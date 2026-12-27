#include "firmware/fmini1/Fmini1Module.h"
#include "firmware/skiff/SkiffModule.h"
#include "firmware/smksynth/SmksynthModule.h"
#include "firmware/snoop37/Snoop37Module.h"
#include "firmware/x0x/X0XModule.h"
#include "firmware/zen1/Zen1Module.h"
#ifdef SHFW_SMKTRON_PATH
#include "firmware/smktron/SmktronModule.h"
#endif
#include "pack_drive.h"
#include "packs/PackFirmwareModule.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

using namespace cartucho;

namespace {
void compare(FirmwareModule &embedded, const char *path) {
    juce::String error;
    auto packed = PackFirmwareModule::load(path, error);
    INFO(error);
    REQUIRE(packed);
    CHECK(packed->info().id == embedded.info().id);
    CHECK(packed->info().version == embedded.info().version);

    VirtualBoard boardA, boardB;
    FlashStore flashA, flashB;
    embedded.init(boardA, flashA);
    packed->init(boardB, flashB);
    const int sizes[] = {64, 128, 33, 512, 1, 256};
    std::vector<float> al, ar, bl, br;
    float peak = 0.0f;
    std::chrono::nanoseconds timeA{}, timeB{};
    for (int block = 0; block < 6000; ++block) {
        const auto n = static_cast<size_t>(sizes[block % 6]);
        al.assign(n, 0.0f);
        ar = bl = br = al;
        drive(boardA, block);
        drive(boardB, block);
        const auto t0 = std::chrono::steady_clock::now();
        embedded.processBlock(al.data(), ar.data(), int(n));
        const auto t1 = std::chrono::steady_clock::now();
        packed->processBlock(bl.data(), br.data(), int(n));
        const auto t2 = std::chrono::steady_clock::now();
        timeA += t1 - t0;
        timeB += t2 - t1;
        INFO("bloco " << block);
        REQUIRE(std::memcmp(al.data(), bl.data(), n * sizeof(float)) == 0);
        REQUIRE(std::memcmp(ar.data(), br.data(), n * sizeof(float)) == 0);
        for (const auto s : al)
            peak = std::max(peak, std::abs(s));
        embedded.tickUi();
        packed->tickUi();
        REQUIRE((boardA.display().pixels == boardB.display().pixels));
        REQUIRE(boardA.leds().padRgb == boardB.leds().padRgb);
        REQUIRE(boardA.leds().buttons == boardB.leds().buttons);
        REQUIRE(boardA.leds().keys == boardB.leds().keys);
        REQUIRE(boardA.leds().dimButtons == boardB.leds().dimButtons);
    }
    CHECK(peak > 0.01f);
    int flashDifferences = 0; // data() só devolve ponteiro dentro das regiões do firmware
    for (uint32_t at = 0; at < FlashStore::kCapacity; ++at) {
        const auto *a = flashA.data(at), *b = flashB.data(at);
        flashDifferences += a != nullptr && b != nullptr && *a != *b;
    }
    CHECK(flashDifferences == 0);
    std::cout << embedded.info().id << ": CPU embutido " << timeA.count() / 1000 << " us, pacote "
              << timeB.count() / 1000 << " us\n";
}
} // namespace

TEST_CASE("FMini-1 em pacote é idêntico ao embutido", "[packs]") {
    Fmini1Module embedded;
    compare(embedded, SHFW_FMINI1_PATH);
}
TEST_CASE("SMKSYNTH em pacote é idêntico ao embutido", "[packs]") {
    SmksynthModule embedded;
    compare(embedded, SHFW_SMKSYNTH_PATH);
}
#ifdef SHFW_SMKTRON_PATH
TEST_CASE("SMKTRON em pacote é idêntico ao embutido", "[packs]") {
    SmktronModule embedded;
    compare(embedded, SHFW_SMKTRON_PATH);
}
#endif
TEST_CASE("Skiff em pacote é idêntico ao embutido", "[packs]") {
    SkiffModule embedded;
    compare(embedded, SHFW_SKIFF_PATH);
}
TEST_CASE("Snoop37 em pacote é idêntico ao embutido", "[packs]") {
    Snoop37Module embedded;
    compare(embedded, SHFW_SNOOP37_PATH);
}
TEST_CASE("X0X em pacote é idêntico ao embutido", "[packs]") {
    X0XModule embedded;
    compare(embedded, SHFW_X0X_PATH);
}
TEST_CASE("ZEN-1 em pacote é idêntico ao embutido", "[packs]") {
    Zen1Module embedded;
    compare(embedded, SHFW_ZEN1_PATH);
}

namespace {
// Mesmo som com blocos regulares (embutido) e irregulares (pacote, com estado próprio).
template <typename Module> void irregularBlocks(const char *path) {
    juce::String error;
    auto packed = PackFirmwareModule::load(path, error);
    INFO(error);
    REQUIRE(packed);
    Module embedded;
    VirtualBoard boardA, boardB;
    FlashStore flashA, flashB;
    embedded.init(boardA, flashA);
    packed->init(boardB, flashB);
    boardA.setKey(12, 0.8f);
    boardB.setKey(12, 0.8f);
    std::vector<float> leftA(44100), rightA(44100), leftB(44100), rightB(44100);
    for (size_t offset = 0; offset < leftA.size(); offset += 256) {
        const auto count = static_cast<int>(std::min<size_t>(256, leftA.size() - offset));
        embedded.processBlock(leftA.data() + offset, rightA.data() + offset, count);
    }
    constexpr int irregular[] = {118, 77, 511, 32, 249, 101, 367};
    size_t offset = 0, block = 0;
    while (offset < leftB.size()) {
        const auto count = static_cast<int>(std::min<size_t>(irregular[block++ % 7], leftB.size() - offset));
        packed->processBlock(leftB.data() + offset, rightB.data() + offset, count);
        offset += static_cast<size_t>(count);
    }
    float maximumDifference = 0.0f, peak = 0.0f;
    for (size_t i = 0; i < leftA.size(); ++i) {
        maximumDifference = std::max(maximumDifference, std::abs(leftA[i] - leftB[i]));
        maximumDifference = std::max(maximumDifference, std::abs(rightA[i] - rightB[i]));
        peak = std::max(peak, std::abs(leftA[i]));
    }
    CHECK(peak > 0.01f); // não compara dois silêncios
    REQUIRE(maximumDifference < 1.0e-7f);
}
} // namespace

TEST_CASE("Blocos irregulares preservam a sequência de áudio nativa", "[F2.4][packs]") {
    irregularBlocks<Fmini1Module>(SHFW_FMINI1_PATH);
}
