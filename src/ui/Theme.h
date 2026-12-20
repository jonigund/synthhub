#pragma once
#include <array>
#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui {
class Theme final {
  public:
    static constexpr std::array<float, 4> cornerRadii{10.0f, 14.0f, 18.0f, 22.0f};
    static constexpr std::array<int, 5> spacing{4, 8, 12, 16, 20};
    static const juce::Colour background;
    static const juce::Colour surface;
    static const juce::Colour border;
    static const juce::Colour text;
    static const juce::Colour textSecondary;
    static const juce::Colour accent;
    static const juce::Colour snoop37;
    static const juce::Colour erik37;
    static const juce::Colour smksynth;
    static const juce::Colour skiff;
    static const juce::Colour textStrong;
    static const juce::Colour textMuted;
    static const juce::Colour surfaceRaised;
    static const juce::Colour surfaceHigh;
    static const juce::Colour success;
    static const juce::Colour warning;
    static const juce::Colour coral;
    static const juce::Colour yellow;
    static const juce::Colour blue;
    static const juce::Colour periwinkle;

    static juce::Array<juce::Colour> colors();
    static bool contains(juce::Colour color);
    static juce::Typeface::Ptr spaceGrotesk(int weight = 500);
    static juce::Typeface::Ptr inter(int weight = 400);
    static juce::Typeface::Ptr jetBrainsMono(int weight = 500);
    static juce::Font displayFont(float height, int weight = 500);
    static juce::Font bodyFont(float height, int weight = 400);
    static juce::Font monoFont(float height, int weight = 500);
};
} // namespace cartucho::ui
