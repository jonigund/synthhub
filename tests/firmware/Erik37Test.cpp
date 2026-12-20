#include "firmware/erik37/Erik37Module.h"
#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

TEST_CASE("Erik37 renders native-rate audio and responds to key velocity", "[F2.4]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    cartucho::Erik37Module firmware;
    firmware.init(board, flash);
    std::array<float, 44100> left{}, right{};
    board.setKey(12, 0.8f);
    for (size_t offset = 0; offset < left.size(); offset += 256)
        firmware.processBlock(left.data() + offset, right.data() + offset,
                              static_cast<int>(std::min<size_t>(256, left.size() - offset)));
    double energy = 0.0;
    for (size_t i = 0; i < left.size(); ++i) {
        REQUIRE(std::isfinite(left[i]));
        energy += left[i] * left[i];
    }
    REQUIRE(std::sqrt(energy / left.size()) > 0.01);
    board.setKey(12, 0.0f);
    REQUIRE(firmware.info().nativeSampleRate == 44100.0);
}

TEST_CASE("Erik37 remains silent without a note", "[F2.4]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    cartucho::Erik37Module firmware;
    firmware.init(board, flash);
    std::array<float, 44100> left{}, right{};
    for (size_t offset = 0; offset < left.size(); offset += 256)
        firmware.processBlock(left.data() + offset, right.data() + offset,
                              static_cast<int>(std::min<size_t>(256, left.size() - offset)));
    double energy = 0.0;
    for (float sample : left) {
        REQUIRE(std::isfinite(sample));
        energy += sample * sample;
    }
    REQUIRE(std::sqrt(energy / left.size()) < 0.001);
}

TEST_CASE("Erik37 writes its RGB565 framebuffer during UI ticks", "[F2.4]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    cartucho::Erik37Module firmware;
    firmware.init(board, flash);
    firmware.tickUi();
    REQUIRE(board.display().writes > 0);
}

TEST_CASE("Girar um knob do painel altera o display do Erik37", "[F2.4]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    cartucho::Erik37Module firmware;
    firmware.init(board, flash);
    firmware.tickUi();
    const auto before = board.display().pixels;
    board.setKnob(0, 1.0f, true);
    std::array<float, 1470> left{}, right{};
    firmware.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    firmware.tickUi();
    REQUIRE(board.display().pixels != before);
}
