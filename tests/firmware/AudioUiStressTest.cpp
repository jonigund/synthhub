#include "firmware/FirmwareRegistry.h"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

TEST_CASE("Firmware audio stays finite during 30 simulated seconds of UI ticks", "[audio-quality][stress]") {
    struct Instance {
        const char *id;
        std::unique_ptr<cartucho::FirmwareModule> module;
        cartucho::VirtualBoard board;
        cartucho::FlashStore flash;
    };
    std::vector<const char *> ids{"atelier", "erik37", "fmini1", "skiff",    "smksynth", "snoop37",
                                  "x0x",     "zen1",   "fomni",  "obervave", "s1vave",   "jr106"};
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
    ids.push_back("smktron");
    ids.push_back("fmel1");
#endif
    std::vector<std::unique_ptr<Instance>> instances;
    for (const char *id : ids) {
        auto instance = std::make_unique<Instance>();
        instance->id = id;
        instance->module = cartucho::FirmwareRegistry::instance().create(id);
        REQUIRE(instance->module != nullptr);
        instance->module->init(instance->board, instance->flash);
        if (std::strcmp(id, "x0x") == 0) {
            for (int part = 0; part < 2; ++part) {
                instance->board.setKnob(6, 1.0f, true);
                instance->module->tickUi();
            }
            instance->board.setButton(cartucho::ButtonId::Rec, true);
            instance->module->tickUi();
        }
        instance->board.setKey(12, 0.85f);
        instances.push_back(std::move(instance));
    }

    std::atomic<bool> running{true};
    std::atomic<int> uiTicks{0};
    std::thread ui([&] {
        uint32_t event = 0;
        while (running.load(std::memory_order_acquire)) {
            for (auto &instance : instances) {
                instance->board.setKey(static_cast<int>(event % cartucho::VirtualBoard::kKeyCount),
                                       (event & 1u) ? 0.0f : 0.7f);
                instance->board.setButton(cartucho::ButtonId::Play, (event & 2u) != 0u);
                instance->module->tickUi();
            }
            ++event;
            uiTicks.fetch_add(1, std::memory_order_relaxed);
            std::this_thread::yield();
        }
    });

    constexpr int rate = 44100;
    constexpr int blockSize = 128;
    std::array<float, blockSize> left{}, right{};
    uint64_t nonFinite = 0;
    uint64_t discontinuities = 0;
    std::vector<uint64_t> moduleDiscontinuities(instances.size());
    std::vector<float> previous(instances.size());
    std::vector<bool> havePrevious(instances.size(), false);
    for (int offset = 0; offset < rate * 30; offset += blockSize) {
        for (size_t i = 0; i < instances.size(); ++i) {
            left.fill(0.0f);
            right.fill(0.0f);
            instances[i]->module->processBlock(left.data(), right.data(), blockSize);
            for (int frame = 0; frame < blockSize; ++frame) {
                const float sample = left[static_cast<size_t>(frame)];
                nonFinite += !std::isfinite(sample);
                if (havePrevious[i] && std::abs(sample - previous[i]) > 2.0f) {
                    ++discontinuities;
                    ++moduleDiscontinuities[i];
                }
                previous[i] = sample;
                havePrevious[i] = true;
            }
        }
        if ((offset & 8191) == 0)
            std::this_thread::yield();
    }
    running.store(false, std::memory_order_release);
    ui.join();

    std::printf("AUDIO_STRESS ticks=%d nonfinite=%llu jumps_gt_2fs=%llu\n", uiTicks.load(),
                static_cast<unsigned long long>(nonFinite), static_cast<unsigned long long>(discontinuities));
    for (size_t i = 0; i < instances.size(); ++i)
        std::printf("AUDIO_STRESS %s jumps_gt_2fs=%llu\n", instances[i]->id,
                    static_cast<unsigned long long>(moduleDiscontinuities[i]));
    INFO("UI ticks=" << uiTicks.load() << " non-finite=" << nonFinite
                     << " discontinuities over 2 FS=" << discontinuities);
    for (size_t i = 0; i < instances.size(); ++i)
        INFO("firmware=" << instances[i]->id << " discontinuities=" << moduleDiscontinuities[i]);
    REQUIRE(uiTicks.load() > 0);
    REQUIRE(nonFinite == 0);
    REQUIRE(discontinuities == 0);
}
