#include "../../src/audio/Resampler.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

namespace {
std::atomic<bool> countAllocations{false};
std::atomic<int> audioAllocations{0};
} // namespace

void *operator new(std::size_t size) {
    if (countAllocations.load(std::memory_order_relaxed))
        audioAllocations.fetch_add(1, std::memory_order_relaxed);
    if (void *memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc();
}

void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

TEST_CASE("Resampler converte 44,1 kHz para 48 kHz continuamente", "[F2.5]") {
    cartucho::Resampler resampler(44100.0, 48000.0);
    std::array<float, 44100> inputLeft{}, inputRight{};
    for (size_t i = 0; i < inputLeft.size(); ++i) {
        const float value = std::sin(2.0 * 3.14159265358979323846 * 1000.0 * i / 44100.0);
        inputLeft[i] = value;
        inputRight[i] = value;
    }
    std::array<float, 48000> outputLeft{}, outputRight{};
    int outputFrames = 0;
    bool accepted = true;
    audioAllocations.store(0, std::memory_order_relaxed);
    countAllocations.store(true, std::memory_order_relaxed);
    for (size_t offset = 0; offset < inputLeft.size(); offset += 118) {
        const int count = static_cast<int>(std::min<size_t>(118, inputLeft.size() - offset));
        accepted = accepted && resampler.push(inputLeft.data() + offset, inputRight.data() + offset, count);
        outputFrames += resampler.pull(outputLeft.data() + outputFrames, outputRight.data() + outputFrames,
                                       static_cast<int>(outputLeft.size()) - outputFrames);
    }
    countAllocations.store(false, std::memory_order_relaxed);
    REQUIRE(accepted);
    REQUIRE(audioAllocations.load(std::memory_order_relaxed) == 0);
    REQUIRE(outputFrames > 47800);
    int positiveCrossings = 0;
    float maxStep = 0.0f;
    constexpr int filterTransient = 2 * 128;
    for (int i = filterTransient; i < outputFrames; ++i) {
        REQUIRE(std::isfinite(outputLeft[static_cast<size_t>(i)]));
        if (i > 0) {
            positiveCrossings +=
                outputLeft[static_cast<size_t>(i - 1)] <= 0.0f && outputLeft[static_cast<size_t>(i)] > 0.0f;
            maxStep = std::max(maxStep, std::abs(outputLeft[static_cast<size_t>(i)] -
                                                 outputLeft[static_cast<size_t>(i - 1)]));
        }
    }
    const double measuredHz = positiveCrossings * 48000.0 / (outputFrames - filterTransient);
    REQUIRE(std::abs(measuredHz - 1000.0) / 1000.0 < 0.01);
    REQUIRE(maxStep < 0.2f);
}

namespace {
double toneAmplitude(const std::vector<float> &samples, int begin, int end, double rate, double hz) {
    double inPhase = 0.0, quadrature = 0.0;
    for (int i = begin; i < end; ++i) {
        const double angle = 2.0 * 3.14159265358979323846 * hz * i / rate;
        inPhase += samples[static_cast<size_t>(i)] * std::cos(angle);
        quadrature += samples[static_cast<size_t>(i)] * std::sin(angle);
    }
    return 2.0 * std::hypot(inPhase, quadrature) / (end - begin);
}

std::vector<float> convertTone(double inputRate, double outputRate, double frequency) {
    constexpr int inputFrames = 12000;
    std::vector<float> input(inputFrames), output(14000), right(output.size());
    for (int i = 0; i < inputFrames; ++i)
        input[static_cast<size_t>(i)] =
            static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * frequency * i / inputRate));
    cartucho::Resampler resampler(inputRate, outputRate);
    int produced = 0;
    for (int offset = 0; offset < inputFrames; offset += 128) {
        const int count = std::min(128, inputFrames - offset);
        REQUIRE(resampler.push(input.data() + offset, input.data() + offset, count));
        produced += resampler.pull(output.data() + produced, right.data() + produced,
                                   static_cast<int>(output.size()) - produced);
    }
    output.resize(static_cast<size_t>(produced));
    return output;
}
} // namespace

TEST_CASE("Resampler preserva exatamente a taxa igual e mantém 20 kHz plano", "[audio-quality][resampler]") {
    cartucho::Resampler identity(44100.0, 44100.0);
    const std::array<float, 8> input{{0.0f, -0.1f, 0.2f, 0.3f, -0.4f, 0.5f, 0.0f, 0.8f}};
    std::array<float, 8> left{}, right{};
    REQUIRE(identity.push(input.data(), input.data(), static_cast<int>(input.size())));
    REQUIRE(identity.pull(left.data(), right.data(), static_cast<int>(left.size())) == 8);
    REQUIRE(left == input);
    REQUIRE(right == input);

    const auto passband = convertTone(44100.0, 48000.0, 20000.0);
    REQUIRE(passband.size() > 10000);
    const double amplitude = toneAmplitude(passband, 4096, 9000, 48000.0, 20000.0);
    INFO("20 kHz amplitude=" << amplitude);
    REQUIRE(std::abs(20.0 * std::log10(amplitude)) < 0.05);
}

TEST_CASE("Resampler suprime alias de ultrassom ao reduzir a taxa", "[audio-quality][resampler]") {
    const auto converted = convertTone(48000.0, 44100.0, 23500.0);
    REQUIRE(converted.size() > 9000);
    const double alias = toneAmplitude(converted, 4096, 8500, 44100.0, 20600.0);
    std::printf("RESAMPLER_ALIAS 23.5 kHz -> 20.6 kHz %.9g dBFS\n", 20.0 * std::log10(alias));
    INFO("alias 20.6 kHz amplitude=" << alias);
    REQUIRE(alias < 3.1623e-5); // −90 dBFS amplitude
}

TEST_CASE("Resampler mantém resposta plana na varredura audível", "[audio-quality][resampler]") {
    constexpr std::array<double, 6> frequencies{{20.0, 100.0, 1000.0, 10000.0, 19000.0, 20000.0}};
    for (const double frequency : frequencies) {
        const auto converted = convertTone(44100.0, 48000.0, frequency);
        const double amplitude = toneAmplitude(converted, 2400, 12000, 48000.0, frequency);
        const double errorDb = 20.0 * std::log10(amplitude);
        std::printf("RESAMPLER_SWEEP %.0f Hz %.5f dB\n", frequency, errorDb);
        INFO("frequency=" << frequency << " Hz, response=" << errorDb << " dB");
        REQUIRE(std::abs(errorDb) < 0.05);
    }
}
