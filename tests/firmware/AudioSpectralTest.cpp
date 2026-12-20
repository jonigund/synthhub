#include "../../src/audio/AudioEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <juce_dsp/juce_dsp.h>
#include <vector>

TEST_CASE("Audio test tone spectrum and THD+N", "[audio-quality][spectrum]") {
    constexpr int fftOrder = 13;
    constexpr int fftSize = 1 << fftOrder;
    constexpr double rate = 440.0 * fftSize / 75.0;
    constexpr double frequency = 440.0;
    constexpr int fundamentalBin = 75;
    std::vector<float> left(fftSize), right(fftSize), spectrum(fftSize * 2, 0.0f);
    double phase = 0.0;
    cartucho::AudioEngine::renderTestTone(left.data(), right.data(), fftSize, rate, phase);

    juce::dsp::FFT fft(fftOrder);
    std::copy(left.begin(), left.end(), spectrum.begin());
    fft.performFrequencyOnlyForwardTransform(spectrum.data(), true);
    const auto fundamental = spectrum[fundamentalBin];
    double residualPower = 0.0;
    for (int bin = 1; bin < fftSize / 2; ++bin) {
        if (bin < fundamentalBin - 1 || bin > fundamentalBin + 1)
            residualPower +=
                static_cast<double>(spectrum[static_cast<size_t>(bin)]) * spectrum[static_cast<size_t>(bin)];
    }
    const double thdnDb =
        20.0 * std::log10(std::sqrt(residualPower) / std::max(1.0e-20, static_cast<double>(fundamental)));
    std::printf("AUDIO_SPECTRUM rate=%.0f frequency=%.5f fundamental=%.6f thdn_db=%.2f\n", rate, frequency,
                fundamental, thdnDb);
    REQUIRE(fundamental > 30.0f);
    REQUIRE(thdnDb < -90.0);
}
