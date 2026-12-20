#pragma once

#include "DspCommon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace cartucho::dsp {

// Limitador de pico estéreo com look-ahead.
// O ganho exigido por cada amostra entra numa janela deslizante de mínimo (deque monotônica)
// que cobre o look-ahead inteiro. O ganho desce com rampa linear de duração igual ao ataque,
// portanto chega ao alvo antes do pico (ataque <= look-ahead), e sobe com subida exponencial
// (soltura suave). Um mínimo rígido final garante que nenhuma amostra passe do teto.
// Atraso de saída = look-ahead em amostras. prepare() aloca; o resto não aloca.

struct LimiterSettings {
    float ceilingDb = -0.3f; // teto de pico, -24 a 0 dBFS
    float attackMs = 1.5f;   // 0,5 a 2 ms
    float releaseMs = 120.0f;
    float lookaheadMs = 2.0f; // 0,5 a 10 ms; nunca menor que o ataque
};

class StereoLimiter {
  public:
    static constexpr float kMaxLookaheadMs = 10.0f;

    void prepare(double sampleRate) {
        sampleRate_ = sampleRate;
        const int maxSamples = static_cast<int>(kMaxLookaheadMs * 0.001 * sampleRate) + 4;
        ringCapacity_ = maxSamples + 1;
        inL_.assign(static_cast<size_t>(ringCapacity_), 0.0f);
        inR_.assign(static_cast<size_t>(ringCapacity_), 0.0f);
        dequeValue_.assign(static_cast<size_t>(ringCapacity_), 1.0f);
        dequeIndex_.assign(static_cast<size_t>(ringCapacity_), 0);
        reset();
        setSettings(settings_);
    }

    void reset() noexcept {
        std::fill(inL_.begin(), inL_.end(), 0.0f);
        std::fill(inR_.begin(), inR_.end(), 0.0f);
        head_ = tail_ = 0;
        sampleIndex_ = 0;
        gain_ = 1.0f;
    }

    void setSettings(const LimiterSettings &s) noexcept {
        settings_ = s;
        ceiling_ = dbToGain(std::clamp(s.ceilingDb, -24.0f, 0.0f));
        attackSamples_ =
            std::max(1.0, static_cast<double>(std::clamp(s.attackMs, 0.5f, 2.0f)) * 0.001 * sampleRate_);
        lookaheadSamples_ =
            static_cast<int>(std::max(static_cast<double>(std::clamp(s.lookaheadMs, 0.5f, kMaxLookaheadMs)),
                                      static_cast<double>(std::clamp(s.attackMs, 0.5f, 2.0f))) *
                             0.001 * sampleRate_);
        lookaheadSamples_ = std::min(lookaheadSamples_, ringCapacity_ - 2);
        stepDown_ = static_cast<float>(1.0 / attackSamples_);
        const double releaseSamples =
            std::max(1.0, static_cast<double>(std::clamp(s.releaseMs, 5.0f, 2000.0f)) * 0.001 * sampleRate_);
        releaseCoeff_ = static_cast<float>(1.0 - std::exp(-1.0 / releaseSamples));
    }

    int latencySamples() const noexcept { return lookaheadSamples_; }

    // In-place. Atraso de look-ahead na saída; a saída passa a ter latencySamples() de atraso.
    void process(float *left, float *right, int numSamples) noexcept {
        const int ring = ringCapacity_;
        for (int n = 0; n < numSamples; ++n) {
            const float xl = left[n];
            const float xr = right[n];
            const float peak = std::max(std::abs(xl), std::abs(xr));
            const float required = peak > ceiling_ ? ceiling_ / peak : 1.0f;

            // Entrada no ring e no deque monotônico de mínimos (índices de amostra absolutos).
            const int slot = static_cast<int>(sampleIndex_ % ring);
            inL_[static_cast<size_t>(slot)] = xl;
            inR_[static_cast<size_t>(slot)] = xr;
            while (tail_ != head_ && dequeValue_[static_cast<size_t>(prevSlot(tail_))] >= required) {
                tail_ = prevSlot(tail_);
            }
            dequeValue_[static_cast<size_t>(tail_)] = required;
            dequeIndex_[static_cast<size_t>(tail_)] = sampleIndex_;
            tail_ = nextSlot(tail_);
            while (head_ != tail_ &&
                   dequeIndex_[static_cast<size_t>(head_)] < sampleIndex_ - lookaheadSamples_) {
                head_ = nextSlot(head_);
            }
            const float target = dequeValue_[static_cast<size_t>(head_)];

            // Rampa de descida linear (ataque) e subida exponencial (soltura).
            if (target < gain_) {
                gain_ = std::max(target, gain_ - stepDown_);
            } else {
                gain_ += (target - gain_) * releaseCoeff_;
            }
            gain_ = flushDenormal(std::min(gain_, target));

            // Saída: amostra de n - look-ahead, com o ganho que cobre sua janela.
            const int outSlot = static_cast<int>((sampleIndex_ - lookaheadSamples_ + ring * 4LL) % ring);
            left[n] = inL_[static_cast<size_t>(outSlot)] * gain_;
            right[n] = inR_[static_cast<size_t>(outSlot)] * gain_;
            ++sampleIndex_;
        }
    }

  private:
    int nextSlot(int i) const noexcept { return (i + 1) % (ringCapacity_); }
    int prevSlot(int i) const noexcept { return (i + ringCapacity_ - 1) % ringCapacity_; }

    LimiterSettings settings_{};
    double sampleRate_ = 48000.0;
    float ceiling_ = 0.966f;
    double attackSamples_ = 72.0;
    float stepDown_ = 1.0f / 72.0f;
    float releaseCoeff_ = 0.0f;
    int lookaheadSamples_ = 96;
    int ringCapacity_ = 1;
    std::vector<float> inL_, inR_;
    std::vector<float> dequeValue_;
    std::vector<long long> dequeIndex_;
    int head_ = 0, tail_ = 0;
    long long sampleIndex_ = 0;
    float gain_ = 1.0f;
};

// Saturador tanh de aproximação rápida (tanhFast), com ganho de entrada e compensação de saída.
class Saturator {
  public:
    void setDriveDb(float driveDb) noexcept {
        drive_ = dbToGain(std::clamp(driveDb, 0.0f, 24.0f));
        makeup_ = 1.0f / tanhFast(drive_);
    }

    void process(float *data, int numSamples) const noexcept {
        for (int n = 0; n < numSamples; ++n) {
            data[n] = tanhFast(data[n] * drive_) * makeup_;
        }
    }

  private:
    float drive_ = 1.0f;
    float makeup_ = 1.0f;
};

} // namespace cartucho::dsp
