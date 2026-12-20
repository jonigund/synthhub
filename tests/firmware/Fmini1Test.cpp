#include "firmware/FirmwareRegistry.h"
#include "firmware/fmini1/Fmini1Module.h"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <juce_graphics/juce_graphics.h>

namespace {
juce::Image capture(const cartucho::VirtualBoard &board) {
    juce::Image image(juce::Image::RGB, 240, 240, true);
    for (int y = 0; y < 240; ++y)
        for (int x = 0; x < 240; ++x) {
            const auto p = board.display().pixels[static_cast<size_t>(y * 240 + x)];
            image.setPixelAt(x, y,
                             juce::Colour::fromRGB(static_cast<juce::uint8>(((p >> 11) & 31) * 255 / 31),
                                                   static_cast<juce::uint8>(((p >> 5) & 63) * 255 / 63),
                                                   static_cast<juce::uint8>((p & 31) * 255 / 31)));
        }
    return image;
}
void savePng(const juce::Image &image, const juce::String &name) {
    auto output = juce::File(CARTUCHO_QA_DIR).getChildFile(name);
    REQUIRE(output.getParentDirectory().createDirectory().wasOk());
    juce::FileOutputStream stream(output);
    REQUIRE(stream.openedOk());
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(image, stream));
    stream.flush();
    REQUIRE(output.getSize() > 1000);
}
} // namespace

TEST_CASE("FMini-1 uses its real SMK app and advances UI clock at wall time", "[firmware][fmini1]") {
    auto module = cartucho::FirmwareRegistry::instance().create("fmini1");
    REQUIRE(module != nullptr);
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module->init(board, flash);
    auto *fmini = dynamic_cast<cartucho::Fmini1Module *>(module.get());
    REQUIRE(fmini != nullptr);
    const auto before = fmini->testFirmwareClockMs();
    for (int i = 0; i < 30; ++i)
        module->tickUi();
    CHECK(fmini->testFirmwareClockMs() == before);
    std::array<float, 128> left{}, right{};
    for (int i = 0; i < (44100 + 127) / 128; ++i)
        module->processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    CHECK(fmini->testFirmwareClockMs() >= before + 999u);
    const auto first = capture(board);
    savePng(first, "fmini1-display-1s.png");
    const auto beforeKnob = board.display().pixels;
    board.setKnob(1, 12.0f, true);
    for (int i = 0; i < 12; ++i)
        module->processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    module->tickUi();
    CHECK(board.display().pixels != beforeKnob);
    savePng(capture(board), "fmini1-display-knob.png");
    REQUIRE(fmini->testPersistentFlash(0xA5) == 1);
    module.reset();
    board.fillDisplay(0);
    const auto writesBeforeReopen = board.display().writes;
    auto second = cartucho::FirmwareRegistry::instance().create("fmini1");
    REQUIRE(second != nullptr);
    second->init(board, flash);
    CHECK(board.display().writes > writesBeforeReopen);
    CHECK(std::count_if(board.display().pixels.begin(), board.display().pixels.end(),
                        [](uint16_t p) { return p != 0; }) > 1000);
    auto *secondFmini = dynamic_cast<cartucho::Fmini1Module *>(second.get());
    REQUIRE(secondFmini != nullptr);
    CHECK(secondFmini->testPersistentFlash(0xFF) == 0xA5);
}
