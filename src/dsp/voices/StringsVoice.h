#pragma once

// Cordas em conjunto (cinco dentes de serra band-limited, vibrato lento, filtro de 3 kHz
// e ensemble de src/dsp) e coro "aah" (mesma fonte filtrada pelo FormantFilter de src/dsp).

#include <cstddef>

#include "../Chorus.h"
#include "../Filters.h"
#include "../Oscillators.h"
#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class StringsModel : int { Ensemble = 0, Choir, Count };

enum class StringsParam : std::size_t {
    Model = 0, // StringsModel como float (0..1)
    Attack,    // escala do ataque, 0..1 (0,2 s .. 2,5 s)
    Detune,    // desafinação e vibrato, 0..1 (0..8 cents, vibrato 0,2%)
    Chorus,    // mistura do ensemble, 0..1 (só no conjunto)
    Count
};

namespace detail {

struct StringsNote {
    static constexpr int kSaws = 3; // três dentes de serra: o ensemble espalha a largura

    // Chamado uma vez por voz, fora da thread de áudio.
    void prepareOscillators(double sampleRate);

    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    float sr = 44100.0f;
    float hz = 440.0f;
    float level = 0.0f;
    float attackInc = 0.0f;
    float ampEnv = 0.0f;
    float relDecay = 0.9f;
    float peakEnv = 0.0f;
    float peakDecay = 0.99f;
    float vibDepth = 0.0f;      // fração de frequência (0 = sem vibrato)
    float detuneRatio[kSaws]{}; // razão de desafinação de cada dente de serra
    Phasor vib{};
    int vibCount = 0;
    BandlimitedOscillator osc[kSaws]{};
    float panL[kSaws]{};
    float panR[kSaws]{};
    bool released = false;
    bool active_ = false;
    float baseHz = 440.0f;   // frequência nominal da nota (sem bend)
    float pitchRatio = 1.0f; // razão de afinação aplicada
};

} // namespace detail

class StringsVoice {
  public:
    void prepare(double sampleRate);
    void setParam(StringsParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::StringsNote, StringsParam, static_cast<std::size_t>(StringsParam::Count)> bank_;
    Svf lowL_{};
    Svf lowR_{};
    StereoModulator ensemble_{};
    FormantFilter formantL_{};
    FormantFilter formantR_{};
    double sampleRate_ = 48000.0;
};

} // namespace cartucho::dsp::voices
