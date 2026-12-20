#include "CartuchoLookAndFeel.h"

namespace cartucho::ui {
namespace {
// Mesmo âmbar dos LEDs do painel (design::Tokens::led).
const juce::Colour kLed{0xffff9a2e};
} // namespace
CartuchoLookAndFeel::CartuchoLookAndFeel() {
    setColour(juce::ResizableWindow::backgroundColourId, Theme::background);
    setColour(juce::Label::textColourId, Theme::text);
    setColour(juce::TextButton::buttonColourId, Theme::surface);
    setColour(juce::TextButton::buttonOnColourId, Theme::accent);
    setColour(juce::TextButton::textColourOffId, Theme::text);
    setColour(juce::TextButton::textColourOnId, Theme::background);
    setColour(juce::Slider::thumbColourId, Theme::accent);
    setColour(juce::Slider::trackColourId, Theme::border);
    setColour(juce::Slider::backgroundColourId, Theme::surfaceHigh);
    setColour(juce::Slider::textBoxTextColourId, Theme::text);
    setColour(juce::Slider::textBoxBackgroundColourId, Theme::surface);
    setColour(juce::ComboBox::backgroundColourId, Theme::surface);
    setColour(juce::ComboBox::textColourId, Theme::text);
    setColour(juce::ComboBox::outlineColourId, Theme::border);
    setColour(juce::TextEditor::backgroundColourId, Theme::surface);
    setColour(juce::TextEditor::textColourId, Theme::text);
    setColour(juce::TextEditor::outlineColourId, Theme::border);
    setColour(juce::TextEditor::focusedOutlineColourId, Theme::accent);
    setColour(juce::ToggleButton::textColourId, Theme::text);
    setColour(juce::PopupMenu::backgroundColourId, Theme::surfaceHigh);
    setColour(juce::PopupMenu::textColourId, Theme::text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, Theme::accent.withAlpha(0.22f));
    setColour(juce::PopupMenu::highlightedTextColourId, Theme::text);
    setColour(juce::ScrollBar::thumbColourId, Theme::textMuted);
}

void CartuchoLookAndFeel::drawButtonBackground(juce::Graphics &g, juce::Button &button, const juce::Colour &,
                                               bool highlighted, bool down) {
    auto colour = button.findColour(button.getToggleState() ? juce::TextButton::buttonOnColourId
                                                            : juce::TextButton::buttonColourId);
    if (down)
        colour = colour.brighter(0.12f);
    else if (highlighted)
        colour = colour.brighter(0.07f);
    // Tecla de painel: sombra embaixo, face lisa, filete de luz no alto e, quando ligada, LED âmbar embaixo.
    auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    const float radius = juce::jmin(7.0f, bounds.getHeight() * .25f);
    if (!down) {
        g.setColour(juce::Colours::black.withAlpha(.5f));
        g.fillRoundedRectangle(bounds.translated(0.0f, 1.0f), radius);
    }
    g.setColour(button.isEnabled() ? colour : colour.withAlpha(0.45f));
    g.fillRoundedRectangle(bounds, radius);
    g.setColour(juce::Colours::white.withAlpha(down ? .03f : .09f));
    g.drawLine(bounds.getX() + radius, bounds.getY() + 1.0f, bounds.getRight() - radius, bounds.getY() + 1.0f,
               1.0f);
    g.setColour(highlighted ? kLed.withAlpha(.7f) : juce::Colours::black.withAlpha(.6f));
    g.drawRoundedRectangle(bounds.reduced(.5f), radius, 1.0f);
    if (button.getToggleState()) {
        const auto led =
            juce::Rectangle<float>(bounds.getCentreX() - 12.0f, bounds.getBottom() - 6.0f, 24.0f, 3.0f);
        g.setColour(kLed.withAlpha(.25f));
        g.fillRoundedRectangle(led.expanded(4.0f, 2.0f), 3.0f);
        g.setColour(kLed);
        g.fillRoundedRectangle(led, 1.5f);
    }
}

void CartuchoLookAndFeel::drawButtonText(juce::Graphics &g, juce::TextButton &button, bool, bool) {
    g.setFont(Theme::bodyFont(14.0f, 600));
    g.setColour(button.findColour(button.getToggleState() ? juce::TextButton::textColourOnId
                                                          : juce::TextButton::textColourOffId));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(8, 2),
                     juce::Justification::centred, 1);
}

void CartuchoLookAndFeel::drawLinearSlider(juce::Graphics &g, int x, int y, int width, int height,
                                           float sliderPos, float minPos, float maxPos,
                                           juce::Slider::SliderStyle style, juce::Slider &slider) {
    auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                         static_cast<float>(width), static_cast<float>(height));
    if (style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical) {
        const auto track = bounds.withWidth(6.0f).withCentre({bounds.getCentreX(), bounds.getCentreY()});
        g.setColour(slider.findColour(juce::Slider::backgroundColourId));
        g.fillRoundedRectangle(track, 3.0f);
        g.setColour(slider.findColour(juce::Slider::trackColourId));
        g.fillRoundedRectangle(track.withTop(sliderPos).withBottom(bounds.getBottom()), 3.0f);
        g.setColour(slider.findColour(juce::Slider::thumbColourId));
        g.fillRoundedRectangle({bounds.getCentreX() - 9.0f, sliderPos - 5.0f, 18.0f, 10.0f}, 3.0f);
    } else {
        const auto track = bounds.withHeight(6.0f).withCentre({bounds.getCentreX(), bounds.getCentreY()});
        g.setColour(slider.findColour(juce::Slider::backgroundColourId));
        g.fillRoundedRectangle(track, 3.0f);
        g.setColour(slider.findColour(juce::Slider::trackColourId));
        g.fillRoundedRectangle(track.withRight(sliderPos), 3.0f);
        g.setColour(slider.findColour(juce::Slider::thumbColourId));
        g.fillEllipse(sliderPos - 6.0f, bounds.getCentreY() - 6.0f, 12.0f, 12.0f);
    }
    juce::ignoreUnused(minPos, maxPos);
}

void CartuchoLookAndFeel::drawComboBox(juce::Graphics &g, int w, int h, bool down, int, int, int, int,
                                       juce::ComboBox &) {
    auto r = juce::Rectangle<float>(0, 0, static_cast<float>(w), static_cast<float>(h)).reduced(0.5f);
    g.setColour(down ? Theme::surfaceHigh : Theme::surface);
    g.fillRoundedRectangle(r, 10.0f);
    g.setColour(Theme::border);
    g.drawRoundedRectangle(r, 10.0f, 1.0f);
    juce::Path arrow;
    arrow.addTriangle(w - 20.0f, h * 0.42f, w - 12.0f, h * 0.42f, w - 16.0f, h * 0.58f);
    g.setColour(Theme::textSecondary);
    g.fillPath(arrow);
}

void CartuchoLookAndFeel::drawToggleButton(juce::Graphics &g, juce::ToggleButton &b, bool, bool) {
    auto r = b.getLocalBounds().toFloat();
    g.setColour(b.getToggleState() ? kLed : Theme::surfaceHigh);
    g.fillRoundedRectangle(r.removeFromLeft(34.0f).withHeight(20.0f).withY(r.getCentreY() - 10.0f), 10.0f);
    g.setColour(Theme::text);
    g.fillEllipse(b.getToggleState() ? 20.0f : 2.0f, b.getHeight() * 0.5f - 8.0f, 16.0f, 16.0f);
    g.setFont(Theme::bodyFont(13.0f));
    g.setColour(Theme::text);
    g.drawText(b.getButtonText(), 42, 0, juce::jmax(0, b.getWidth() - 42), b.getHeight(),
               juce::Justification::centredLeft);
}

void CartuchoLookAndFeel::drawTextEditorOutline(juce::Graphics &g, int w, int h, juce::TextEditor &e) {
    g.setColour(e.hasKeyboardFocus(true) ? kLed : Theme::border);
    g.drawRoundedRectangle(0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f, 9.0f,
                           1.0f);
}

void CartuchoLookAndFeel::drawScrollbar(juce::Graphics &g, juce::ScrollBar &, int x, int y, int w, int h,
                                        bool vertical, int thumbStart, int thumbSize, bool, bool) {
    auto r = vertical ? juce::Rectangle<float>(x + w * 0.5f - 3.0f, thumbStart, 6.0f, thumbSize)
                      : juce::Rectangle<float>(thumbStart, y + h * 0.5f - 3.0f, thumbSize, 6.0f);
    g.setColour(Theme::textMuted);
    g.fillRoundedRectangle(r, 3.0f);
}

void CartuchoLookAndFeel::drawPopupMenuBackground(juce::Graphics &g, int w, int h) {
    g.fillAll(Theme::surfaceHigh);
    g.setColour(Theme::border);
    g.drawRect(0, 0, w, h);
}

void CartuchoLookAndFeel::drawPopupMenuItem(juce::Graphics &g, const juce::Rectangle<int> &area,
                                            bool highlighted, bool, bool active, bool ticked, bool,
                                            const juce::String &text, const juce::String &shortcut,
                                            const juce::Drawable *, const juce::Colour *) {
    if (highlighted) {
        g.setColour(Theme::accent.withAlpha(0.22f));
        g.fillRect(area);
    }
    g.setFont(Theme::bodyFont(14.0f));
    g.setColour(active ? Theme::text : Theme::textMuted);
    auto bounds = area;
    if (ticked)
        g.drawText(juce::String::fromUTF8("✓"), bounds.removeFromLeft(24), juce::Justification::centred);
    g.drawText(text, bounds.reduced(8, 0), juce::Justification::centredLeft);
    if (shortcut.isNotEmpty()) {
        g.setColour(Theme::textMuted);
        g.drawText(shortcut, bounds.reduced(8, 0), juce::Justification::centredRight);
    }
}

juce::Font CartuchoLookAndFeel::getTextButtonFont(juce::TextButton &, int h) {
    return Theme::bodyFont(juce::jmin(14.0f, h * 0.65f), 600);
}
juce::Font CartuchoLookAndFeel::getLabelFont(juce::Label &label) {
    const auto font = label.getFont();
    const auto typeface = font.getTypefacePtr();
    if (typeface == Theme::spaceGrotesk(500) || typeface == Theme::spaceGrotesk(700) ||
        typeface == Theme::inter(400) || typeface == Theme::inter(500) || typeface == Theme::inter(600) ||
        typeface == Theme::jetBrainsMono(500) || typeface == Theme::jetBrainsMono(600))
        return font;
    return Theme::bodyFont(font.getHeight() > 0.0f ? font.getHeight() : 15.0f);
}
juce::Font CartuchoLookAndFeel::getComboBoxFont(juce::ComboBox &) { return Theme::bodyFont(14.0f); }
juce::Font CartuchoLookAndFeel::getTextEditorFont(juce::TextEditor &) { return Theme::bodyFont(14.0f); }
} // namespace cartucho::ui
