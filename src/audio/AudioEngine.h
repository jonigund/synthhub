#pragma once

#include "AudioSafety.h"
#include <array>
#include <atomic>
#include <juce_audio_devices/juce_audio_devices.h>
#include <vector>

namespace cartucho {

class AudioRenderer {
  public:
    virtual ~AudioRenderer() = default;
    virtual void render(juce::AudioBuffer<float> &buffer) noexcept = 0;
    virtual void prepareForAudio(double, int) {}
};

class AudioEngine final : private juce::AudioIODeviceCallback {
  public:
    struct Stats {
        juce::String backend;
        juce::String outputDevice;
        int xruns = 0;
        uint64_t invalidBlocks = 0;
        float cpuLoad = 0.0f;
        double latencyMs = 0.0;
        double sampleRate = 0.0;
        int bufferSize = 0;
        int requestedBufferSize = 0;
        int nativeSampleRate = 0;
        int nativeFramesPerBuffer = 0;
        int oboeSampleRate = 0;
        int oboeBufferSize = 0;
        int oboeFramesPerBurst = 0;
        int oboeFramesPerCallback = 0;
        bool lowLatencyMode = false;
        bool exclusiveModeRequested = false;
        bool exclusiveMode = false;
    };
    AudioEngine() = default;
    ~AudioEngine() override;
    AudioEngine(const AudioEngine &) = delete;
    AudioEngine &operator=(const AudioEngine &) = delete;

    bool start();
    void stop();
    void setTestToneEnabled(bool enabled) noexcept;
    void setRenderer(AudioRenderer *renderer) noexcept;
    bool isTestToneEnabled() const noexcept;
    float cpuLoad() const noexcept;
    juce::StringArray outputDeviceNames();
    juce::String currentOutputDevice();
    // [message-thread] Saída por Bluetooth (atraso de 150-300 ms que nenhum app compensa). No Linux, com o
    // dispositivo "default" do PipeWire/Pulse, consulta a saída padrão do sistema (no máximo a cada 3 s).
    bool outputIsBluetooth();
    static bool looksLikeBluetooth(const juce::String &name) noexcept;
    double currentSampleRate();
    int currentBufferSize();
    double currentLatencyMs();
    bool isActive();
    bool isBluetoothOutput();
    bool setOutputDevice(const juce::String &name);
    bool setBufferSize(int samples);
    bool setSampleRate(double rate);
    int xruns() const; // falhas de áudio contadas pelo dispositivo (thread de controle)
    Stats stats();     // consulta na thread de controle/UI; os valores não são lidos no callback
    static void renderTestTone(float *left, float *right, int samples, double sampleRate,
                               double &phase) noexcept;

  private:
    bool bluetoothCached_ = false;
    juce::uint32 bluetoothCheckedAt_ = 0;
    juce::String bluetoothCheckedFor_;
    void audioDeviceIOCallbackWithContext(const float *const *, int, float *const *, int, int,
                                          const juce::AudioIODeviceCallbackContext &) override;
    void audioDeviceAboutToStart(juce::AudioIODevice *) override;
    void audioDeviceStopped() override;
    juce::AudioDeviceManager deviceManager_;
    MasterOutput master_; // limitador de saída; preparado em audioDeviceAboutToStart
    std::atomic<bool> toneEnabled_{false};
    std::atomic<float> cpuLoad_{0.0f};
    std::atomic<uint64_t> invalidBlocks_{0};
    double phase_ = 0.0;
    double sampleRate_ = 48000.0;
    int blockSize_ = 128;
    std::atomic<AudioRenderer *> renderer_{nullptr};
    std::array<float, 2048> renderLeft_{}, renderRight_{};
};

} // namespace cartucho
