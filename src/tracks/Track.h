#pragma once

#include "../core/ControlEvent.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace cartucho {

enum class TrackType { Empty, Firmware };

class Track {
  public:
    virtual ~Track() = default;
    virtual TrackType type() const = 0;
    virtual void prepare(double sampleRate, int maxBlock) = 0;
    virtual void handle(const ControlEvent &event) = 0;         // [audio-thread]
    virtual void process(juce::AudioBuffer<float> &buffer) = 0; // [audio-thread], soma no buffer
    virtual void allNotesOff() = 0;
    virtual bool holding() const noexcept { return false; } // [audio-thread] há tecla ou pedal preso
    virtual juce::var saveState() const = 0;
    virtual void loadState(const juce::var &state) = 0;
};

} // namespace cartucho
