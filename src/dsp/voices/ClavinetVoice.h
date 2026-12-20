#pragma once

// Clavinete: FM de razão 3 com índice que cai depressa (ataque "ponteado") e decaimento curto.

#include <cstddef>

#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class ClavinetParam : std::size_t {
    Bright = 0, // índice de FM inicial, 0..1
    Decay,      // escala de decaimento, 0.25..2
    Count
};

namespace detail {

struct ClavinetNote {
    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    float phC = 0.0f;
    float phM = 0.0f;
    float incC = 0.0f;
    float incM = 0.0f;
    float idx = 0.0f;
    float idxBase = 0.0f;
    float idxDecay = 1.0f;
    float ampEnv = 0.0f;
    float ampDecay = 1.0f;
    float relDecay = 0.9f;
    float level = 0.0f;
    float peakEnv = 0.0f;
    float peakDecay = 0.99f;
    bool released = false;
    bool active_ = false;
    float baseHz = 440.0f; // frequência nominal da nota (sem bend)
    float sr = 44100.0f;
    float pitchRatio = 1.0f; // razão de afinação aplicada
};

} // namespace detail

class ClavinetVoice {
  public:
    void prepare(double sampleRate);
    void setParam(ClavinetParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::ClavinetNote, ClavinetParam, static_cast<std::size_t>(ClavinetParam::Count)> bank_;
};

} // namespace cartucho::dsp::voices
