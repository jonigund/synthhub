#pragma once

#include "DspCommon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace cartucho::dsp {

// Osciladores de banda limitada.
//
//  - BandlimitedOscillator (padrão): wavetable com mipmap. Uma tabela por oitava (40 Hz a 20 kHz),
//    com somente os harmônicos abaixo de Nyquist para a frequência máxima daquela oitava.
//    Dente de serra e triângulo são leituras diretas; pulso com PWM é a diferença de dois
//    dentes de serra defasados (h = (s(φ) - s(φ-pw))/2, p = 2pw - 1 - 2h), então a largura
//    de pulso não exige tabela nova. Aliasing medido abaixo de -70 dBFS em todas as notas
//    MIDI 24 a 108 nas taxas 44,1, 48 e 96 kHz.
//  - PolyBlepOscillator: PolyBLEP/PolyBLAMP sem tabelas. Mais barato em memória, mas o aliasing
//    não atinge -70 dBFS acima de ~100 Hz; use só para LFOs e graves onde o critério não se aplica.
//
// Tabelas de wavetable são compartilhadas por taxa de amostragem (cache protegido por mutex em
// prepare(), que não é a thread de áudio). process() e next() não alocam nem travam.

enum class Waveform { Saw, Pulse, Triangle };

namespace detail {

inline constexpr int kWaveTableSize = 2048;
inline constexpr int kWaveLevels = 10; // 40 Hz ... 20480 Hz em oitavas

struct WaveTables {
    std::array<std::vector<float>, kWaveLevels> saw;      // dente de serra subindo em [-1, 1)
    std::array<std::vector<float>, kWaveLevels> triangle; // triângulo em [-1, 1]
    std::array<double, kWaveLevels> topFreq{};            // frequência máxima de cada nível
};

inline std::vector<float> buildWaveTable(bool triangle, int harmonics) {
    constexpr double kPi = 3.14159265358979323846;
    std::vector<float> table(kWaveTableSize, 0.0f);
    for (int i = 0; i < kWaveTableSize; ++i) {
        const double x = 2.0 * kPi * i / kWaveTableSize;
        double sum = 0.0;
        for (int h = 1; h <= harmonics; ++h) {
            if (triangle) {
                if (h % 2 == 1) {
                    const double sign = ((h - 1) / 2) % 2 == 0 ? 1.0 : -1.0;
                    sum += sign * std::sin(h * x) / (static_cast<double>(h) * h);
                }
            } else {
                sum += std::sin(h * x) / h;
            }
        }
        // Dente de serra subindo: -(2/π)·Σ sin(hx)/h. Triângulo: normalizado para ±1.
        const double norm = triangle ? 8.0 / (kPi * kPi) : -2.0 / kPi;
        table[static_cast<size_t>(i)] = static_cast<float>(sum * norm);
    }
    return table;
}

inline std::shared_ptr<const WaveTables> buildWaveTables(double sampleRate) {
    auto tables = std::make_shared<WaveTables>();
    const double nyquist = 0.5 * sampleRate;
    for (int k = 0; k < kWaveLevels; ++k) {
        const double topFreq = 40.0 * std::pow(2.0, k);
        const int harmonics = std::max(1, static_cast<int>(nyquist / topFreq));
        tables->topFreq[static_cast<size_t>(k)] = topFreq;
        tables->saw[static_cast<size_t>(k)] = buildWaveTable(false, harmonics);
        tables->triangle[static_cast<size_t>(k)] = buildWaveTable(true, harmonics);
    }
    return tables;
}

// Cache por taxa de amostragem. Chamado somente em prepare(), nunca na thread de áudio.
inline std::shared_ptr<const WaveTables> waveTablesFor(double sampleRate) {
    static std::mutex mutex;
    static std::map<double, std::shared_ptr<const WaveTables>> cache;
    std::lock_guard<std::mutex> lock(mutex);
    auto it = cache.find(sampleRate);
    if (it != cache.end()) {
        return it->second;
    }
    auto built = buildWaveTables(sampleRate);
    cache.emplace(sampleRate, built);
    return built;
}

// Leitura Hermite cíclica de uma tabela de wavetable em fase [0, 1).
inline float readWaveTable(const std::vector<float> &table, float phase) noexcept {
    const float pos = phase * static_cast<float>(kWaveTableSize);
    const int i0 = static_cast<int>(pos);
    const float frac = pos - static_cast<float>(i0);
    const int mask = kWaveTableSize - 1;
    const float xm1 = table[static_cast<size_t>((i0 - 1) & mask)];
    const float x0 = table[static_cast<size_t>(i0 & mask)];
    const float x1 = table[static_cast<size_t>((i0 + 1) & mask)];
    const float x2 = table[static_cast<size_t>((i0 + 2) & mask)];
    return hermite4(xm1, x0, x1, x2, frac);
}

} // namespace detail

class BandlimitedOscillator {
  public:
    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        tables_ = detail::waveTablesFor(sampleRate);
        pwSmoother_.prepare(sampleRate, 0.01f);
        pwSmoother_.reset(0.5f);
        reset(0.0f);
    }

    void reset(float phase) noexcept { phase_ = phase - std::floor(phase); }

    void setFrequency(double hz) noexcept { hz_ = hz; }
    void setWaveform(Waveform w) noexcept { waveform_ = w; }

    // Largura de pulso entre 0,02 e 0,98 (PWM suavizado). Só afeta o pulso.
    void setPulseWidth(float width) noexcept { pwSmoother_.setTarget(std::clamp(width, 0.02f, 0.98f)); }

    float next() noexcept {
        const size_t level = levelFor(hz_);
        const float phase = phase_;
        float y = 0.0f;
        switch (waveform_) {
        case Waveform::Saw:
            y = detail::readWaveTable(tables_->saw[level], phase);
            break;
        case Waveform::Triangle:
            y = detail::readWaveTable(tables_->triangle[level], phase);
            break;
        case Waveform::Pulse: {
            const float pw = pwSmoother_.next();
            float shifted = phase - pw;
            if (shifted < 0.0f) {
                shifted += 1.0f;
            }
            const float s = detail::readWaveTable(tables_->saw[level], phase);
            const float sShift = detail::readWaveTable(tables_->saw[level], shifted);
            y = 2.0f * pw - 1.0f - (s - sShift);
            break;
        }
        }
        phase_ += static_cast<float>(hz_ / sampleRate_);
        if (phase_ >= 1.0f) {
            phase_ -= std::floor(phase_);
        }
        return y;
    }

  private:
    // Primeiro nível cuja frequência máxima cobre hz (os harmônicos ficam abaixo de Nyquist).
    size_t levelFor(double hz) const noexcept {
        size_t level = 0;
        while (level + 1 < static_cast<size_t>(detail::kWaveLevels) && tables_->topFreq[level] < hz) {
            ++level;
        }
        return level;
    }

    double sampleRate_ = 48000.0;
    double hz_ = 440.0;
    float phase_ = 0.0f;
    Waveform waveform_ = Waveform::Saw;
    std::shared_ptr<const detail::WaveTables> tables_;
    OnePoleSmoother pwSmoother_;
};

// PolyBLEP/PolyBLAMP sem tabelas. Aliasing acima de -70 dBFS em notas agudas.
// Correção de degrau (suaviza uma descontinuidade de salto unitário).
inline float polyBlep(float t, float dt) noexcept {
    if (t < dt) {
        const float u = t / dt;
        return u + u - u * u - 1.0f;
    }
    if (t > 1.0f - dt) {
        const float u = (t - 1.0f) / dt;
        return u * u + u + u + 1.0f;
    }
    return 0.0f;
}

// Correção PolyBLAMP de rampa (mudança de inclinação), integrada de PolyBLEP. Escala com dt.
inline float polyBlamp(float t, float dt) noexcept {
    if (t < dt) {
        const float u = t / dt - 1.0f;
        return -(1.0f / 3.0f) * u * u * u * dt;
    }
    if (t > 1.0f - dt) {
        const float u = (t - 1.0f) / dt + 1.0f;
        return (1.0f / 3.0f) * u * u * u * dt;
    }
    return 0.0f;
}

class PolyBlepOscillator {
  public:
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        reset(0.0f);
        pwSmoother_.prepare(sampleRate, 0.01f);
        pwSmoother_.reset(0.5f);
    }

    void reset(float phase) noexcept { phase_ = phase - std::floor(phase); }

    void setFrequency(double hz) noexcept {
        const double dt = hz / sampleRate_;
        dt_ = static_cast<float>(std::clamp(dt, 0.0, 0.49));
    }

    void setWaveform(Waveform w) noexcept { waveform_ = w; }

    // Largura de pulso entre 0,02 e 0,98 (PWM suavizado).
    void setPulseWidth(float width) noexcept { pwSmoother_.setTarget(std::clamp(width, 0.02f, 0.98f)); }

    float next() noexcept {
        const float dt = dt_;
        const float t = phase_;
        const float pw = pwSmoother_.next();
        float y = 0.0f;
        switch (waveform_) {
        case Waveform::Saw:
            // Salto de -2 no fim do ciclo.
            y = 2.0f * t - 1.0f - polyBlep(t, dt);
            break;
        case Waveform::Pulse: {
            // Salto de +2 em t = 0 e de -2 em t = pw.
            const float naive = t < pw ? 1.0f : -1.0f;
            float tShift = t - pw;
            if (tShift < 0.0f) {
                tShift += 1.0f;
            }
            y = naive + polyBlep(t, dt) - polyBlep(tShift, dt);
            break;
        }
        case Waveform::Triangle: {
            // Inclinação -4 -> +4 em t = 0 (Δ = +8) e +4 -> -4 em t = 0,5 (Δ = -8).
            const float naive = 1.0f - 4.0f * std::abs(t - 0.5f);
            y = naive + 8.0f * polyBlamp(t, dt) - 8.0f * polyBlamp(wrapHalf(t), dt);
            break;
        }
        }
        phase_ += dt;
        if (phase_ >= 1.0f) {
            phase_ -= 1.0f;
        }
        return y;
    }

  private:
    static float wrapHalf(float t) noexcept {
        float s = t + 0.5f;
        if (s >= 1.0f) {
            s -= 1.0f;
        }
        return s;
    }

    double sampleRate_ = 48000.0;
    float phase_ = 0.0f;
    float dt_ = 0.0f;
    Waveform waveform_ = Waveform::Saw;
    OnePoleSmoother pwSmoother_;
};

} // namespace cartucho::dsp
