#include "../../src/dsp/Chorus.h"
#include "SignalTestUtil.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace cartucho::dsp;
using Catch::Matchers::WithinAbs;
using dsptest::Rng;

namespace {

double correlation(const std::vector<float> &a, const std::vector<float> &b) {
    double sxy = 0, sxx = 0, syy = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        sxy += static_cast<double>(a[i]) * b[i];
        sxx += static_cast<double>(a[i]) * a[i];
        syy += static_cast<double>(b[i]) * b[i];
    }
    return sxy / std::sqrt(sxx * syy);
}

double rms(const std::vector<float> &x, size_t from = 0) {
    double acc = 0;
    for (size_t i = from; i < x.size(); ++i) {
        acc += static_cast<double>(x[i]) * x[i];
    }
    return std::sqrt(acc / static_cast<double>(x.size() - from));
}

} // namespace

TEST_CASE("Interpolação Hermite do atraso fracionário é precisa", "[dsp][chorus][interp]") {
    const double sr = 48000.0;
    const double freq = 1000.0;
    DelayLine line;
    line.prepare(512);
    const float fracDelay = 10.37f;
    double maxError = 0.0;
    const size_t n = 4000;
    for (size_t i = 0; i < n; ++i) {
        const double x = std::sin(2.0 * dsptest::kPi * freq * static_cast<double>(i) / sr);
        line.push(static_cast<float>(x));
        if (i > 100) {
            // Após push(x_i) o índice de escrita é i+1: readHermite(d) lê o instante i+1-d.
            const double t = static_cast<double>(i + 1) - static_cast<double>(fracDelay);
            const double expected = std::sin(2.0 * dsptest::kPi * freq * t / sr);
            maxError =
                std::max(maxError, std::abs(expected - static_cast<double>(line.readHermite(fracDelay))));
        }
    }
    INFO("erro maximo=" << maxError << " (" << 20.0 * std::log10(maxError) << " dB)");
    REQUIRE(maxError < 1.0e-3); // melhor que -60 dB a 1 kHz em 48 kHz
}

TEST_CASE("Flanger com atraso fixo cria o pente exato", "[dsp][chorus]") {
    const double sr = 48000.0;
    ModulationSettings s;
    s.mode = ModulationMode::Flanger;
    s.rateHz = 0.1f;
    s.depth = 0.0f;
    s.baseDelayMs = 1.0f; // 48 amostras
    s.feedback = 0.0f;
    s.mix = 0.5f;
    StereoModulator m;
    m.prepare(sr);
    m.setSettings(s);
    const size_t n = static_cast<size_t>(sr);
    // Pula o primeiro segundo para os suavizadores convergirem.
    const size_t warm = static_cast<size_t>(sr);
    const auto notch = dsptest::sine(500.0, sr, n + warm);
    const auto pass = dsptest::sine(1000.0, sr, n + warm);
    auto l1 = notch, r1 = notch;
    m.process(l1.data(), r1.data(), static_cast<int>(l1.size()));
    StereoModulator m2;
    m2.prepare(sr);
    m2.setSettings(s);
    auto l2 = pass, r2 = pass;
    m2.process(l2.data(), r2.data(), static_cast<int>(l2.size()));
    const std::vector<float> tailNotch(l1.begin() + static_cast<long>(warm), l1.end());
    const std::vector<float> tailPass(l2.begin() + static_cast<long>(warm), l2.end());
    INFO("rms 500 Hz=" << rms(tailNotch) << " rms 1 kHz=" << rms(tailPass));
    REQUIRE(rms(tailNotch) < 1.0e-3); // 0,5·x + 0,5·x(t-1 ms) = 0 em 500 Hz
    REQUIRE(rms(tailPass) > 0.6);     // 1 kHz passa: soma em fase
}

TEST_CASE("Chorus limita o número de vozes entre 3 e 6", "[dsp][chorus]") {
    StereoModulator m;
    m.prepare(48000.0);
    ModulationSettings s;
    s.mode = ModulationMode::Chorus;
    s.voices = 10;
    m.setSettings(s);
    REQUIRE(m.activeVoices() == 6);
    s.voices = 1;
    m.setSettings(s);
    REQUIRE(m.activeVoices() == 3);
    s.voices = 5;
    m.setSettings(s);
    REQUIRE(m.activeVoices() == 5);
}

TEST_CASE("Chorus estéreo decorrelaciona canais a partir de entrada mono", "[dsp][chorus]") {
    const double sr = 48000.0;
    StereoModulator m;
    m.prepare(sr);
    ModulationSettings s;
    s.mode = ModulationMode::Chorus;
    s.voices = 4;
    s.mix = 1.0f;
    s.rateHz = 0.8f;
    s.depth = 0.7f;
    m.setSettings(s);
    Rng rng(11);
    std::vector<float> l(static_cast<size_t>(2 * sr)), r(l.size());
    for (size_t i = 0; i < l.size(); ++i) {
        l[i] = r[i] = 0.3f * rng.white();
    }
    m.process(l.data(), r.data(), static_cast<int>(l.size()));
    const size_t from = static_cast<size_t>(0.5 * sr);
    const std::vector<float> a(l.begin() + static_cast<long>(from), l.end());
    const std::vector<float> b(r.begin() + static_cast<long>(from), r.end());
    const double corr = correlation(a, b);
    INFO("corr=" << corr);
    REQUIRE(corr < 0.9);
    REQUIRE(corr > -0.5);
}

TEST_CASE("Modulador: resultado independe do tamanho do bloco", "[dsp][chorus]") {
    const double sr = 44100.0;
    for (const auto mode : {ModulationMode::Chorus, ModulationMode::Flanger, ModulationMode::Ensemble}) {
        ModulationSettings s;
        s.mode = mode;
        s.feedback = 0.6f;
        s.mix = 0.6f;
        Rng rng(3);
        std::vector<float> in(static_cast<size_t>(sr / 2));
        for (auto &v : in) {
            v = 0.4f * rng.white();
        }
        auto runWithBlock = [&](int block) {
            StereoModulator m;
            m.prepare(sr);
            m.setSettings(s);
            auto l = in, r = in;
            for (size_t i = 0; i < l.size(); i += static_cast<size_t>(block)) {
                const int count = static_cast<int>(std::min(static_cast<size_t>(block), l.size() - i));
                m.process(l.data() + i, r.data() + i, count);
            }
            return std::make_pair(l, r);
        };
        const auto ref = runWithBlock(1);
        for (int block : {13, 128, 512}) {
            const auto out = runWithBlock(block);
            REQUIRE(out.first == ref.first);
            REQUIRE(out.second == ref.second);
        }
    }
}

TEST_CASE("Flanger com realimentação alta permanece estável", "[dsp][chorus][stability]") {
    const double sr = 48000.0;
    StereoModulator m;
    m.prepare(sr);
    ModulationSettings s;
    s.mode = ModulationMode::Flanger;
    s.feedback = 0.9f;
    s.depth = 1.0f;
    s.rateHz = 5.0f;
    s.baseDelayMs = 0.4f;
    s.mix = 0.5f;
    m.setSettings(s);
    Rng rng(4);
    std::vector<float> l(512), r(512);
    float peak = 0.0f;
    for (int blk = 0; blk < static_cast<int>(10 * sr / 512); ++blk) {
        for (size_t i = 0; i < l.size(); ++i) {
            l[i] = 0.2f * rng.white();
            r[i] = 0.2f * rng.white();
        }
        m.process(l.data(), r.data(), static_cast<int>(l.size()));
        for (size_t i = 0; i < l.size(); ++i) {
            REQUIRE(std::isfinite(l[i]));
            REQUIRE(std::isfinite(r[i]));
            peak = std::max(peak, std::max(std::abs(l[i]), std::abs(r[i])));
        }
    }
    INFO("pico=" << peak);
    REQUIRE(peak < 20.0f);
    // Silêncio prolongado: a realimentação deve esvaziar sem denormais.
    bool sawSubnormal = false;
    for (int blk = 0; blk < 300; ++blk) {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        m.process(l.data(), r.data(), static_cast<int>(l.size()));
        for (size_t i = 0; i < l.size(); ++i) {
            sawSubnormal = sawSubnormal || std::fpclassify(l[i]) == FP_SUBNORMAL ||
                           std::fpclassify(r[i]) == FP_SUBNORMAL;
        }
    }
    REQUIRE_FALSE(sawSubnormal);
}

TEST_CASE("Ensemble de cordas é finito e tem nível razoável", "[dsp][chorus]") {
    const double sr = 96000.0;
    StereoModulator m;
    m.prepare(sr);
    ModulationSettings s;
    s.mode = ModulationMode::Ensemble;
    s.rateHz = 0.4f;
    s.depth = 0.6f;
    s.mix = 0.5f;
    m.setSettings(s);
    REQUIRE(m.activeVoices() == 6);
    auto l = dsptest::sine(220.0, sr, static_cast<size_t>(2 * sr), 0.5);
    auto r = l;
    m.process(l.data(), r.data(), static_cast<int>(l.size()));
    for (size_t i = 0; i < l.size(); ++i) {
        REQUIRE(std::isfinite(l[i]));
        REQUIRE(std::isfinite(r[i]));
    }
    const double level = rms(l, static_cast<size_t>(sr));
    INFO("rms=" << level);
    REQUIRE(level > 0.1);
    REQUIRE(level < 0.5);
}
