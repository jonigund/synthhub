#include "firmware/FirmwareRegistry.h"
#include "firmware/smksynth/SmksynthModule.h"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <juce_graphics/juce_graphics.h>

namespace {
void advance(cartucho::FirmwareModule &module, int frames = 1470) {
    std::array<float, 1470> left{}, right{};
    module.processBlock(left.data(), right.data(), frames);
    module.tickUi();
}
} // namespace

TEST_CASE("SMKSYNTH runs its real host app and paints a 240x240 display", "[firmware][smksynth]") {
    auto module = cartucho::FirmwareRegistry::instance().create("smksynth");
    REQUIRE(module != nullptr);
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module->init(board, flash);
    module->tickUi();
    for (int i = 0; i < 30; ++i)
        advance(*module);
    REQUIRE(board.display().writes > 0);
    CHECK(board.display().pixels[239u * 240u + 239u] == 0x0883u);

    juce::Image image(juce::Image::ARGB, 240, 240, true);
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 240; ++x) {
            const auto p = board.display().pixels[static_cast<size_t>(y * 240 + x)];
            image.setPixelAt(x, y,
                             juce::Colour::fromRGB(static_cast<juce::uint8>((((p >> 11) & 31) * 255) / 31),
                                                   static_cast<juce::uint8>((((p >> 5) & 63) * 255) / 63),
                                                   static_cast<juce::uint8>(((p & 31) * 255) / 31)));
        }
    }
    CHECK(image.getPixelAt(239, 239) == juce::Colour::fromRGB(8, 16, 24));
    auto output = juce::File(CARTUCHO_QA_DIR).getChildFile("smksynth-display.png");
    REQUIRE(output.getParentDirectory().createDirectory().wasOk());
    output.deleteFile();
    juce::FileOutputStream stream(output);
    REQUIRE(stream.openedOk());
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(image, stream));
    stream.flush();
    REQUIRE(output.getSize() > 1000);
}

TEST_CASE("SMKSYNTH UI clock advances one second over thirty ticks", "[firmware][smksynth]") {
    auto module = cartucho::FirmwareRegistry::instance().create("smksynth");
    REQUIRE(module != nullptr);
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module->init(board, flash);
    auto *smk = dynamic_cast<cartucho::SmksynthModule *>(module.get());
    REQUIRE(smk != nullptr);
    const uint32_t before = smk->testFirmwareClockMs();
    for (int i = 0; i < 30; ++i)
        advance(*module);
    CHECK(smk->testFirmwareClockMs() - before == 1000u);
}

TEST_CASE("SMKSYNTH settings survive destroying and recreating the module", "[firmware][smksynth]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    auto first = cartucho::FirmwareRegistry::instance().create("smksynth");
    REQUIRE(first != nullptr);
    first->init(board, flash);
    auto *firstSmk = dynamic_cast<cartucho::SmksynthModule *>(first.get());
    REQUIRE(firstSmk != nullptr);
    REQUIRE(firstSmk->testPersistentFlash(0xA5) == 0);
    first.reset();

    auto second = cartucho::FirmwareRegistry::instance().create("smksynth");
    REQUIRE(second != nullptr);
    second->init(board, flash);
    auto *secondSmk = dynamic_cast<cartucho::SmksynthModule *>(second.get());
    REQUIRE(secondSmk != nullptr);
    REQUIRE(secondSmk->testPersistentFlash(0xFF) == 0xA5);
}

TEST_CASE("SMKSYNTH redraws the whole screen when reopened", "[firmware][smksynth]") {
    cartucho::FlashStore flash;
    for (int round = 0; round < 2; ++round) {
        auto module = cartucho::FirmwareRegistry::instance().create("smksynth");
        REQUIRE(module != nullptr);
        cartucho::VirtualBoard board;
        module->init(board, flash);
        for (int i = 0; i < 30; ++i)
            advance(*module);
        int drawn = 0; // cabeçalho e knobs: tudo que não é o fundo na metade de cima
        for (size_t i = 0; i < 240u * 130u; ++i)
            drawn += board.display().pixels[i] != 0x0883u;
        INFO("abertura " << round + 1);
        CHECK(drawn > 2000);
    }
}
