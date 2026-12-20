#pragma once

#include "Sf2Library.h"
#include <vector>

namespace cartucho::sf2 {

struct Entry {
    juce::File file;
    Metadata metadata;
    std::vector<Preset> presets;
};

class LibraryStore final {
  public:
    static constexpr int64_t kMaximumLibraryBytes = 1024LL * 1024LL * 1024LL;
    explicit LibraryStore(juce::File appFolder);

    juce::File folder() const { return folder_; }
    std::vector<Entry> list() const;
    bool add(const juce::File &source, Entry &entry, juce::String &error);
    bool remove(const juce::File &file, juce::String &error);
    juce::String lastSelected() const;
    void setLastSelected(const juce::String &fileName) const;

  private:
    juce::File folder_;
};

} // namespace cartucho::sf2
