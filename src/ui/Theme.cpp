#include "Theme.h"
#include <BinaryData.h>

namespace cartucho::ui {
const juce::Colour Theme::background = juce::Colour::fromString("FF0C0B0E");
const juce::Colour Theme::surface = juce::Colour::fromString("FF15131A");
const juce::Colour Theme::border = juce::Colour::fromString("FF2A2732");
const juce::Colour Theme::text = juce::Colour::fromString("FFEDEAF2");
const juce::Colour Theme::textSecondary = juce::Colour::fromString("FFA39FAD");
const juce::Colour Theme::accent = juce::Colour::fromString("FFB794FF");
const juce::Colour Theme::snoop37 = juce::Colour::fromString("FF5CE1E6");
const juce::Colour Theme::erik37 = juce::Colour::fromString("FFF2B66D");
const juce::Colour Theme::smksynth = juce::Colour::fromString("FFFF6FA8");
const juce::Colour Theme::skiff = juce::Colour::fromString("FFC6F25E");
const juce::Colour Theme::textStrong = juce::Colour::fromString("FFCFCAD8");
const juce::Colour Theme::textMuted = juce::Colour::fromString("FF8A8594");
const juce::Colour Theme::surfaceRaised = juce::Colour::fromString("FF17151C");
const juce::Colour Theme::surfaceHigh = juce::Colour::fromString("FF24212A");
const juce::Colour Theme::success = juce::Colour::fromString("FF5BE38C");
const juce::Colour Theme::warning = juce::Colour::fromString("FFFFB86B");
const juce::Colour Theme::coral = juce::Colour::fromString("FFFF9F7A");
const juce::Colour Theme::yellow = juce::Colour::fromString("FFFFE36B");
const juce::Colour Theme::blue = juce::Colour::fromString("FF7FC8FF");
const juce::Colour Theme::periwinkle = juce::Colour::fromString("FF9DA8FF");

juce::Array<juce::Colour> Theme::colors() {
    return {background, surface,  border, text,       textSecondary, accent,        snoop37,
            erik37,     smksynth, skiff,  textStrong, textMuted,     surfaceRaised, surfaceHigh,
            success,    warning,  coral,  yellow,     blue,          periwinkle};
}

bool Theme::contains(juce::Colour color) { return colors().contains(color); }

juce::Typeface::Ptr Theme::spaceGrotesk(int weight) {
    static auto medium = juce::Typeface::createSystemTypefaceFor(BinaryData::SpaceGrotesk500_ttf,
                                                                 BinaryData::SpaceGrotesk500_ttfSize);
    static auto bold = juce::Typeface::createSystemTypefaceFor(BinaryData::SpaceGrotesk700_ttf,
                                                               BinaryData::SpaceGrotesk700_ttfSize);
    return weight >= 600 ? bold : medium;
}

juce::Typeface::Ptr Theme::inter(int weight) {
    static auto regular =
        juce::Typeface::createSystemTypefaceFor(BinaryData::Inter400_ttf, BinaryData::Inter400_ttfSize);
    static auto medium =
        juce::Typeface::createSystemTypefaceFor(BinaryData::Inter500_ttf, BinaryData::Inter500_ttfSize);
    static auto semibold =
        juce::Typeface::createSystemTypefaceFor(BinaryData::Inter600_ttf, BinaryData::Inter600_ttfSize);
    if (weight >= 550)
        return semibold;
    return weight >= 450 ? medium : regular;
}

juce::Typeface::Ptr Theme::jetBrainsMono(int weight) {
    static auto medium = juce::Typeface::createSystemTypefaceFor(BinaryData::JetBrainsMono500_ttf,
                                                                 BinaryData::JetBrainsMono500_ttfSize);
    static auto semibold = juce::Typeface::createSystemTypefaceFor(BinaryData::JetBrainsMono600_ttf,
                                                                   BinaryData::JetBrainsMono600_ttfSize);
    return weight >= 550 ? semibold : medium;
}

juce::Font Theme::displayFont(float height, int weight) {
    return juce::Font(juce::FontOptions(spaceGrotesk(weight)).withHeight(height));
}
juce::Font Theme::bodyFont(float height, int weight) {
    return juce::Font(juce::FontOptions(inter(weight)).withHeight(height));
}
juce::Font Theme::monoFont(float height, int weight) {
    return juce::Font(juce::FontOptions(jetBrainsMono(weight)).withHeight(height));
}
} // namespace cartucho::ui
