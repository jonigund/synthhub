// Afinação contínua (setPitchBend) e corte por tecla (killNote) em todas as vozes.
// Bend: ±12 semitons dobra e divide a frequência (tolerância 5 cents); a troca é suavizada e sem
// estalo; nota iniciada com bend ativo já entra afinada; killNote corta sem cauda.

#include "../../../src/dsp/voices/ClavinetVoice.h"
#include "../../../src/dsp/voices/ElectricPianoVoice.h"
#include "../../../src/dsp/voices/ModalVoice.h"
#include "../../../src/dsp/voices/OrganVoice.h"
#include "../../../src/dsp/voices/PadVoice.h"
#include "../../../src/dsp/voices/PianoVoice.h"
#include "../../../src/dsp/voices/PluckVoice.h"
#include "../../../src/dsp/voices/StringsVoice.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

using namespace cartucho::dsp::voices;

namespace {

constexpr double kSr = 48000.0;
constexpr double kPi = 3.14159265358979323846;

// Renderiza `sec` segundos do canal esquerdo em blocos de 256 amostras.
template <typename Voice> std::vector<float> render(Voice &v, double sec) {
    const std::size_t n = static_cast<std::size_t>(sec * kSr);
    std::vector<float> out(n);
    std::vector<float> R(256);
    for (std::size_t i = 0; i < n; i += 256) {
        const std::size_t m = std::min<std::size_t>(256, n - i);
        std::vector<float> L(256, 0.0f);
        std::fill(R.begin(), R.end(), 0.0f);
        v.process(L.data(), R.data(), static_cast<int>(m));
        std::copy(L.begin(), L.begin() + static_cast<std::ptrdiff_t>(m),
                  out.begin() + static_cast<std::ptrdiff_t>(i));
    }
    return out;
}

// Magnitude de um tom por Goertzel (normalizada pelo comprimento).
double toneMagnitude(const std::vector<float> &x, double f) {
    const double w = 2.0 * kPi * f / kSr;
    const double c = 2.0 * std::cos(w);
    double s1 = 0.0, s2 = 0.0;
    for (float v : x) {
        const double s0 = v + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / static_cast<double>(x.size());
}

// Frequência de pico perto de `expected` (varredura de ±50 cents em passos de 0,5 cent).
double peakHz(const std::vector<float> &x, double expected) {
    double best = expected;
    double bestMag = -1.0;
    for (double c = -50.0; c <= 50.0; c += 0.5) {
        const double f = expected * std::exp2(c / 1200.0);
        const double m = toneMagnitude(x, f);
        if (m > bestMag) {
            bestMag = m;
            best = f;
        }
    }
    return best;
}

double centsBetween(double f, double target) { return 1200.0 * std::log2(f / target); }

// Energia total de uma janela.
double energy(const std::vector<float> &x) {
    double e = 0.0;
    for (float s : x)
        e += static_cast<double>(s) * s;
    return e;
}

// Mede a afinação na janela de `sec` segundos. Janela silenciosa falha o teste (não há tom para medir).
template <typename Voice> double measuredHz(Voice &v, double expected, double sec = 0.2) {
    const auto x = render(v, sec);
    double energy = 0.0;
    for (float s : x)
        energy += static_cast<double>(s) * s;
    INFO("rms=" << std::sqrt(energy / static_cast<double>(x.size())));
    REQUIRE(energy > 1.0e-8);
    return peakHz(x, expected);
}

// Critério: a voz dobrada (ou dividida) tem de soar como uma nota nova iniciada na altura-alvo, na
// mesma idade. Assim o bend é comparado com start() na mesma frequência, e o viés de timbre por
// altura (FM com índice decaindo, parciais) aparece nos dois lados e não entra na diferença.
template <typename Voice, typename Setup>
void requireBendStep(const char *tag, Voice &fresh, Voice &bent, Setup setup, float semitones) {
    INFO(tag << " bend=" << semitones);
    fresh.prepare(kSr);
    bent.prepare(kSr);
    setup(fresh);
    setup(bent);
    const int target = 69 + static_cast<int>(std::lround(semitones));
    // Bend só depois de 0,6 s: o índice FM do ataque já decaiu e o pico espectral é estável.
    // As duas notas começam juntas, então têm a mesma idade na janela medida.
    fresh.noteOn(target, 100);
    bent.noteOn(69, 100);
    render(fresh, 0.6);
    render(bent, 0.6);
    bent.setPitchBend(semitones);
    render(fresh, 0.25);
    render(bent, 0.25);
    const auto xr = render(fresh, 0.2);
    const auto xb = render(bent, 0.2);
    const double target_hz = 440.0 * std::exp2((target - 69) / 12.0);
    const double fr = peakHz(xr, target_hz);
    const double fb = peakHz(xb, target_hz);
    const double diff = centsBetween(fb, fr);
    INFO("bend cents=" << diff << " alvo=" << target_hz << " Hz");
    REQUIRE(energy(xr) > 1.0e-8);
    REQUIRE(energy(xb) > 1.0e-8);
    REQUIRE(std::fabs(diff) <= 5.0);
}

// Três passos (+12, −12, 0), cada um com par novo: referência e voz com bend.
template <typename Voice, typename Setup> void requireBendAndKill(const char *name, Setup setup) {
    for (float st : {12.0f, -12.0f, 0.0f}) {
        Voice fresh;
        Voice bent;
        requireBendStep(name, fresh, bent, setup, st);
    }
}

template <typename Voice, typename Setup> void requireSmoothBend(const char *name, Voice &v, Setup setup) {
    INFO(name);
    v.prepare(kSr);
    setup(v);
    v.noteOn(69, 100);
    auto before = render(v, 0.5);
    double maxStep0 = 0.0;
    for (std::size_t i = before.size() - 9600; i + 1 < before.size(); ++i)
        maxStep0 = std::max(maxStep0, std::fabs(static_cast<double>(before[i + 1]) - before[i]));
    v.setPitchBend(12.0f);
    auto during = render(v, 0.5);
    double maxStep1 = 0.0;
    for (std::size_t i = 0; i + 1 < during.size(); ++i)
        maxStep1 = std::max(maxStep1, std::fabs(static_cast<double>(during[i + 1]) - during[i]));
    INFO("passo antes=" << maxStep0 << " durante=" << maxStep1);
    // Um estalo é um salto da ordem da amplitude; uma troca suave só dobra a derivada (+12 st).
    REQUIRE(maxStep1 <= 3.0 * maxStep0 + 1.0e-3);
}

} // namespace

TEST_CASE("Afinação: ±12 semitons em todas as vozes (tolerância 5 cents)", "[dsp][voices][bend]") {
    {
        requireBendAndKill<PianoVoice>("piano", [](PianoVoice &) {});
    }
    {
        requireBendAndKill<ElectricPianoVoice>("rhodes", [](ElectricPianoVoice &) {});
    }
    {
        requireBendAndKill<ClavinetVoice>("clavinete", [](ClavinetVoice &) {});
    }
    {
        requireBendAndKill<ModalVoice>("modal", [](ModalVoice &m) { m.setParam(ModalParam::Timbre, 0.0f); });
    }
    {
        requireBendAndKill<PluckVoice>("pluck", [](PluckVoice &p) { p.setParam(PluckParam::Timbre, 0.0f); });
    }
    {
        requireBendAndKill<PadVoice>("pad", [](PadVoice &p) {
            p.setParam(PadParam::Attack, 0.0f);
            p.setParam(PadParam::Detune, 0.0f);
        });
    }
    {
        requireBendAndKill<StringsVoice>("cordas", [](StringsVoice &s) {
            s.setParam(StringsParam::Attack, 0.0f);
            s.setParam(StringsParam::Detune, 0.0f);
            s.setParam(StringsParam::Chorus, 0.0f);
        });
    }
    {
        requireBendAndKill<OrganVoice>("órgão", [](OrganVoice &o) {
            o.setParam(OrganParam::Draw8, 1.0f);
            o.setParam(OrganParam::Leslie, 0.0f);
        });
    }
}

TEST_CASE("Afinação: a troca de bend é suave (sem estalo) em todas as vozes", "[dsp][voices][bend]") {
    {
        PianoVoice v;
        requireSmoothBend("piano", v, [](PianoVoice &) {});
    }
    {
        ElectricPianoVoice v;
        requireSmoothBend("rhodes", v, [](ElectricPianoVoice &) {});
    }
    {
        ClavinetVoice v;
        requireSmoothBend("clavinete", v, [](ClavinetVoice &) {});
    }
    {
        ModalVoice v;
        requireSmoothBend("modal", v, [](ModalVoice &m) { m.setParam(ModalParam::Timbre, 0.0f); });
    }
    {
        PluckVoice v;
        requireSmoothBend("pluck", v, [](PluckVoice &p) { p.setParam(PluckParam::Timbre, 0.0f); });
    }
    {
        PadVoice v;
        requireSmoothBend("pad", v, [](PadVoice &p) { p.setParam(PadParam::Attack, 0.0f); });
    }
    {
        StringsVoice v;
        requireSmoothBend("cordas", v, [](StringsVoice &s) { s.setParam(StringsParam::Attack, 0.0f); });
    }
    {
        OrganVoice v;
        requireSmoothBend("órgão", v, [](OrganVoice &o) { o.setParam(OrganParam::Draw8, 1.0f); });
    }
}

TEST_CASE("Afinação: nota iniciada com bend ativo entra afinada; faixa limitada a ±24",
          "[dsp][voices][bend]") {
    PadVoice v;
    v.prepare(kSr);
    v.setParam(PadParam::Attack, 0.0f);
    v.setParam(PadParam::Detune, 0.0f);
    v.setPitchBend(12.0f);
    render(v, 0.3);
    v.noteOn(69, 100);
    render(v, 0.4);
    const double hz = measuredHz(v, 880.0);
    INFO("cents=" << centsBetween(hz, 880.0));
    REQUIRE(std::fabs(centsBetween(hz, 880.0)) <= 5.0);

    // 100 st é limitado a 24: 4x = 1760 Hz.
    v.setPitchBend(100.0f);
    render(v, 0.3);
    const double clamped = measuredHz(v, 1760.0);
    INFO("clamp cents=" << centsBetween(clamped, 1760.0));
    REQUIRE(std::fabs(centsBetween(clamped, 1760.0)) <= 5.0);
}

TEST_CASE("killNote corta a nota com a tecla na hora, sem cauda", "[dsp][voices][kill]") {
    PianoVoice piano;
    piano.prepare(kSr);
    piano.noteOn(60, 100);
    render(piano, 0.2);
    piano.killNote(60);
    const auto after = render(piano, 0.05);
    for (float s : after)
        REQUIRE(s == 0.0f);

    OrganVoice organ;
    organ.prepare(kSr);
    organ.noteOn(60, 100);
    organ.noteOn(64, 100);
    render(organ, 0.2);
    organ.killNote(60);
    // Só a tecla 60 sai: a 64 continua soando.
    const auto rest = render(organ, 0.1);
    double energy = 0.0;
    for (float s : rest)
        energy += static_cast<double>(s) * s;
    REQUIRE(energy > 0.0);
}
