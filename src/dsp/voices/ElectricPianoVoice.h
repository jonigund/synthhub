#pragma once

// Pianos elétricos: Rhodes (FM de lâmina) e Wurlitzer (palheta com saturação).

#include <cstddef>

#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class ElectricPianoParam : std::size_t {
    Model = 0, // 0 = Rhodes, 1 = Wurlitzer (lido na soltura da nota)
    Bark,      // quanto a velocity empurra o timbre para "bark" (0..1)
    Tremolo,   // profundidade do tremolo do amplificador (0..1)
    Decay,     // escala do decaimento (0.25..2)
    Count
};

namespace detail {

struct ElectricPianoNote {
    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    float level = 0.0f;
    float idx = 0.0f; // índice de FM atual
    float idxBase = 0.0f;
    float idxDecay = 1.0f; // fator por amostra do índice
    float ampEnv = 0.0f;
    float ampDecay = 1.0f; // fator por amostra enquanto sustenta
    float relDecay = 0.9f; // fator por amostra depois da soltura
    float phC = 0.0f;
    float phM = 0.0f;
    float incC = 0.0f;
    float incM = 0.0f;
    bool wurli = false;
    bool released = false;
    bool active_ = false;
    float baseHz = 440.0f; // frequência nominal da nota (sem bend)
    float sr = 44100.0f;
    float pitchRatio = 1.0f; // razão de afinação aplicada
};

} // namespace detail

class ElectricPianoVoice {
  public:
    void prepare(double sampleRate);
    void setParam(ElectricPianoParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::ElectricPianoNote, ElectricPianoParam,
              static_cast<std::size_t>(ElectricPianoParam::Count)>
        bank_;
    Lfo trem_{};
    float tremDepth_ = 0.0f;
    float sr_ = 44100.0f;
};

} // namespace cartucho::dsp::voices
