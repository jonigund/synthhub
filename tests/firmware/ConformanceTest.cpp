#include "firmware/FirmwareRegistry.h"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>

namespace {
constexpr int kBlock = 256;
void render(cartucho::FirmwareModule &module, float *left, float *right, int count) {
    int uiClock = 0;
    for (int offset = 0; offset < count;) {
        const int frames = std::min(kBlock, count - offset);
        module.processBlock(left + offset, right + offset, frames);
        offset += frames;
        uiClock += frames * 30;
        if (uiClock >= 44100) {
            uiClock -= 44100;
            module.tickUi();
        }
    }
}
double rms(const float *samples, int count) {
    double sum = 0.0;
    for (int i = 0; i < count; ++i) {
        REQUIRE(std::isfinite(samples[i]));
        REQUIRE(samples[i] >= -1.5f);
        REQUIRE(samples[i] <= 1.5f);
        sum += static_cast<double>(samples[i]) * samples[i];
    }
    return std::sqrt(sum / count);
}
} // namespace

TEST_CASE("Registered firmware conforms to the SMK-37 host contract", "[conformance]") {
    const auto ids = cartucho::FirmwareRegistry::instance().ids();
    REQUIRE_FALSE(ids.isEmpty());
    for (const auto &id : ids) {
        DYNAMIC_SECTION("firmware " << id.toStdString()) {
            auto module = cartucho::FirmwareRegistry::instance().create(id);
            REQUIRE(module != nullptr);
            cartucho::VirtualBoard board;
            cartucho::FlashStore flash;
            module->init(board, flash);
            // The optional SF2 player has no display and remains silent unless a
            // user has installed and selected a SoundFont preset.
            if (id == "sf2player")
                continue;
            module->tickUi();
            REQUIRE(board.display().writes > 0);
            const auto initialDisplay = board.display().pixels;

            if (id == "zen1") {
                std::array<float, 1470> warmLeft{}, warmRight{};
                board.setButton(cartucho::ButtonId::Home, true);
                for (int tick = 0; tick < 21; ++tick) {
                    module->processBlock(warmLeft.data(), warmRight.data(),
                                         static_cast<int>(warmLeft.size()));
                    module->tickUi();
                }
                board.setButton(cartucho::ButtonId::Home, false);
                module->processBlock(warmLeft.data(), warmRight.data(), static_cast<int>(warmLeft.size()));
                module->tickUi();
            }

            constexpr int samples = 44100;
            std::array<float, samples> left{}, right{};
            if (id == "x0x") {
                // X0X keys play the selected 303 only while REC is active.
                std::array<float, 128> setupLeft{}, setupRight{};
                for (int part = 0; part < 2; ++part) {
                    board.setKnob(6, 1.0f, true);
                    module->processBlock(setupLeft.data(), setupRight.data(),
                                         static_cast<int>(setupLeft.size()));
                }
                board.setButton(cartucho::ButtonId::Rec, true);
                module->processBlock(setupLeft.data(), setupRight.data(), static_cast<int>(setupLeft.size()));
            }
            board.setKey(12, 0.85f);
            render(*module, left.data(), right.data(), samples);
            const double initialRms = rms(left.data(), samples);
            REQUIRE(initialRms > 0.01);
            bool knobChangedSoundOrScreen = board.display().pixels != initialDisplay;
            for (int knob = 0; knob < cartucho::VirtualBoard::kKnobCount; ++knob) {
                // Exercise each control; K5 is the master level in the common board contract.
                board.setKnob(knob, knob == 4 ? 0.0f : 1.0f, knob != 4);
                module->tickUi();
                left.fill(0.0f);
                right.fill(0.0f);
                render(*module, left.data(), right.data(), samples);
                const double changedRms = rms(left.data(), samples);
                if (std::abs(changedRms - initialRms) > std::max(0.001, initialRms * 0.02) ||
                    board.display().pixels != initialDisplay)
                    knobChangedSoundOrScreen = true;
            }
            REQUIRE(knobChangedSoundOrScreen);
            board.setKnob(4, 1.0f, false);
            board.setKey(12, 0.0f);
            if (id == "x0x") {
                board.setButton(cartucho::ButtonId::Rec, false);
                module->tickUi();
            }

            // Fixed-seed xorshift drives a minute of varied controls without host randomness.
            uint32_t state = 0x37c0ffee;
            for (int second = 0; second < 60; ++second) {
                left.fill(0.0f);
                right.fill(0.0f);
                for (int event = 0; event < 16; ++event) {
                    state ^= state << 13;
                    state ^= state >> 17;
                    state ^= state << 5;
                    const int key = static_cast<int>(state % cartucho::VirtualBoard::kKeyCount);
                    board.setKey(key, (state & 0x10000u) ? 0.7f : 0.0f);
                    board.setKnob(static_cast<int>((state >> 8) % cartucho::VirtualBoard::kKnobCount),
                                  static_cast<float>((state >> 16) & 0xffffu) / 65535.0f, false);
                    board.setFader(static_cast<int>((state >> 4) % cartucho::VirtualBoard::kFaderCount),
                                   static_cast<float>((state >> 24) & 0xffu) / 255.0f);
                    board.setPad(static_cast<int>((state >> 12) % cartucho::VirtualBoard::kPadCount),
                                 (state & 0x20000u) ? 0.6f : 0.0f);
                    board.setWheel(cartucho::Wheel::Pitch,
                                   static_cast<float>(state & 0xffffu) / 32767.5f - 1.0f);
                }
                render(*module, left.data(), right.data(), samples);
                (void)rms(left.data(), samples);
                module->tickUi();
            }
        }
    }
}
