#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "profiles/LearnSession.h"
#include "profiles/ProfileLoader.h"

using namespace cartucho;

namespace {

// Mensagens como saem do MidiHub: 3 bytes, canal de 1 a 16 no nibble baixo do status.
RawMidi msgNota(uint8_t canal, uint8_t nota, uint8_t velocidade) {
    RawMidi r;
    r.bytes = {static_cast<uint8_t>(0x90 | (canal - 1)), nota, velocidade};
    r.size = 3;
    return r;
}

RawMidi msgCc(uint8_t canal, uint8_t numero, uint8_t valor) {
    RawMidi r;
    r.bytes = {static_cast<uint8_t>(0xB0 | (canal - 1)), numero, valor};
    r.size = 3;
    return r;
}

// Sessão já no passo de knobs (pula teclas, pads e faders).
LearnSession ateKnobs() {
    LearnSession s("teste-knobs", "Knobs de teste", "Teste MIDI");
    REQUIRE(s.nextStep(true).wasOk());
    REQUIRE(s.nextStep(true).wasOk());
    REQUIRE(s.nextStep(true).wasOk());
    REQUIRE(s.step() == LearnSession::Step::Knobs);
    return s;
}

const ProfileControl *controle(const Profile &p, const char *id) {
    for (const auto &c : p.controls) {
        if (c.id == id)
            return &c;
    }
    return nullptr;
}

} // namespace

TEST_CASE("roteiro de mensagens gera o perfil esperado e o grava como cartucho.profile/1", "[F4.6]") {
    LearnSession sessao("m-teste-learn", "Controlador de teste", "Teste MIDI");

    // Teclas: a mais grave (48), a mais aguda (72) e uma do meio; a soltura não conta.
    REQUIRE(sessao.step() == LearnSession::Step::Keys);
    CHECK(sessao.feed(msgNota(1, 48, 100)));
    CHECK(sessao.feed(msgNota(1, 72, 100)));
    CHECK_FALSE(sessao.feed(msgNota(1, 60, 90))); // entre as extremas: não acrescenta nada
    CHECK_FALSE(sessao.feed(msgNota(1, 48, 0)));
    REQUIRE(sessao.nextStep().wasOk());

    // Pads: notas no canal 10; repetir a mesma nota não cria outro pad.
    REQUIRE(sessao.step() == LearnSession::Step::Pads);
    CHECK(sessao.feed(msgNota(10, 36, 100)));
    CHECK(sessao.feed(msgNota(10, 37, 100)));
    CHECK_FALSE(sessao.feed(msgNota(10, 36, 100)));
    CHECK(sessao.feed(msgNota(10, 38, 100)));
    REQUIRE(sessao.nextStep().wasOk());

    // Faders: CC 20 e 21, absolutos.
    REQUIRE(sessao.step() == LearnSession::Step::Faders);
    CHECK(sessao.feed(msgCc(1, 20, 0)));
    CHECK(sessao.feed(msgCc(1, 21, 10)));
    CHECK_FALSE(sessao.feed(msgCc(1, 20, 127)));
    REQUIRE(sessao.nextStep().wasOk());

    // Knobs: CC 40 oscila em 1 e 127 (infinito, complemento de dois); CC 41 em 63 e 65 (offset binário);
    // CC 42 espalha os valores (absoluto).
    REQUIRE(sessao.step() == LearnSession::Step::Knobs);
    for (int i = 0; i < 4; ++i) {
        sessao.feed(msgCc(1, 40, i % 2 == 0 ? 1 : 127));
        sessao.feed(msgCc(1, 41, i % 2 == 0 ? 63 : 65));
    }
    for (uint8_t v : {0, 40, 127, 90})
        sessao.feed(msgCc(1, 42, v));
    REQUIRE(sessao.nextStep().wasOk());

    // Botões: CC 80, que vai de 0 a 127.
    REQUIRE(sessao.step() == LearnSession::Step::Buttons);
    CHECK(sessao.feed(msgCc(1, 80, 127)));
    CHECK_FALSE(sessao.feed(msgCc(1, 80, 0))); // mesmo botão, já aprendido
    REQUIRE(sessao.nextStep().wasOk());
    REQUIRE(sessao.step() == LearnSession::Step::Done);

    Profile p;
    REQUIRE(sessao.buildProfile(p).wasOk());
    CHECK(p.id == "m-teste-learn");
    CHECK(p.name == "Controlador de teste");
    REQUIRE(p.match.portNameContains.size() == 1);
    CHECK(p.match.portNameContains[0] == "Teste MIDI");
    CHECK(p.keys.count == 25); // 48..72
    CHECK(p.keys.lowestNote == 48);
    CHECK(p.keys.channel == 1);

    REQUIRE(p.controls.size() == 9);
    const auto *pad1 = controle(p, "pad1");
    REQUIRE(pad1 != nullptr);
    CHECK(pad1->kind == ControlKind::Pad);
    CHECK(pad1->index == 0);
    CHECK(pad1->msg == ProfileMsg::Note);
    CHECK(pad1->channel == 10);
    CHECK(pad1->number == 36);
    CHECK(controle(p, "pad3")->number == 38);

    const auto *fader2 = controle(p, "fader2");
    REQUIRE(fader2 != nullptr);
    CHECK(fader2->kind == ControlKind::Fader);
    CHECK(fader2->index == 1);
    CHECK(fader2->msg == ProfileMsg::Cc);
    CHECK(fader2->number == 21);
    CHECK(fader2->mode == ControlMode::Absolute);

    CHECK(controle(p, "knob1")->mode == ControlMode::RelativeTwos);
    CHECK(controle(p, "knob2")->mode == ControlMode::RelativeBinOffset);
    CHECK(controle(p, "knob2")->number == 41);
    CHECK(controle(p, "knob3")->mode == ControlMode::Absolute);

    const auto *botao = controle(p, "botao1");
    REQUIRE(botao != nullptr);
    CHECK(botao->kind == ControlKind::Button);
    CHECK(botao->number == 80);

    // Gravado é JSON cartucho.profile/1 que o ProfileLoader lê de volta, igual ao que foi montado.
    const auto temp = juce::File::createTempFile(".json");
    REQUIRE(sessao.saveProfile(temp).wasOk());
    Profile relido;
    REQUIRE(ProfileLoader::loadFile(temp, relido).wasOk());
    temp.deleteFile();
    REQUIRE(relido.controls.size() == p.controls.size());
    for (size_t i = 0; i < p.controls.size(); ++i) {
        CHECK(relido.controls[i].id == p.controls[i].id);
        CHECK(relido.controls[i].mode == p.controls[i].mode);
        CHECK(relido.controls[i].number == p.controls[i].number);
    }
    CHECK(relido.keys.count == 25);
}

TEST_CASE("detecção de knob infinito por 1/127 e 63/65; o resto é absoluto", "[F4.6]") {
    struct Caso {
        std::vector<uint8_t> valores;
        ControlMode esperado;
    };
    const std::vector<Caso> casos = {
        {{1, 127, 1, 127}, ControlMode::RelativeTwos},
        {{1, 1, 1, 127, 1}, ControlMode::RelativeTwos},
        {{63, 65, 63, 65}, ControlMode::RelativeBinOffset},
        {{63, 65, 65, 63, 65}, ControlMode::RelativeBinOffset},
        {{0, 40, 127, 90}, ControlMode::Absolute}, // espalhado: absoluto
        {{1, 40, 127, 90}, ControlMode::Absolute}, // só um extremo e o resto espalhado
        {{63, 65, 64, 64}, ControlMode::Absolute}, // metade no centro: não é 63/65 puro
        {{1}, ControlMode::Absolute},              // uma leitura não basta
    };
    for (const auto &caso : casos) {
        CAPTURE(caso.valores.size());
        LearnSession s = ateKnobs();
        for (uint8_t v : caso.valores)
            s.feed(msgCc(1, 40, v));
        REQUIRE(s.nextStep(true).wasOk());
        Profile p;
        REQUIRE(s.buildProfile(p).wasOk());
        REQUIRE(controle(p, "knob1") != nullptr);
        CHECK(controle(p, "knob1")->mode == caso.esperado);
    }
}

TEST_CASE("passo de teclas exige duas teclas diferentes, a menos que seja pulado", "[F4.6]") {
    LearnSession s("teste-teclas", "Teclas", "Teste MIDI");
    CHECK(s.nextStep().failed()); // nenhuma tecla
    s.feed(msgNota(1, 60, 100));
    const auto r = s.nextStep();
    CHECK(r.failed());
    CHECK(r.getErrorMessage().contains("duas teclas"));
    CHECK(s.step() == LearnSession::Step::Keys);
    REQUIRE(s.nextStep(true).wasOk()); // pulado: vai para pads
    CHECK(s.step() == LearnSession::Step::Pads);
}

TEST_CASE("controle já aprendido não vira outro e controle de outro tipo é ignorado", "[F4.6]") {
    LearnSession s("teste-dedupe", "Dedupe", "Teste MIDI");
    REQUIRE(s.nextStep(true).wasOk());
    REQUIRE(s.nextStep(true).wasOk());
    REQUIRE(s.step() == LearnSession::Step::Faders);
    CHECK(s.feed(msgCc(1, 20, 0)));
    CHECK_FALSE(s.feed(msgCc(1, 20, 64)));
    CHECK_FALSE(s.feed(msgCc(1, 20, 127)));
    CHECK(s.controlCount() == 1);
    CHECK(s.feed(msgCc(2, 20, 0))); // outro canal é outro controle
    CHECK(s.controlCount() == 2);
}

TEST_CASE("sessão sem nada aprendido gera perfil válido sem teclas nem controles", "[F4.6]") {
    LearnSession s("teste-vazio", "Vazio", "Teste MIDI");
    while (s.step() != LearnSession::Step::Done)
        REQUIRE(s.nextStep(true).wasOk());
    Profile p;
    REQUIRE(s.buildProfile(p).wasOk());
    CHECK(p.keys.count == 0);
    CHECK(p.controls.empty());
    CHECK(s.nextStep(true).failed()); // já terminou
}
