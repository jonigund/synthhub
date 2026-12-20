#include "../../src/dsp/Chorus.h"
#include "../../src/dsp/Filters.h"
#include "../../src/dsp/Limiter.h"
#include "../../src/dsp/Oscillators.h"
#include "../../src/dsp/Reverb.h"
#include "SignalTestUtil.h"

#include <catch2/catch_test_macros.hpp>

#include <thread>
#include <vector>

using namespace cartucho::dsp;

namespace {

// Processa todos os blocos sobre o mesmo sinal e devolve uma assinatura (soma das amostras
// e soma dos quadrados). Cada chamada cria seus próprios objetos: nada é compartilhado.
struct Signature {
    double sum = 0.0;
    double energy = 0.0;
    bool operator==(const Signature &o) const { return sum == o.sum && energy == o.energy; }
};

Signature runAllBlocks(double sr, unsigned seed) {
    const size_t n = static_cast<size_t>(0.5 * sr);
    dsptest::Rng rng(seed);
    std::vector<float> in(n);
    for (auto &v : in) {
        v = 0.3f * rng.white();
    }
    Signature sig;
    auto accumulate = [&](const std::vector<float> &x) {
        for (float v : x) {
            sig.sum += v;
            sig.energy += static_cast<double>(v) * v;
        }
    };

    {
        StereoReverb rv;
        rv.prepare(sr);
        ReverbSettings s;
        s.rt60Seconds = 1.2f;
        rv.setSettings(s);
        auto l = in, r = in;
        rv.process(l.data(), r.data(), static_cast<int>(n));
        accumulate(l);
        accumulate(r);
    }
    {
        StereoModulator m;
        m.prepare(sr);
        ModulationSettings s;
        s.mode = ModulationMode::Ensemble;
        m.setSettings(s);
        auto l = in, r = in;
        m.process(l.data(), r.data(), static_cast<int>(n));
        accumulate(l);
    }
    {
        StereoLimiter lim;
        lim.prepare(sr);
        auto l = in, r = in;
        for (auto &v : l) {
            v *= 4.0f;
        }
        lim.process(l.data(), r.data(), static_cast<int>(n));
        accumulate(l);
    }
    {
        BandlimitedOscillator o;
        o.prepare(sr);
        o.setFrequency(523.0);
        o.setWaveform(Waveform::Pulse);
        std::vector<float> y(n);
        for (auto &v : y) {
            v = o.next();
        }
        accumulate(y);
    }
    {
        SvfFilter f;
        f.prepare(sr);
        f.setMode(SvfMode::BandPass);
        f.setResonance(8.0f);
        std::vector<float> y = in;
        for (auto &v : y) {
            v = f.process(v);
        }
        accumulate(y);
    }
    return sig;
}

} // namespace

TEST_CASE("Objetos DSP em threads separadas dão o mesmo resultado", "[dsp][threads]") {
    const double sr = 48000.0;
    // Referência sequencial, depois quatro threads, cada uma com seus próprios objetos.
    const Signature reference = runAllBlocks(sr, 77u);
    std::vector<Signature> results(4);
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&results, t, sr] { results[static_cast<size_t>(t)] = runAllBlocks(sr, 77u); });
    }
    for (auto &th : threads) {
        th.join();
    }
    for (const auto &r : results) {
        REQUIRE(r == reference);
    }
}
