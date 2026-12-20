#include "../../src/dsp/Oscillators.h"
#include "SignalTestUtil.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace cartucho::dsp;
using Catch::Matchers::WithinAbs;
using dsptest::aliasDbfs;
using dsptest::exactCycles;
using dsptest::midiNoteHz;

namespace {

constexpr size_t kWindow = 1 << 17;

template <typename Osc> std::vector<float> render(Osc &osc, size_t n) {
    std::vector<float> out(n);
    for (auto &v : out) {
        v = osc.next();
    }
    return out;
}

const char *waveName(Waveform w) {
    switch (w) {
    case Waveform::Saw:
        return "dente de serra";
    case Waveform::Pulse:
        return "pulso";
    case Waveform::Triangle:
        return "triângulo";
    }
    return "?";
}

} // namespace

// Meta do projeto: aliasing abaixo de -70 dBFS até 15 kHz em todas as notas do teclado (MIDI 24 a 108),
// nas três taxas e nas três formas de onda. O limite não foi afrouxado para passar.
TEST_CASE("Oscilador padrão: aliasing abaixo de -70 dBFS em MIDI 24-108", "[dsp][oscillator][alias]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        for (const Waveform w : {Waveform::Saw, Waveform::Pulse, Waveform::Triangle}) {
            for (int note = 24; note <= 108; ++note) {
                const double f = midiNoteHz(note);
                const size_t m = exactCycles(f, sr, kWindow);
                const double exact = sr * static_cast<double>(m) / static_cast<double>(kWindow);
                BandlimitedOscillator osc;
                osc.prepare(sr);
                osc.setFrequency(exact);
                osc.setWaveform(w);
                osc.setPulseWidth(0.5f);
                const auto x = render(osc, kWindow);
                const double alias = aliasDbfs(x, kWindow, m, sr);
                INFO("sr=" << sr << " nota=" << note << " f=" << exact << " forma=" << waveName(w)
                           << " alias=" << alias);
                REQUIRE(alias < -70.0);
            }
        }
    }
}

TEST_CASE("Oscilador padrão: pulso com PWM também abaixo de -70 dBFS", "[dsp][oscillator][alias]") {
    const double sr = 48000.0;
    for (const float pw : {0.1f, 0.25f, 0.75f, 0.9f}) {
        for (int note = 24; note <= 108; note += 3) {
            const double f = midiNoteHz(note);
            const size_t m = exactCycles(f, sr, kWindow);
            const double exact = sr * static_cast<double>(m) / static_cast<double>(kWindow);
            BandlimitedOscillator osc;
            osc.prepare(sr);
            osc.setFrequency(exact);
            osc.setWaveform(Waveform::Pulse);
            osc.setPulseWidth(pw);
            const auto x = render(osc, kWindow);
            const double alias = aliasDbfs(x, kWindow, m, sr);
            INFO("pw=" << pw << " nota=" << note << " alias=" << alias);
            REQUIRE(alias < -70.0);
        }
    }
}

TEST_CASE("PolyBlepOscillator: limite documentado (não atende -70 dBFS)", "[dsp][oscillator][alias]") {
    // Registro, não requisito: mede o PolyBLEP/PolyBLAMP em 440 Hz para que uma regressão apareça.
    // Acima de ~100 Hz esse oscilador não atinge -70 dBFS.
    const double sr = 48000.0;
    const size_t m = exactCycles(440.0, sr, kWindow);
    const double exact = sr * static_cast<double>(m) / static_cast<double>(kWindow);
    for (const auto w : {Waveform::Saw, Waveform::Pulse, Waveform::Triangle}) {
        PolyBlepOscillator osc;
        osc.prepare(sr);
        osc.setFrequency(exact);
        osc.setWaveform(w);
        osc.setPulseWidth(0.5f);
        const auto x = render(osc, kWindow);
        const double alias = aliasDbfs(x, kWindow, m, sr);
        INFO("forma=" << waveName(w) << " alias=" << alias);
        REQUIRE(alias < -50.0);
    }
}

TEST_CASE("Oscilador padrão: frequência e PWM corretos", "[dsp][oscillator]") {
    const double sr = 48000.0;
    BandlimitedOscillator osc;
    osc.prepare(sr);
    osc.setFrequency(1000.0);
    osc.setWaveform(Waveform::Saw);
    const auto x = render(osc, static_cast<size_t>(sr));
    int crossings = 0;
    for (size_t i = 1; i < x.size(); ++i) {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            ++crossings;
        }
    }
    REQUIRE(std::abs(crossings - 1000) <= 1);

    // +1 durante a fração pw do ciclo e -1 no resto: média 2·pw - 1.
    for (const float pw : {0.25f, 0.5f, 0.8f}) {
        BandlimitedOscillator p;
        p.prepare(sr);
        p.setFrequency(500.0);
        p.setWaveform(Waveform::Pulse);
        p.setPulseWidth(pw);
        render(p, static_cast<size_t>(0.2 * sr)); // converge o suavizador de PWM
        const auto y = render(p, static_cast<size_t>(sr));
        double mean = 0.0;
        for (float v : y) {
            mean += v;
        }
        mean /= static_cast<double>(y.size());
        INFO("pw=" << pw << " media=" << mean);
        REQUIRE_THAT(mean, WithinAbs(2.0 * pw - 1.0, 0.01));
    }
}

TEST_CASE("Oscilador padrão: saída finita e limitada em notas agudas e entre taxas", "[dsp][oscillator]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        for (const auto w : {Waveform::Saw, Waveform::Pulse, Waveform::Triangle}) {
            BandlimitedOscillator osc;
            osc.prepare(sr);
            osc.setFrequency(4186.0);
            osc.setWaveform(w);
            osc.setPulseWidth(0.3f);
            for (int i = 0; i < 100000; ++i) {
                const float v = osc.next();
                REQUIRE(std::isfinite(v));
                // Overshoot de Gibbs de ondas band-limitadas: medido até 1,364 em 4186 Hz (4 harmônicos na
                // oitava).
                REQUIRE(std::abs(v) < 1.5f);
            }
        }
    }
}
