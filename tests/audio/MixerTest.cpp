#include "../../src/audio/Mixer.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace cartucho;

namespace {
float sineAt(int sample) {
    return 0.25f *
           std::sin(static_cast<float>(2.0 * juce::MathConstants<double>::pi * 187.5 * sample / 48000.0));
}

class SineTrack final : public Track {
  public:
    explicit SineTrack(float level) : level_(level) {}
    TrackType type() const override { return TrackType::Empty; }
    void prepare(double, int) override {}
    void handle(const ControlEvent &) override {}
    void process(juce::AudioBuffer<float> &buffer) override {
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample) {
            const float value = level_ * std::sin(static_cast<float>(2.0 * juce::MathConstants<double>::pi *
                                                                     187.5 * (position_ + sample) / 48000.0));
            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                buffer.addSample(channel, sample, value);
        }
        position_ += buffer.getNumSamples();
    }
    void allNotesOff() override {}
    juce::var saveState() const override { return {}; }
    void loadState(const juce::var &) override {}

  private:
    float level_;
    int position_ = 0;
};

class ConstantTrack final : public Track {
  public:
    explicit ConstantTrack(float level, bool impulse = false) : level_(level), impulse_(impulse) {}
    TrackType type() const override { return TrackType::Empty; }
    void prepare(double, int) override {}
    void handle(const ControlEvent &) override {}
    void process(juce::AudioBuffer<float> &buffer) override {
        ++calls_;
        processed_ += buffer.getNumSamples();
        for (int frame = 0; frame < buffer.getNumSamples(); ++frame) {
            const float value = impulse_ ? (played_ ? 0.0f : frame == 0 ? level_ : 0.0f) : level_;
            if (impulse_ && frame == 0)
                played_ = true;
            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                buffer.addSample(channel, frame, value);
        }
    }
    void allNotesOff() override {}
    juce::var saveState() const override { return {}; }
    void loadState(const juce::var &) override {}
    int calls() const { return calls_; }
    int processed() const { return processed_; }

  private:
    float level_;
    bool impulse_;
    bool played_ = false;
    int calls_ = 0;
    int processed_ = 0;
};

void render(Mixer &mixer, int frames, float *peak = nullptr) {
    int rendered = 0;
    while (rendered < frames) {
        const int block = std::min(128, frames - rendered);
        juce::AudioBuffer<float> audio(2, block);
        audio.clear();
        mixer.process(audio);
        if (peak != nullptr)
            for (int channel = 0; channel < 2; ++channel)
                for (int frame = 0; frame < block; ++frame)
                    *peak = std::max(*peak, std::abs(audio.getSample(channel, frame)));
        rendered += block;
    }
}
} // namespace

TEST_CASE("Mixer soma oito pistas, mute, solo e pan central de -3 dB [F5.1]", "[F5.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    std::array<SineTrack, 8> tracks = {SineTrack(0.25f), SineTrack(0.25f), SineTrack(0.25f),
                                       SineTrack(0.25f), SineTrack(0.25f), SineTrack(0.25f),
                                       SineTrack(0.25f), SineTrack(0.25f)};
    for (int slot = 0; slot < Mixer::kTrackCount; ++slot)
        mixer.setTrack(slot, &tracks[static_cast<size_t>(slot)]);

    juce::AudioBuffer<float> output(2, 128);
    output.clear();
    mixer.process(output);
    const float sampleValue =
        0.25f * std::sin(static_cast<float>(2.0 * juce::MathConstants<double>::pi * 187.5 * 32.0 / 48000.0));
    REQUIRE(output.getSample(0, 32) == Catch::Approx(8.0f * sampleValue * std::sqrt(0.5f)).margin(0.0001f));
    REQUIRE(output.getSample(1, 32) == Catch::Approx(8.0f * sampleValue * std::sqrt(0.5f)).margin(0.0001f));

    mixer.setMuted(0, true);
    for (int block = 0; block < 4; ++block) {
        output.clear();
        mixer.process(output);
    }
    const float mutedExpected = 7.0f * sineAt(128 + 4 * 128 - 1) * std::sqrt(0.5f);
    REQUIRE(output.getSample(0, 127) == Catch::Approx(mutedExpected).margin(0.0001f));

    mixer.setSolo(2, true);
    for (int block = 0; block < 4; ++block) {
        output.clear();
        mixer.process(output);
    }
    const float soloExpected = sineAt(128 + 8 * 128 - 1) * std::sqrt(0.5f);
    REQUIRE(output.getSample(0, 127) == Catch::Approx(soloExpected).margin(0.0001f));
    REQUIRE(output.getSample(1, 127) == Catch::Approx(soloExpected).margin(0.0001f));
}

TEST_CASE("Mixer processa slots silenciados e aplica rampas com medidor [F5.1]", "[F5.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    ConstantTrack first(1.0f);
    ConstantTrack second(0.5f);
    mixer.setTrack(0, &first);
    mixer.setTrack(1, &second);
    juce::AudioBuffer<float> audio(2, 128);
    audio.clear();
    mixer.process(audio);
    REQUIRE(mixer.peakLevel(0) == Catch::Approx(std::sqrt(0.5f)).margin(0.001f));

    mixer.setMuted(0, true);
    float maxStep = 0.0f;
    float previous = audio.getSample(0, 127);
    for (int block = 0; block < 4; ++block) {
        audio.clear();
        mixer.process(audio);
        for (int frame = 0; frame < 128; ++frame) {
            maxStep = std::max(maxStep, std::abs(audio.getSample(0, frame) - previous));
            previous = audio.getSample(0, frame);
        }
    }
    REQUIRE(first.calls() == 5);
    REQUIRE(maxStep < 0.01f);
    REQUIRE(audio.getSample(0, 127) == Catch::Approx(0.5f * std::sqrt(0.5f)).margin(0.001f));
    audio.clear();
    mixer.process(audio);
    REQUIRE(first.calls() == 6);
    REQUIRE(mixer.peakLevel(0) < 0.001f);

    mixer.setVolume(0, 1.0f);
    mixer.setMuted(0, false);
    render(mixer, 512);
    mixer.setVolume(0, 0.0f);
    audio.clear();
    mixer.process(audio);
    REQUIRE(audio.getSample(0, 0) > 0.001f);
    render(mixer, 512);
    REQUIRE(std::abs(mixer.peakLevel(0)) < 0.001f);

    mixer.setVolume(0, 1.0f);
    mixer.setPan(0, -1.0f);
    render(mixer, 512);
    REQUIRE(mixer.peakLevel(0) == Catch::Approx(1.0f).margin(0.001f));
}

TEST_CASE("Mixer processa buffers maiores que maxBlock em partes [F5.1]", "[F5.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    ConstantTrack source(0.25f);
    mixer.setTrack(0, &source);
    juce::AudioBuffer<float> audio(2, 300);
    audio.clear();
    mixer.process(audio);
    REQUIRE(source.calls() == 3);
    REQUIRE(source.processed() == 300);
    REQUIRE(audio.getSample(0, 250) > 0.1f);
}

TEST_CASE("Mixer envia para reverb e preserva cauda após a fonte parar [F5.1]", "[F5.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    ConstantTrack impulse(0.5f, true);
    mixer.setTrack(0, &impulse);
    mixer.setReverbSend(0, 0.8f);
    float sourcePeak = 0.0f;
    render(mixer, 128, &sourcePeak);
    float tailPeak = 0.0f;
    render(mixer, 48000 - 128, &tailPeak);
    REQUIRE(sourcePeak > 0.1f);
    REQUIRE(tailPeak > 0.01f);
}

TEST_CASE("Mixer envia para delay com cauda após a fonte parar [F5.1]", "[F5.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    ConstantTrack impulse(0.5f, true);
    mixer.setTrack(0, &impulse);
    mixer.setDelaySend(0, 0.8f);
    float sourcePeak = 0.0f;
    render(mixer, 128, &sourcePeak);
    float delayedPeak = 0.0f;
    render(mixer, 48000 - 128, &delayedPeak);
    REQUIRE(sourcePeak > 0.1f);
    REQUIRE(delayedPeak > 0.01f);
}

TEST_CASE("Mixer sem envios não cria cauda [F5.1]", "[F5.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    ConstantTrack impulse(0.5f, true);
    mixer.setTrack(0, &impulse);
    juce::AudioBuffer<float> audio(2, 128);
    audio.clear();
    mixer.process(audio);
    REQUIRE(audio.getSample(0, 0) > 0.1f);
    for (int frame = 1; frame < audio.getNumSamples(); ++frame)
        REQUIRE(std::abs(audio.getSample(0, frame)) < 0.000001f);
    float tailPeak = 0.0f;
    render(mixer, 48000, &tailPeak);
    REQUIRE(tailPeak == 0.0f);
}
