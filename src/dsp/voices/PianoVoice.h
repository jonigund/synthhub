#pragma once

// Piano acústico sintetizado: cordas como parciais inarmônicos (B por nota),
// martelo de ruído filtrado, tampo simples e amortecedor na soltura.

#include <cstddef>

#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class PianoParam : std::size_t {
    Tail = 0,   // cauda: escala do tempo de decaimento (0 = curta, 1 = longa)
    Brightness, // brilho: peso do martelo e dos parciais agudos (0..1)
    Honky,      // honky: desafinação entre cordas do mesmo grupo, em cents (0..1 -> 0..8)
    Count
};

namespace detail {

struct PianoNote {
    static constexpr int kStrings = 3;
    static constexpr int kPartials = 24;

    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    Resonator res[kStrings][kPartials]{};
    float rBase[kStrings][kPartials]{};
    float gain[kStrings][kPartials]{};
    float panL[kStrings]{};
    float panR[kStrings]{};
    int partials = 0;
    bool stringOn[kStrings]{true, true, true};
    int flushCounter = 0;
    Resonator body[2]{};

    Rng rng{1};
    float hammerLp = 0.0f;
    float hammerEnv = 0.0f;
    float hammerDecay = 0.0f;
    float hammerAlpha = 0.0f;
    float hammerAmp = 0.0f;
    float dampAmt = 0.0f;
    float dampStep = 0.0f;
    float dampTarget = 0.0f;
    float pedalDamp = 0.0f; // meio-pedal: abafamento parcial (0..1) de uma nota segurada só pelo pedal
    float rDamp = 0.0f;
    float peakEnv = 0.0f;
    float peakDecay = 0.0f;
    float outGain = 0.0f;
    float sr = 44100.0f;
    bool released = false;
    bool active_ = false;
    float baseHz = 440.0f;   // frequência nominal da nota (sem bend)
    float pitchRatio = 1.0f; // razão de afinação aplicada
    float inharm = 0.0f;
    float t60Base = 1.0f;
    float centFactor[kStrings]{1.0f, 1.0f, 1.0f};
    float gainBase[kStrings][kPartials]{};
};

} // namespace detail

class PianoVoice {
  public:
    void prepare(double sampleRate);
    void setParam(PianoParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Meio-pedal: abafamento parcial (0 = pedal no fundo, 1 = abafador encostado) das notas desta tecla que
    // estão seguradas só pelo pedal. A soltura (noteOff) continua abafando por completo. [audio-thread]
    void setPedalDamping(int note, float amount) noexcept;
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    // Soma em L/R; não zera o buffer.
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::PianoNote, PianoParam, static_cast<std::size_t>(PianoParam::Count)> bank_;
};

} // namespace cartucho::dsp::voices
