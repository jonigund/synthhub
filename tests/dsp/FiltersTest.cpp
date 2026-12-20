#include "../../src/dsp/Filters.h"
#include "SignalTestUtil.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace cartucho::dsp;
using Catch::Matchers::WithinAbs;
using dsptest::Rng;

namespace {

// Amplitude de regime de um seno no filtro, medida depois de 0,5 s de transitório.
template <typename Process> double steadyAmplitude(double freq, double sr, Process &&process) {
    const size_t warm = static_cast<size_t>(0.5 * sr);
    const size_t n = warm + static_cast<size_t>(0.5 * sr);
    double peak = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const float x = static_cast<float>(std::sin(2.0 * dsptest::kPi * freq * static_cast<double>(i) / sr));
        const float y = process(x);
        if (i >= warm) {
            peak = std::max(peak, static_cast<double>(std::abs(y)));
        }
    }
    return peak;
}

} // namespace

TEST_CASE("SVF TPT: LP e HP têm -3 dB em fc com Q = 0,707", "[dsp][filter]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        SvfFilter lp;
        lp.prepare(sr);
        lp.setMode(SvfMode::LowPass);
        lp.setCutoff(2000.0f);
        lp.setResonance(0.7071f);
        const double a = steadyAmplitude(2000.0, sr, [&](float x) { return lp.process(x); });
        INFO("LP sr=" << sr << " amp=" << a);
        REQUIRE_THAT(20.0 * std::log10(a), WithinAbs(-3.0, 0.1));

        SvfFilter hp;
        hp.prepare(sr);
        hp.setMode(SvfMode::HighPass);
        hp.setCutoff(2000.0f);
        hp.setResonance(0.7071f);
        const double b = steadyAmplitude(2000.0, sr, [&](float x) { return hp.process(x); });
        INFO("HP sr=" << sr << " amp=" << b);
        REQUIRE_THAT(20.0 * std::log10(b), WithinAbs(-3.0, 0.1));
    }
}

TEST_CASE("SVF: ressonância alta permanece estável com modulação de frequência", "[dsp][filter][stability]") {
    const double sr = 48000.0;
    SvfFilter f;
    f.prepare(sr);
    f.setMode(SvfMode::BandPass);
    f.setResonance(50.0f);
    Rng rng(17);
    float peak = 0.0f;
    for (int blk = 0; blk < static_cast<int>(10 * sr / 64); ++blk) {
        // Varre a frequência de corte aleatoriamente a cada 64 amostras, de 20 Hz a Nyquist·0,45.
        f.setCutoff(20.0f * std::pow(2.0f, 10.5f * (rng.white() * 0.5f + 0.5f)));
        for (int i = 0; i < 64; ++i) {
            const float y = f.process(0.1f * rng.white());
            REQUIRE(std::isfinite(y));
            peak = std::max(peak, std::abs(y));
        }
    }
    INFO("pico=" << peak);
    REQUIRE(peak < 100.0f);
}

TEST_CASE("SVF: mudança de corte sem estalo (rampa em log2)", "[dsp][filter]") {
    const double sr = 48000.0;
    SvfFilter f;
    f.prepare(sr);
    f.setMode(SvfMode::LowPass);
    f.setResonance(0.7071f);
    f.setCutoff(100.0f);
    // Deixa estabilizar antes do salto.
    const auto sig = dsptest::sine(100.0, sr, static_cast<size_t>(sr), 1.0);
    for (size_t i = 0; i < sig.size() / 2; ++i) {
        f.process(sig[i]);
    }
    f.setCutoff(8000.0f); // salto grande de corte
    double maxJump = 0.0;
    float prev = f.process(sig[sig.size() / 2]);
    for (size_t i = sig.size() / 2 + 1; i < sig.size(); ++i) {
        const float y = f.process(sig[i]);
        maxJump = std::max(maxJump, static_cast<double>(std::abs(y - prev)));
        prev = y;
    }
    INFO("salto maximo=" << maxJump);
    // Sinal de 100 Hz tem variação máxima ~0,013 por amostra; com corte rápido sem rampa o salto seria maior.
    REQUIRE(maxJump < 0.05);
}

TEST_CASE("Biquad RBJ: LP/HP em -3 dB, pico com ganho pedido, notch no centro", "[dsp][filter]") {
    const double sr = 48000.0;
    Biquad lp;
    lp.prepare(sr);
    lp.setParams(BiquadType::LowPass, 1000.0, 0.7071);
    REQUIRE_THAT(20.0 * std::log10(steadyAmplitude(1000.0, sr, [&](float x) { return lp.process(x); })),
                 WithinAbs(-3.0, 0.05));

    Biquad pk;
    pk.prepare(sr);
    pk.setParams(BiquadType::Peak, 1000.0, 1.0, 6.0);
    REQUIRE_THAT(20.0 * std::log10(steadyAmplitude(1000.0, sr, [&](float x) { return pk.process(x); })),
                 WithinAbs(6.0, 0.05));

    Biquad notch;
    notch.prepare(sr);
    notch.setParams(BiquadType::Notch, 1000.0, 5.0);
    const double residual = steadyAmplitude(1000.0, sr, [&](float x) { return notch.process(x); });
    INFO("residuo do notch=" << residual);
    REQUIRE(residual < 1.0e-3);
}

TEST_CASE("Bloqueador de DC: remove componente contínua e preserva 200 Hz", "[dsp][filter]") {
    const double sr = 48000.0;
    DcBlocker dc;
    dc.prepare(sr, 10.0);
    float y = 1.0f;
    for (int i = 0; i < static_cast<int>(4 * sr); ++i) {
        y = dc.process(1.0f);
    }
    REQUIRE(std::abs(y) < 1.0e-3f);

    DcBlocker pass;
    pass.prepare(sr, 10.0);
    // Passa-altas de 1ª ordem em 10 Hz: 1/sqrt(1+(10/200)^2) = 0,9988 em 200 Hz.
    const double amp = steadyAmplitude(200.0, sr, [&](float x) { return pass.process(x); });
    REQUIRE_THAT(amp, WithinAbs(0.9988, 0.002));
}

TEST_CASE("FormantFilter: picos nas formantes da vogal A", "[dsp][filter]") {
    const double sr = 48000.0;
    FormantFilter ff;
    ff.prepare(sr);
    ff.setVowel(Vowel::A);
    Rng rng(29);
    const size_t n = 1 << 17;
    std::vector<float> out(n);
    // Deixa as formantes convergirem antes de medir.
    for (size_t i = 0; i < static_cast<size_t>(0.5 * sr); ++i) {
        ff.process(0.2f * rng.white());
    }
    for (auto &v : out) {
        v = ff.process(0.2f * rng.white());
    }
    const auto db = dsptest::magnitudeDb(out, n);
    const double bin = sr / static_cast<double>(n);
    auto levelAt = [&](double hz) {
        double best = -300.0;
        const int center = static_cast<int>(hz / bin);
        for (int k = center - 3; k <= center + 3; ++k) {
            best = std::max(best, db[static_cast<size_t>(k)]);
        }
        return best;
    };
    const double f1 = levelAt(730.0), f2 = levelAt(1090.0), f3 = levelAt(2440.0);
    const double valley = levelAt(1500.0);
    const double low = levelAt(250.0);
    INFO("F1=" << f1 << " F2=" << f2 << " F3=" << f3 << " vale=" << valley << " grave=" << low);
    REQUIRE(f1 > low + 8.0);
    REQUIRE(f2 > valley + 6.0);
    REQUIRE(f3 > low + 8.0);
}

TEST_CASE("FormantFilter: mudança de vogal sem NaN e determinística", "[dsp][filter][stability]") {
    const double sr = 44100.0;
    auto run = [&]() {
        FormantFilter ff;
        ff.prepare(sr);
        Rng rng(31);
        std::vector<float> out;
        for (int i = 0; i < static_cast<int>(3 * sr); ++i) {
            if (i % 9000 == 0) {
                ff.setVowel(static_cast<Vowel>((i / 9000) % 5));
            }
            const float y = ff.process(0.2f * rng.white());
            REQUIRE(std::isfinite(y));
            out.push_back(y);
        }
        return out;
    };
    const auto a = run();
    const auto b = run();
    REQUIRE(a == b);
}

TEST_CASE("Filtros estáveis em 44,1, 48 e 96 kHz com corte próximo de Nyquist", "[dsp][filter]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        SvfFilter f;
        f.prepare(sr);
        f.setCutoff(static_cast<float>(sr * 0.49));
        f.setResonance(10.0f);
        Biquad b;
        b.prepare(sr);
        b.setParams(BiquadType::LowPass, sr * 0.49, 5.0);
        Rng rng(2);
        for (int i = 0; i < static_cast<int>(2 * sr); ++i) {
            const float x = 0.5f * rng.white();
            REQUIRE(std::isfinite(f.process(x)));
            REQUIRE(std::isfinite(b.process(x)));
        }
    }
}
