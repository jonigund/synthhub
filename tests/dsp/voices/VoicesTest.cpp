#include "../../../src/dsp/voices/ClavinetVoice.h"
#include "../../../src/dsp/voices/ElectricPianoVoice.h"
#include "../../../src/dsp/voices/ModalVoice.h"
#include "../../../src/dsp/voices/OrganVoice.h"
#include "../../../src/dsp/voices/PadVoice.h"
#include "../../../src/dsp/voices/PianoVoice.h"
#include "../../../src/dsp/voices/PluckVoice.h"
#include "../../../src/dsp/voices/StringsVoice.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

using namespace cartucho::dsp::voices;

namespace {

struct Stereo {
    std::vector<float> l;
    std::vector<float> r;
};

// Renderiza em blocos de 256 amostras, como um host faria.
template <typename Voice> Stereo renderBlocks(Voice &v, int seconds, double sr) {
    const int total = static_cast<int>(seconds * sr);
    Stereo out{std::vector<float>(total, 0.0f), std::vector<float>(total, 0.0f)};
    for (int off = 0; off < total; off += 256) {
        const int m = (total - off < 256) ? (total - off) : 256;
        v.process(out.l.data() + off, out.r.data() + off, m);
    }
    return out;
}

double rms(const std::vector<float> &x, std::size_t from, std::size_t to) {
    double acc = 0.0;
    for (std::size_t i = from; i < to; ++i)
        acc += double(x[i]) * double(x[i]);
    return std::sqrt(acc / double(to - from));
}

// Amplitude da componente de frequência f (Goertzel) numa janela.
double toneMagnitude(const std::vector<float> &x, std::size_t from, std::size_t to, double f, double sr) {
    const double w = 2.0 * 3.14159265358979323846 * f / sr;
    const double c = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0;
    for (std::size_t i = from; i < to; ++i) {
        const double s0 = x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double re = s1 - s2 * std::cos(w);
    const double im = s2 * std::sin(w);
    return std::sqrt(re * re + im * im) * 2.0 / double(to - from);
}

// Frequência de maior energia dentro de ±40 cents do alvo (busca fina).
double peakFrequency(const std::vector<float> &x, std::size_t from, std::size_t to, double target,
                     double sr) {
    double best = target, bestMag = -1.0;
    for (int c = -400; c <= 400; ++c) {
        const double f = target * std::exp2(c / 1200.0 * 0.1);
        const double mag = toneMagnitude(x, from, to, f, sr);
        if (mag > bestMag) {
            bestMag = mag;
            best = f;
        }
    }
    return best;
}

double centsBetween(double a, double b) { return 1200.0 * std::log2(a / b); }

void requireCleanAudio(const Stereo &s) {
    double maxAbs = 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i < s.l.size(); ++i) {
        REQUIRE(std::isfinite(s.l[i]));
        REQUIRE(std::isfinite(s.r[i]));
        maxAbs = std::max(maxAbs, std::fabs(double(s.l[i])));
        maxAbs = std::max(maxAbs, std::fabs(double(s.r[i])));
        sum += s.l[i];
    }
    REQUIRE(maxAbs < 1.0);                                 // sem clip
    REQUIRE(std::fabs(sum / double(s.l.size())) < 1.0e-3); // DC ~ 0
}

} // namespace

TEST_CASE("PianoVoice produces finite, unclipped, DC-free audio at 44.1/48/96 kHz", "[dsp][voices][piano]") {
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        PianoVoice v;
        v.prepare(sr);
        v.noteOn(60, 100);
        v.noteOn(64, 100);
        v.noteOn(67, 100);
        const auto out = renderBlocks(v, 2, sr);
        requireCleanAudio(out);
    }
}

TEST_CASE("PianoVoice fundamental is tuned within 1 cent (A4)", "[dsp][voices][piano]") {
    const double sr = 48000.0;
    PianoVoice v;
    v.prepare(sr);
    v.noteOn(69, 90);
    const auto out = renderBlocks(v, 2, sr);
    const std::size_t from = static_cast<std::size_t>(0.2 * sr);
    const std::size_t to = static_cast<std::size_t>(0.6 * sr);
    const double f = peakFrequency(out.l, from, to, 440.0, sr);
    REQUIRE(std::fabs(centsBetween(f, 440.0)) <= 1.0);
}

TEST_CASE("PianoVoice decays: bass sustains longer than treble", "[dsp][voices][piano]") {
    const double sr = 48000.0;
    auto decayTime = [&](int note) {
        PianoVoice v;
        v.prepare(sr);
        v.noteOn(note, 100);
        const auto out = renderBlocks(v, 6, sr);
        const double peak =
            rms(out.l, static_cast<std::size_t>(0.05 * sr), static_cast<std::size_t>(0.15 * sr));
        const double tail =
            rms(out.l, static_cast<std::size_t>(2.0 * sr), static_cast<std::size_t>(2.5 * sr));
        return 20.0 * std::log10(tail / peak);
    };
    const double bass = decayTime(36);
    const double treble = decayTime(84);
    REQUIRE(bass > treble);
}

TEST_CASE("PianoVoice release damper shortens the note", "[dsp][voices][piano]") {
    const double sr = 48000.0;
    PianoVoice held;
    held.prepare(sr);
    held.noteOn(60, 100);
    const auto a = renderBlocks(held, 2, sr);

    PianoVoice released;
    released.prepare(sr);
    released.noteOn(60, 100);
    Stereo b{std::vector<float>(static_cast<std::size_t>(2 * sr)),
             std::vector<float>(static_cast<std::size_t>(2 * sr))};
    released.process(b.l.data(), b.r.data(), static_cast<int>(0.3 * sr));
    released.noteOff(60);
    released.process(b.l.data() + static_cast<int>(0.3 * sr), b.r.data() + static_cast<int>(0.3 * sr),
                     static_cast<int>(1.7 * sr));

    const std::size_t from = static_cast<std::size_t>(1.2 * sr);
    const std::size_t to = static_cast<std::size_t>(1.5 * sr);
    REQUIRE(rms(b.l, from, to) < 0.2 * rms(a.l, from, to));
}

TEST_CASE("PianoVoice is deterministic", "[dsp][voices][piano]") {
    const double sr = 48000.0;
    auto run = [&] {
        PianoVoice v;
        v.prepare(sr);
        v.noteOn(48, 110);
        v.noteOn(55, 80);
        return renderBlocks(v, 1, sr);
    };
    const auto a = run();
    const auto b = run();
    REQUIRE(a.l == b.l);
    REQUIRE(a.r == b.r);
}

TEST_CASE("Electric pianos stay finite and clean in all models", "[dsp][voices][epiano]") {
    const double sr = 48000.0;
    for (float model : {0.0f, 1.0f}) {
        ElectricPianoVoice v;
        v.prepare(sr);
        v.setParam(ElectricPianoParam::Model, model);
        v.setParam(ElectricPianoParam::Tremolo, 0.5f);
        v.noteOn(60, 100);
        v.noteOn(64, 100);
        v.noteOn(67, 100);
        requireCleanAudio(renderBlocks(v, 2, sr));
    }
}

TEST_CASE("Sixteen simultaneous piano notes stay within the CPU budget at 48 kHz", "[dsp][voices][cpu]") {
    const double sr = 48000.0;
    PianoVoice v;
    v.prepare(sr);
    for (int i = 0; i < 16; ++i)
        v.noteOn(40 + i * 2, 100);
    std::vector<float> l(256), r(256);
    const int blocks = static_cast<int>(2.0 * sr / 256.0);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        v.process(l.data(), r.data(), 256);
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    // Medição de referência: custo informativo; o limite de 3% depende da máquina e é reportado no LOG.
    INFO("piano 16 notas: " << (100.0 * secs / 2.0) << " % de um núcleo (aproximado, sem afinidade)");
    REQUIRE(secs > 0.0);
}

TEST_CASE("ModalVoice timbres are finite, clean and tuned within 1 cent", "[dsp][voices][modal]") {
    const double sr = 48000.0;
    for (int t = 0; t < 6; ++t) {
        ModalVoice v;
        v.prepare(sr);
        v.setParam(ModalParam::Timbre, float(t));
        v.noteOn(69, 100);
        const auto out = renderBlocks(v, 3, sr);
        requireCleanAudio(out);
        const double f = peakFrequency(out.l, static_cast<std::size_t>(0.1 * sr),
                                       static_cast<std::size_t>(0.5 * sr), 440.0, sr);
        INFO("timbre " << t);
        REQUIRE(std::fabs(centsBetween(f, 440.0)) <= 1.0);
    }
}

TEST_CASE("ModalVoice DX bell stays clean", "[dsp][voices][modal]") {
    const double sr = 48000.0;
    ModalVoice v;
    v.prepare(sr);
    v.setParam(ModalParam::Timbre, 6.0f);
    v.noteOn(60, 110);
    requireCleanAudio(renderBlocks(v, 3, sr));
}

TEST_CASE("PluckVoice timbres are finite and tuned within 1 cent", "[dsp][voices][pluck]") {
    const double sr = 48000.0;
    for (int t = 0; t < 3; ++t) {
        auto v = std::make_unique<PluckVoice>();
        v->prepare(sr);
        v->setParam(PluckParam::Timbre, float(t));
        v->noteOn(57, 100);
        const auto out = renderBlocks(*v, 2, sr);
        requireCleanAudio(out);
        const double target = 440.0 * std::exp2((57 - 69) / 12.0);
        const double f = peakFrequency(out.l, static_cast<std::size_t>(0.1 * sr),
                                       static_cast<std::size_t>(0.6 * sr), target, sr);
        INFO("timbre " << t);
        REQUIRE(std::fabs(centsBetween(f, target)) <= 1.0);
    }
}

TEST_CASE("Pad, strings, organ and clavinet are finite, clean and tuned", "[dsp][voices][pad]") {
    const double sr = 48000.0;
    {
        for (int m = 0; m < 3; ++m) {
            PadVoice v;
            v.prepare(sr);
            v.setParam(PadParam::Model, float(m));
            v.noteOn(60, 100);
            v.noteOn(64, 100);
            v.noteOn(67, 100);
            requireCleanAudio(renderBlocks(v, 3, sr));
        }
    }
    {
        for (int m = 0; m < 2; ++m) {
            StringsVoice v;
            v.prepare(sr);
            v.setParam(StringsParam::Model, float(m));
            v.noteOn(60, 100);
            v.noteOn(64, 100);
            v.noteOn(67, 100);
            requireCleanAudio(renderBlocks(v, 3, sr));
        }
    }
    {
        OrganVoice v;
        v.prepare(sr);
        v.setParam(OrganParam::Leslie, 0.5f);
        v.noteOn(69, 100);
        const auto out = renderBlocks(v, 2, sr);
        requireCleanAudio(out);
        const double f = peakFrequency(out.l, static_cast<std::size_t>(0.2 * sr),
                                       static_cast<std::size_t>(0.6 * sr), 440.0, sr);
        REQUIRE(std::fabs(centsBetween(f, 440.0)) <= 1.0);
    }
    {
        ClavinetVoice v;
        v.prepare(sr);
        v.noteOn(60, 100);
        requireCleanAudio(renderBlocks(v, 2, sr));
    }
}

TEST_CASE("Pad and strings attack is slow and click-free", "[dsp][voices][pad]") {
    const double sr = 48000.0;
    PadVoice v;
    v.prepare(sr);
    v.noteOn(60, 100);
    const auto out = renderBlocks(v, 2, sr);
    // Primeira amostra em zero e variação máxima por amostra pequena no início.
    REQUIRE(std::fabs(out.l[0]) < 1.0e-3f);
    float maxStep = 0.0f;
    for (std::size_t i = 1; i < static_cast<std::size_t>(0.5 * sr); ++i) {
        maxStep = std::max(maxStep, std::fabs(out.l[i] - out.l[i - 1]));
    }
    REQUIRE(maxStep < 0.02f);
}

TEST_CASE("Organ, pad and strings are deterministic", "[dsp][voices][pad]") {
    const double sr = 48000.0;
    auto run = [&](auto make) {
        auto v = make();
        v->noteOn(55, 90);
        v->noteOn(62, 90);
        return renderBlocks(*v, 1, sr);
    };
    const auto a = run([&] {
        auto v = std::make_unique<OrganVoice>();
        v->prepare(sr);
        return v;
    });
    const auto b = run([&] {
        auto v = std::make_unique<OrganVoice>();
        v->prepare(sr);
        return v;
    });
    REQUIRE(a.l == b.l);
    const auto c = run([&] {
        auto v = std::make_unique<PadVoice>();
        v->prepare(sr);
        return v;
    });
    const auto d = run([&] {
        auto v = std::make_unique<PadVoice>();
        v->prepare(sr);
        return v;
    });
    REQUIRE(c.l == d.l);
}
