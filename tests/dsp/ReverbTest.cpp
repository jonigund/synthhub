#include "../../src/dsp/Reverb.h"
#include "SignalTestUtil.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace cartucho::dsp;
using Catch::Matchers::WithinRel;
using dsptest::fitRt60;
using dsptest::Rng;

namespace {

// Resposta ao impulso molhada (mix = 1) no canal esquerdo, em n amostras.
std::vector<float> impulseResponse(const ReverbSettings &settings, double sr, size_t n,
                                   std::vector<float> *right = nullptr) {
    StereoReverb rev;
    rev.prepare(sr);
    ReverbSettings s = settings;
    s.mix = 1.0f;
    rev.setSettings(s);
    // Silêncio de 1,5 s: deixa os parâmetros suavizados (mix, atrasos) convergirem antes do impulso.
    std::vector<float> prime(static_cast<size_t>(1.5 * sr), 0.0f), primeR(prime.size(), 0.0f);
    rev.process(prime.data(), primeR.data(), static_cast<int>(prime.size()));
    std::vector<float> l(n, 0.0f), r(n, 0.0f);
    l[0] = 1.0f;
    r[0] = 1.0f;
    rev.process(l.data(), r.data(), static_cast<int>(n));
    if (right) {
        *right = r;
    }
    return l;
}

double rmsOf(const std::vector<float> &x) {
    double acc = 0.0;
    for (float v : x) {
        acc += static_cast<double>(v) * v;
    }
    return std::sqrt(acc / static_cast<double>(x.size()));
}

// Desvio do espectro (dB) em relação ao seu envelope suavizado, entre 300 Hz e 6 kHz.
// Valores altos indicam picos estreitos e ressonantes (toque metálico).
double spectralRidge(const std::vector<float> &ir, double sr) {
    const size_t n = 1 << 16;
    std::vector<float> seg(ir.begin(), ir.begin() + static_cast<long>(std::min(n, ir.size())));
    auto db = dsptest::magnitudeDb(seg, n);
    const double binHz = sr / static_cast<double>(n);
    const int lo = static_cast<int>(300.0 / binHz);
    const int hi = static_cast<int>(6000.0 / binHz);
    const int half = 24; // ~ 1/6 de oitava em torno de 1 kHz; largura fixa em bins
    double acc = 0.0;
    int count = 0;
    for (int k = lo; k <= hi; ++k) {
        double avg = 0.0;
        int c = 0;
        for (int j = k - half; j <= k + half; ++j) {
            if (j >= 1 && j < static_cast<int>(db.size())) {
                avg += db[static_cast<size_t>(j)];
                ++c;
            }
        }
        avg /= c;
        const double d = db[static_cast<size_t>(k)] - avg;
        acc += d * d;
        ++count;
    }
    return std::sqrt(acc / count);
}

} // namespace

TEST_CASE("Reverb Hall: RT60 pedido com ±10% e cauda exponencial", "[dsp][reverb]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        for (const float rt : {0.8f, 2.0f, 4.0f}) {
            ReverbSettings s;
            s.type = ReverbType::Hall;
            s.rt60Seconds = rt;
            s.damping = 0.0f;
            s.preDelayMs = 0.0f;
            const size_t n = static_cast<size_t>((rt * 1.3 + 0.2) * sr);
            const auto ir = impulseResponse(s, sr, n);
            const auto fit = fitRt60(ir, sr);
            INFO("sr=" << sr << " rt=" << rt << " medido=" << fit.rt60 << " r2=" << fit.r2);
            REQUIRE_THAT(fit.rt60, WithinRel(static_cast<double>(rt), 0.10));
            REQUIRE(fit.r2 > 0.97);
        }
    }
}

TEST_CASE("Reverb Plate: RT60 pedido com ±10%", "[dsp][reverb]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        for (const float rt : {0.6f, 1.5f}) {
            ReverbSettings s;
            s.type = ReverbType::Plate;
            s.rt60Seconds = rt;
            s.damping = 0.0f;
            s.preDelayMs = 0.0f;
            const size_t n = static_cast<size_t>((rt * 1.3 + 0.2) * sr);
            const auto ir = impulseResponse(s, sr, n);
            const auto fit = fitRt60(ir, sr);
            INFO("sr=" << sr << " rt=" << rt << " medido=" << fit.rt60);
            REQUIRE_THAT(fit.rt60, WithinRel(static_cast<double>(rt), 0.10));
            REQUIRE(fit.r2 > 0.97);
        }
    }
}

TEST_CASE("Reverb: amortecimento encurta a cauda de agudos sem quebrar a faixa grave", "[dsp][reverb]") {
    const double sr = 48000.0;
    ReverbSettings s;
    s.rt60Seconds = 2.0f;
    s.preDelayMs = 0.0f;
    s.damping = 0.8f;
    const size_t n = static_cast<size_t>(2.8 * sr);
    const auto ir = impulseResponse(s, sr, n);
    // Compara a energia no quarto final da cauda entre um filtro de graves e de agudos.
    // O FDN com amortecimento deve ter menos energia em 4 kHz que em 200 Hz depois de 1 s.
    double low = 0.0, high = 0.0;
    const size_t start = static_cast<size_t>(1.0 * sr);
    const auto tail = std::vector<float>(ir.begin() + static_cast<long>(start), ir.end());
    const auto spec = dsptest::magnitudeDb(tail, 1 << 16);
    const double binHz = sr / static_cast<double>(1 << 16);
    low = spec[static_cast<size_t>(200.0 / binHz)];
    high = spec[static_cast<size_t>(4000.0 / binHz)];
    INFO("low=" << low << " high=" << high);
    REQUIRE(high < low - 6.0);
}

TEST_CASE("Reverb: modulação dos atrasos reduz o toque metálico", "[dsp][reverb]") {
    const double sr = 48000.0;
    ReverbSettings fixed;
    fixed.type = ReverbType::Hall;
    fixed.rt60Seconds = 2.5f;
    fixed.damping = 0.0f;
    fixed.preDelayMs = 0.0f;
    fixed.modulation = 0.0f;
    ReverbSettings modulated = fixed;
    modulated.modulation = 1.0f;
    const size_t n = static_cast<size_t>(1.0 * sr);
    // Começa após 150 ms para medir a cauda densa e não o início.
    const auto irFixed = impulseResponse(fixed, sr, static_cast<size_t>(1.2 * sr));
    const auto irMod = impulseResponse(modulated, sr, static_cast<size_t>(1.2 * sr));
    const std::vector<float> a(irFixed.begin() + static_cast<long>(0.15 * sr),
                               irFixed.begin() + static_cast<long>(0.15 * sr + static_cast<double>(n)));
    const std::vector<float> b(irMod.begin() + static_cast<long>(0.15 * sr),
                               irMod.begin() + static_cast<long>(0.15 * sr + static_cast<double>(n)));
    const double ridgeFixed = spectralRidge(a, sr);
    const double ridgeMod = spectralRidge(b, sr);
    INFO("ridge fixo=" << ridgeFixed << " ridge modulado=" << ridgeMod);
    // Espectro difuso ideal (ruído) já tem ~5,6 dB de desvio por causa da estatística;
    // o critério é a redução relativa causada pela modulação.
    REQUIRE(ridgeMod < ridgeFixed - 0.5);
}

TEST_CASE("Reverb: canais decorrelacionados e cauda limitada", "[dsp][reverb]") {
    const double sr = 48000.0;
    ReverbSettings s;
    s.rt60Seconds = 2.0f;
    s.preDelayMs = 0.0f;
    std::vector<float> r;
    const auto l = impulseResponse(s, sr, static_cast<size_t>(1.0 * sr), &r);
    double sxy = 0, sxx = 0, syy = 0;
    for (size_t i = static_cast<size_t>(0.05 * sr); i < l.size(); ++i) {
        sxy += static_cast<double>(l[i]) * r[i];
        sxx += static_cast<double>(l[i]) * l[i];
        syy += static_cast<double>(r[i]) * r[i];
    }
    const double corr = sxy / std::sqrt(sxx * syy);
    INFO("corr=" << corr);
    REQUIRE(std::abs(corr) < 0.5);
    for (float v : l) {
        REQUIRE(std::isfinite(v));
        REQUIRE(std::abs(v) < 2.0f);
    }
}

TEST_CASE("Reverb: resultado independe do tamanho do bloco e é determinístico", "[dsp][reverb]") {
    const double sr = 48000.0;
    ReverbSettings s;
    s.rt60Seconds = 1.5f;
    s.preDelayMs = 20.0f;
    s.mix = 0.5f;
    Rng rng(7);
    std::vector<float> in(static_cast<size_t>(sr));
    for (auto &v : in) {
        v = 0.3f * rng.white();
    }
    auto runWithBlock = [&](int block) {
        StereoReverb rev;
        rev.prepare(sr);
        rev.setSettings(s);
        auto l = in;
        auto r = in;
        for (size_t i = 0; i < l.size(); i += static_cast<size_t>(block)) {
            const int count = static_cast<int>(std::min(static_cast<size_t>(block), l.size() - i));
            rev.process(l.data() + i, r.data() + i, count);
        }
        return std::make_pair(l, r);
    };
    const auto ref = runWithBlock(1);
    for (int block : {7, 64, 512}) {
        const auto out = runWithBlock(block);
        REQUIRE(out.first == ref.first);
        REQUIRE(out.second == ref.second);
    }
}

TEST_CASE("Reverb: sem NaN, inf ou denormais com ruído e silêncio", "[dsp][reverb][stability]") {
    const double sr = 96000.0;
    StereoReverb rev;
    rev.prepare(sr);
    ReverbSettings s;
    s.type = ReverbType::Plate;
    s.rt60Seconds = 8.0f;
    s.damping = 0.9f;
    rev.setSettings(s);
    Rng rng(99);
    std::vector<float> l(4096), r(4096);
    for (int blk = 0; blk < 300; ++blk) {
        for (size_t i = 0; i < l.size(); ++i) {
            l[i] = 0.5f * rng.white();
            r[i] = 0.5f * rng.white();
        }
        rev.process(l.data(), r.data(), static_cast<int>(l.size()));
        for (size_t i = 0; i < l.size(); ++i) {
            REQUIRE(std::isfinite(l[i]));
            REQUIRE(std::isfinite(r[i]));
            REQUIRE(std::abs(l[i]) < 4.0f);
        }
    }
    // Silêncio longo: a cauda deve decair para zero exato ou normal, nunca subnormal.
    bool sawSubnormal = false;
    for (int blk = 0; blk < 200; ++blk) {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        rev.process(l.data(), r.data(), static_cast<int>(l.size()));
        for (size_t i = 0; i < l.size(); ++i) {
            sawSubnormal = sawSubnormal || std::fpclassify(l[i]) == FP_SUBNORMAL ||
                           std::fpclassify(r[i]) == FP_SUBNORMAL;
        }
    }
    REQUIRE_FALSE(sawSubnormal);
}

// Teste de longa duração: 10 minutos de áudio simulado (~5 s na máquina de medição, bem abaixo de 60 s).
TEST_CASE("Reverb: 10 minutos sem NaN nem inf (longo)", "[dsp][reverb][stability][long]") {
    const double sr = 48000.0;
    StereoReverb rev;
    rev.prepare(sr);
    ReverbSettings s;
    s.type = ReverbType::Hall;
    s.rt60Seconds = 10.0f;
    s.damping = 0.5f;
    rev.setSettings(s);
    Rng rng(2026);
    std::vector<float> l(512), r(512);
    const size_t total = static_cast<size_t>(600.0 * sr);
    size_t nonFinite = 0;
    float peak = 0.0f;
    for (size_t done = 0; done < total; done += l.size()) {
        for (size_t i = 0; i < l.size(); ++i) {
            l[i] = 0.25f * rng.white();
            r[i] = 0.25f * rng.white();
        }
        rev.process(l.data(), r.data(), static_cast<int>(l.size()));
        for (size_t i = 0; i < l.size(); ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) {
                ++nonFinite;
            }
            peak = std::max(peak, std::max(std::abs(l[i]), std::abs(r[i])));
        }
    }
    INFO("pico=" << peak);
    REQUIRE(nonFinite == 0);
    REQUIRE(peak < 4.0f);
}

TEST_CASE("Reverb: ruído branco de entrada não estoura a saída", "[dsp][reverb]") {
    const double sr = 48000.0;
    StereoReverb rev;
    rev.prepare(sr);
    ReverbSettings s;
    s.rt60Seconds = 4.0f;
    rev.setSettings(s);
    Rng rng(5);
    std::vector<float> l(static_cast<size_t>(10 * sr)), r(l.size());
    for (size_t i = 0; i < l.size(); ++i) {
        l[i] = 0.25f * rng.white();
        r[i] = 0.25f * rng.white();
    }
    rev.process(l.data(), r.data(), static_cast<int>(l.size()));
    const double level = rmsOf(l);
    INFO("rms saida=" << level);
    REQUIRE(level > 0.01);
    REQUIRE(level < 1.0);
}
