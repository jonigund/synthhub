#pragma once

#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace cartucho::sf2 {

struct Preset {
    juce::String name;
    int bank = 0;
    int program = 0;
};

struct Metadata {
    juce::String name;
    juce::String engineer;
    juce::String product;
    juce::String copyright;
    juce::String comment;
    juce::String software;
};

// Keeps a read-only memory mapping alive. Parsing is intended for a worker/UI thread;
// audio callbacks must only consume prepared, immutable data.
class Library final {
  public:
    Library() = default;
    Library(Library &&) noexcept = default;
    Library &operator=(Library &&) noexcept = default;
    Library(const Library &) = delete;
    Library &operator=(const Library &) = delete;

    static bool open(const juce::File &file, Library &result, juce::String &error,
                     int64_t maxBytes = 1024LL * 1024LL * 1024LL);
    static bool parse(const void *data, size_t size, Metadata &metadata, std::vector<Preset> &presets,
                      juce::String &error);

    const juce::File &file() const noexcept { return file_; }
    const Metadata &metadata() const noexcept { return metadata_; }
    const std::vector<Preset> &presets() const noexcept { return presets_; }
    int64_t mappedBytes() const noexcept { return mapping_ ? mapping_->getSize() : 0; }
    const uint8_t *mappedData() const noexcept {
        return mapping_ ? static_cast<const uint8_t *>(mapping_->getData()) : nullptr;
    }
    size_t mappedSize() const noexcept { return mapping_ ? mapping_->getSize() : 0; }

  private:
    juce::File file_;
    std::unique_ptr<juce::MemoryMappedFile> mapping_;
    Metadata metadata_;
    std::vector<Preset> presets_;
};

} // namespace cartucho::sf2
