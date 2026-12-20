#pragma once
#include "pack_drive.h"
#include "packs/PackFirmwareModule.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <vector>

namespace cartucho {
// ABI 1.2: o pacote grava o som de agora igual ao embutido, sem mudar o que toca nem a própria flash, e volta
// a ele depois de fechado e aberto.
template <typename Embedded> void compareState(const char *path) {
    const auto same = [](FirmwareModule &a, VirtualBoard &boardA, FirmwareModule &b, VirtualBoard &boardB,
                         int blocks) {
        float al[256], ar[256], bl[256], br[256], peak = 0.0f;
        for (int block = 0; block < blocks; ++block) {
            drive(boardA, block);
            drive(boardB, block);
            a.processBlock(al, ar, 256);
            b.processBlock(bl, br, 256);
            INFO("bloco " << block);
            REQUIRE(std::memcmp(al, bl, sizeof(al)) == 0);
            REQUIRE(std::memcmp(ar, br, sizeof(ar)) == 0);
            for (const float s : al)
                peak = std::max(peak, std::abs(s));
            a.tickUi();
            b.tickUi();
        }
        return peak;
    };
    const auto load = [path] {
        juce::String error;
        auto packed = PackFirmwareModule::load(path, error);
        INFO(error);
        REQUIRE(packed);
        return packed;
    };
    FlashStore stateA, stateB;
    {
        VirtualBoard boardA, boardB;
        FlashStore flashA, flashB;
        Embedded embedded;
        auto packed = load();
        embedded.init(boardA, flashA);
        packed->init(boardB, flashB);
        same(embedded, boardA, *packed, boardB, 1500);
        for (int k = 0; k < 4; ++k) { // encoders: passos, não posição
            boardA.setKnob(k, 5.0f, true);
            boardB.setKnob(k, 5.0f, true);
        }
        same(embedded, boardA, *packed, boardB, 20);
        REQUIRE(packed->storesState());
        stateA.copyFrom(flashA);
        stateB.copyFrom(flashB);
        REQUIRE(embedded.storeState(stateA));
        REQUIRE(packed->storeState(stateB));
        CHECK(stateA.image() == stateB.image());
        CHECK(flashA.image() == flashB.image());
        CHECK(same(embedded, boardA, *packed, boardB, 600) > 0.001f); // continua tocando igual
        CHECK(flashA.image() == flashB.image());
    }
    VirtualBoard boardA, boardB;
    Embedded embedded;
    auto packed = load();
    embedded.init(boardA, stateA);
    packed->init(boardB, stateB);
    CHECK(same(embedded, boardA, *packed, boardB, 1500) > 0.001f);
}
} // namespace cartucho
