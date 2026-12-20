#include "firmware/FirmwareRegistry.h"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <string>
#include <vector>

namespace {
constexpr int kRate = 44100;
constexpr int kBlock = 128;
constexpr int kMusicalSeconds = 10;
constexpr int kFftSize = 32768;
constexpr double kPi = 3.14159265358979323846;
constexpr std::array<const char *, 13> kFirmwares{{"erik37", "fmini1", "fomni", "obervave", "s1vave", "skiff",
                                                   "smksynth", "snoop37", "x0x", "zen1", "jr106", "smktron",
                                                   "fmel1"}};

std::array<int, 4> chordAt(int second) {
    constexpr std::array<std::array<int, 4>, 5> chords{{
        {{48, 52, 55, 60}},
        {{53, 57, 60, 65}},
        {{55, 59, 62, 67}},
        {{57, 60, 64, 69}},
        {{48, 52, 55, 60}},
    }};
    return chords[static_cast<size_t>(std::min(second / 2, 4))];
}

struct Metrics {
    double thdnDb = -120.0;
    double tonalSnrDb = -120.0;
    double aliasDb = -120.0;
    double dc = 0.0;
    double peak = 0.0;
    double rms = 0.0;
};

Metrics analyze(const std::vector<float> &samples, int offset, int chordSecond) {
    Metrics m;
    std::vector<float> fftData(static_cast<size_t>(kFftSize * 2), 0.0f);
    double sum = 0.0, square = 0.0;
    for (int i = 0; i < kFftSize; ++i) {
        const double value = samples[static_cast<size_t>(offset + i)];
        const double window = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (kFftSize - 1));
        fftData[static_cast<size_t>(i)] = static_cast<float>(value * window);
        sum += value;
        square += value * value;
        m.peak = std::max(m.peak, std::abs(value));
    }
    m.dc = sum / kFftSize;
    m.rms = std::sqrt(square / kFftSize);
    juce::dsp::FFT fft(15);
    fft.performFrequencyOnlyForwardTransform(fftData.data(), true);

    const auto notes = chordAt(chordSecond);
    std::array<bool, kFftSize / 2> harmonicBins{};
    std::array<bool, kFftSize / 2> fundamentalBins{};
    for (const int note : notes) {
        const double fundamental = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        for (int harmonic = 1; harmonic <= 8; ++harmonic) {
            const double frequency = fundamental * harmonic;
            if (frequency >= kRate * 0.5)
                break;
            const int center = static_cast<int>(std::lround(frequency * kFftSize / kRate));
            for (int bin = std::max(1, center - 1); bin <= std::min(kFftSize / 2 - 1, center + 1); ++bin) {
                harmonicBins[static_cast<size_t>(bin)] = true;
                if (harmonic == 1)
                    fundamentalBins[static_cast<size_t>(bin)] = true;
            }
        }
    }
    double signalPower = 0.0, residualPower = 0.0, aliasPower = 0.0, totalPower = 0.0;
    for (int bin = 1; bin < kFftSize / 2; ++bin) {
        const double value = fftData[static_cast<size_t>(bin)];
        const double power = value * value;
        totalPower += power;
        if (fundamentalBins[static_cast<size_t>(bin)])
            signalPower += power;
        else if (!harmonicBins[static_cast<size_t>(bin)])
            residualPower += power;
        if (static_cast<double>(bin) * kRate / kFftSize >= 20000.0)
            aliasPower += power;
    }
    const auto db = [](double numerator, double denominator) {
        return 10.0 * std::log10(std::max(1.0e-30, numerator) / std::max(1.0e-30, denominator));
    };
    const double harmonicPower = std::max(0.0, totalPower - signalPower - residualPower);
    m.thdnDb = db(harmonicPower + residualPower, signalPower);
    m.tonalSnrDb = db(signalPower, residualPower);
    m.aliasDb = db(aliasPower, totalPower);
    return m;
}
} // namespace

TEST_CASE("Ten second chord sequence reports musical output quality metrics", "[audio-quality][musical]") {
    auto &registry = cartucho::FirmwareRegistry::instance();
    std::puts("AUDIO_MUSICAL firmware thdn_db tonal_snr_db energy_above_20khz_db dc peak_dbfs rms_dbfs");
    for (const char *id : kFirmwares) {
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
            std::array<float, kBlock> setupLeft{}, setupRight{};
            board.setKnob(6, 1.0f, true);
            module->processBlock(setupLeft.data(), setupRight.data(), kBlock);
            board.setKnob(6, 1.0f, true);
            module->processBlock(setupLeft.data(), setupRight.data(), kBlock);
            board.setButton(cartucho::ButtonId::Rec, true);
            module->processBlock(setupLeft.data(), setupRight.data(), kBlock);
        }
        std::vector<float> captured(static_cast<size_t>(kRate * kMusicalSeconds));
        std::array<float, kBlock> left{}, right{};
        uint64_t downKeys = 0;
        for (int offset = 0; offset < static_cast<int>(captured.size()); offset += kBlock) {
            const int second = offset / kRate;
            const auto chord = chordAt(second);
            uint64_t newDownKeys = 0;
            for (const int key : chord)
                newDownKeys |= uint64_t{1} << (key - 48);
            for (int key = 0; key < cartucho::VirtualBoard::kKeyCount; ++key) {
                const uint64_t mask = uint64_t{1} << key;
                if ((downKeys & mask) != (newDownKeys & mask))
                    board.setKey(key, (newDownKeys & mask) ? 0.72f : 0.0f);
            }
            downKeys = newDownKeys;
            module->processBlock(left.data(), right.data(), kBlock);
            std::copy_n(left.begin(), std::min(kBlock, static_cast<int>(captured.size()) - offset),
                        captured.begin() + offset);
        }
        const int analysisSecond = 1;
        const int analysisOffset = kRate * analysisSecond;
        const auto metrics = analyze(captured, analysisOffset, analysisSecond);
        const double peakDb = metrics.peak > 0.0 ? 20.0 * std::log10(metrics.peak) : -120.0;
        const double rmsDb = metrics.rms > 0.0 ? 20.0 * std::log10(metrics.rms) : -120.0;
        std::printf("AUDIO_MUSICAL %s %.3f %.3f %.3f %.9f %.3f %.3f\n", id, metrics.thdnDb,
                    metrics.tonalSnrDb, metrics.aliasDb, metrics.dc, peakDb, rmsDb);
        REQUIRE(metrics.rms > 0.0);
        REQUIRE(std::isfinite(metrics.thdnDb));
        REQUIRE(std::isfinite(metrics.tonalSnrDb));
        REQUIRE(std::isfinite(metrics.aliasDb));
        REQUIRE(std::isfinite(metrics.dc));
    }
}
