#pragma once
#include "Theme.h"

namespace cartucho::ui {
class CartuchoLookAndFeel final : public juce::LookAndFeel_V4 {
  public:
    CartuchoLookAndFeel();
    void drawButtonBackground(juce::Graphics &, juce::Button &, const juce::Colour &, bool, bool) override;
    void drawButtonText(juce::Graphics &, juce::TextButton &, bool, bool) override;
    void drawLinearSlider(juce::Graphics &, int, int, int, int, float, float, float,
                          juce::Slider::SliderStyle, juce::Slider &) override;
    void drawComboBox(juce::Graphics &, int, int, bool, int, int, int, int, juce::ComboBox &) override;
    void drawToggleButton(juce::Graphics &, juce::ToggleButton &, bool, bool) override;
    void drawTextEditorOutline(juce::Graphics &, int, int, juce::TextEditor &) override;
    void drawScrollbar(juce::Graphics &, juce::ScrollBar &, int, int, int, int, bool, int, int, bool,
                       bool) override;
    void drawPopupMenuBackground(juce::Graphics &, int, int) override;
    void drawPopupMenuItem(juce::Graphics &, const juce::Rectangle<int> &, bool, bool, bool, bool, bool,
                           const juce::String &, const juce::String &, const juce::Drawable *,
                           const juce::Colour *) override;
    juce::Font getTextButtonFont(juce::TextButton &, int) override;
    juce::Font getLabelFont(juce::Label &) override;
    juce::Font getComboBoxFont(juce::ComboBox &) override;
    juce::Font getTextEditorFont(juce::TextEditor &);
};
} // namespace cartucho::ui
