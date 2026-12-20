#pragma once

#include "DspCommon.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace cartucho::dsp {

// Reverb estéreo em rede de atraso com realimentação (FDN de 8 linhas).
// Topologia: pré-atraso -> difusores allpass (um conjunto por canal) -> FDN com
// matriz de Householder, ganho por linha para o RT60 pedido, filtro one-pole de
// amortecimento na realimentação e modulação lenta dos atrasos (quebra o toque metálico).
// Tudo é tratado por amostra, portanto qualquer tamanho de bloco dá o mesmo resultado.
// prepare() aloca; setSettings(), process() e reset() não alocam nem travam.

enum class ReverbType { Plate, Hall };

struct ReverbSettings {
    ReverbType type = ReverbType::Hall;
    float rt60Seconds = 2.5f; // 0,1 a 30 s: decaimento em baixas frequências
    float damping = 0.35f;    // 0 = sem amortecimento de agudos; 1 = agudos caem ~85% mais rápido
    float preDelayMs = 15.0f; // 0 a 200 ms
    float size = 1.0f;        // 0,5 a 1,5: escala do comprimento das linhas
    float modulation = 1.0f;  // 0 = atrasos fixos (com toque metálico); 1 = modulação padrão
    float mix = 0.35f;        // 0 = só seco; 1 = só molhado
};

class StereoReverb {
  public:
    static constexpr int kLines = 8;

    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        invSampleRate_ = 1.0 / sampleRate;
        const int maxSamples = msToSamples(kMaxDelayMs);
        for (auto &line : lines_) {
            line.prepare(maxSamples);
        }
        for (int c = 0; c < 2; ++c) {
            pre_[c].prepare(maxSamples);
            for (int k = 0; k < kAllpassPerChannel; ++k) {
                allpass_[c][k].line.prepare(msToSamples(kAllpassMs[c][k]) + 16);
                allpass_[c][k].length = std::max(1, msToSamples(kAllpassMs[c][k]));
            }
        }
        paramCoeff_ = smoothCoeff(0.03);
        delayCoeff_ = smoothCoeff(0.2);
        reset();
        setSettings(settings_);
        // Os valores atuais partem dos alvos para não haver rampa inicial.
        for (int i = 0; i < kLines; ++i) {
            baseCur_[i] = baseTarget_[i];
            gainCur_[i] = gainTarget_[i];
            pCur_[i] = pTarget_[i];
        }
        preCur_ = preTarget_;
        mixCur_ = mixTarget_;
        outCur_ = outTarget_;
        apGainCur_[0] = apGainCur_[1] = apGainTarget_;
    }

    void reset() noexcept {
        for (auto &line : lines_) {
            line.clear();
        }
        for (int c = 0; c < 2; ++c) {
            pre_[c].clear();
            for (auto &ap : allpass_[c]) {
                ap.line.clear();
            }
        }
        lpState_.fill(0.0f);
    }

    void setSettings(const ReverbSettings &s) noexcept {
        settings_ = s;
        const float rt60 = clampf(s.rt60Seconds, 0.1f, 30.0f);
        const float damping = clampf(s.damping, 0.0f, 1.0f);
        const float size = clampf(s.size, 0.5f, 1.5f);
        const float modulation = clampf(s.modulation, 0.0f, 1.0f);
        const double sr = sampleRate_;
        // Alvo de RT60 para altas frequências: mais curto quando há amortecimento.
        const double rtHigh = rt60 * (1.0 - 0.85 * damping);
        const float *table = s.type == ReverbType::Plate ? kPlateLinesMs : kHallLinesMs;
        for (int i = 0; i < kLines; ++i) {
            const float lengthMs = table[i] * size;
            const double lengthSamples = static_cast<double>(lengthMs) * sr * 0.001;
            const double lowGain = std::pow(10.0, -3.0 * lengthSamples / (rt60 * sr));
            const double highGain = std::pow(10.0, -3.0 * lengthSamples / (rtHigh * sr));
            // Filtro (1-p)/(1-p z^-1): ganho 1 em DC e (1-p)/(1+p) em Nyquist.
            const double ratio = highGain / lowGain;
            const double p = (1.0 - ratio) / (1.0 + ratio);
            gainTarget_[i] = static_cast<float>(std::min(lowGain, 0.99999));
            pTarget_[i] = static_cast<float>(std::clamp(p, 0.0, 0.98));
            baseTarget_[i] = static_cast<float>(lengthSamples);
            depth_[i] = static_cast<float>(kModDepthMs * 0.001 * sr * modulation);
        }
        const float typeAllpass = s.type == ReverbType::Plate ? 0.75f : 0.6f;
        apGainTarget_ = typeAllpass;
        preTarget_ = static_cast<float>(std::max(3.0, clampf(s.preDelayMs, 0.0f, 200.0f) * 0.001 * sr));
        mixTarget_ = clampf(s.mix, 0.0f, 1.0f);
        outTarget_ = static_cast<float>(kWetScale / std::sqrt(1.0 + rt60 * 0.5));
    }

    // In-place: left e right têm numSamples amostras. Pode ser chamado com qualquer tamanho.
    void process(float *left, float *right, int numSamples) noexcept {
        for (int n = 0; n < numSamples; ++n) {
            const float dryL = left[n];
            const float dryR = right[n];

            preCur_ += (preTarget_ - preCur_) * delayCoeff_;
            pre_[0].push(dryL);
            pre_[1].push(dryR);
            float xl = pre_[0].readHermite(preCur_);
            float xr = pre_[1].readHermite(preCur_);

            apGainCur_[0] += (apGainTarget_ - apGainCur_[0]) * paramCoeff_;
            apGainCur_[1] = apGainCur_[0];
            for (auto &ap : allpass_[0]) {
                xl = ap.process(xl, apGainCur_[0]);
            }
            for (auto &ap : allpass_[1]) {
                xr = ap.process(xr, apGainCur_[1]);
            }

            std::array<float, kLines> out{};
            for (int i = 0; i < kLines; ++i) {
                baseCur_[i] += (baseTarget_[i] - baseCur_[i]) * delayCoeff_;
                gainCur_[i] += (gainTarget_[i] - gainCur_[i]) * paramCoeff_;
                pCur_[i] += (pTarget_[i] - pCur_[i]) * paramCoeff_;
                phase_[i] += kLfoHz[i] * static_cast<float>(invSampleRate_);
                if (phase_[i] >= 1.0f) {
                    phase_[i] -= 1.0f;
                }
                const float modulated = baseCur_[i] + depth_[i] * std::sin(kTwoPi * phase_[i]);
                out[i] = lines_[i].readHermite(std::max(3.0f, modulated));
            }

            // Amortecimento (one-pole) e ganho por linha, depois matriz de Householder.
            std::array<float, kLines> fb{};
            float sum = 0.0f;
            for (int i = 0; i < kLines; ++i) {
                lpState_[i] = flushDenormal((1.0f - pCur_[i]) * out[i] + pCur_[i] * lpState_[i]);
                fb[i] = gainCur_[i] * lpState_[i];
                sum += fb[i];
            }
            const float householder = 0.25f * sum; // 2/N com N = 8
            for (int i = 0; i < kLines; ++i) {
                // Linhas pares recebem a entrada esquerda, ímpares a direita.
                const float input = ((i & 1) == 0 ? xl : xr) * 0.5f;
                lines_[i].push(flushDenormal(input + fb[i] - householder));
            }

            float wetL = 0.0f;
            float wetR = 0.0f;
            for (int i = 0; i < kLines; i += 2) {
                wetL += out[i];
                wetR += out[i + 1];
            }
            mixCur_ += (mixTarget_ - mixCur_) * paramCoeff_;
            outCur_ += (outTarget_ - outCur_) * paramCoeff_;
            left[n] = dryL * (1.0f - mixCur_) + wetL * outCur_ * mixCur_;
            right[n] = dryR * (1.0f - mixCur_) + wetR * outCur_ * mixCur_;
        }
    }

    const ReverbSettings &settings() const noexcept { return settings_; }

  private:
    struct Allpass {
        DelayLine line;
        int length = 1;
        // Difusor de Schroeder: saída = d - g*x; grava x + g*d.
        float process(float x, float g) noexcept {
            const float d = line.readInt(length);
            const float y = d - g * x;
            line.push(flushDenormal(x + g * d));
            return y;
        }
    };

    static constexpr int kAllpassPerChannel = 4;
    static constexpr float kMaxDelayMs = 220.0f;
    static constexpr float kModDepthMs = 0.12f;
    static constexpr double kWetScale = 0.5;

    static constexpr float kPlateLinesMs[kLines] = {17.3f, 21.9f, 27.4f, 31.8f, 37.9f, 43.6f, 51.2f, 59.7f};
    static constexpr float kHallLinesMs[kLines] = {47.1f, 56.3f, 63.9f, 71.7f, 79.4f, 88.3f, 97.9f, 109.1f};
    static constexpr float kLfoHz[kLines] = {0.31f, 0.37f, 0.41f, 0.47f, 0.53f, 0.59f, 0.67f, 0.73f};
    static constexpr float kAllpassMs[2][kAllpassPerChannel] = {
        {4.8f, 6.3f, 9.1f, 12.7f},
        {5.9f, 7.7f, 10.9f, 14.3f},
    };

    static float clampf(float v, float lo, float hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

    int msToSamples(float ms) const noexcept {
        return static_cast<int>(static_cast<double>(ms) * sampleRate_ * 0.001);
    }

    float smoothCoeff(double seconds) const noexcept {
        return static_cast<float>(1.0 - std::exp(-1.0 / (seconds * sampleRate_)));
    }

    ReverbSettings settings_{};
    double sampleRate_ = 48000.0;
    double invSampleRate_ = 1.0 / 48000.0;
    float paramCoeff_ = 0.0f;
    float delayCoeff_ = 0.0f;

    std::array<DelayLine, kLines> lines_{};
    std::array<DelayLine, 2> pre_{};
    std::array<std::array<Allpass, kAllpassPerChannel>, 2> allpass_{};

    std::array<float, kLines> baseTarget_{}, baseCur_{};
    std::array<float, kLines> gainTarget_{}, gainCur_{};
    std::array<float, kLines> pTarget_{}, pCur_{};
    std::array<float, kLines> depth_{};
    std::array<float, kLines> phase_{};
    std::array<float, kLines> lpState_{};
    float preTarget_ = 1.0f, preCur_ = 1.0f;
    float apGainTarget_ = 0.6f;
    std::array<float, 2> apGainCur_{0.6f, 0.6f};
    float mixTarget_ = 0.35f, mixCur_ = 0.35f;
    float outTarget_ = 1.0f, outCur_ = 1.0f;
};

} // namespace cartucho::dsp
