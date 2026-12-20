#include "firmware/FirmwareRegistry.h"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
constexpr double kRate = 44100.0;
constexpr int kMeasureSamples = 44100;
constexpr int kRenderBlock = 128;

double calibratedGain(const char *id) {
    if (std::strcmp(id, "atelier") == 0)
        return 1.0;
    if (std::strcmp(id, "erik37") == 0)
        return 2.188;
    if (std::strcmp(id, "fmini1") == 0)
        return 0.655;
    if (std::strcmp(id, "skiff") == 0)
        return 1.721;
    if (std::strcmp(id, "smksynth") == 0)
        return 1.620;
    if (std::strcmp(id, "snoop37") == 0)
        return 0.350;
    if (std::strcmp(id, "x0x") == 0)
        return 0.547;
    return 2.490;
}

struct Measurement {
    int firstAudible = -1;
    int onset = -1;
    double peak = 0.0;
    double rms = 0.0;
    double dc = 0.0;
    std::array<float, kMeasureSamples> samples{};
};

Measurement measure(cartucho::FirmwareModule &module, cartucho::VirtualBoard &board,
                    bool enterInstrumentMode) {
    Measurement result;
    std::array<float, kRenderBlock> left{}, right{};
    double square = 0.0;
    double sum = 0.0;
    int measured = 0;
    if (enterInstrumentMode) {
        std::array<float, 1470> warmLeft{}, warmRight{};
        board.setButton(cartucho::ButtonId::Home, true);
        for (int tick = 0; tick < 21; ++tick) {
            module.processBlock(warmLeft.data(), warmRight.data(), static_cast<int>(warmLeft.size()));
            module.tickUi();
        }
        board.setButton(cartucho::ButtonId::Home, false);
        module.processBlock(warmLeft.data(), warmRight.data(), static_cast<int>(warmLeft.size()));
        module.tickUi();
    }
    board.setKey(12, 0.85f);
    int uiClock = 0;
    for (int offset = 0; offset < kMeasureSamples;) {
        const int count = std::min<int>(left.size(), kMeasureSamples - offset);
        left.fill(0.0f);
        right.fill(0.0f);
        module.processBlock(left.data(), right.data(), count);
        uiClock += count * 30;
        if (uiClock >= static_cast<int>(kRate)) {
            uiClock -= static_cast<int>(kRate);
            module.tickUi();
        }
        for (int i = 0; i < count; ++i, ++offset) {
            const double sample = left[static_cast<size_t>(i)];
            result.samples[static_cast<size_t>(offset)] = static_cast<float>(sample);
            if (result.firstAudible < 0 && std::abs(sample) > 1.0e-5)
                result.firstAudible = offset;
            result.peak = std::max(result.peak, std::abs(sample));
            square += sample * sample;
            sum += sample;
            ++measured;
        }
    }
    result.rms = std::sqrt(square / std::max(1, measured));
    result.dc = sum / std::max(1, measured);
    const double onsetThreshold = std::max(1.0e-5, result.peak * 0.1);
    for (int i = 0; i < measured; ++i)
        if (std::abs(result.samples[static_cast<size_t>(i)]) >= onsetThreshold) {
            result.onset = i;
            break;
        }
    return result;
}
} // namespace

TEST_CASE("Audio baseline: nível, DC e latência de tecla por firmware", "[audio-quality][baseline]") {
    auto &registry = cartucho::FirmwareRegistry::instance();
    constexpr std::array<const char *, 8> ids{
        {"atelier", "erik37", "fmini1", "skiff", "smksynth", "snoop37", "x0x", "zen1"}};
    std::puts("AUDIO_BASELINE firmware first_sample first_onset ms peak_dbfs rms_dbfs dc");
    for (const char *id : ids) {
        DYNAMIC_SECTION(id) {
            auto module = registry.create(id);
            REQUIRE(module != nullptr);
            cartucho::VirtualBoard board;
            cartucho::FlashStore flash;
            module->init(board, flash);
            if (std::strcmp(id, "x0x") == 0) {
                std::array<float, kRenderBlock> setupLeft{}, setupRight{};
                for (int part = 0; part < 2; ++part) {
                    board.setKnob(6, 1.0f, true);
                    module->processBlock(setupLeft.data(), setupRight.data(), kRenderBlock);
                }
                board.setButton(cartucho::ButtonId::Rec, true);
                module->processBlock(setupLeft.data(), setupRight.data(), kRenderBlock);
            }
            const auto m = measure(*module, board, std::strcmp(id, "zen1") == 0);
            const double peakDb = m.peak > 0 ? 20.0 * std::log10(m.peak) : -120.0;
            const double rmsDb = m.rms > 0 ? 20.0 * std::log10(m.rms) : -120.0;
            const double gain = calibratedGain(id);
            const double normalizedRmsDb = m.rms > 0 ? 20.0 * std::log10(m.rms * gain) : -120.0;
            const double alpha = std::exp(-2.0 * 3.14159265358979323846 * 5.0 / kRate);
            double filteredPeak = 0.0, filteredSquare = 0.0, filteredSum = 0.0;
            double previousInput = 0.0, previousOutput = 0.0;
            for (float raw : m.samples) {
                const double input = raw * gain;
                const double output = alpha * (previousOutput + input - previousInput);
                previousInput = input;
                previousOutput = output;
                filteredPeak = std::max(filteredPeak, std::abs(output));
                filteredSquare += output * output;
                filteredSum += output;
            }
            const double afterPeakDb = filteredPeak > 0 ? 20.0 * std::log10(filteredPeak) : -120.0;
            const double afterRmsDb =
                filteredSquare > 0 ? 10.0 * std::log10(filteredSquare / kMeasureSamples) : -120.0;
            const double afterDc = filteredSum / kMeasureSamples;
            std::printf("AUDIO_BASELINE %s %d %d %.4f %.3f %.3f %.8f\n", id, m.firstAudible, m.onset,
                        m.onset * 1000.0 / kRate, peakDb, rmsDb, m.dc);
            std::printf("AUDIO_NORMALIZED %s gain=%.3f rms_dbfs=%.3f\n", id, gain, normalizedRmsDb);
            std::printf("AUDIO_AFTER %s peak_dbfs=%.3f rms_dbfs=%.3f dc=%.9f\n", id, afterPeakDb, afterRmsDb,
                        afterDc);
            REQUIRE(m.firstAudible >= 0);
            REQUIRE(m.firstAudible * 1000.0 / kRate <= 6.0);
            REQUIRE(std::isfinite(m.peak));
            REQUIRE(std::isfinite(m.rms));
            REQUIRE(std::isfinite(m.dc));
            REQUIRE(afterRmsDb >= -24.0);
            REQUIRE(afterRmsDb <= -22.0);
        }
    }
}
