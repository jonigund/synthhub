#include "firmware/erik37/Erik37ModuleCopies.h"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

TEST_CASE("Blocos irregulares preservam a sequência de áudio nativa", "[F2.4]") {
    cartucho::VirtualBoard boardA, boardB;
    cartucho::FlashStore flashA, flashB;
    cartucho::Erik37CopyA firmwareA;
    cartucho::Erik37CopyB firmwareB;
    firmwareA.init(boardA, flashA);
    firmwareB.init(boardB, flashB);
    boardA.setKey(12, 0.8f);
    boardB.setKey(12, 0.8f);
    std::array<float, 44100> leftA{}, rightA{}, leftB{}, rightB{};
    for (size_t offset = 0; offset < leftA.size(); offset += 256) {
        const auto count = static_cast<int>(std::min<size_t>(256, leftA.size() - offset));
        firmwareA.processBlock(leftA.data() + offset, rightA.data() + offset, count);
    }
    constexpr std::array<int, 7> irregular{118, 77, 511, 32, 249, 101, 367};
    size_t offset = 0, block = 0;
    while (offset < leftB.size()) {
        const auto count =
            static_cast<int>(std::min<size_t>(irregular[block++ % irregular.size()], leftB.size() - offset));
        firmwareB.processBlock(leftB.data() + offset, rightB.data() + offset, count);
        offset += static_cast<size_t>(count);
    }
    float maximumDifference = 0.0f;
    for (size_t i = 0; i < leftA.size(); ++i) {
        maximumDifference = std::max(maximumDifference, std::abs(leftA[i] - leftB[i]));
        maximumDifference = std::max(maximumDifference, std::abs(rightA[i] - rightB[i]));
    }
    REQUIRE(maximumDifference < 1.0e-7f);
}
