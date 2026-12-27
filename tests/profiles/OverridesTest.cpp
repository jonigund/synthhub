#include <catch2/catch_test_macros.hpp>

#include "PerfilFixture.h"
#include "profiles/Overrides.h"

using namespace cartucho;

namespace {

// Pasta do app em um diretório temporário próprio do teste.
juce::File pastaDoApp() {
    const auto pasta = juce::File::getSpecialLocation(juce::File::tempDirectory)
                           .getChildFile("cartucho-ajustes-" + juce::Uuid().toString());
    pasta.createDirectory();
    return pasta;
}

bool temRotaDireta(const AutoFitResult &r, ControlKind fk, int fi, ControlKind tk, int ti) {
    for (const auto &rota : r.rotas) {
        if (rota.type == RouteType::Direct && rota.from.kind == fk && rota.from.index == fi &&
            rota.to.kind == tk && rota.to.index == ti)
            return true;
    }
    return false;
}

int rotasParaDestino(const AutoFitResult &r, ControlKind tk, int ti) {
    int n = 0;
    for (const auto &rota : r.rotas)
        n += rota.to.kind == tk && rota.to.index == ti ? 1 : 0;
    return n;
}

int rotasDaOrigem(const AutoFitResult &r, ControlKind fk, int fi) {
    int n = 0;
    for (const auto &rota : r.rotas)
        n += rota.from.kind == fk && rota.from.index == fi ? 1 : 0;
    return n;
}

// Perfil de 37 teclas com 4 faders e 8 knobs: o encaixe automático liga knob 1 → knob 1 do painel.
Profile perfilComKnobs() { return perfil(37, juntos(controles("fader", 4), controles("knob", 8))); }

} // namespace

TEST_CASE("ajustes ficam em overrides/<firmware>__<perfil>.json", "[F4.7]") {
    const auto app = pastaDoApp();
    const auto arquivo = Overrides::fileFor(app, "obervave", "m-vave-smk37-pro");
    CHECK(arquivo.getFileName() == "obervave__m-vave-smk37-pro.json");
    CHECK(arquivo.getParentDirectory().getFileName() == "overrides");
    CHECK(arquivo.getParentDirectory().getParentDirectory() == app);

    // Nome de firmware ou perfil com barra não pode sair da pasta overrides.
    const auto seguro = Overrides::fileFor(app, "a/b", "c..d");
    CHECK(seguro.getFileName() == "a_b__c__d.json");
    CHECK(seguro.getParentDirectory().getFileName() == "overrides");
    app.deleteRecursively();
}

TEST_CASE("ajuste tem prioridade sobre o encaixe automático e continua valendo depois de reiniciar",
          "[F4.7]") {
    const auto app = pastaDoApp();
    const Profile profile = perfilComKnobs();
    const VirtualPanel painel;

    // Sem ajuste: o encaixe automático liga knob 1 do perfil ao knob 1 do painel.
    AutoFitResult semAjuste;
    REQUIRE(Overrides::applyFor(app, "obervave", profile, painel, semAjuste).wasOk());
    CHECK(temRotaDireta(semAjuste, ControlKind::Knob, 0, ControlKind::Knob, 0));

    // Ajuste da tela Mapear: knob 1 vai para o knob 3 do painel.
    RouteOverride ajuste;
    ajuste.from = {ControlKind::Knob, 0};
    ajuste.to = {ControlKind::Knob, 2};
    REQUIRE(Overrides::save(Overrides::fileFor(app, "obervave", profile.id), "obervave", profile.id, {ajuste})
                .wasOk());

    // Como se o app tivesse sido reiniciado: lê o arquivo de novo e aplica.
    AutoFitResult comAjuste;
    REQUIRE(Overrides::applyFor(app, "obervave", profile, painel, comAjuste).wasOk());
    CHECK(temRotaDireta(comAjuste, ControlKind::Knob, 0, ControlKind::Knob, 2));
    CHECK_FALSE(temRotaDireta(comAjuste, ControlKind::Knob, 0, ControlKind::Knob, 0));
    // O destino que era do knob 3 saiu do encaixe automático: só o ajuste ocupa knob 3 do painel.
    CHECK(rotasParaDestino(comAjuste, ControlKind::Knob, 2) == 1);

    // Outro firmware não herda o ajuste deste.
    AutoFitResult outroFirmware;
    REQUIRE(Overrides::applyFor(app, "snoop37", profile, painel, outroFirmware).wasOk());
    CHECK(temRotaDireta(outroFirmware, ControlKind::Knob, 0, ControlKind::Knob, 0));

    app.deleteRecursively();
}

TEST_CASE("ajuste de remoção só tira a rota da origem", "[F4.7]") {
    const auto app = pastaDoApp();
    const Profile profile = perfilComKnobs();
    const VirtualPanel painel;

    RouteOverride remove;
    remove.from = {ControlKind::Knob, 1};
    remove.to = {ControlKind::Knob, 1};
    remove.remove = true;
    REQUIRE(Overrides::save(Overrides::fileFor(app, "obervave", profile.id), "obervave", profile.id, {remove})
                .wasOk());

    AutoFitResult r;
    REQUIRE(Overrides::applyFor(app, "obervave", profile, painel, r).wasOk());
    CHECK(rotasDaOrigem(r, ControlKind::Knob, 1) == 0);
    CHECK(temRotaDireta(r, ControlKind::Knob, 0, ControlKind::Knob, 0)); // o resto continua
    app.deleteRecursively();
}

TEST_CASE("ajuste de oitava e de pad segurado são gravados e lidos de volta", "[F4.7]") {
    RouteOverride oitava;
    oitava.from = {ControlKind::Button, 0};
    oitava.to = {ControlKind::Button, 12};
    oitava.type = RouteType::Octave;
    oitava.octaveStep = -1;

    RouteOverride segurado;
    segurado.from = {ControlKind::Knob, 4};
    segurado.to = {ControlKind::Button, 3};
    segurado.type = RouteType::PadHold;
    segurado.modifierPad = 7;

    const auto app = pastaDoApp();
    const auto arquivo = Overrides::fileFor(app, "obervave", "p");
    REQUIRE(Overrides::save(arquivo, "obervave", "p", {oitava, segurado}).wasOk());

    std::vector<RouteOverride> lidos;
    REQUIRE(Overrides::load(arquivo, lidos).wasOk());
    REQUIRE(lidos.size() == 2);
    CHECK(lidos[0].type == RouteType::Octave);
    CHECK(lidos[0].octaveStep == -1);
    CHECK(lidos[0].to.index == 12);
    CHECK(lidos[1].type == RouteType::PadHold);
    CHECK(lidos[1].modifierPad == 7);
    CHECK(lidos[1].from.kind == ControlKind::Knob);
    app.deleteRecursively();
}

TEST_CASE("arquivo de ajustes inválido é recusado e não mexe no mapa", "[F4.7]") {
    const auto app = pastaDoApp();
    const Profile profile = perfilComKnobs();
    const VirtualPanel painel;

    const auto arquivo = Overrides::fileFor(app, "obervave", profile.id);
    arquivo.getParentDirectory().createDirectory();
    arquivo.replaceWithText(
        R"({"schema":"cartucho.overrides/1","ajustes":[{"from":{"kind":"tecla","index":0},"to":{"kind":"knob","index":0}}]})");

    AutoFitResult alvo;
    alvo.profileKeys = -7; // marca: não deve mudar
    const auto r = Overrides::applyFor(app, "obervave", profile, painel, alvo);
    CHECK(r.failed());
    CHECK(r.getErrorMessage().contains("tecla"));
    CHECK(alvo.profileKeys == -7);

    // Arquivo sem schema também é recusado.
    arquivo.replaceWithText(R"({"ajustes":[]})");
    CHECK(Overrides::applyFor(app, "obervave", profile, painel, alvo).failed());
    app.deleteRecursively();
}
