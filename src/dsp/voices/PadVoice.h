#pragma once

// Pads sintetizados: quatro dentes de serra desafinados (oscilador band-limited de
// src/dsp), senoides com brilho de vidro, e evolutivo (dentes de serra com corte em LFO).

#include <cstddef>

#include "../Oscillators.h"
#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class PadModel : int { Warm = 0, Glass, Evolving, Count };

enum class PadParam : std::size_t {
    Model = 0, // PadModel como float (0..2)
    Cutoff,    // corte do filtro, 0..1 (300 Hz .. 12 kHz)
    Attack,    // escala do ataque, 0..1 (0,1 s .. 3 s)
    Detune,    // desafinação das cinco vozes, 0..1 (0..13 cents)
    Count
};

namespace detail {

struct PadNote {
    static constexpr int kSaws = 4; // quatro dentes de serra: custo por nota

    // Chamado uma vez por voz, fora da thread de áudio (aloca as tabelas).
    void prepareOscillators(double sampleRate);

    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    float sr = 44100.0f;
    float level = 0.0f;
    float attackInc = 0.0f;
    float ampEnv = 0.0f;
    float relDecay = 0.9f;
    float peakEnv = 0.0f;
    float peakDecay = 0.99f;
    float filterEnvInc = 0.0f;
    float filterEnv = 0.0f;
    float cutoffBase = 2000.0f;
    float cutoffRange = 4000.0f;
    int model = 0;
    int svfCount = 0;
    bool released = false;
    bool active_ = false;
    float baseHz = 440.0f;   // frequência nominal da nota (sem bend)
    float pitchRatio = 1.0f; // razão de afinação aplicada
    float detuneRatio[kSaws]{1.0f, 1.0f, 1.0f, 1.0f};
    float glassRatio[4]{1.0f, 2.0f, 3.0f, 4.0f};

    BandlimitedOscillator osc[kSaws]{};
    float panL[kSaws]{};
    float panR[kSaws]{};
    Phasor glass[4]{};
    float glassGain[4]{};
    Phasor morph{};
    Svf svf{};
    Svf svfR{};
    // Bloqueador de DC de 20 Hz por canal: garante DC nulo por nota (a média de um dente de serra
    // em janela curta não é exatamente zero).
    float dcR = 0.0f;
    float dcXL = 0.0f, dcYL = 0.0f, dcXR = 0.0f, dcYR = 0.0f;
};

} // namespace detail

class PadVoice {
  public:
    void prepare(double sampleRate);
    void setParam(PadParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::PadNote, PadParam, static_cast<std::size_t>(PadParam::Count)> bank_;
};

} // namespace cartucho::dsp::voices
