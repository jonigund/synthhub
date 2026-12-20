#pragma once

#include "../dsp/Chorus.h"
#include "../dsp/Reverb.h"
#include "Sf2Library.h"
#include <array>
#include <atomic>

namespace cartucho::sf2 {

// Fixed-capacity SF2 renderer. loadPreset() is a control-thread operation; MIDI
// and render() are allocation-free and never acquire a lock.
class Synth final {
  public:
    enum class InterpolationMode { QualitySinc, EconomicHermite };
    static constexpr int kVoices = 32;
    Synth() = default;
    Synth(const Synth &) = delete;
    Synth &operator=(const Synth &) = delete;
    bool loadPreset(Library library, int bank, int program, juce::String &error);
    void setOutputGain(float gain) noexcept;
    void prepare(double sampleRate) noexcept;
    void noteOn(int channel, int key, int velocity) noexcept;
    void noteOff(int channel, int key) noexcept;
    void controller(int channel, int cc, int value) noexcept;
    void setMacro(int index, float value) noexcept;
    void channelPressure(int channel, int value) noexcept;
    void pitchBend(int channel, int value14) noexcept;
    void allNotesOff(int channel) noexcept;
    void render(float *left, float *right, int samples) noexcept;
    int activeVoices() const noexcept;
    void setInterpolationMode(InterpolationMode mode) noexcept { interpolationMode_.store(mode); }
    InterpolationMode interpolationMode() const noexcept { return interpolationMode_.load(); }

  private:
    static constexpr int kRenderBlock = 256;
    struct Zone {
        uint32_t start = 0, end = 0, loopStart = 0, loopEnd = 0;
        uint32_t stereoRightStart = 0, stereoRightEnd = 0;
        bool stereo = false;
        uint32_t sampleRate = 44100;
        int root = 60, tune = 0, keyLo = 0, keyHi = 127, velLo = 0, velHi = 127;
        int loopMode = 0, exclusive = 0;
        struct Modulator {
            uint16_t source = 0, destination = 0, amountSource = 0, transform = 0;
            int16_t amount = 0;
        };
        std::vector<Modulator> modulators;
        struct Envelope {
            float delay = 0.0f, attack = 0.001f, hold = 0.0f, decay = 0.15f;
            float sustainDb = 0.0f, release = 0.25f;
            float holdKeyScale = 0.0f, decayKeyScale = 0.0f;
        };
        float gain = 1.0f, pan = 0.0f;
        Envelope volumeEnv{}, modulationEnv{};
        float modLfoDelay = 0.0f, vibLfoDelay = 0.0f;
        float modLfoHz = 8.176f, vibLfoHz = 8.176f;
        float modLfoToPitch = 0.0f, vibLfoToPitch = 0.0f, modEnvToPitch = 0.0f;
        float modLfoToFilter = 0.0f, modEnvToFilter = 0.0f, modLfoToVolume = 0.0f;
        float reverbSend = 0.0f, chorusSend = 0.0f;
        float cutoff = 18000.0f, resonance = 0.0f;
        float filterG = 0.0f, filterK = 2.0f;
    };
    struct Voice {
        struct StealTail {
            bool active = false, loopWhileKeyDown = false;
            uint32_t zone = 0;
            double position = 0.0, step = 1.0;
            float gain = 0.0f, pan = 0.0f;
            float filterIc1 = 0.0f, filterIc2 = 0.0f, filterRightIc1 = 0.0f, filterRightIc2 = 0.0f;
            int remaining = 0, total = 0;
        };
        struct EnvelopeState {
            int stage = 0; // delay, attack, hold, decay, sustain, release, off
            float level = 0.0f, releaseStart = 0.0f;
            double elapsed = 0.0;
            Zone::Envelope parameters{};
        };
        bool active = false, keyDown = false, sustained = false;
        int channel = 0, key = 0, exclusive = 0;
        uint32_t zone = 0;
        double position = 0.0, step = 1.0;
        EnvelopeState volumeEnv{}, modulationEnv{};
        float filterIc1 = 0.0f, filterIc2 = 0.0f, filterRightIc1 = 0.0f, filterRightIc2 = 0.0f;
        float velocity = 1.0f;
        float modLfoPhase = 0.0f, vibLfoPhase = 0.0f;
        double ageSeconds = 0.0;
        float stealGain = 1.0f, stealStep = 0.0f;
        float lastGain = 0.0f, lastPan = 0.0f;
        StealTail tail{};
    };
    static void enterStage(Voice::EnvelopeState &envelope, int stage) noexcept;
    static float advanceEnvelope(Voice::EnvelopeState &envelope, float sampleRate) noexcept;
    static void beginRelease(Voice::EnvelopeState &envelope) noexcept;
    void renderBlock(float *left, float *right, int samples) noexcept;
    void release(Voice &voice) noexcept;
    float sampleAt(const Zone &zone, int64_t index, bool right = false) const noexcept;
    void startVoice(const Zone &zone, int zoneIndex, int channel, int key, int velocity) noexcept;
    float sourceValue(uint16_t source, const Voice &voice) const noexcept;

    Library library_;
    const uint8_t *sampleData_ = nullptr;
    size_t sampleBytes_ = 0;
    const uint8_t *sample24Data_ = nullptr;
    size_t sample24Bytes_ = 0;
    std::vector<Zone> zones_;
    std::array<Voice, kVoices> voices_{};
    std::array<uint8_t, 16> sustain_{};
    std::array<std::atomic<float>, 8> macros_{};
    std::array<std::array<uint8_t, 128>, 16> controllers_{};
    std::array<uint8_t, 16> pressure_{};
    std::array<int16_t, 16> bend_{};
    std::array<std::array<std::array<float, 16>, 64>, 16> sincTable_{};
    std::atomic<InterpolationMode> interpolationMode_{InterpolationMode::QualitySinc};
    double sampleRate_ = 44100.0;
    float outputGain_ = 1.0f;
    dsp::StereoReverb reverb_;
    dsp::StereoModulator chorus_;
};

} // namespace cartucho::sf2
