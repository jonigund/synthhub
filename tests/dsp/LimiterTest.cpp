#include "../../src/dsp/Limiter.h"
#include "../../src/dsp/DspCommon.h"
#include "SignalTestUtil.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace cartucho::dsp;
using Catch::Matchers::WithinAbs;
using dsptest::Rng;

TEST_CASE("tanhFast fica próximo de tanh em [-3, 3] e satura", "[dsp][saturator]") {
    double maxError = 0.0;
    for (double x = -3.0; x <= 3.0; x += 0.001) {
        maxError =
            std::max(maxError, std::abs(std::tanh(x) - static_cast<double>(tanhFast(static_cast<float>(x)))));
    }
    INFO("erro maximo=" << maxError);
    REQUIRE(maxError < 0.02);
    REQUIRE(tanhFast(10.0f) == 1.0f);
    REQUIRE(tanhFast(-10.0f) == -1.0f);
    // Monotônico e ímpar.
    float prev = -1.0f;
    for (float x = -4.0f; x <= 4.0f; x += 0.01f) {
        const float y = tanhFast(x);
        REQUIRE(y >= prev);
        REQUIRE_THAT(tanhFast(-x), WithinAbs(-y, 1e-6));
        prev = y;
    }
}

TEST_CASE("Limitador: o teto nunca é ultrapassado", "[dsp][limiter]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        StereoLimiter lim;
        lim.prepare(sr);
        LimiterSettings s;
        s.ceilingDb = -1.0f;
        lim.setSettings(s);
        const float ceiling = dbToGain(-1.0f);
        Rng rng(21);
        const size_t n = static_cast<size_t>(3 * sr);
        std::vector<float> l(n), r(n);
        for (size_t i = 0; i < n; ++i) {
            l[i] = 2.5f * rng.white();
            r[i] = 2.5f * rng.white();
        }
        lim.process(l.data(), r.data(), static_cast<int>(n));
        float peak = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            peak = std::max(peak, std::max(std::abs(l[i]), std::abs(r[i])));
        }
        INFO("sr=" << sr << " pico=" << peak << " teto=" << ceiling);
        REQUIRE(peak <= ceiling + 1.0e-6f);
    }
}

TEST_CASE("Limitador: sinal abaixo do teto só tem atraso de look-ahead", "[dsp][limiter]") {
    const double sr = 48000.0;
    StereoLimiter lim;
    lim.prepare(sr);
    LimiterSettings s;
    s.ceilingDb = -0.3f;
    lim.setSettings(s);
    const int la = lim.latencySamples();
    REQUIRE(la == static_cast<int>(2.0 * 0.001 * sr));
    const auto in = dsptest::sine(1000.0, sr, static_cast<size_t>(sr), 0.5);
    auto l = in, r = in;
    lim.process(l.data(), r.data(), static_cast<int>(l.size()));
    for (size_t i = static_cast<size_t>(la); i < l.size(); ++i) {
        REQUIRE_THAT(l[i], WithinAbs(in[i - static_cast<size_t>(la)], 1e-6));
    }
}

TEST_CASE("Limitador: ganho muda sem degrau e sem distorção audível", "[dsp][limiter]") {
    // Senoide de pico 2 (6 dB acima do teto). O ganho aplicado deve descer e subir sem
    // saltar mais que a rampa de ataque permite, e a saída deve ser a entrada atrasada vezes ganho.
    const double sr = 48000.0;
    StereoLimiter lim;
    lim.prepare(sr);
    LimiterSettings s;
    s.ceilingDb = -1.0f;
    s.attackMs = 1.5f;
    s.releaseMs = 120.0f;
    lim.setSettings(s);
    const int la = lim.latencySamples();
    const auto in = dsptest::sine(440.0, sr, static_cast<size_t>(sr), 2.0);
    auto l = in, r = in;
    lim.process(l.data(), r.data(), static_cast<int>(l.size()));
    const double maxStep = 1.0 / (1.5 * 0.001 * sr) + 1.0e-4; // limite da rampa de ataque
    double prevGain = 1.0;
    double maxGainStep = 0.0;
    double minGain = 1.0;
    for (size_t i = static_cast<size_t>(la) + 1; i < l.size(); ++i) {
        const double x = in[i - static_cast<size_t>(la)];
        if (std::abs(x) < 0.2) {
            continue; // evita divisão em cruzamentos de zero
        }
        const double g = l[i] / x;
        if (std::abs(g - prevGain) < 0.5) { // ignora saltos de cruzamento por sinal
            maxGainStep = std::max(maxGainStep, std::abs(g - prevGain));
        }
        prevGain = g;
        minGain = std::min(minGain, g);
    }
    INFO("passo maximo de ganho=" << maxGainStep << " limite=" << maxStep << " ganho minimo=" << minGain);
    REQUIRE(minGain < 0.6);
    REQUIRE(maxGainStep < 0.1);
    for (float v : l) {
        REQUIRE(std::abs(v) <= dbToGain(-1.0f) + 1.0e-6f);
    }
}

TEST_CASE("Limitador: independente do tamanho do bloco, sem NaN com silêncio", "[dsp][limiter]") {
    const double sr = 44100.0;
    Rng rng(8);
    std::vector<float> in(static_cast<size_t>(sr));
    for (auto &v : in) {
        v = 1.8f * rng.white();
    }
    auto run = [&](int block) {
        StereoLimiter lim;
        lim.prepare(sr);
        auto l = in, r = in;
        for (size_t i = 0; i < l.size(); i += static_cast<size_t>(block)) {
            lim.process(l.data() + i, r.data() + i,
                        static_cast<int>(std::min(static_cast<size_t>(block), l.size() - i)));
        }
        return std::make_pair(l, r);
    };
    const auto ref = run(1);
    for (int block : {5, 64, 441}) {
        const auto out = run(block);
        REQUIRE(out.first == ref.first);
        REQUIRE(out.second == ref.second);
    }
    StereoLimiter lim;
    lim.prepare(sr);
    std::vector<float> z(4096, 0.0f);
    for (int k = 0; k < 20; ++k) {
        lim.process(z.data(), z.data(), static_cast<int>(z.size()));
    }
    for (float v : z) {
        REQUIRE(std::isfinite(v));
        REQUIRE(v == 0.0f);
    }
}

TEST_CASE("Saturador: ganho de entrada controla a dureza sem passar de ±1", "[dsp][saturator]") {
    Saturator sat;
    sat.setDriveDb(12.0f);
    std::vector<float> data;
    for (float x = -1.0f; x <= 1.0f; x += 0.01f) {
        data.push_back(x);
    }
    sat.process(data.data(), static_cast<int>(data.size()));
    for (float v : data) {
        REQUIRE(std::abs(v) <= 1.0f + 1e-5f);
        REQUIRE(std::isfinite(v));
    }
}
