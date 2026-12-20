#pragma once

// Banco de ressonadores modais: cada parcial tem razão inarmônica e fator Q
// definidos pelo timbre. O timbre DX (FM) usa dois operadores em vez de modos.

#include <cstddef>

#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class ModalTimbre : int {
    Glockenspiel = 0,
    Vibraphone,
    Marimba,
    Kalimba,
    TubularBell,
    GlassBell,
    DxBell, // FM tipo DX (2 operadores)
    Count
};

enum class ModalParam : std::size_t {
    Timbre = 0, // ModalTimbre como float (0..6)
    Decay,      // escala de Q/decaimento (0.25..3)
    Tremolo,    // tremolo de motor do vibrafone (0..1)
    Count
};

namespace detail {

struct ModalNote {
    static constexpr int kModes = 6;

    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    Resonator modes[kModes]{};
    float modeGain[kModes]{};
    int modeCount = 0;
    float strike = 0.0f; // impulso de ataque (martelo/baqueta), decai em poucas amostras
    float strikeDecay = 0.0f;
    float ampEnv = 0.0f;
    float ampDecay = 1.0f;
    float ampRel = 1.0f; // fade de soltura
    float relDecay = 0.9f;
    float peakEnv = 0.0f;
    float peakDecay = 0.9f;
    float level = 0.0f;
    // DX: carrier e modulador por fase explícita
    bool fm = false;
    float phC = 0.0f;
    float phM = 0.0f;
    float incC = 0.0f;
    float incM = 0.0f;
    float idx = 0.0f;
    float idxBase = 0.0f;
    float idxDecay = 1.0f;
    float sr = 44100.0f;
    bool active_ = false;
    float baseHz = 440.0f;   // frequência nominal da nota (sem bend)
    float pitchRatio = 1.0f; // razão de afinação aplicada
    int presetIdx = 0;
    float decay = 1.0f;
    bool released = false;
};

} // namespace detail

class ModalVoice {
  public:
    void prepare(double sampleRate);
    void setParam(ModalParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::ModalNote, ModalParam, static_cast<std::size_t>(ModalParam::Count)> bank_;
    Lfo trem_{};
    float tremDepth_ = 0.0f;
};

} // namespace cartucho::dsp::voices
