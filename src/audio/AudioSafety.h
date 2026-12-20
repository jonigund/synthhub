#pragma once

#include "../dsp/Limiter.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cartucho {

// Returns true when a non-finite sample invalidated the complete block (the block is silenced).
inline bool sanitize(float *const *channels, int channelCount, int samples) noexcept {
    bool invalid = false;
    for (int channel = 0; channel < channelCount; ++channel)
        for (int i = 0; i < samples; ++i)
            invalid |= !std::isfinite(channels[channel][i]);
    if (invalid)
        for (int channel = 0; channel < channelCount; ++channel)
            std::fill(channels[channel], channels[channel] + samples, 0.0f);
    return invalid;
}

// Saída mestre: limpa NaN/Inf e limita picos com look-ahead, sem distorcer.
// Antes havia aqui um "soft clip" amostra a amostra a partir de −3 dBFS: qualquer acorde forte era
// remodelado (distorção harmônica audível). Agora o ganho só desce antes de um pico real e volta suave;
// abaixo do teto o sinal passa intacto (apenas atrasado pelo look-ahead de 1 ms).
class MasterOutput {
  public:
    static constexpr float kCeilingDb = -1.0f;

    // [message-thread] Aloca; chamar antes de o áudio começar.
    void prepare(double sampleRate) {
        limiter_.prepare(sampleRate > 0.0 ? sampleRate : 48000.0);
        dsp::LimiterSettings settings;
        settings.ceilingDb = kCeilingDb;
        settings.attackMs = 1.0f;
        settings.lookaheadMs = 1.0f;
        settings.releaseMs = 150.0f;
        limiter_.setSettings(settings);
        mono_.assign(1024, 0.0f);
        prepared_ = true;
    }
    int latencySamples() const noexcept { return limiter_.latencySamples(); }

    // [audio-thread] Retorna true quando o bloco tinha NaN/Inf e foi silenciado.
    bool process(float *const *channels, int channelCount, int samples) noexcept {
        if (channelCount <= 0 || samples <= 0)
            return false;
        const bool invalid = sanitize(channels, channelCount, samples);
        if (prepared_) {
            if (channelCount >= 2) {
                limiter_.process(channels[0], channels[1], samples);
            } else {
                for (int offset = 0; offset < samples;) {
                    const int count = std::min(samples - offset, static_cast<int>(mono_.size()));
                    std::copy(channels[0] + offset, channels[0] + offset + count, mono_.begin());
                    limiter_.process(channels[0] + offset, mono_.data(), count);
                    offset += count;
                }
            }
        }
        // Rede de segurança: nunca entregar mais que fundo de escala ao dispositivo.
        for (int channel = 0; channel < channelCount; ++channel)
            for (int i = 0; i < samples; ++i)
                channels[channel][i] = std::clamp(channels[channel][i], -1.0f, 1.0f);
        return invalid;
    }

  private:
    dsp::StereoLimiter limiter_;
    std::vector<float> mono_;
    bool prepared_ = false;
};

} // namespace cartucho
