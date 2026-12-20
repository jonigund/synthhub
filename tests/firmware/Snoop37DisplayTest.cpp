#include "firmware/snoop37/Snoop37Module.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <cstring>
#include <juce_graphics/juce_graphics.h>

TEST_CASE("Snoop37 full upstream UI renders its real RGB565 display", "[F3.2][snoop37][display]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    cartucho::Snoop37Module module;
    module.init(board, flash);
    REQUIRE(board.display().writes > 0);
    const auto initial = board.display().pixels;

    // Encoder 0 is the first mapped page control in the SMK-37 app.
    board.setKnob(0, 1.0f, true);
    float left[1470]{}, right[1470]{};
    module.processBlock(left, right, 1470);
    module.tickUi();
    const auto changed = board.display().pixels;
    REQUIRE(std::memcmp(changed.data(), initial.data(), sizeof(initial)) != 0);
    board.setKnob(0, -1.0f, true);
    module.processBlock(left, right, 1470);
    module.tickUi();

    juce::Image image(juce::Image::RGB, cartucho::Framebuffer::kWidth, cartucho::Framebuffer::kHeight, true);
    juce::Image::BitmapData bitmap(image, juce::Image::BitmapData::writeOnly);
    bool hasVisiblePixel = false;
    for (int y = 0; y < bitmap.height; ++y) {
        for (int x = 0; x < bitmap.width; ++x) {
            const auto pixel = board.display().pixels[static_cast<size_t>(y * bitmap.width + x)];
            const auto red = static_cast<uint8_t>(((pixel >> 11) & 31u) * 255u / 31u);
            const auto green = static_cast<uint8_t>(((pixel >> 5) & 63u) * 255u / 63u);
            const auto blue = static_cast<uint8_t>((pixel & 31u) * 255u / 31u);
            bitmap.setPixelColour(x, y, juce::Colour(red, green, blue));
            hasVisiblePixel |= pixel != 0;
        }
    }
    REQUIRE(hasVisiblePixel);
    const char *configuredPath = std::getenv("CARTUCHO_SCREENSHOT_PATH");
    const juce::File output = configuredPath ? juce::File(juce::String::fromUTF8(configuredPath))
                                             : juce::File::getSpecialLocation(juce::File::tempDirectory)
                                                   .getChildFile("cartucho-snoop37-display.png");
    REQUIRE(output.getParentDirectory().createDirectory().wasOk());
    juce::FileOutputStream stream(output);
    REQUIRE(stream.openedOk());
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(image, stream));
    stream.flush();
}
