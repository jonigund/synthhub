#pragma once
#include "../Theme.h"

namespace cartucho::ui::common {

class Card : public juce::Component {
  public:
    explicit Card(float radius = 18.0f) : radius_(radius) {}
    void paint(juce::Graphics &g) override {
        auto b = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(Theme::surface);
        g.fillRoundedRectangle(b, radius_);
        g.setColour(Theme::border);
        g.drawRoundedRectangle(b, radius_, 1.0f);
    }

  private:
    float radius_;
};

class Pill : public juce::TextButton {
  public:
    explicit Pill(const juce::String &label = {}) : juce::TextButton(label) {
        setClickingTogglesState(true);
        setColour(juce::TextButton::buttonColourId, Theme::surfaceHigh);
        setColour(juce::TextButton::buttonOnColourId, Theme::accent);
        setColour(juce::TextButton::textColourOffId, Theme::textStrong);
        setColour(juce::TextButton::textColourOnId, Theme::background);
    }
};

class MonoLabel : public juce::Label {
  public:
    explicit MonoLabel(const juce::String &label = {}) : juce::Label({}, label) {
        setFont(Theme::monoFont(11.0f));
        setColour(juce::Label::textColourId, Theme::textMuted);
    }
};

} // namespace cartucho::ui::common
