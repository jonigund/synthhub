#pragma once

// Karplus-Strong de alta qualidade: linha de atraso com passa-tudo fracionário
// (afinação exata), dispersão de rigidez em 2 estágios e média de 2 pontos na malha.

#include <cstddef>

#include "VoiceCore.h"

namespace cartucho::dsp::voices {

enum class PluckTimbre : int { Harp = 0, Koto, NylonGuitar, Count };

enum class PluckParam : std::size_t {
    Timbre = 0, // PluckTimbre como float
    Decay,      // escala do tempo de decaimento (0.25..3)
    Brightness, // brilho da excitação (0..1)
    Count
};

namespace detail {

struct PluckNote {
    static constexpr int kBufferSize = 4096; // potência de 2; cobre 27,5 Hz até 96 kHz

    void start(float hz, float vel, float sampleRate, std::uint32_t seed, const float *p) noexcept;
    void release(float sampleRate) noexcept;
    bool active() const noexcept { return active_; }
    // Afinação relativa à nota (1 = sem bend). Recalcula só o que depende da frequência; não zera estados.
    void setPitchRatio(float ratio) noexcept;
    void tick(const float *p, float &outL, float &outR) noexcept;

    float buf[kBufferSize]{};
    int writePos = 0;
    int delayN = 2;        // atraso inteiro da linha
    float frac = 0.0f;     // coeficiente do passa-tudo fracionário
    float disp = 0.0f;     // coeficiente dos estágios de dispersão
    float gain = 0.99f;    // ganho de malha por passagem
    float gainFast = 0.9f; // ganho depois da soltura (amortecimento)
    float gainCur = 0.99f;
    float gainRelCoef = 0.0f;
    bool released = false;

    // Estados dos passa-tudo e do filtro de média (ordem dos estágios: fracionário, dispersão 1, dispersão
    // 2).
    float lpPrev = 0.0f;
    float apInFrac = 0.0f;
    float apOutFrac = 0.0f;
    float apIn1 = 0.0f;
    float apOut1 = 0.0f;
    float apIn2 = 0.0f;
    float apOut2 = 0.0f;

    float peakEnv = 0.0f;
    float peakDecay = 0.99f;
    float level = 0.0f;
    float sr = 44100.0f;
    bool active_ = false;
    float baseHz = 440.0f;   // frequência nominal da nota (sem bend)
    float pitchRatio = 1.0f; // razão de afinação aplicada
    // Crossfade de retune: entre o atraso antigo (oldN) e o novo (pendingN), em kXfadeLen amostras,
    // com passa-tudo fracionário e ganho interpolados. Ambos os atrasos leem o buffer já escrito.
    static constexpr int kXfadeLen = 64;
    int oldN = 2;
    float oldFrac = 0.0f;
    float oldGain = 0.0f;
    int pendingN = 2;
    float pendingFrac = 0.0f;
    float pendingGain = 0.0f;
    int xfadeLeft = 0;
    float loopT60 = 1.0f; // T60 base da malha (s), para recalcular o ganho
};

} // namespace detail

class PluckVoice {
  public:
    void prepare(double sampleRate);
    void setParam(PluckParam p, float value);
    void noteOn(int note, int velocity);
    void noteOff(int note);
    // Afinação contínua (semitons, ±24, suavizada) e corte imediato de uma tecla; ver VoiceBank.
    void setPitchBend(float semitones);
    void killNote(int key);
    void process(float *L, float *R, int n);
    void reset();
    bool isActive() const;

  private:
    VoiceBank<detail::PluckNote, PluckParam, static_cast<std::size_t>(PluckParam::Count)> bank_;
};

} // namespace cartucho::dsp::voices
