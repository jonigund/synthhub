#include <catch2/catch_test_macros.hpp>

#include "PerfilFixture.h"
#include "profiles/AutoFit.h"

using namespace cartucho;

namespace {

// Rota direta, de oitava ou de pad segurado com origem e destino dados.
bool temRota(const AutoFitResult &r, RouteType tipo, ControlKind fk, int fi, ControlKind tk, int ti) {
    for (const auto &rota : r.rotas)
        if (rota.type == tipo && rota.from.kind == fk && rota.from.index == fi && rota.to.kind == tk &&
            rota.to.index == ti)
            return true;
    return false;
}

// Igualdade com um item da lista.
bool temTexto(const juce::StringArray &lista, const char *texto) {
    return lista.contains(juce::String::fromUTF8(texto));
}

// Trecho dentro de algum item (itens de sem controle agrupam vários intervalos).
bool contem(const juce::StringArray &lista, const char *trecho) {
    return lista.joinIntoString("|").contains(juce::String::fromUTF8(trecho));
}

const Route *rotaDe(const AutoFitResult &r, ControlKind fk, int fi) {
    for (const auto &rota : r.rotas)
        if (rota.from.kind == fk && rota.from.index == fi)
            return &rota;
    return nullptr;
}

} // namespace

TEST_CASE("Oitava usa os botões 12 e 13 do painel", "[F4.5]") {
    const VirtualPanel painel{};
    REQUIRE(painel.octaveDown == 12);
    REQUIRE(painel.octaveUp == 13);

    const auto r = AutoFit::run(perfil(25, juntos(controles("knob", 8), controles("button", 2))), painel);
    const auto *baixo = rotaDe(r, ControlKind::Button, 0);
    const auto *cima = rotaDe(r, ControlKind::Button, 1);
    REQUIRE(baixo != nullptr);
    REQUIRE(cima != nullptr);
    REQUIRE(baixo->type == RouteType::Octave);
    REQUIRE(baixo->to == Endpoint{ControlKind::Button, 12});
    REQUIRE(baixo->octaveStep == -1);
    REQUIRE(cima->type == RouteType::Octave);
    REQUIRE(cima->to == Endpoint{ControlKind::Button, 13});
    REQUIRE(cima->octaveStep == +1);
}

TEST_CASE("Rotas são estruturadas: diretas, oitava e pad segurado", "[F4.5]") {
    // 18 pads: 1–16 diretos; pads 17 e 18 livres viram os controles dos botões 1 e 2.
    const auto r = AutoFit::run(perfil(37, controles("pad", 18)), VirtualPanel{});
    REQUIRE(temRota(r, RouteType::Direct, ControlKind::Pad, 15, ControlKind::Pad, 15));
    REQUIRE(temRota(r, RouteType::PadHold, ControlKind::Pad, 16, ControlKind::Button, 0));
    REQUIRE(temRota(r, RouteType::PadHold, ControlKind::Pad, 17, ControlKind::Button, 1));
    for (const auto &rota : r.rotas)
        if (rota.type == RouteType::PadHold)
            REQUIRE(rota.modifierPad == 7);
}

TEST_CASE("Knobs 5–8 viram faders 1–4 nas rotas diretas", "[F4.5]") {
    const auto r =
        AutoFit::run(perfil(25, juntos(controles("knob", 8), controles("button", 2))), VirtualPanel{});
    REQUIRE(temRota(r, RouteType::Direct, ControlKind::Knob, 4, ControlKind::Fader, 0));
    REQUIRE(temRota(r, RouteType::Direct, ControlKind::Knob, 7, ControlKind::Fader, 3));
    REQUIRE(temRota(r, RouteType::Direct, ControlKind::Key, 24, ControlKind::Key, 24));
}

TEST_CASE("Lista legível é derivada das rotas", "[F4.5]") {
    const auto r25 =
        AutoFit::run(perfil(25, juntos(controles("knob", 8), controles("button", 2))), VirtualPanel{});
    const auto linhas = r25.linhas();
    REQUIRE(temTexto(linhas, "Knobs 5–8 → Faders 1–4"));
    REQUIRE(temTexto(linhas, "Botão 1 → Oitava -"));
    REQUIRE(temTexto(linhas, "Botão 2 → Oitava +"));
    REQUIRE(temTexto(linhas, "Teclas 26–37 → alcançadas pela oitava"));

    const auto r18 = AutoFit::run(perfil(37, controles("pad", 18)), VirtualPanel{});
    REQUIRE(temTexto(r18.linhas(), "Pad 8 segurado + Pad 17 → Botão 1"));
}

TEST_CASE("Sem controle e sobras: 61 teclas sem controles", "[F4.5]") {
    const auto r = AutoFit::run(perfil(61, {}), VirtualPanel{});
    REQUIRE(temRota(r, RouteType::Direct, ControlKind::Key, 36, ControlKind::Key, 36));
    REQUIRE(r.rotas.size() == 37);
    REQUIRE(contem(r.sobras, "Teclas 38–61"));
    REQUIRE(contem(r.semControle, "Faders 1–4"));
    REQUIRE(contem(r.semControle, "Knobs 1–8"));
    REQUIRE(contem(r.semControle, "Botões 1–18"));
    REQUIRE(contem(r.semControle, "Pads 1–16"));
}

TEST_CASE("Sobras aparecem em linhas legíveis", "[F4.5]") {
    // 36 pads: 1–16 diretos; 18 pads livres seguram os 18 botões; pads 35 e 36 vão para a tela.
    const auto r = AutoFit::run(perfil(37, controles("pad", 36)), VirtualPanel{});
    REQUIRE(contem(r.sobras, "Pads 35–36"));
    REQUIRE(temTexto(r.linhas(), "Vai para a tela: Pads 35–36"));
}

TEST_CASE("Ajuste substitui a rota da origem e a que ocupava o destino", "[F4.5]") {
    const auto base =
        AutoFit::run(perfil(25, juntos(controles("knob", 8), controles("button", 2))), VirtualPanel{});
    // Knob 1 passa a sair para Fader 4. A rota que já ia para Fader 4 (Knob 8) sai, e Knob 8 fica sem
    // destino.
    const auto r = AutoFit::apply(
        perfil(25, juntos(controles("knob", 8), controles("button", 2))), VirtualPanel{}, base,
        {RouteOverride{Endpoint{ControlKind::Knob, 0}, Endpoint{ControlKind::Fader, 3}, RouteType::Direct}});
    REQUIRE(temRota(r, RouteType::Direct, ControlKind::Knob, 0, ControlKind::Fader, 3));
    REQUIRE_FALSE(temRota(r, RouteType::Direct, ControlKind::Knob, 0, ControlKind::Knob, 0));
    REQUIRE_FALSE(temRota(r, RouteType::Direct, ControlKind::Knob, 7, ControlKind::Fader, 3));
    REQUIRE(contem(r.sobras, "Knob 8"));
    REQUIRE(contem(r.semControle, "Knob 1,"));
    REQUIRE(temTexto(r.linhas(), "Knob 1 → Fader 4"));
}

TEST_CASE("Ajuste de remoção tira a origem e recalcula a tela", "[F4.5]") {
    const auto base =
        AutoFit::run(perfil(25, juntos(controles("knob", 8), controles("button", 2))), VirtualPanel{});
    const auto r = AutoFit::apply(
        perfil(25, juntos(controles("knob", 8), controles("button", 2))), VirtualPanel{}, base,
        {RouteOverride{Endpoint{ControlKind::Knob, 2}, Endpoint{}, RouteType::Direct, -1, 0, true}});
    REQUIRE(rotaDe(r, ControlKind::Knob, 2) == nullptr);
    REQUIRE(contem(r.sobras, "Knob 3"));
    REQUIRE(contem(r.semControle, "Knob 3"));
}
