#pragma once

#include "DspCommon.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace cartucho::dsp {

// Chorus, flanger e ensemble de cordas estéreos.
// Cada voz lê a linha de atraso do seu canal de origem com interpolação Hermite de 4 pontos
// e é enviada ao lado de saída (voz par -> esquerda, ímpar -> direita). LFOs com fases
// desfasadas dão a largura estéreo. O flanger realimenta a saída atrasada.
// prepare() aloca; setSettings(), process() e reset() não alocam nem travam.

enum class ModulationMode { Chorus, Flanger, Ensemble };

struct ModulationSettings {
    ModulationMode mode = ModulationMode::Chorus;
    int voices = 4;            // Chorus: 3 a 6 vozes. Flanger: 2. Ensemble: 6 (fixo).
    float rateHz = 0.6f;       // 0,05 a 10 Hz
    float depth = 0.5f;        // 0 a 1 (fração da profundidade máxima do modo)
    float baseDelayMs = 15.0f; // Chorus 5-30 ms; Flanger 0,3-5 ms; Ensemble 8-20 ms
    float feedback = 0.0f;     // só flanger: -0,9 a 0,9
    float mix = 0.5f;          // 0 = seco; 1 = molhado
};

class StereoModulator {
  public:
    static constexpr int kMaxVoices = 6;

    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        const int maxSamples = static_cast<int>(0.060 * sampleRate);
        for (auto &line : lines_) {
            line.prepare(maxSamples);
        }
        rateSmoother_.prepare(sampleRate, 0.05f);
        depthSmoother_.prepare(sampleRate, 0.05f);
        baseSmoother_.prepare(sampleRate, 0.05f);
        mixSmoother_.prepare(sampleRate, 0.02f);
        feedbackSmoother_.prepare(sampleRate, 0.02f);
        // Coeficiente do filtro de agudos do ensemble (~7 kHz).
        toneCoeff_ = static_cast<float>(std::exp(-kTwoPi * 7000.0 / sampleRate));
        reset();
        setSettings(settings_);
        rateSmoother_.reset(rateTarget_);
        depthSmoother_.reset(depthTarget_);
        baseSmoother_.reset(baseTarget_);
        mixSmoother_.reset(mixTarget_);
        feedbackSmoother_.reset(feedbackTarget_);
    }

    void reset() noexcept {
        for (auto &line : lines_) {
            line.clear();
        }
        for (int v = 0; v < kMaxVoices; ++v) {
            phase_[v] = kPhaseOffset[v];
        }
        lastOut_.fill(0.0f);
        tone_.fill(0.0f);
    }

    void setSettings(const ModulationSettings &s) noexcept {
        settings_ = s;
        switch (s.mode) {
        case ModulationMode::Chorus:
            voices_ = std::clamp(s.voices, 3, 6);
            baseTarget_ = std::clamp(s.baseDelayMs, 5.0f, 30.0f);
            maxDepthMs_ = 5.0f;
            feedbackTarget_ = 0.0f;
            break;
        case ModulationMode::Flanger:
            voices_ = 2;
            baseTarget_ = std::clamp(s.baseDelayMs, 0.3f, 5.0f);
            maxDepthMs_ = 2.0f;
            feedbackTarget_ = std::clamp(s.feedback, -0.9f, 0.9f);
            break;
        case ModulationMode::Ensemble:
            voices_ = kMaxVoices;
            baseTarget_ = std::clamp(s.baseDelayMs, 8.0f, 20.0f);
            maxDepthMs_ = 2.5f;
            feedbackTarget_ = 0.0f;
            break;
        }
        rateTarget_ = std::clamp(s.rateHz, 0.05f, 10.0f);
        depthTarget_ = std::clamp(s.depth, 0.0f, 1.0f);
        mixTarget_ = std::clamp(s.mix, 0.0f, 1.0f);
        ensemble_ = s.mode == ModulationMode::Ensemble;
        flanger_ = s.mode == ModulationMode::Flanger;
        // Cada lado tem sua contagem de vozes (voz par -> esquerda, ímpar -> direita).
        sideGain_[0] = 1.0f / static_cast<float>(std::max(1, (voices_ + 1) / 2));
        sideGain_[1] = 1.0f / static_cast<float>(std::max(1, voices_ / 2));
        rateSmoother_.setTarget(rateTarget_);
        depthSmoother_.setTarget(depthTarget_);
        baseSmoother_.setTarget(baseTarget_);
        mixSmoother_.setTarget(mixTarget_);
        feedbackSmoother_.setTarget(feedbackTarget_);
    }

    // In-place. Qualquer tamanho de bloco; o resultado é igual amostra a amostra.
    void process(float *left, float *right, int numSamples) noexcept {
        const float invSr = static_cast<float>(1.0 / sampleRate_);
        const float msToSamples = static_cast<float>(sampleRate_ * 0.001);
        for (int n = 0; n < numSamples; ++n) {
            const float dry[2] = {left[n], right[n]};
            const float rate = rateSmoother_.next();
            const float depthMs = depthSmoother_.next() * maxDepthMs_;
            const float baseSamples = baseSmoother_.next() * msToSamples;
            const float depthSamples = depthMs * msToSamples;
            const float mix = mixSmoother_.next();
            const float feedback = feedbackSmoother_.next();

            for (int c = 0; c < 2; ++c) {
                lines_[c].push(flushDenormal(dry[c] + feedback * lastOut_[c]));
            }

            std::array<float, 2> wet{0.0f, 0.0f};
            for (int v = 0; v < voices_; ++v) {
                const int channel = v & 1;
                const float voiceRate = ensemble_ ? rate * kEnsembleRatio[v] : rate;
                phase_[v] += voiceRate * invSr;
                if (phase_[v] >= 1.0f) {
                    phase_[v] -= 1.0f;
                }
                const float lfo = 0.5f + 0.5f * std::sin(kTwoPi * phase_[v]);
                const float delay = std::max(3.0f, baseSamples + depthSamples * lfo);
                // Após push(x_n), readHermite(d) lê x_(n+1-d): +1 faz o atraso pedido ser o real.
                wet[channel] += lines_[channel].readHermite(delay + 1.0f);
            }

            for (int c = 0; c < 2; ++c) {
                float w = wet[c] * sideGain_[c];
                if (ensemble_) {
                    // Filtro de agudos suave: dá o caráter de cordas e tira a aspereza.
                    tone_[c] = flushDenormal((1.0f - toneCoeff_) * w + toneCoeff_ * tone_[c]);
                    w = tone_[c];
                }
                lastOut_[c] = flanger_ ? w : 0.0f;
                const float out = dry[c] * (1.0f - mix) + w * mix;
                if (c == 0) {
                    left[n] = out;
                } else {
                    right[n] = out;
                }
            }
        }
    }

    const ModulationSettings &settings() const noexcept { return settings_; }
    int activeVoices() const noexcept { return voices_; }

  private:
    static constexpr std::array<float, kMaxVoices> kPhaseOffset = {0.0f,   0.618f, 0.236f,
                                                                   0.854f, 0.472f, 0.090f};
    static constexpr std::array<float, kMaxVoices> kEnsembleRatio = {1.00f, 1.07f, 0.93f,
                                                                     1.13f, 0.88f, 1.19f};

    ModulationSettings settings_{};
    double sampleRate_ = 48000.0;
    std::array<DelayLine, 2> lines_{};
    std::array<float, kMaxVoices> phase_{};
    std::array<float, 2> lastOut_{};
    std::array<float, 2> tone_{};
    int voices_ = 4;
    std::array<float, 2> sideGain_{0.5f, 0.5f};
    float maxDepthMs_ = 5.0f;
    float toneCoeff_ = 0.0f;
    bool ensemble_ = false;
    bool flanger_ = false;

    float rateTarget_ = 0.6f, depthTarget_ = 0.5f, baseTarget_ = 15.0f;
    float mixTarget_ = 0.5f, feedbackTarget_ = 0.0f;
    OnePoleSmoother rateSmoother_, depthSmoother_, baseSmoother_, mixSmoother_, feedbackSmoother_;
};

} // namespace cartucho::dsp
