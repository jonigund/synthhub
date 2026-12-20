// Aliasing das vozes harmônicas, pelo mesmo método do oscilador padrão (tests/dsp/OscillatorsTest.cpp):
// janela Blackman-Harris de 2^16 amostras, componentes não harmônicas até 15 kHz, notas MIDI 24 a 108,
// velocity 127. Limite: -70 dBFS absolutos (seno de amplitude 1 = 0 dB), como em src/dsp.
//
// Escopo: famílias com espectro harmônico conhecido (pad, cordas, órgão, clavinete). Piano, Rhodes,
// modal e pluck têm parciais inarmônicos de propósito; este método não separa parcial inarmônico de
// alias, então esses timbres não são medidos aqui.
//
// Desafinação, vibrato, coro e Leslie são zerados no teste: o espalhamento deles não é alias e
// aparece como componente não harmônica. Os timbres são medidos com os osciladores de src/dsp.

#include "../../../src/dsp/voices/ClavinetVoice.h"
#include "../../../src/dsp/voices/OrganVoice.h"
#include "../../../src/dsp/voices/PadVoice.h"
#include "../../../src/dsp/voices/StringsVoice.h"
#include "../SignalTestUtil.h"
#include "VoiceMeasure.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace cartucho::dsp::voices;
using dsptest::midiNoteHz;

namespace {

using voicemeasure::combAliasDb;
using voicemeasure::kSr;
using voicemeasure::steadyWindow;

constexpr double kLimitDb = -70.0;

template <typename Voice, typename Setup>
double aliasForNote(Voice &v, int note, double combScale, Setup setup) {
    v.prepare(kSr);
    setup(v);
    v.noteOn(note, 127);
    const auto x = steadyWindow([&v](float *l, float *r, int m) { v.process(l, r, m); }, kSr);
    return combAliasDb(x, midiNoteHz(note) * combScale, kSr);
}

} // namespace

TEST_CASE("Vozes harmônicas: aliasing abaixo de -70 dBFS em MIDI 24-108 (velocity 127)",
          "[dsp][voices][alias]") {
    for (int note = 24; note <= 108; ++note) {
        INFO("nota=" << note);
        {
            PadVoice v;
            const double a = aliasForNote(v, note, 1.0, [](PadVoice &p) {
                p.setParam(PadParam::Model, 0.0f);  // Warm
                p.setParam(PadParam::Detune, 0.0f); // sem espalhamento
                p.setParam(PadParam::Cutoff, 1.0f);
                p.setParam(PadParam::Attack, 0.0f); // rampa curta; a janela fica em regime
            });
            INFO("pad warm alias=" << a);
            REQUIRE(a < kLimitDb);
        }
        {
            PadVoice v;
            const double a = aliasForNote(v, note, 1.0, [](PadVoice &p) {
                p.setParam(PadParam::Model, 1.0f); // Glass (senoides harmônicas)
                p.setParam(PadParam::Detune, 0.0f);
                p.setParam(PadParam::Attack, 0.0f);
            });
            INFO("pad glass alias=" << a);
            REQUIRE(a < kLimitDb);
        }
        {
            StringsVoice v;
            const double a = aliasForNote(v, note, 1.0, [](StringsVoice &s) {
                s.setParam(StringsParam::Model, 0.0f);  // Ensemble
                s.setParam(StringsParam::Detune, 0.0f); // sem vibrato nem espalhamento
                s.setParam(StringsParam::Chorus, 0.0f);
                s.setParam(StringsParam::Attack, 0.0f);
            });
            INFO("cordas ensemble alias=" << a);
            REQUIRE(a < kLimitDb);
        }
        {
            StringsVoice v;
            const double a = aliasForNote(v, note, 1.0, [](StringsVoice &s) {
                s.setParam(StringsParam::Model, 1.0f); // Choir
                s.setParam(StringsParam::Detune, 0.0f);
                s.setParam(StringsParam::Attack, 0.0f);
            });
            INFO("cordas coro alias=" << a);
            REQUIRE(a < kLimitDb);
        }
        {
            OrganVoice v;
            const double a =
                aliasForNote(v, note, 0.5, [](OrganVoice &o) { o.setParam(OrganParam::Leslie, 0.0f); });
            INFO("organo alias=" << a);
            REQUIRE(a < kLimitDb);
        }
        {
            ClavinetVoice v;
            const double a = aliasForNote(v, note, 1.0, [](ClavinetVoice &) {});
            INFO("clavinete alias=" << a);
            REQUIRE(a < kLimitDb);
        }
    }
}
