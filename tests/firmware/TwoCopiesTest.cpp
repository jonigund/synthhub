#include "firmware/erik37/Erik37ModuleCopies.h"

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <thread>

TEST_CASE("Duas cópias prefixadas do Erik37 mantêm áudio independente", "[F3.1]") {
    cartucho::VirtualBoard boardA, boardB;
    cartucho::FlashStore flashA, flashB;
    cartucho::Erik37CopyA firmwareA;
    cartucho::Erik37CopyB firmwareB;
    firmwareA.init(boardA, flashA);
    firmwareB.init(boardB, flashB);
    boardA.setKey(12, 0.8f);
    std::array<float, 44100> leftA{}, rightA{}, leftB{}, rightB{};
    std::thread threadA([&] {
        for (size_t offset = 0; offset < leftA.size(); offset += 256) {
            const auto count = static_cast<int>(std::min<size_t>(256, leftA.size() - offset));
            firmwareA.processBlock(leftA.data() + offset, rightA.data() + offset, count);
        }
    });
    std::thread threadB([&] {
        for (size_t offset = 0; offset < leftB.size(); offset += 256) {
            const auto count = static_cast<int>(std::min<size_t>(256, leftB.size() - offset));
            firmwareB.processBlock(leftB.data() + offset, rightB.data() + offset, count);
        }
    });
    threadA.join();
    threadB.join();
    double energyA = 0.0, energyB = 0.0;
    for (size_t i = 0; i < leftA.size(); ++i) {
        REQUIRE(std::isfinite(leftA[i]));
        energyA += leftA[i] * leftA[i];
        energyB += leftB[i] * leftB[i];
    }
    REQUIRE(std::sqrt(energyA / leftA.size()) > 0.01);
    REQUIRE(std::sqrt(energyB / leftB.size()) < 0.001);
}
