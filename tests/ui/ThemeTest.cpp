#include "Theme.h"
#include "CartuchoLookAndFeel.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Tema contém as cores da interface", "[F0.4]") {
    using cartucho::ui::Theme;
    const juce::Array<juce::Colour> expected{
        juce::Colour::fromString("FF0C0B0E"), juce::Colour::fromString("FF15131A"),
        juce::Colour::fromString("FF2A2732"), juce::Colour::fromString("FFEDEAF2"),
        juce::Colour::fromString("FFA39FAD"), juce::Colour::fromString("FFB794FF"),
        juce::Colour::fromString("FF5CE1E6"), juce::Colour::fromString("FFF2B66D"),
        juce::Colour::fromString("FFFF6FA8"), juce::Colour::fromString("FFC6F25E"),
        juce::Colour::fromString("FFCFCAD8"), juce::Colour::fromString("FF8A8594"),
        juce::Colour::fromString("FF17151C"), juce::Colour::fromString("FF24212A"),
        juce::Colour::fromString("FF5BE38C"), juce::Colour::fromString("FFFFB86B"),
        juce::Colour::fromString("FFFF9F7A"), juce::Colour::fromString("FFFFE36B"),
        juce::Colour::fromString("FF7FC8FF"), juce::Colour::fromString("FF9DA8FF")};
    for (auto color : expected)
        REQUIRE(Theme::contains(color));
}

TEST_CASE("Fontes do tema estão embutidas", "[F0.4]") {
    using cartucho::ui::Theme;
    REQUIRE(Theme::spaceGrotesk(500) != nullptr);
    REQUIRE(Theme::spaceGrotesk(700) != nullptr);
    REQUIRE(Theme::inter(400) != nullptr);
    REQUIRE(Theme::inter(500) != nullptr);
    REQUIRE(Theme::inter(600) != nullptr);
    REQUIRE(Theme::jetBrainsMono(500) != nullptr);
    REQUIRE(Theme::jetBrainsMono(600) != nullptr);
    REQUIRE((Theme::cornerRadii == std::array<float, 4>{10.0f, 14.0f, 18.0f, 22.0f}));
    REQUIRE((Theme::spacing == std::array<int, 5>{4, 8, 12, 16, 20}));
}

TEST_CASE("LookAndFeel preserva papel e tamanho tipográfico explícitos dos rótulos", "[QA]") {
    cartucho::ui::CartuchoLookAndFeel look;
    juce::Label heading;
    heading.setFont(cartucho::ui::Theme::displayFont(28.0f, 700));
    CHECK(look.getLabelFont(heading).getHeight() == 28.0f);
    juce::Label defaultLabel;
    CHECK(look.getLabelFont(defaultLabel).getHeight() == 15.0f);
}

TEST_CASE("LookAndFeel respeita cores customizadas de botão e slider", "[QA]") {
    cartucho::ui::CartuchoLookAndFeel look;
    const auto buttonColour = juce::Colour::fromRGB(12, 170, 90);
    juce::TextButton button;
    button.setBounds(0, 0, 40, 40);
    button.setColour(juce::TextButton::buttonColourId, buttonColour);
    juce::Image buttonImage(juce::Image::RGB, 40, 40, true);
    juce::Graphics buttonGraphics(buttonImage);
    look.drawButtonBackground(buttonGraphics, button, buttonColour, false, false);
    CHECK(buttonImage.getPixelAt(20, 20) == buttonColour);

    const auto trackColour = juce::Colour::fromRGB(30, 110, 210);
    juce::Slider slider;
    slider.setColour(juce::Slider::backgroundColourId, juce::Colours::black);
    slider.setColour(juce::Slider::trackColourId, trackColour);
    slider.setColour(juce::Slider::thumbColourId, juce::Colours::white);
    juce::Image sliderImage(juce::Image::RGB, 100, 30, true);
    juce::Graphics sliderGraphics(sliderImage);
    look.drawLinearSlider(sliderGraphics, 0, 0, 100, 30, 80.0f, 0.0f, 100.0f, juce::Slider::LinearHorizontal,
                          slider);
    CHECK(sliderImage.getPixelAt(40, 15) == trackColour);
}
