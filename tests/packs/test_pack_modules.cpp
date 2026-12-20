#include "firmware/fmini1/Fmini1Module.h"
#include "firmware/skiff/SkiffModule.h"
#include "firmware/snoop37/Snoop37Module.h"
#include "firmware/x0x/X0XModule.h"
#include "firmware/zen1/Zen1Module.h"
#include "firmware/smksynth/SmksynthModule.h"
#ifdef SHFW_SMKTRON_PATH
#include "firmware/smktron/SmktronModule.h"
#endif
#include "pack_drive.h"
#include "packs/PackFirmwareModule.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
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
