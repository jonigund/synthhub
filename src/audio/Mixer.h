#pragma once

#include "../tracks/Track.h"
#include <array>
#include <atomic>
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace cartucho {

class Mixer final {
  public:
    static constexpr int kTrackCount = 8;

    Mixer();
    void prepare(double sampleRate, int maxBlock);
    void setTrack(int slot, Track *track) noexcept;
    Track *track(int slot) const noexcept;
    void setVolume(int slot, float value) noexcept;
    void setPan(int slot, float value) noexcept;
    void setMuted(int slot, bool muted) noexcept;
    void setSolo(int slot, bool solo) noexcept;
    void setReverbSend(int slot, float value) noexcept;
    void setDelaySend(int slot, float value) noexcept;
    float peakLevel(int slot) const noexcept;
    float volume(int slot) const noexcept;
    bool muted(int slot) const noexcept;
    bool solo(int slot) const noexcept;

    // Troca a pista do slot com crossfade: a antiga sai e a nova entra no mesmo intervalo, e a antiga
    // só vira "retirada" quando o fade termina. Thread de controle. Retorna false se o slot ainda tem
    // troca pedida, em andamento ou com pista retirada não coletada: chame de novo depois de swapBusy().
    // `next` pode ser nullptr (o slot só fica mudo). Quem criou as pistas continua dono delas.
    bool beginTrackSwap(int slot, Track *next, float fadeSeconds) noexcept;
    // Troca do Modo Live: a nova entra já no volume cheio (rampa de 5 ms contra estalo). Com `letRing`, a
    // antiga termina de soar sozinha: segue inteira enquanto houver tecla presa e depois até o silêncio (no
    // máximo kRingSeconds, com saída suave). Sem `letRing`, as notas são soltas e ela sai em `fadeSeconds`.
    bool beginTrackChange(int slot, Track *next, bool letRing, float fadeSeconds) noexcept;
    static constexpr float kRingSeconds = 5.0f;
    // Apressa a pista que está terminando de soar: sai em 10 ms. Sem efeito no crossfade comum.
    void hurrySwap(int slot) noexcept;
    // [audio-thread] A pista que está saindo, para receber o soltar das teclas presas nela.
    Track *outgoing(int slot) const noexcept;
    bool swapBusy(int slot) const noexcept;
    // Só a troca em si (a pista nova já está no áudio quando for false); não espera a coleta da pista antiga.
    bool swapInProgress(int slot) const noexcept;
    // Thread de controle: pista que a troca retirou e que o áudio já soltou; nullptr se não há nenhuma.
    Track *takeRetired(int slot) noexcept;

    void process(juce::AudioBuffer<float> &output); // [audio-thread]

  private:
    static constexpr int kSwapIdle = 0;
    static constexpr int kSwapRequested = 1;
    static constexpr int kSwapFading = 2;

    struct Slot {
        std::atomic<Track *> track{nullptr};
        std::atomic<Track *> pendingTrack{nullptr};
        std::atomic<int> pendingFadeSamples{1};
        std::atomic<int> swapState{kSwapIdle};
        std::atomic<Track *> retiredTrack{nullptr};
        Track *fadingOut = nullptr; // [audio-thread] pista que sai durante o fade
        int swapPosition = 0;       // [audio-thread]
        int swapSamples = 1;        // [audio-thread]
        std::atomic<bool> pendingChange{false}, pendingRing{false}, hurry{false};
        std::atomic<bool> change{false}; // a troca em andamento é do Modo Live
        bool ringing = false;            // [audio-thread] a que sai ainda está inteira
        float outGain = 1.0f, outStep = 0.0f;
        int freeSamples = 0, quietSamples = 0; // [audio-thread] desde a última tecla solta; em silêncio
        std::atomic<float> volume{1.0f};
        std::atomic<float> pan{0.0f};
        std::atomic<float> reverbSend{0.0f};
        std::atomic<float> delaySend{0.0f};
        std::atomic<bool> muted{false};
        std::atomic<bool> solo{false};
        std::atomic<float> peak{0.0f};
        float currentLeftGain = 0.0f;
        float currentRightGain = 0.0f;
        float targetLeftGain = 0.0f;
        float targetRightGain = 0.0f;
        int rampRemaining = 0;
        bool gainsInitialized = false;
    };

    void startRequestedSwaps() noexcept;                         // [audio-thread]
    static void finishSwap(Slot &slot) noexcept;                 // [audio-thread]
    void fadeOutgoing(Slot &slot, float seconds) const noexcept; // [audio-thread]
    bool mixChange(Slot &slot, int samples) noexcept;            // [audio-thread]

    std::array<Slot, kTrackCount> slots_;
    juce::AudioBuffer<float> trackBuffer_{2, 128};
    juce::AudioBuffer<float> swapBuffer_{2, 128};
    juce::AudioBuffer<float> reverbBuffer_{2, 128};
    juce::AudioBuffer<float> delayBuffer_{2, 128};
    juce::dsp::Reverb reverb_;
    std::vector<float> delayLeft_;
    std::vector<float> delayRight_;
    size_t delayPosition_ = 0;
    int maxBlock_ = 128;
    int rampSamples_ = 480;
    double sampleRate_ = 48000.0;
};

} // namespace cartucho
