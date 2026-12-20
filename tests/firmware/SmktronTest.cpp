#include "firmware/FirmwareRegistry.h"
#include "firmware/smktron/SmktronModule.h"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <juce_graphics/juce_graphics.h>

namespace {
void render(cartucho::FirmwareModule &module, uint32_t count) {
    std::array<float, 1024> left{}, right{};
    while (count) {
        const int n = static_cast<int>(std::min<uint32_t>(count, static_cast<uint32_t>(left.size())));
        module.processBlock(left.data(), right.data(), n);
        count -= static_cast<uint32_t>(n);
    }
}
} // namespace

#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
TEST_CASE("SMKTRON non-commercial host firmware starts, renders, clocks and reopens", "[firmware][smktron]") {
    auto &registry = cartucho::FirmwareRegistry::instance();
    REQUIRE(registry.ids().contains("smktron"));
    auto first = registry.create("smktron");
    REQUIRE(first != nullptr);
    const auto info = first->info();
    CHECK(info.name == "SMKTRON");
    CHECK(info.license.contains("TESTE"));
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    first->init(board, flash);
    REQUIRE(board.display().writes > 0);
    const auto initial = board.display().pixels;

    // Audio time drives the same 44.1 kHz web host; 30 UI copies over one second.
    for (int tick = 0; tick < 30; ++tick) {
        render(*first, 1470);
        first->tickUi();
    }
    const auto *smktron = dynamic_cast<cartucho::SmktronModule *>(first.get());
    REQUIRE(smktron != nullptr);
    CHECK(smktron->testFirmwareClockMs() >= 990);
    CHECK(smktron->testFirmwareClockMs() <= 1010);
    CHECK(board.display().pixels != initial);

    juce::Image image(juce::Image::RGB, 240, 240, true);
    for (int y = 0; y < 240; ++y)
        for (int x = 0; x < 240; ++x) {
            const uint16_t rgb = board.display().pixels[static_cast<size_t>(y * 240 + x)];
            image.setPixelAt(x, y,
                             juce::Colour::fromRGB(static_cast<uint8_t>(((rgb >> 11) & 31) * 255 / 31),
                                                   static_cast<uint8_t>(((rgb >> 5) & 63) * 255 / 63),
                                                   static_cast<uint8_t>((rgb & 31) * 255 / 31)));
        }
    const auto png = juce::File(CARTUCHO_QA_DIR).getChildFile("smktron-display.png");
    REQUIRE(png.getParentDirectory().createDirectory().wasOk());
    juce::FileOutputStream stream(png);
    REQUIRE(stream.openedOk());
    juce::PNGImageFormat encoder;
    REQUIRE(encoder.writeImageToStream(image, stream));
    stream.flush();
    juce::MemoryBlock encoded;
    REQUIRE(png.loadFileAsData(encoded));
    juce::MemoryInputStream input(encoded, false);
    const auto opened = encoder.decodeImage(input);
    REQUIRE(opened.isValid());
    CHECK(opened.getWidth() == 240);
    CHECK(opened.getHeight() == 240);

    board.setButton(cartucho::ButtonId::Edit, true);
    render(*first, 4410);
    board.setButton(cartucho::ButtonId::Edit, false);
    render(*first, 2205);
    first->tickUi();
    CHECK((board.leds().buttons & (1u << static_cast<unsigned>(cartucho::ButtonId::Edit))) != 0);

    first.reset();
    auto reopened = registry.create("smktron");
    REQUIRE(reopened != nullptr);
    cartucho::VirtualBoard reopenedBoard;
    reopened->init(reopenedBoard, flash);
    reopened->tickUi();
    CHECK(reopenedBoard.display().writes > 0);
}

TEST_CASE("SMKTRON application settings survive FlashStore recreation", "[firmware][smktron][persistence]") {
    auto &registry = cartucho::FirmwareRegistry::instance();
    cartucho::FlashStore flash;
    auto module = registry.create("smktron");
    REQUIRE(module != nullptr);
    cartucho::VirtualBoard board;
    module->init(board, flash);
    board.setKnob(0, 0.82f, true);
    render(*module, 3u * 44100u);
    module->tickUi(); // Persist the audio-thread snapshot on the UI thread.
    std::array<uint8_t, 256> saved{};
    CHECK(flash.load(2, saved.data(), static_cast<uint32_t>(saved.size())) > 0);
    module.reset();
    auto reopened = registry.create("smktron");
    REQUIRE(reopened != nullptr);
    cartucho::VirtualBoard reopenedBoard;
    reopened->init(reopenedBoard, flash);
    CHECK(reopenedBoard.display().writes > 0);
}
#else
TEST_CASE("SMKTRON is fully excluded from production configuration", "[firmware][smktron]") {
    const auto ids = cartucho::FirmwareRegistry::instance().ids();
    CHECK_FALSE(ids.contains("smktron"));
    CHECK(cartucho::FirmwareRegistry::instance().create("smktron") == nullptr);
    CHECK_FALSE(ids.contains("fmel1")); // as fitas do FMEL-1 têm a mesma restrição
}
#endif
