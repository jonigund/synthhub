#pragma once

#include "core/ControlEvent.h"
#include "midi/RawMidi.h"
#include <array>
#include <juce_core/juce_core.h>
#include <vector>

namespace cartucho {

// Imutável depois da publicação ao áudio; cópias podem ser substituídas pela thread de controle.
// O estado de CC absoluto fica fora do objeto em arrays de execução áudio, sem lock ou alocação.
class ControlMappings {
  public:
    static constexpr int kMaxMappings = 64;
    enum class Mode : uint8_t { Absolute, RelativeTwos, RelativeBinOffset, Auto };
    struct Entry {
        juce::String targetId;
        ControlKind kind = ControlKind::Button;
        uint16_t index = 0;
        uint8_t family = 0, channel = 1, number = 0;
        Mode mode = Mode::Auto;
    };

    bool learn(const juce::String &targetId, ControlKind kind, uint16_t index, const RawMidi &raw);
    bool forget(const juce::String &targetId);
    bool contains(const juce::String &targetId) const;
    int size() const noexcept { return static_cast<int>(entries_.size()); }
    const std::vector<Entry> &entries() const noexcept { return entries_; }

    bool map(const RawMidi &raw, ControlEvent &out, std::array<uint8_t, kMaxMappings> &previous,
             std::array<bool, kMaxMappings> &hasPrevious) const noexcept;
    juce::Result save(const juce::File &file, const juce::String &deviceIdentity) const;
    static juce::Result load(const juce::File &file, const juce::String &deviceIdentity,
                             ControlMappings &out);

  private:
    std::vector<Entry> entries_;
};

} // namespace cartucho
