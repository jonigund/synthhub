#include "firmware/erik37/Erik37Module.h"
#include "pack_drive.h"
#include "packs/PackFirmwareModule.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstring>
#include <iostream>
#include <vector>

using namespace cartucho;

namespace {
struct Rig {
    VirtualBoard board;
    FlashStore flash;
    std::vector<float> left, right;
};
} // namespace

TEST_CASE("Erik37 em pacote gera áudio, display e LEDs idênticos ao embutido", "[packs]") {
    juce::String error;
    auto packed = PackFirmwareModule::load(SHFW_ERIK37_PATH, error);
    INFO(error);
    REQUIRE(packed);
    Erik37Module embedded;
    CHECK(packed->info().id == embedded.info().id);
    CHECK(packed->info().version == embedded.info().version);

    Rig a, b;
    embedded.init(a.board, a.flash);
    packed->init(b.board, b.flash);
    const int sizes[] = {64, 128, 33, 512, 1, 256};
    float peak = 0.0f;
    std::chrono::nanoseconds timeA{}, timeB{};
    for (int block = 0; block < 6000; ++block) {
        const auto n = static_cast<size_t>(sizes[block % 6]);
        a.left.assign(n, 0.0f);
        a.right.assign(n, 0.0f);
        b.left = a.left;
        b.right = a.right;
        drive(a.board, block);
        drive(b.board, block);
        const auto t0 = std::chrono::steady_clock::now();
        embedded.processBlock(a.left.data(), a.right.data(), int(n));
        const auto t1 = std::chrono::steady_clock::now();
        packed->processBlock(b.left.data(), b.right.data(), int(n));
        const auto t2 = std::chrono::steady_clock::now();
        timeA += t1 - t0;
        timeB += t2 - t1;
        REQUIRE(std::memcmp(a.left.data(), b.left.data(), n * sizeof(float)) == 0);
        REQUIRE(std::memcmp(a.right.data(), b.right.data(), n * sizeof(float)) == 0);
        for (const auto s : a.left)
            peak = std::max(peak, std::abs(s));
        embedded.tickUi();
        packed->tickUi();
        REQUIRE(a.board.display().writes == b.board.display().writes);
        REQUIRE(std::memcmp(&a.board.display(), &b.board.display(), sizeof(Framebuffer)) == 0);
        REQUIRE(a.board.leds().buttons == b.board.leds().buttons);
        REQUIRE(a.board.leds().keys == b.board.leds().keys);
        REQUIRE(a.board.leds().smkButtons == b.board.leds().smkButtons);
    }
    CHECK(peak > 0.01f); // garante que a comparação não é entre dois silêncios
    std::cout << "CPU embutido " << timeA.count() / 1000 << " us, pacote " << timeB.count() / 1000 << " us\n";
}
