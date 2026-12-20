#include "firmware/FirmwareRegistry.h"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <time.h>
#include <vector>

namespace {
double callbackCpuSeconds() {
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec value{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &value) == 0)
        return static_cast<double>(value.tv_sec) + static_cast<double>(value.tv_nsec) * 1.0e-9;
#endif
    return static_cast<double>(std::clock()) / CLOCKS_PER_SEC;
}
} // namespace

TEST_CASE("Firmware callback budget at 64 and 128 frames for ten simulated minutes",
          "[audio-quality][deadline]") {
    constexpr int rate = 44100;
    constexpr int simulatedSeconds = 600;
    constexpr std::array<const char *, 14> ids{{"atelier", "erik37", "fmini1", "fomni", "jr106", "obervave",
                                                "s1vave", "skiff", "smksynth", "snoop37", "x0x", "zen1",
                                                "smktron", "fmel1"}};
    auto &registry = cartucho::FirmwareRegistry::instance();
    std::puts("AUDIO_DEADLINE firmware frames callbacks cpu_avg_pct cpu_p999_pct cpu_max_pct max_callback "
              "callbacks_over_70pct");
    uint64_t totalOverBudget = 0;

    for (const int frames : {64, 128}) {
        for (const char *id : ids) {
            auto module = registry.create(id);
            if (module == nullptr) {
                if (std::string(id) == "smktron" || std::string(id) == "fmel1")
                    continue;
                FAIL("firmware not registered: " << id);
            }
            cartucho::VirtualBoard board;
            cartucho::FlashStore flash;
            module->init(board, flash);
            if (std::string(id) == "x0x") {
                std::array<float, 128> setupLeft{}, setupRight{};
                board.setKnob(6, 1.0f, true);
                module->processBlock(setupLeft.data(), setupRight.data(), 128);
                board.setKnob(6, 1.0f, true);
                module->processBlock(setupLeft.data(), setupRight.data(), 128);
                board.setButton(cartucho::ButtonId::Rec, true);
                module->processBlock(setupLeft.data(), setupRight.data(), 128);
            }
            board.setKey(12, 0.85f);
            std::vector<float> left(static_cast<size_t>(frames)), right(static_cast<size_t>(frames));
            constexpr int warmupSeconds = 5;
            for (int warmedFrames = 0; warmedFrames < rate * warmupSeconds;) {
                const int count = std::min(frames, rate * warmupSeconds - warmedFrames);
                module->processBlock(left.data(), right.data(), count);
                warmedFrames += count;
            }
            const int totalFrames = rate * simulatedSeconds;
            const int callbacks = (totalFrames + frames - 1) / frames;
            double cpuTotal = 0.0;
            double cpuMaximum = 0.0;
            int maximumCallback = -1;
            uint64_t overBudget = 0;
            int processedFrames = 0;
            std::vector<double> callbackRatios;
            callbackRatios.reserve(static_cast<size_t>(callbacks));
            for (int callback = 0; callback < callbacks; ++callback) {
                const int callbackFrames = std::min(frames, totalFrames - processedFrames);
                const double before = callbackCpuSeconds();
                module->processBlock(left.data(), right.data(), callbackFrames);
                const double ratio = (callbackCpuSeconds() - before) * rate / callbackFrames;
                callbackRatios.push_back(ratio);
                cpuTotal += ratio;
                if (ratio > cpuMaximum) {
                    cpuMaximum = ratio;
                    maximumCallback = callback;
                }
                overBudget += ratio >= 0.70;
                processedFrames += callbackFrames;
            }
            std::sort(callbackRatios.begin(), callbackRatios.end());
            const size_t p999Index =
                std::min(callbackRatios.size() - 1u,
                         static_cast<size_t>(std::ceil(callbackRatios.size() * 0.999)) - 1u);
            const double p999Percent = 100.0 * callbackRatios[p999Index];
            const double averagePercent = 100.0 * cpuTotal / callbacks;
            const double maximumPercent = 100.0 * cpuMaximum;
            totalOverBudget += overBudget;
            std::printf("AUDIO_DEADLINE %s %d %d %.4f %.4f %.4f %d %llu\n", id, frames, callbacks,
                        averagePercent, p999Percent, maximumPercent, maximumCallback,
                        static_cast<unsigned long long>(overBudget));
        }
    }
    REQUIRE(totalOverBudget == 0);
}
