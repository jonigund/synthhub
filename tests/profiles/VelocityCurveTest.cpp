#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "VelocityCurve.h"
#include "midi/RawMidi.h"
#include "profiles/ProfileMapper.h"

using namespace cartucho;

namespace {
// Restaura a curva linear ao sair, para não afetar os outros testes do mesmo executável.
struct CurveGuard {
    ~CurveGuard() { VelocityCurve::set(VelocityCurve::presetSettings(VelocityCurve::Preset::Linear)); }
};

Profile perfil() {
    Profile p;
    p.id = "curva";
    p.keys.count = 37;
    p.keys.lowestNote = 48;
    p.keys.channel = 1;
    ProfileControl pad;
    pad.id = "pad1";
    pad.kind = ControlKind::Pad;
    pad.index = 0;
    pad.msg = ProfileMsg::Note;
    pad.channel = 10;
    pad.number = 36;
    p.controls.push_back(pad);
    return p;
}

RawMidi noteOn(uint8_t channel, uint8_t note, uint8_t velocity) {
    RawMidi raw;
    raw.bytes = {static_cast<uint8_t>(0x90 | (channel - 1)), note, velocity};
    raw.size = 3;
    return raw;
}
} // namespace

TEST_CASE("Curva de velocidade: presets são monótonos, cobrem 0..1 e soltar continua zero", "[velocity]") {
    for (int i = 0; i < VelocityCurve::kPresetCount; ++i) {
        const auto preset = static_cast<VelocityCurve::Preset>(i);
        const auto s = preset == VelocityCurve::Preset::Calibrada ? VelocityCurve::calibrated(0.2f, 0.8f)
                                                                  : VelocityCurve::presetSettings(preset);
        CHECK(VelocityCurve::evaluate(s, 0.0f) == 0.0f);
        float previous = 0.0f;
        for (int v = 1; v <= 127; ++v) {
            const float out = VelocityCurve::evaluate(s, v / 127.0f);
            CHECK(out > 0.0f); // nota tocada nunca vira silêncio
            CHECK(out <= 1.0f);
            if (preset != VelocityCurve::Preset::Fixa)
                CHECK(out >= previous);
            previous = out;
        }
        if (preset != VelocityCurve::Preset::Fixa)
            CHECK(VelocityCurve::evaluate(s, 1.0f) == Catch::Approx(1.0f));
    }
}

TEST_CASE("Curva de velocidade: SMK-37 e Leve facilitam o forte; Firme pede mais força", "[velocity]") {
    using P = VelocityCurve::Preset;
    const float mid = 64.0f / 127.0f;
    const float linear = VelocityCurve::evaluate(VelocityCurve::presetSettings(P::Linear), mid);
    CHECK(VelocityCurve::evaluate(VelocityCurve::presetSettings(P::Smk37), mid) > linear);
    CHECK(VelocityCurve::evaluate(VelocityCurve::presetSettings(P::Leve), mid) > linear);
    CHECK(VelocityCurve::evaluate(VelocityCurve::presetSettings(P::Firme), mid) < linear);
    CHECK(VelocityCurve::evaluate(VelocityCurve::presetSettings(P::Smk37), 0.9f) == Catch::Approx(1.0f));
}

TEST_CASE("Curva de velocidade: calibração leva o toque do usuário à faixa inteira", "[velocity]") {
    const auto s = VelocityCurve::calibrated(30.0f / 127.0f, 100.0f / 127.0f);
    CHECK(VelocityCurve::evaluate(s, 30.0f / 127.0f) < 0.1f);
    CHECK(VelocityCurve::evaluate(s, 100.0f / 127.0f) == Catch::Approx(1.0f));
}

TEST_CASE("Curva de velocidade é salva e recarregada; sem arquivo vira SMK-37", "[velocity]") {
    CurveGuard guard;
    const auto folder = juce::File::createTempFile("curva");
    folder.createDirectory();
    VelocityCurve::load(folder);
    CHECK(VelocityCurve::current().preset == VelocityCurve::Preset::Smk37);
    VelocityCurve::set(VelocityCurve::calibrated(0.25f, 0.75f));
    REQUIRE(VelocityCurve::save(folder));
    VelocityCurve::set(VelocityCurve::presetSettings(VelocityCurve::Preset::Linear));
    VelocityCurve::load(folder);
    const auto s = VelocityCurve::current();
    CHECK(s.preset == VelocityCurve::Preset::Calibrada);
    CHECK(s.high == Catch::Approx(0.75f));
    folder.deleteRecursively();
}

TEST_CASE("Mapeador aplica a curva só às teclas (pads e soltura intactos)", "[velocity]") {
    CurveGuard guard;
    ProfileMapper mapper(perfil(), 0);
    VelocityCurve::set(VelocityCurve::presetSettings(VelocityCurve::Preset::Firme));
    ControlEvent key{};
    REQUIRE(mapper.map(noteOn(1, 60, 64), key));
    CHECK(key.kind == ControlKind::Key);
    CHECK(key.value == Catch::Approx(VelocityCurve::apply(64.0f / 127.0f)));
    CHECK(key.value < 64.0f / 127.0f);
    ControlEvent pad{};
    REQUIRE(mapper.map(noteOn(10, 36, 64), pad));
    CHECK(pad.kind == ControlKind::Pad);
    CHECK(pad.value == Catch::Approx(64.0f / 127.0f));
    ControlEvent release{};
    REQUIRE(mapper.map(noteOn(1, 60, 0), release));
    CHECK(release.value == 0.0f);
}

TEST_CASE("Calibração pelo toque grava o mais leve e o mais forte e vira o preset Calibrada", "[velocity]") {
    CurveGuard guard;
    VelocityCurve::startRecording();
    for (float v : {0.3f, 0.5f, 0.25f, 0.8f, 0.6f, 0.4f, 0.7f})
        VelocityCurve::apply(v);
    REQUIRE(VelocityCurve::recording().notes == 7);
    REQUIRE(VelocityCurve::stopRecording());
    const auto s = VelocityCurve::current();
    CHECK(s.preset == VelocityCurve::Preset::Calibrada);
    CHECK(VelocityCurve::apply(0.8f) == Catch::Approx(1.0f));
    CHECK_FALSE(VelocityCurve::isRecording());
    VelocityCurve::startRecording();
    VelocityCurve::apply(0.5f);
    CHECK_FALSE(VelocityCurve::stopRecording()); // poucas notas: mantém a curva anterior
    CHECK(VelocityCurve::current().preset == VelocityCurve::Preset::Calibrada);
}
