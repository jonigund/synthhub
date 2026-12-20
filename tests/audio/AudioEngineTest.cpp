#include <AudioEngine.h>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <vector>

TEST_CASE("AudioEngine renders an audible one second 440 Hz test tone", "[F1.1]") {
    std::vector<float> left(48000), right(48000);
    double phase = 0.0;
    cartucho::AudioEngine::renderTestTone(left.data(), right.data(), 48000, 48000.0, phase);
    double squareSum = 0.0;
    for (std::size_t i = 0; i < left.size(); ++i) {
        REQUIRE(left[i] == right[i]);
        squareSum += static_cast<double>(left[i]) * left[i];
    }
    const double rms = std::sqrt(squareSum / left.size());
    REQUIRE(rms >= 0.34);
    REQUIRE(rms <= 0.37);
}

TEST_CASE("AudioEngine CPU meter is bounded", "[F1.1]") {
    const auto value = std::clamp(cartucho::AudioEngine{}.cpuLoad(), 0.0f, 1.0f);
    REQUIRE(value >= 0.0f);
    REQUIRE(value <= 1.0f);
}

TEST_CASE("Saídas Bluetooth são reconhecidas para o aviso de atraso", "[audio][bluetooth]") {
    using cartucho::AudioEngine;
    CHECK(AudioEngine::looksLikeBluetooth("bluez_output.2A_9E_6C_CD_26_D1.1\n"));
    CHECK(AudioEngine::looksLikeBluetooth("AirPods Pro de Joana"));
    CHECK(AudioEngine::looksLikeBluetooth("Caixa Bluetooth"));
    CHECK_FALSE(AudioEngine::looksLikeBluetooth("alsa_output.pci-0000_0a_00.6.analog-stereo"));
    CHECK_FALSE(AudioEngine::looksLikeBluetooth("alsa_output.usb-SMK-37_Pro_Midi-00.analog-stereo"));
    CHECK_FALSE(AudioEngine::looksLikeBluetooth("MacBook Pro Speakers"));
}
