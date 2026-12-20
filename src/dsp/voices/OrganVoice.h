#pragma once

// Órgão de tubos com nove drawbars (senoides harmônicas), chiado de tecla
// e um Leslie simples (modulação de amplitude e de panorâmica).

#include <cstddef>

#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class OrganParam : std::size_t {
    Draw16 = 0, // 16' (sub-oitava, 0.5x)
    Draw513,    // 5 1/3' (1.5x)
    Draw8,      // 8' (1x)
    Draw4,      // 4' (2x)
    Draw223,    // 2 2/3' (3x)
    Draw2,      // 2' (4x)
    Draw135,    // 1 3/5' (5x)
    Draw113,    // 1 1/3' (6x)
    Draw1,      // 1' (8x)
    Click,      // chiado de tecla, 0..1
    Leslie,     // velocidade do Leslie: 0 = desligado, 1 = rápido
    Count
};

namespace detail {

struct OrganNote {
    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    static constexpr int kBars = 9;
    float phase[kBars]{}; // fase em ciclos, [0, 1)
    float cyc[kBars]{};   // ciclos por amostra
    bool barOn[kBars]{};
    float sr = 44100.0f;
    float level = 0.0f;
    float ampEnv = 0.0f;
    float attackInc = 0.0f;
    float relDecay = 0.9f;
    float clickEnv = 0.0f;
    float clickDecay = 0.0f;
    float peakEnv = 0.0f;
    float peakDecay = 0.99f;
    Rng rng{1};
    bool released = false;
    bool active_ = false;
    float baseHz = 440.0f;   // frequência nominal da nota (sem bend)
    float pitchRatio = 1.0f; // razão de afinação aplicada
};

} // namespace detail

class OrganVoice {
  public:
    void prepare(double sampleRate);
    void setParam(OrganParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::OrganNote, OrganParam, static_cast<std::size_t>(OrganParam::Count)> bank_;
    Lfo leslie_{};
    float leslieDepth_ = 0.0f;
    float sr_ = 44100.0f;
};

} // namespace cartucho::dsp::voices
