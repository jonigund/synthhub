#include "firmware/FirmwareRegistry.h"
#include "firmware/skiff/SkiffModule.h"
#include "tracks/FirmwareTrack.h"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <juce_graphics/juce_graphics.h>
#include <vector>

TEST_CASE("Skiff host app paints its real display and exposes persistent storage", "[firmware][skiff]") {
    auto module = cartucho::FirmwareRegistry::instance().create("skiff");
    REQUIRE(module != nullptr);
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module->init(board, flash);
    module->tickUi();
    REQUIRE(board.display().writes > 0);
    auto *skiff = dynamic_cast<cartucho::SkiffModule *>(module.get());
    REQUIRE(skiff != nullptr);
    REQUIRE(skiff->testPersistentFlash(0x5A));

    juce::Image image(juce::Image::RGB, 240, 240, true);
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 240; ++x) {
            const auto p = board.display().pixels[static_cast<size_t>(y * 240 + x)];
            image.setPixelAt(x, y,
                             juce::Colour::fromRGB(static_cast<juce::uint8>((((p >> 11) & 31) * 255) / 31),
                                                   static_cast<juce::uint8>((((p >> 5) & 63) * 255) / 63),
                                                   static_cast<juce::uint8>(((p & 31) * 255) / 31)));
        }
    }
    auto output = juce::File(CARTUCHO_QA_DIR).getChildFile("skiff-display.png");
    REQUIRE(output.getParentDirectory().createDirectory().wasOk());
    juce::FileOutputStream stream(output);
    REQUIRE(stream.openedOk());
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(image, stream));
    stream.flush();
    REQUIRE(output.getSize() > 1000);
}

TEST_CASE("Skiff firmware can be recreated while keeping FlashStore contents", "[firmware][skiff]") {
    auto first = cartucho::FirmwareRegistry::instance().create("skiff");
    REQUIRE(first != nullptr);
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    first->init(board, flash);
    auto *skiffFirst = dynamic_cast<cartucho::SkiffModule *>(first.get());
    REQUIRE(skiffFirst != nullptr);
    REQUIRE(skiffFirst->testPersistentFlash(0xA5) == 1);
    first.reset();
    auto second = cartucho::FirmwareRegistry::instance().create("skiff");
    REQUIRE(second != nullptr);
    second->init(board, flash);
    auto *skiffSecond = dynamic_cast<cartucho::SkiffModule *>(second.get());
    REQUIRE(skiffSecond != nullptr);
    REQUIRE(skiffSecond->testPersistentFlash(0xFF) == 0xA5);
}

TEST_CASE("Skiff chord onset has no isolated sample-step outlier", "[audio-quality][skiff]") {
    constexpr int outputRate = 48000;
    constexpr int blockSize = 128;
    constexpr int duration = outputRate * 3;
    auto module = cartucho::FirmwareRegistry::instance().create("skiff");
    REQUIRE(module != nullptr);
    // Flash temporária: o resultado não pode depender do estado do Skiff salvo na pasta do usuário.
    const auto flashFolder = juce::File::createTempFile("synthhub-skiff-flash");
    REQUIRE(flashFolder.createDirectory());
    cartucho::FirmwareTrack track(std::move(module), {}, {}, {}, flashFolder);
    track.prepare(outputRate, blockSize);
    for (int fader = 0; fader < cartucho::VirtualBoard::kFaderCount; ++fader)
        track.board().setFader(fader, 1.0f);

    juce::AudioBuffer<float> block(2, blockSize);
    float previousLeft = 0.0f, previousRight = 0.0f;
    std::vector<float> attackJumps;
    std::vector<float> stableJumps;
    int uiClock = 0;
    bool pressed = false, released = false;
    for (int rendered = 0; rendered < duration; rendered += blockSize) {
        if (!pressed && rendered >= outputRate / 2) {
            for (const int key : {12, 16, 19, 24})
                track.board().setKey(key, 1.0f);
            pressed = true;
        }
        if (!released && rendered >= outputRate * 2) {
            for (const int key : {12, 16, 19, 24})
                track.board().setKey(key, 0.0f);
            released = true;
        }
        block.clear();
        track.process(block);
        for (int i = 0; i < blockSize; ++i) {
            const int sample = rendered + i;
            const float currentLeft = block.getSample(0, i);
            const float currentRight = block.getSample(1, i);
            const float jump =
                std::max(std::abs(currentLeft - previousLeft), std::abs(currentRight - previousRight));
            if (sample >= outputRate / 2 && sample < outputRate)
                attackJumps.push_back(jump);
            if (sample >= outputRate && sample < outputRate * 2)
                stableJumps.push_back(jump);
            previousLeft = currentLeft;
            previousRight = currentRight;
        }
        uiClock += blockSize * 30;
        if (uiClock >= outputRate) {
            uiClock -= outputRate;
            track.tickUi();
        }
    }
    std::sort(stableJumps.begin(), stableJumps.end());
    const float stableP999 = stableJumps[static_cast<size_t>(std::ceil(stableJumps.size() * 0.999)) - 1];
    REQUIRE(stableP999 > 0.0f);

    // The raw Skiff waveform is a sawtooth. Its sharp edge repeats at the oscillator period and
    // naturally dominates adjacent-sample statistics during the loud decay. Exclude only edges
    // that recur twice at the same period; isolated onset discontinuities remain in the metric.
    const float edgeThreshold = 5.0f * stableP999;
    std::vector<bool> periodicEdge(attackJumps.size(), false);
    for (size_t i = 0; i < attackJumps.size(); ++i) {
        if (attackJumps[i] < edgeThreshold)
            continue;
        for (int period = 20; period <= 256; ++period) {
            bool repeatsTwice = true;
            for (int cycle = 1; cycle <= 2 && repeatsTwice; ++cycle) {
                bool found = false;
                const int expected = static_cast<int>(i) + period * cycle;
                for (int offset = -cycle; offset <= cycle; ++offset) {
                    const int candidate = expected + offset;
                    if (candidate >= 0 && candidate < static_cast<int>(attackJumps.size()) &&
                        attackJumps[static_cast<size_t>(candidate)] >=
                            std::max(edgeThreshold, attackJumps[i] * 0.35f)) {
                        found = true;
                        break;
                    }
                }
                repeatsTwice = found;
            }
            if (repeatsTwice) {
                for (int cycle = -2; cycle <= 2; ++cycle) {
                    const int candidate = static_cast<int>(i) + period * cycle;
                    if (candidate >= 0 && candidate < static_cast<int>(attackJumps.size()))
                        periodicEdge[static_cast<size_t>(candidate)] = true;
                }
                break;
            }
        }
    }
    float maxIsolatedJump = 0.0f;
    float maxPeriodicJump = 0.0f;
    size_t maxIsolatedIndex = 0;
    size_t maxPeriodicIndex = 0;
    size_t periodicEdgeCount = 0;
    for (size_t i = 0; i < attackJumps.size(); ++i) {
        if (periodicEdge[i]) {
            ++periodicEdgeCount;
            if (attackJumps[i] > maxPeriodicJump) {
                maxPeriodicJump = attackJumps[i];
                maxPeriodicIndex = i;
            }
        } else {
            if (attackJumps[i] > maxIsolatedJump) {
                maxIsolatedJump = attackJumps[i];
                maxIsolatedIndex = i;
            }
        }
    }
    std::printf("SKIFF_TRANSIENT isolated_max=%.6f@%.4fms periodic_max=%.6f@%.4fms stable_p999=%.6f "
                "periodic_edges=%zu\n",
                maxIsolatedJump, 1000.0 * maxIsolatedIndex / outputRate, maxPeriodicJump,
                1000.0 * maxPeriodicIndex / outputRate, stableP999, periodicEdgeCount);
    REQUIRE(periodicEdgeCount > 0);
    REQUIRE(maxIsolatedJump <= maxPeriodicJump);
    REQUIRE(maxIsolatedJump <= 10.0f * stableP999);
    flashFolder.deleteRecursively();
}
