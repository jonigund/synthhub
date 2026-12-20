#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <atomic>

#include "PerfilFixture.h"
#include "profiles/AutoFit.h"
#include "profiles/PanelRouter.h"

using namespace cartucho;

namespace {

ControlEvent ev(ControlKind kind, int index, uint8_t note, float value, bool relative = false) {
    ControlEvent e{};
    e.device = 0;
    e.kind = kind;
    e.index = static_cast<uint16_t>(index);
    e.note = note;
    e.channel = 1;
    e.value = value;
    e.relative = relative;
    e.sampleOffset = 0;
    return e;
}

// Perfil de 25 teclas, 8 knobs e 2 botões de oitava (mapa padrão do AutoFit).
Profile perfil25() { return perfil(25, juntos(controles("knob", 8), controles("button", 2))); }

// Perfil de 37 teclas e 18 pads: pads 17 e 18 seguram os botões 1 e 2, pad 8 é o modificador.
Profile perfilPads18() { return perfil(37, controles("pad", 18)); }

} // namespace

TEST_CASE("Pad direto passa valor e canal para o destino", "[F4.5]") {
    const auto p = perfil(37, controles("pad", 16));
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    REQUIRE(router.route(ev(ControlKind::Pad, 0, 36, 0.5f), out, 2) == 1);
    REQUIRE(out[0].kind == ControlKind::Pad);
    REQUIRE(out[0].index == 0);
    REQUIRE_THAT(out[0].value, Catch::Matchers::WithinAbs(0.5f, 1e-5));
    REQUIRE(out[0].channel == 1);
}

TEST_CASE("Knob relativo mantém o indicador relativo no destino", "[F4.5]") {
    const auto p = perfil25();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    REQUIRE(router.route(ev(ControlKind::Knob, 2, 0, 0.25f, true), out, 2) == 1);
    REQUIRE(out[0].kind == ControlKind::Knob);
    REQUIRE(out[0].index == 2);
    REQUIRE(out[0].relative);
    REQUIRE_THAT(out[0].value, Catch::Matchers::WithinAbs(0.25f, 1e-5));
}

TEST_CASE("Tecla vai para o índice do painel e a nota de saída é a do painel", "[F4.5]") {
    const auto p = perfil25();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    // Tecla física 5 (nota 53) sem deslocamento vai para a tecla 5 do painel (nota 53).
    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.8f), out, 2) == 1);
    REQUIRE(out[0].kind == ControlKind::Key);
    REQUIRE(out[0].index == 5);
    REQUIRE(out[0].note == 53);
    REQUIRE_THAT(out[0].value, Catch::Matchers::WithinAbs(0.8f, 1e-5));

    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.0f), out, 2) == 1);
    REQUIRE(out[0].index == 5);
    REQUIRE(out[0].value == 0.0f);
}

TEST_CASE("Tecla com oitava deslocada cai na posição nova do painel", "[F4.5]") {
    const auto p = perfil25();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    // Botão 1 (oitava -) em 0 não desce abaixo de 0.
    REQUIRE(router.route(ev(ControlKind::Button, 0, 0, 1.0f), out, 2) == 0);
    REQUIRE(router.shift() == 0);
    REQUIRE(router.route(ev(ControlKind::Button, 0, 0, 0.0f), out, 2) == 0);

    // Botão 2 (oitava +) sobe uma oitava: tecla física 5 vai para a tecla 17 do painel (nota 65).
    REQUIRE(router.route(ev(ControlKind::Button, 1, 0, 1.0f), out, 2) == 0);
    REQUIRE(router.shift() == 1);
    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.9f), out, 2) == 1);
    REQUIRE(out[0].index == 17);
    REQUIRE(out[0].note == 65);
}

TEST_CASE("Oitava só muda uma vez por toque e fica dentro dos limites", "[F4.5]") {
    const auto p = perfil25();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    // Com 25 teclas, só há uma oitava de deslocamento para cima (cobre as teclas 26–37).
    router.route(ev(ControlKind::Button, 1, 0, 1.0f), out, 2);
    router.route(ev(ControlKind::Button, 1, 0, 1.0f), out, 2); // repetido sem soltar
    REQUIRE(router.shift() == 1);
    router.route(ev(ControlKind::Button, 1, 0, 0.0f), out, 2);
    router.route(ev(ControlKind::Button, 1, 0, 1.0f), out, 2); // novo toque, já no máximo
    REQUIRE(router.shift() == 1);
}

TEST_CASE("Nota solta depois de mudar a oitava sai do lugar em que entrou (sem nota presa)", "[F4.5]") {
    const auto p = perfil25();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    // Nota 53 entra na tecla 5 (sem deslocamento).
    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.7f), out, 2) == 1);
    REQUIRE(out[0].index == 5);

    // Muda a oitava para cima enquanto a nota ainda está presa.
    router.route(ev(ControlKind::Button, 1, 0, 1.0f), out, 2);
    REQUIRE(router.shift() == 1);

    // O note off tem que soltar a tecla 5, não a 17.
    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.0f), out, 2) == 1);
    REQUIRE(out[0].index == 5);
    REQUIRE(out[0].value == 0.0f);

    // Nada ficou preso.
    REQUIRE(router.releaseAll(out, 2) == 0);
}

TEST_CASE("Nota acionada com a oitava nova é solta na mesma posição mesmo após voltar a oitava", "[F4.5]") {
    const auto p = perfil25();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    router.route(ev(ControlKind::Button, 1, 0, 1.0f), out, 2); // oitava +
    router.route(ev(ControlKind::Button, 1, 0, 0.0f), out, 2);
    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.6f), out, 2) == 1);
    REQUIRE(out[0].index == 17);

    router.route(ev(ControlKind::Button, 0, 0, 1.0f), out, 2); // oitava - antes de soltar
    REQUIRE(router.shift() == 0);
    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.0f), out, 2) == 1);
    REQUIRE(out[0].index == 17); // mesma posição do acionamento
    REQUIRE(router.releaseAll(out, 2) == 0);
}

TEST_CASE("Note on repetido sem note off solta a posição anterior antes de acionar a nova", "[F4.5]") {
    const auto p = perfil25();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    router.route(ev(ControlKind::Key, 5, 53, 0.7f), out, 2);
    router.route(ev(ControlKind::Button, 1, 0, 1.0f), out, 2); // oitava +
    REQUIRE(router.route(ev(ControlKind::Key, 5, 53, 0.7f), out, 2) == 2);
    REQUIRE(out[0].index == 5);
    REQUIRE(out[0].value == 0.0f);
    REQUIRE(out[1].index == 17);
    REQUIRE_THAT(out[1].value, Catch::Matchers::WithinAbs(0.7f, 1e-5));
}

TEST_CASE("Pad segurado só dispara com o modificador e solta sem prender", "[F4.5]") {
    const auto p = perfilPads18();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    // Sem o pad 8 segurado, o controle livre não faz nada.
    REQUIRE(router.route(ev(ControlKind::Pad, 16, 52, 1.0f), out, 2) == 0);
    REQUIRE(router.route(ev(ControlKind::Pad, 16, 52, 0.0f), out, 2) == 0);

    // Pad 8 segurado: o controle livre aciona o botão 1; soltar o controle solta o botão.
    REQUIRE(router.route(ev(ControlKind::Pad, 7, 43, 1.0f), out, 2) == 0);
    REQUIRE(router.route(ev(ControlKind::Pad, 16, 52, 1.0f), out, 2) == 1);
    REQUIRE(out[0].kind == ControlKind::Button);
    REQUIRE(out[0].index == 0);
    REQUIRE(out[0].value == 1.0f);
    REQUIRE(router.route(ev(ControlKind::Pad, 16, 52, 0.0f), out, 2) == 1);
    REQUIRE(out[0].index == 0);
    REQUIRE(out[0].value == 0.0f);
    REQUIRE(router.route(ev(ControlKind::Pad, 7, 43, 0.0f), out, 2) == 0);
}

TEST_CASE("Pad modificador não dispara o próprio destino", "[F4.5]") {
    const auto p = perfilPads18();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    // O pad 8 tem rota direta para o pad 8 do painel, mas como modificador ele não deve disparar.
    ControlEvent out[2];
    REQUIRE(router.route(ev(ControlKind::Pad, 7, 43, 1.0f), out, 2) == 0);
    REQUIRE(router.route(ev(ControlKind::Pad, 7, 43, 0.0f), out, 2) == 0);
}

TEST_CASE("Soltar o modificador antes do controle não prende o botão", "[F4.5]") {
    const auto p = perfilPads18();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    router.route(ev(ControlKind::Pad, 7, 43, 1.0f), out, 2);
    REQUIRE(router.route(ev(ControlKind::Pad, 16, 52, 1.0f), out, 2) == 1);
    REQUIRE(router.route(ev(ControlKind::Pad, 7, 43, 0.0f), out, 2) == 0); // modificador solto primeiro
    REQUIRE(router.route(ev(ControlKind::Pad, 16, 52, 0.0f), out, 2) == 1);
    REQUIRE(out[0].index == 0);
    REQUIRE(out[0].value == 0.0f);
}

TEST_CASE("releaseAll solta notas presas e botões de pad segurado", "[F4.5]") {
    const auto p = perfilPads18();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    router.route(ev(ControlKind::Key, 5, 53, 0.7f), out, 2);
    router.route(ev(ControlKind::Pad, 7, 43, 1.0f), out, 2);
    router.route(ev(ControlKind::Pad, 16, 52, 1.0f), out, 2);

    ControlEvent solta[4];
    REQUIRE(router.releaseAll(solta, 4) == 2);
    REQUIRE(router.releaseAll(solta, 4) == 0);
}

TEST_CASE("Ajuste aplicado ao roteador muda a saída", "[F4.5]") {
    const auto p = perfil25();
    const auto base = AutoFit::run(p, VirtualPanel{});
    const auto mapa = AutoFit::apply(
        p, VirtualPanel{}, base,
        {RouteOverride{Endpoint{ControlKind::Knob, 0}, Endpoint{ControlKind::Fader, 3}, RouteType::Direct}});
    PanelRouter router(mapa, p, VirtualPanel{});

    ControlEvent out[2];
    REQUIRE(router.route(ev(ControlKind::Knob, 0, 0, 0.5f), out, 2) == 1);
    REQUIRE(out[0].kind == ControlKind::Fader);
    REQUIRE(out[0].index == 3);
}

TEST_CASE("route() não aloca memória na thread de áudio", "[F4.5]") {
    const auto p = perfilPads18();
    const auto mapa = AutoFit::run(p, VirtualPanel{});
    PanelRouter router(mapa, p, VirtualPanel{});

    // Eventos preparados antes da contagem.
    const std::array<ControlEvent, 6> entrada{
        ev(ControlKind::Key, 5, 53, 0.7f),  ev(ControlKind::Key, 5, 53, 0.0f),
        ev(ControlKind::Pad, 7, 43, 1.0f),  ev(ControlKind::Pad, 16, 52, 1.0f),
        ev(ControlKind::Pad, 16, 52, 0.0f), ev(ControlKind::Pad, 7, 43, 0.0f),
    };
    ControlEvent out[2];
    long eventos = 0;
    gAlocacoesContadas.store(0);
    gContandoAlocacoes.store(true);
    for (int i = 0; i < 1000; ++i)
        for (const auto &e : entrada)
            eventos += router.route(e, out, 2);
    gContandoAlocacoes.store(false);

    REQUIRE(eventos > 0);
    REQUIRE(gAlocacoesContadas.load() == 0);
}
