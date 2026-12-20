#include <catch2/catch_test_macros.hpp>

#include "profiles/ProfileLoader.h"

using namespace cartucho;

namespace {

// Os fixtures ficam em tests/fixtures/profiles, ao lado de tests/ (caminho pelo arquivo deste teste).
juce::File fixture(const char *name) {
    return juce::File(__FILE__)
        .getParentDirectory()
        .getParentDirectory()
        .getChildFile("fixtures/profiles")
        .getChildFile(name);
}

juce::Result loadFixture(const char *name, Profile &out) {
    return ProfileLoader::loadFile(fixture(name), out);
}

} // namespace

TEST_CASE("Perfil válido carrega com todos os campos", "[F4.1]") {
    Profile p;
    auto result = loadFixture("perfil-valido.json", p);
    REQUIRE(result.wasOk());

    REQUIRE(p.id == "teste-controlador");
    REQUIRE(p.name == "Controlador de teste");
    REQUIRE(p.match.portNameContains.size() == 1);
    REQUIRE(p.match.portNameContains[0] == "Teste");
    REQUIRE_FALSE(p.match.identity.has_value());
    REQUIRE(p.keys.count == 37);
    REQUIRE(p.keys.lowestNote == 48);
    REQUIRE(p.keys.channel == 1);

    REQUIRE(p.controls.size() == 5);
    REQUIRE(p.controls[0].id == "pad1");
    REQUIRE(p.controls[0].kind == ControlKind::Pad);
    REQUIRE(p.controls[0].msg == ProfileMsg::Note);
    REQUIRE(p.controls[0].channel == 10);
    REQUIRE(p.controls[0].number == 36);
    REQUIRE(p.controls[2].kind == ControlKind::Knob);
    REQUIRE(p.controls[2].mode == ControlMode::RelativeTwos);
    REQUIRE(p.controls[3].mode == ControlMode::Absolute); // botão sem "mode" usa o padrão
    REQUIRE(p.controls[4].kind == ControlKind::PitchWheel);
    REQUIRE(p.controls[4].msg == ProfileMsg::PitchBend);
}

TEST_CASE("Perfil com schema diferente de cartucho.profile/1 é recusado", "[F4.1]") {
    const auto text = juce::String(R"({"schema": "outro/1", "id": "x", "name": "x",
        "match": {"portNameContains": []}, "keys": {"count": 37, "lowestNote": 48, "channel": 1},
        "controls": []})");
    Profile p;
    auto result = ProfileLoader::parse(text, p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("cartucho.profile/1"));
}

TEST_CASE("Campo obrigatório faltando gera erro claro em português", "[F4.1]") {
    Profile p;
    auto result = loadFixture("perfil-campo-faltando.json", p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains(juce::String::fromUTF8("Campo obrigatório ausente")));
    REQUIRE(result.getErrorMessage().contains("controls[0].number"));
}

TEST_CASE("Tipo de controle desconhecido gera erro com a lista de tipos aceitos", "[F4.1]") {
    Profile p;
    auto result = loadFixture("perfil-kind-desconhecido.json", p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("knobb"));
    REQUIRE(result.getErrorMessage().contains("controls[0].kind"));
}

TEST_CASE("Número acima de 127 gera erro", "[F4.1]") {
    Profile p;
    auto result = loadFixture("perfil-numero-128.json", p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("controls[0].number"));
    REQUIRE(result.getErrorMessage().contains("127"));
    REQUIRE(result.getErrorMessage().contains("128"));
}

TEST_CASE("Canal 0 gera erro", "[F4.1]") {
    Profile p;
    auto result = loadFixture("perfil-canal-0.json", p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("controls[0].channel"));
    REQUIRE(result.getErrorMessage().contains("entre 1 e 16"));
}

TEST_CASE("Id de controle repetido no perfil gera erro", "[F4.1]") {
    Profile p;
    auto result = loadFixture("perfil-id-repetido.json", p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("Id de controle repetido"));
    REQUIRE(result.getErrorMessage().contains("knob1"));
}

TEST_CASE("Pitch bend dispensa número e falha sem canal", "[F4.1]") {
    const auto semNumero = juce::String(R"({"schema": "cartucho.profile/1", "id": "x", "name": "x",
        "match": {"portNameContains": []}, "keys": {"count": 37, "lowestNote": 48, "channel": 1},
        "controls": [{"id": "roda", "kind": "pitchWheel", "index": 0, "msg": "pitchbend", "channel": 1}]})");
    Profile ok;
    REQUIRE(ProfileLoader::parse(semNumero, ok).wasOk());
    REQUIRE(ok.controls[0].msg == ProfileMsg::PitchBend);

    const auto semCanal = juce::String(R"({"schema": "cartucho.profile/1", "id": "x", "name": "x",
        "match": {"portNameContains": []}, "keys": {"count": 37, "lowestNote": 48, "channel": 1},
        "controls": [{"id": "roda", "kind": "pitchWheel", "index": 0, "msg": "pitchbend"}]})");
    Profile bad;
    auto result = ProfileLoader::parse(semCanal, bad);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("controls[0].channel"));
}

TEST_CASE("JSON malformado é recusado com mensagem", "[F4.1]") {
    Profile p;
    auto result = ProfileLoader::parse(juce::String("{ isto não é json"), p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("JSON"));
}

TEST_CASE("Arquivo inexistente é recusado", "[F4.1]") {
    Profile p;
    auto result = ProfileLoader::loadFile(fixture("nao-existe.json"), p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains(juce::String::fromUTF8("não encontrado")));
}

TEST_CASE("Controle 14 bits com número acima de 31 é recusado", "[F4.1]") {
    const auto text = juce::String(R"({"schema": "cartucho.profile/1", "id": "x", "name": "x",
        "match": {"portNameContains": []}, "keys": {"count": 37, "lowestNote": 48, "channel": 1},
        "controls": [{"id": "f", "kind": "fader", "index": 0, "msg": "cc", "channel": 1, "number": 40,
                      "mode": "14bit"}]})");
    Profile p;
    auto result = ProfileLoader::parse(text, p);
    REQUIRE(result.failed());
    REQUIRE(result.getErrorMessage().contains("controls[0].number"));
    REQUIRE(result.getErrorMessage().contains("31"));
}

TEST_CASE("Controlador só de pads aceita keys.count igual a 0", "[F4.1]") {
    const auto text = juce::String(R"({"schema": "cartucho.profile/1", "id": "x", "name": "x",
        "match": {"portNameContains": []}, "keys": {"count": 0, "lowestNote": 48, "channel": 1},
        "controls": []})");
    Profile p;
    REQUIRE(ProfileLoader::parse(text, p).wasOk());
    REQUIRE(p.keys.count == 0);
}
