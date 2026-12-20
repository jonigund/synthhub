#pragma once
#include <juce_audio_devices/juce_audio_devices.h>

#include "profiles/DeviceMatcher.h"

namespace cartucho {

// Implementação real de IdentityProbe com juce::MidiOutput e juce::MidiInput.
// Bloqueia até o timeout: chamar só fora da thread de áudio, nunca no callback de MIDI.
class JuceIdentityProbe final : public IdentityProbe {
  public:
    bool hasOutput(const juce::String &portName) const override;
    std::vector<uint8_t> requestIdentity(const juce::String &portName, const std::vector<uint8_t> &request,
                                         int timeoutMs) override;
};

} // namespace cartucho
