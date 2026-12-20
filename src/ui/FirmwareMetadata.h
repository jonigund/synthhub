#pragma once

#include "Theme.h"

namespace cartucho::ui {

enum class FirmwareCategory { Synth, Groovebox, Piano };

struct FirmwareMetadata {
    const char *id;
    const char *name;
    const char *shortName;
    const char *description;
    FirmwareCategory category;
    juce::Colour colour;
};

const FirmwareMetadata &firmwareMetadata(const juce::String &id);
juce::String firmwareCategoryName(FirmwareCategory category);

} // namespace cartucho::ui
