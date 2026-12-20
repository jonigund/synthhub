#include "../../src/audio/AudioSafety.h"

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <limits>
#include <vector>

namespace {
std::vector<float> sine(float amplitude, double frequency, int samples, double rate = 48000.0) {
    std::vector<float> out(static_cast<size_t>(samples));
    for (int i = 0; i < samples; ++i)
        out[static_cast<size_t>(i)] =
            amplitude * static_cast<float>(std::sin(6.283185307179586 * frequency * i / rate));
    return out;
}
} // namespace

TEST_CASE("Saída mestre deixa áudio abaixo do teto intacto (só atrasado)", "[audio-quality][safety]") {
    cartucho::MasterOutput master;
    master.prepare(48000.0);
    auto left = sine(0.8f, 440.0, 4800); // −1,9 dBFS: abaixo do teto de −1 dBFS
    auto right = left;
    const auto original = left;
    float *channels[]{left.data(), right.data()};
    REQUIRE_FALSE(master.process(channels, 2, static_cast<int>(left.size())));
    const int delay = master.latencySamples();
    REQUIRE(delay > 0);
    REQUIRE(delay <= 48); // no máximo 1 ms a 48 kHz
    for (size_t i = static_cast<size_t>(delay); i < left.size(); ++i)
        REQUIRE(left[i] == Catch::Approx(original[i - static_cast<size_t>(delay)]).margin(1e-6));
}

TEST_CASE("Saída mestre contém picos sem remodelar a onda", "[audio-quality][safety]") {
    cartucho::MasterOutput master;
    master.prepare(48000.0);
    auto left = sine(2.0f, 220.0, 48000); // +6 dBFS
    auto right = left;
    const auto original = left;
    float *channels[]{left.data(), right.data()};
    master.process(channels, 2, static_cast<int>(left.size()));
    const float ceiling = std::pow(10.0f, cartucho::MasterOutput::kCeilingDb / 20.0f);
    for (float sample : left)
        REQUIRE(std::abs(sample) <= ceiling + 1e-6f);
    // Depois de assentar, a saída é a mesma senoide com ganho quase constante (limitador, não clipador):
    // a razão saída/entrada nos trechos fora dos cruzamentos por zero varia pouco.
    const int delay = master.latencySamples();
    float minRatio = 10.0f, maxRatio = 0.0f;
    for (size_t i = 24000; i < left.size(); ++i) {
        const float in = original[i - static_cast<size_t>(delay)];
        if (std::abs(in) < 0.5f)
            continue;
        const float ratio = left[i] / in;
        minRatio = std::min(minRatio, ratio);
        maxRatio = std::max(maxRatio, ratio);
    }
    REQUIRE(maxRatio - minRatio < 0.02f);
}

TEST_CASE("Saída mestre silencia o bloco inteiro com NaN ou infinito", "[audio-quality][safety]") {
    cartucho::MasterOutput master;
    master.prepare(48000.0);
    std::array<float, 4> left{0.2f, 0.3f, std::numeric_limits<float>::quiet_NaN(), 0.4f};
    std::array<float, 4> right{0.1f, std::numeric_limits<float>::infinity(), 0.2f, 0.3f};
    float *channels[]{left.data(), right.data()};
    REQUIRE(master.process(channels, 2, static_cast<int>(left.size())));
    for (float sample : left)
        REQUIRE(sample == 0.0f);
    for (float sample : right)
        REQUIRE(sample == 0.0f);
}

TEST_CASE("Saída mestre funciona em mono", "[audio-quality][safety]") {
    cartucho::MasterOutput master;
    master.prepare(48000.0);
    auto mono = sine(3.0f, 100.0, 9600);
    float *channels[]{mono.data()};
    master.process(channels, 1, static_cast<int>(mono.size()));
    const float ceiling = std::pow(10.0f, cartucho::MasterOutput::kCeilingDb / 20.0f);
    for (float sample : mono)
        REQUIRE(std::abs(sample) <= ceiling + 1e-6f);
}
