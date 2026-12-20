#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "profiles/ProfileLoader.h"
#include "profiles/ProfileMapper.h"
#include "routing/ParameterTargets.h"

using namespace cartucho;

namespace {

// Perfil fictício com a mesma forma do AMW P49 V2 para estes testes: knob relativo, faders e botões.
constexpr const char *kP49 = R"JSON({
  "schema": "cartucho.profile/1", "id": "amw-p49-v2", "name": "AMW P49 V2 (teste)",
  "match": {"portNameContains": ["P49"], "identity": null},
  "keys": {"count": 49, "lowestNote": 36, "channel": 1},
  "controls": [
    {"id": "knob1", "kind": "knob", "index": 0, "msg": "cc", "channel": 1, "number": 21, "mode": "relative-twos"},
    {"id": "fader1", "kind": "fader", "index": 0, "msg": "cc", "channel": 1, "number": 20, "mode": "absolute"},
    {"id": "fader2", "kind": "fader", "index": 1, "msg": "cc", "channel": 1, "number": 22, "mode": "absolute"},
    {"id": "fader3", "kind": "fader", "index": 2, "msg": "cc", "channel": 1, "number": 23, "mode": "absolute"},
    {"id": "botao1", "kind": "button", "index": 0, "msg": "cc", "channel": 1, "number": 30},
    {"id": "botao2", "kind": "button", "index": 1, "msg": "cc", "channel": 1, "number": 31}
  ],
  "feedback": null
})JSON";

Profile p49() {
    Profile p;
    REQUIRE(ProfileLoader::parse(kP49, p).wasOk());
    return p;
}

// Registra o último valor publicado para o Mixer.
struct Gravador final : ParameterSink {
    float volume[9]{};
    float pan[9]{};
    float reverb[9]{};
    bool muted[9]{};
    int proximas = 0;
    float initialVolume = 0.0f;

    void setTrackVolume(int track, float value) override { volume[track] = value; }
    float getTrackVolume(int) const override { return initialVolume; }
    void setTrackPan(int track, float value) override { pan[track] = value; }
    void setTrackMuted(int track, bool value) override { muted[track] = value; }
    void setTrackReverbSend(int track, float value) override { reverb[track] = value; }
    void requestNextSong() override { ++proximas; }
};

// Mensagem de controle de 3 bytes como sai do MidiHub.
RawMidi cc(uint8_t number, uint8_t value) {
    RawMidi raw;
    raw.device = 0;
    raw.bytes = {0xB0, number, value};
    raw.size = 3;
    return raw;
}

// Aplica uma mensagem CC pelo perfil e pelos alvos, como o caminho real da thread de áudio.
void tocar(ProfileMapper &mapper, ParameterTargets &alvos, ParameterSink &sink, uint8_t number,
           uint8_t value) {
    ControlEvent event{};
    REQUIRE(mapper.map(cc(number, value), event));
    alvos.handle(event, sink);
}

juce::Result montar(ParameterTargets &alvos, const std::vector<ControlBinding> &controles) {
    const Profile profile = p49();
    const std::map<juce::String, const Profile *> perfis{{"amw-p49-v2", &profile}};
    const std::map<juce::String, uint16_t> dispositivos{{"amw-p49-v2", 0}};
    return alvos.build(controles, perfis, dispositivos);
}

} // namespace

TEST_CASE("alvos de parâmetro aceitam as formas do contrato e rejeitam o resto", "[F8.2]") {
    struct Caso {
        const char *texto;
        ParamTarget alvo;
        int pista;
        bool valido;
    };
    const std::vector<Caso> casos = {
        {"track.1.volume", ParamTarget::TrackVolume, 1, true},
        {"track.8.pan", ParamTarget::TrackPan, 8, true},
        {"track.3.mute", ParamTarget::TrackMute, 3, true},
        {"track.5.send.reverb", ParamTarget::TrackReverbSend, 5, true},
        {"setlist.next", ParamTarget::SetlistNext, 0, true},
        {"track.0.volume", ParamTarget::TrackVolume, 0, false},
        {"track.9.volume", ParamTarget::TrackVolume, 9, false},
        {"track.1.gain", ParamTarget::TrackVolume, 1, false},
        {"track.1.send.delay", ParamTarget::TrackVolume, 1, false},
        {"pads.key", ParamTarget::TrackVolume, 0, false},
        {"master.volume", ParamTarget::TrackVolume, 0, false},
    };
    for (const auto &caso : casos) {
        CAPTURE(caso.texto);
        ParamSpec spec;
        const auto r = ParameterTargets::parseTarget(caso.texto, spec);
        CHECK(r.wasOk() == caso.valido);
        if (caso.valido) {
            CHECK(spec.target == caso.alvo);
            CHECK(spec.track == caso.pista);
        }
    }
}

TEST_CASE("knob 1 do P49 leva o volume da pista 1 de 0 a 1 pelo MIDI bruto", "[F8.2]") {
    const Profile profile = p49();
    ProfileMapper mapper(profile, 0);
    ParameterTargets alvos;
    REQUIRE(montar(alvos, {{"amw-p49-v2", "knob1", "track.1.volume"}}).wasOk());
    Gravador sink;

    // Giro de 1 detente por mensagem (CC 1 = +1/64, como o modo relative-twos entrega).
    tocar(mapper, alvos, sink, 21, 1);
    CHECK(sink.volume[1] == Catch::Approx(1.0f / 64.0f));

    float anterior = sink.volume[1];
    for (int i = 1; i < 64; ++i) {
        tocar(mapper, alvos, sink, 21, 1);
        CHECK(sink.volume[1] >= anterior);
        anterior = sink.volume[1];
    }
    CHECK(sink.volume[1] == Catch::Approx(1.0f));

    // Mais giro não passa de 1; giro para trás volta.
    tocar(mapper, alvos, sink, 21, 1);
    CHECK(sink.volume[1] == Catch::Approx(1.0f));
    tocar(mapper, alvos, sink, 21, 127); // -1 detente
    CHECK(sink.volume[1] == Catch::Approx(1.0f - 1.0f / 64.0f));
}

TEST_CASE("knob relativo parte do volume atual da pista", "[F8.2]") {
    ParameterTargets targets;
    REQUIRE(montar(targets, {{"amw-p49-v2", "knob1", "track.1.volume"}}).wasOk());
    auto profile = p49();
    ProfileMapper mapper(profile, 0);
    Gravador sink;
    sink.initialVolume = 0.70f;
    tocar(mapper, targets, sink, 21, 1);
    CHECK(sink.volume[1] == Catch::Approx(0.70f + 1.0f / 64.0f));
}

TEST_CASE("knob relativo não passa de 0 quando gira para trás", "[F8.2]") {
    const Profile profile = p49();
    ProfileMapper mapper(profile, 0);
    ParameterTargets alvos;
    REQUIRE(montar(alvos, {{"amw-p49-v2", "knob1", "track.1.volume"}}).wasOk());
    Gravador sink;

    for (int i = 0; i < 5; ++i)
        tocar(mapper, alvos, sink, 21, 127);
    CHECK(sink.volume[1] == Catch::Approx(0.0f));
}

TEST_CASE("fader absoluto escreve pan e envio de reverb", "[F8.2]") {
    const Profile profile = p49();
    ProfileMapper mapper(profile, 0);
    ParameterTargets alvos;
    REQUIRE(montar(alvos,
                   {
                       {"amw-p49-v2", "fader1", "track.2.pan"},
                       {"amw-p49-v2", "fader2", "track.2.send.reverb"},
                   })
                .wasOk());
    Gravador sink;

    tocar(mapper, alvos, sink, 20, 127);
    CHECK(sink.pan[2] == Catch::Approx(1.0f));
    tocar(mapper, alvos, sink, 20, 0);
    CHECK(sink.pan[2] == Catch::Approx(-1.0f));

    tocar(mapper, alvos, sink, 22, 64);
    CHECK(sink.reverb[2] == Catch::Approx(64.0f / 127.0f));

    tocar(mapper, alvos, sink, 23, 0);
}

TEST_CASE("botão de mute alterna só na borda de subida", "[F8.2]") {
    const Profile profile = p49();
    ProfileMapper mapper(profile, 0);
    ParameterTargets alvos;
    REQUIRE(montar(alvos, {{"amw-p49-v2", "botao1", "track.4.mute"}}).wasOk());
    Gravador sink;

    tocar(mapper, alvos, sink, 30, 127); // aperta: muda
    CHECK(sink.muted[4]);
    tocar(mapper, alvos, sink, 30, 127); // repetição enquanto segura: não muda
    CHECK(sink.muted[4]);
    tocar(mapper, alvos, sink, 30, 0); // solta: não muda
    CHECK(sink.muted[4]);
    tocar(mapper, alvos, sink, 30, 127); // aperta de novo: desmuta
    CHECK_FALSE(sink.muted[4]);
}

TEST_CASE("setlist.next avança uma música por aperto de botão", "[F8.2]") {
    const Profile profile = p49();
    ProfileMapper mapper(profile, 0);
    ParameterTargets alvos;
    REQUIRE(montar(alvos, {{"amw-p49-v2", "botao2", "setlist.next"}}).wasOk());
    Gravador sink;

    tocar(mapper, alvos, sink, 31, 127);
    tocar(mapper, alvos, sink, 31, 127);
    tocar(mapper, alvos, sink, 31, 0);
    CHECK(sink.proximas == 1);
    tocar(mapper, alvos, sink, 31, 127);
    CHECK(sink.proximas == 2);
}

TEST_CASE("controle de dispositivo desconectado é ignorado e controle inexistente gera erro", "[F8.2]") {
    const Profile profile = p49();
    ParameterTargets alvos;
    const std::map<juce::String, const Profile *> perfis{{"amw-p49-v2", &profile}};

    // Sem o P49 publicado: nenhum vínculo fica ativo.
    REQUIRE(alvos.build({{"amw-p49-v2", "knob1", "track.1.volume"}}, perfis, {}).wasOk());
    CHECK(alvos.size() == 0);

    // Controle que não existe no perfil é erro.
    const auto r = montar(alvos, {{"amw-p49-v2", "knob9", "track.1.volume"}});
    CHECK(r.failed());
    CHECK(r.getErrorMessage().contains("knob9"));
}
