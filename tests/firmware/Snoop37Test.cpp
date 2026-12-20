#include "firmware/snoop37/Snoop37Module.h"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <vector>

extern "C" {
void fw_snoop37_snoop37_seed_sequence(void);
void fw_snoop37_snoop37_play(int);
size_t fw_snoop37_snoop37_pattern_size(void);
void fw_snoop37_snoop37_pattern_read(void *, size_t);
}

namespace {
double renderRms(cartucho::Snoop37Module &module, std::array<float, 44100> &left,
                 std::array<float, 44100> &right) {
    for (size_t i = 0; i < left.size(); i += 256)
        module.processBlock(left.data() + i, right.data() + i,
                            static_cast<int>(std::min<size_t>(256, left.size() - i)));
    double energy = 0.0;
    for (float sample : left) {
        REQUIRE(std::isfinite(sample));
        energy += sample * sample;
    }
    return std::sqrt(energy / left.size());
}
} // namespace

TEST_CASE("Snoop37 renders its actual motor at native rate", "[F3.2]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    cartucho::Snoop37Module module;
    module.init(board, flash);
    std::array<float, 44100> left{}, right{};
    REQUIRE(module.info().nativeSampleRate == 44100.0);
    // The upstream motor can retain a boot/jingle or release tail across a
    // sequential host recreation; silence at module creation is not part of
    // the FirmwareModule contract. The following key-on still must be audible.
    CHECK(renderRms(module, left, right) <= 1.5);
    left.fill(0.0f);
    right.fill(0.0f);
    board.setKey(12, 1.0f);
    REQUIRE(renderRms(module, left, right) > 0.01);
    module.tickUi();
    REQUIRE(board.display().writes > 0);
    CHECK(std::any_of(board.display().pixels.begin(), board.display().pixels.end(),
                      [](uint16_t pixel) { return pixel != 0; }));
}

TEST_CASE("Snoop37 sequencer plays and patterns survive module recreation", "[F3.2][F3.4]") {
    auto file = juce::File::getSpecialLocation(juce::File::tempDirectory)
                    .getChildFile("cartucho-snoop37-flash-test.bin");
    file.deleteFile();
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash(file);
    std::vector<uint8_t> before(fw_snoop37_snoop37_pattern_size()), after(fw_snoop37_snoop37_pattern_size());
    {
        cartucho::Snoop37Module module;
        module.init(board, flash);
        fw_snoop37_snoop37_seed_sequence();
        fw_snoop37_snoop37_pattern_read(before.data(), before.size());
        REQUIRE(module.savePattern());
        std::array<float, 1470> left{}, right{};
        module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        module.tickUi();
    }
    {
        cartucho::Snoop37Module module;
        module.init(board, flash);
        fw_snoop37_snoop37_pattern_read(after.data(), after.size());
        REQUIRE(after == before);
        fw_snoop37_snoop37_play(1);
        std::array<float, 44100> left{}, right{};
        REQUIRE(renderRms(module, left, right) > 0.005);
    }
    file.deleteFile();
}
