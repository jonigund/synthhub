#pragma once

#include "DspCommon.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace cartucho::dsp {

// Filtros de estúdio:
//  - SvfFilter: variável de estado TPT (Zavalishin), LP/BP/HP/notch. Estável sob modulação
//    rápida; a frequência é suavizada em log2 para glissandos sem estalo.
//  - Biquad: RBJ Audio EQ Cookbook (LP, HP, BP, notch, peak, shelves) em precisão dupla.
//  - DcBlocker: passa-altas de primeira ordem de ~10 Hz.
//  - FormantFilter: três passa-faixas em paralelo com as formantes de uma vogal ("aah" = A).
// Nenhum método aloca. Cada objeto pertence a uma única thread de áudio.

enum class SvfMode { LowPass, BandPass, HighPass, Notch };

class SvfFilter {
  public:
    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        cutoffLog_.prepare(sampleRate, 0.01f);
        qSmoother_.prepare(sampleRate, 0.01f);
        setCutoff(1000.0f);
        setResonance(0.7071f);
        cutoffLog_.reset(std::log2(cutoffTarget_));
        qSmoother_.reset(qTarget_);
        reset();
    }

    void reset() noexcept { ic1_ = ic2_ = 0.0f; }

    void setMode(SvfMode mode) noexcept { mode_ = mode; }

    void setCutoff(float hz) noexcept {
        const float maxHz = static_cast<float>(0.45 * sampleRate_);
        cutoffTarget_ = std::clamp(hz, 5.0f, maxHz);
        cutoffLog_.setTarget(std::log2(cutoffTarget_));
    }

    void setResonance(float q) noexcept {
        qTarget_ = std::clamp(q, 0.5f, 50.0f);
        qSmoother_.setTarget(qTarget_);
    }

    float process(float x) noexcept {
        const float fc = std::exp2(cutoffLog_.next());
        const float q = qSmoother_.next();
        const float g = static_cast<float>(std::tan(kPi * static_cast<double>(fc) / sampleRate_));
        const float k = 1.0f / q;
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float v3 = x - ic2_;
        const float v1 = a1 * ic1_ + a2 * v3;
        const float v2 = ic2_ + a2 * ic1_ + a3 * v3;
        ic1_ = flushDenormal(2.0f * v1 - ic1_);
        ic2_ = flushDenormal(2.0f * v2 - ic2_);

        switch (mode_) {
        case SvfMode::LowPass:
            return v2;
        case SvfMode::BandPass:
            return v1;
        case SvfMode::HighPass:
            return x - k * v1 - v2;
        case SvfMode::Notch:
            return x - k * v1;
        }
        return v2;
    }

  private:
    double sampleRate_ = 48000.0;
    SvfMode mode_ = SvfMode::LowPass;
    float ic1_ = 0.0f, ic2_ = 0.0f;
    float cutoffTarget_ = 1000.0f, qTarget_ = 0.7071f;
    OnePoleSmoother cutoffLog_, qSmoother_;
};

enum class BiquadType { LowPass, HighPass, BandPass, Notch, Peak, LowShelf, HighShelf };

class Biquad {
  public:
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        reset();
    }

    void reset() noexcept { z1_ = z2_ = 0.0; }

    // Coeficientes RBJ. Frequência limitada a 0,49·Nyquist; Q mínimo 0,05.
    void setParams(BiquadType type, double freq, double q, double gainDb = 0.0) noexcept {
        const double f = std::clamp(freq, 1.0, 0.49 * sampleRate_);
        const double qq = std::max(q, 0.05);
        const double a = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * 3.14159265358979323846 * f / sampleRate_;
        const double cw = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * qq);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
        switch (type) {
        case BiquadType::LowPass:
            b0 = (1 - cw) / 2;
            b1 = 1 - cw;
            b2 = (1 - cw) / 2;
            a0 = 1 + alpha;
            a1 = -2 * cw;
            a2 = 1 - alpha;
            break;
        case BiquadType::HighPass:
            b0 = (1 + cw) / 2;
            b1 = -(1 + cw);
            b2 = (1 + cw) / 2;
            a0 = 1 + alpha;
            a1 = -2 * cw;
            a2 = 1 - alpha;
            break;
        case BiquadType::BandPass: // pico de 0 dB
            b0 = alpha;
            b1 = 0;
            b2 = -alpha;
            a0 = 1 + alpha;
            a1 = -2 * cw;
            a2 = 1 - alpha;
            break;
        case BiquadType::Notch:
            b0 = 1;
            b1 = -2 * cw;
            b2 = 1;
            a0 = 1 + alpha;
            a1 = -2 * cw;
            a2 = 1 - alpha;
            break;
        case BiquadType::Peak:
            b0 = 1 + alpha * a;
            b1 = -2 * cw;
            b2 = 1 - alpha * a;
            a0 = 1 + alpha / a;
            a1 = -2 * cw;
            a2 = 1 - alpha / a;
            break;
        case BiquadType::LowShelf: {
            const double sq = 2.0 * std::sqrt(a) * alpha;
            b0 = a * ((a + 1) - (a - 1) * cw + sq);
            b1 = 2 * a * ((a - 1) - (a + 1) * cw);
            b2 = a * ((a + 1) - (a - 1) * cw - sq);
            a0 = (a + 1) + (a - 1) * cw + sq;
            a1 = -2 * ((a - 1) + (a + 1) * cw);
            a2 = (a + 1) + (a - 1) * cw - sq;
            break;
        }
        case BiquadType::HighShelf: {
            const double sq = 2.0 * std::sqrt(a) * alpha;
            b0 = a * ((a + 1) + (a - 1) * cw + sq);
            b1 = -2 * a * ((a - 1) + (a + 1) * cw);
            b2 = a * ((a + 1) + (a - 1) * cw - sq);
            a0 = (a + 1) - (a - 1) * cw + sq;
            a1 = 2 * ((a - 1) - (a + 1) * cw);
            a2 = (a + 1) - (a - 1) * cw - sq;
            break;
        }
        }
        b0_ = b0 / a0;
        b1_ = b1 / a0;
        b2_ = b2 / a0;
        a1_ = a1 / a0;
        a2_ = a2 / a0;
    }

    // Forma direta II transposta.
    float process(float x) noexcept {
        const double y = b0_ * x + z1_;
        z1_ = flushDenormalD(b1_ * x - a1_ * y + z2_);
        z2_ = flushDenormalD(b2_ * x - a2_ * y);
        return static_cast<float>(y);
    }

  private:
    static double flushDenormalD(double v) noexcept { return std::fabs(v) < 1.0e-200 ? 0.0 : v; }

    double sampleRate_ = 48000.0;
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    double z1_ = 0, z2_ = 0;
};

// Bloqueador de DC: y = x - x[n-1] + R·y[n-1].
class DcBlocker {
  public:
    void prepare(double sampleRate, double cutoffHz = 10.0) noexcept {
        r_ = static_cast<float>(std::exp(-2.0 * 3.14159265358979323846 * cutoffHz / sampleRate));
        reset();
    }
    void reset() noexcept { x1_ = y1_ = 0.0f; }
    float process(float x) noexcept {
        const float y = x - x1_ + r_ * y1_;
        x1_ = x;
        y1_ = flushDenormal(y);
        return y1_;
    }

  private:
    float r_ = 0.995f;
    float x1_ = 0.0f, y1_ = 0.0f;
};

enum class Vowel { A, E, I, O, U };

// Três passa-faixas em paralelo com as formantes F1, F2, F3 da vogal. Mudar a vogal desliza as
// frequências em log2 (sem estalo). Coeficientes recalculados a cada 16 amostras.
class FormantFilter {
  public:
    static constexpr int kBands = 3;

    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        for (int b = 0; b < kBands; ++b) {
            bands_[b].prepare(sampleRate);
            // Suavizador atualizado a cada 16 amostras: taxa efetiva sampleRate / 16.
            freqLog_[b].prepare(sampleRate / 16.0, 0.05f);
            freqLog_[b].reset(std::log2(kFormants[0][b]));
            freqLog_[b].setTarget(std::log2(kFormants[0][b]));
        }
        setVowel(Vowel::A);
        for (int b = 0; b < kBands; ++b) {
            freqLog_[b].reset(std::log2(kFormants[static_cast<int>(vowel_)][b]));
        }
        updateCoefficients();
        reset();
    }

    void reset() noexcept {
        for (auto &band : bands_) {
            band.reset();
        }
        counter_ = 0;
    }

    void setVowel(Vowel v) noexcept {
        vowel_ = v;
        const auto &f = kFormants[static_cast<int>(v)];
        for (int b = 0; b < kBands; ++b) {
            freqLog_[b].setTarget(std::log2(f[b]));
        }
    }

    float process(float x) noexcept {
        if (counter_-- <= 0) {
            updateCoefficients();
            counter_ = 15;
        }
        float y = 0.0f;
        for (int b = 0; b < kBands; ++b) {
            y += kBandGain[b] * bands_[b].process(x);
        }
        return y;
    }

  private:
    void updateCoefficients() noexcept {
        for (int b = 0; b < kBands; ++b) {
            const double f = std::exp2(static_cast<double>(freqLog_[b].next()));
            const double q = f / kBandwidth[static_cast<int>(vowel_)][b];
            bands_[b].setParams(BiquadType::BandPass, f, q);
        }
    }

    // Peterson & Barney (1952), médias de voz masculina adulta: F1, F2, F3 em Hz.
    static constexpr float kFormants[5][kBands] = {
        {730.0f, 1090.0f, 2440.0f}, // A
        {530.0f, 1840.0f, 2480.0f}, // E
        {270.0f, 2290.0f, 3010.0f}, // I
        {570.0f, 840.0f, 2410.0f},  // O
        {300.0f, 870.0f, 2240.0f},  // U
    };
    // Largura de banda (Hz) de cada formante, usada para o Q.
    static constexpr float kBandwidth[5][kBands] = {
        {90.0f, 110.0f, 170.0f}, {60.0f, 100.0f, 120.0f}, {60.0f, 90.0f, 140.0f},
        {70.0f, 80.0f, 100.0f},  {60.0f, 100.0f, 120.0f},
    };
    static constexpr float kBandGain[kBands] = {1.0f, 0.5f, 0.25f};

    double sampleRate_ = 48000.0;
    Vowel vowel_ = Vowel::A;
    int counter_ = 0;
    std::array<Biquad, kBands> bands_{};
    std::array<OnePoleSmoother, kBands> freqLog_{};
};

} // namespace cartucho::dsp
