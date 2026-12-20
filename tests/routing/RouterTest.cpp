#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <new>
#include <vector>

#include "routing/Router.h"
#include "routing/RoutingLoader.h"

using namespace cartucho;

// Contagem de alocações globais: só conta enquanto gContando estiver ligado (teste de alocação).
static std::atomic<bool> gContando{false};
static std::atomic<long> gAlocacoes{0};

void *operator new(std::size_t tamanho) {
    if (gContando.load())
        gAlocacoes.fetch_add(1);
    if (void *p = std::malloc(tamanho == 0 ? 1 : tamanho))
        return p;
    throw std::bad_alloc();
}
void *operator new[](std::size_t tamanho) { return operator new(tamanho); }
void operator delete(void *p) noexcept { std::free(p); }
void operator delete[](void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
void operator delete[](void *p, std::size_t) noexcept { std::free(p); }

namespace {

const std::map<juce::String, uint16_t> kConectados{{"amw-p49-v2", 0}, {"m-vave-smk37-pro", 1}};

RoutingZone zona(const char *device, std::vector<ControlKind> kinds, std::vector<int> tracks, int noteLow = 0,
                 int noteHigh = 127, int transpose = 0, int channel = 0) {
    RoutingZone z;
    z.device = device;
    z.kinds = std::move(kinds);
    z.tracks = std::move(tracks);
    z.noteLow = noteLow;
    z.noteHigh = noteHigh;
    z.transpose = transpose;
    z.channel = channel;
    return z;
}

// Zonas do exemplo do contrato, mais uma camada que sobrepõe a zona 3 e um intervalo transposto.
std::vector<RoutingZone> zonasDeTeste() {
    return {
        zona("amw-p49-v2", {ControlKind::Key}, {6}, 36, 47),
        zona("amw-p49-v2", {ControlKind::Key}, {3}, 48, 59),
        zona("amw-p49-v2", {ControlKind::Key}, {1, 2, 8}, 60, 84),
        zona("m-vave-smk37-pro",
             {ControlKind::Key, ControlKind::Fader, ControlKind::PitchWheel, ControlKind::ModWheel}, {4}),
        zona("m-vave-smk37-pro", {ControlKind::Pad}, {7}),
        zona("amw-p49-v2", {ControlKind::Key}, {5}, 60, 72, 12), // camada: nota 60..72 também vai à pista 5
        zona("amw-p49-v2", {ControlKind::Key}, {7}, 120, 127, 12), // transposta para fora de 0..127
    };
}

ControlEvent ev(uint16_t device, ControlKind kind, uint16_t index, int note, int channel, float value,
                bool relative = false) {
    ControlEvent e{};
    e.device = device;
    e.kind = kind;
    e.index = index;
    e.note = static_cast<uint8_t>(note);
    e.channel = static_cast<uint8_t>(channel);
    e.value = value;
    e.relative = relative;
    e.sampleOffset = 0;
    return e;
}

struct Saida {
    int pista;
    int nota;
    float valor;
};

// Roda route() e devolve as saídas em ordem, como (pista, nota, valor).
std::vector<Saida> rotear(Router &router, const ControlEvent &in) {
    RoutedEvent out[Router::kMaxOutputs];
    const int n = router.route(in, out, Router::kMaxOutputs);
    std::vector<Saida> result;
    for (int i = 0; i < n; ++i)
        result.push_back({out[i].track, out[i].event.note, out[i].event.value});
    return result;
}

void confere(const std::vector<Saida> &obtido, const std::vector<Saida> &esperado) {
    REQUIRE(obtido.size() == esperado.size());
    for (size_t i = 0; i < esperado.size(); ++i) {
        CAPTURE(i);
        CHECK(obtido[i].pista == esperado[i].pista);
        CHECK(obtido[i].nota == esperado[i].nota);
        CHECK(obtido[i].valor == Catch::Approx(esperado[i].valor));
    }
}

} // namespace

TEST_CASE("Router segue a tabela de zonas, camadas, transposição e notas fora de zona", "[F8.1]") {
    Router router;
    router.publish(zonasDeTeste(), kConectados);

    struct Linha {
        const char *nome;
        ControlEvent in;
        std::vector<Saida> esperado;
    };
    // As linhas rodam em sequência no mesmo roteador: as de note off dependem das de note on.
    const std::vector<Linha> tabela = {
        {"nota 40 cai na zona 1", ev(0, ControlKind::Key, 0, 40, 1, 0.8f), {{6, 40, 0.8f}}},
        {"nota 50 cai na zona 2", ev(0, ControlKind::Key, 0, 50, 1, 0.8f), {{3, 50, 0.8f}}},
        {"nota 64 vai às três pistas da zona 3 e à camada 5 transposta",
         ev(0, ControlKind::Key, 0, 64, 1, 0.8f),
         {{1, 64, 0.8f}, {2, 64, 0.8f}, {8, 64, 0.8f}, {5, 76, 0.8f}}},
        {"nota 30 fora de qualquer zona não sai", ev(0, ControlKind::Key, 0, 30, 1, 0.8f), {}},
        {"nota 90 acima de todas as zonas não sai", ev(0, ControlKind::Key, 0, 90, 1, 0.8f), {}},
        {"limite inferior da zona 1 (36) é inclusivo",
         ev(0, ControlKind::Key, 0, 36, 1, 0.5f),
         {{6, 36, 0.5f}}},
        {"35 fica abaixo da zona 1", ev(0, ControlKind::Key, 0, 35, 1, 0.5f), {}},
        {"47 é o limite superior da zona 1", ev(0, ControlKind::Key, 0, 47, 1, 0.5f), {{6, 47, 0.5f}}},
        {"48 começa a zona 2", ev(0, ControlKind::Key, 0, 48, 1, 0.5f), {{3, 48, 0.5f}}},
        {"tecla do SMK-37 sem faixa de notas cai na pista 4",
         ev(1, ControlKind::Key, 0, 30, 1, 0.7f),
         {{4, 30, 0.7f}}},
        {"fader do SMK-37 cai na pista 4 com o valor",
         ev(1, ControlKind::Fader, 0, 0, 1, 0.25f),
         {{4, 0, 0.25f}}},
        {"roda de pitch casa com o tipo wheel",
         ev(1, ControlKind::PitchWheel, 0, 0, 1, -0.5f),
         {{4, 0, -0.5f}}},
        {"roda de modulação também casa com wheel",
         ev(1, ControlKind::ModWheel, 0, 0, 1, 0.3f),
         {{4, 0, 0.3f}}},
        {"knob do SMK-37 não tem zona", ev(1, ControlKind::Knob, 0, 0, 1, 0.5f), {}},
        {"pad do SMK-37 cai na pista 7", ev(1, ControlKind::Pad, 0, 36, 10, 0.9f), {{7, 36, 0.9f}}},
        {"pad no P49 não casa com zona de teclas", ev(0, ControlKind::Pad, 0, 36, 10, 0.9f), {}},
        {"dispositivo sem índice (16) não roteia", ev(16, ControlKind::Key, 0, 40, 1, 0.8f), {}},
        {"nota 120 transposta +12 sai da faixa e é descartada", ev(0, ControlKind::Key, 0, 120, 1, 0.6f), {}},
        {"nota 60 do canal 3 roteia (zona sem canal aceita qualquer canal)",
         ev(0, ControlKind::Key, 0, 60, 3, 0.6f),
         {{1, 60, 0.6f}, {2, 60, 0.6f}, {8, 60, 0.6f}, {5, 72, 0.6f}}},
        {"nota 40 solta sai para a pista 6", ev(0, ControlKind::Key, 0, 40, 1, 0.0f), {{6, 40, 0.0f}}},
        {"nota solta de novo não gera nada (sem nota presa)", ev(0, ControlKind::Key, 0, 40, 1, 0.0f), {}},
        {"pad 36 com a nota da linha anterior ainda presa: solta a antiga antes da nova",
         ev(1, ControlKind::Pad, 0, 36, 10, 0.5f),
         {{7, 36, 0.0f}, {7, 36, 0.5f}}},
        {"segundo note on do pad solta a posição anterior",
         ev(1, ControlKind::Pad, 0, 36, 10, 0.6f),
         {{7, 36, 0.0f}, {7, 36, 0.6f}}},
        {"note off da nota 64 solta as quatro saídas do note on, com as notas transpostas",
         ev(0, ControlKind::Key, 0, 64, 1, 0.0f),
         {{1, 64, 0.0f}, {2, 64, 0.0f}, {8, 64, 0.0f}, {5, 76, 0.0f}}},
    };

    for (const auto &linha : tabela) {
        CAPTURE(linha.nome);
        confere(rotear(router, linha.in), linha.esperado);
    }
}

TEST_CASE("note off sai para as mesmas pistas e nota transposta mesmo após mudar as zonas", "[F8.1]") {
    Router router;
    router.publish(zonasDeTeste(), kConectados);

    // Note on na zona 3 com a camada transposta: pistas 1, 2, 8 e 5 (nota 76).
    confere(rotear(router, ev(0, ControlKind::Key, 0, 66, 1, 0.9f)),
            {{1, 66, 0.9f}, {2, 66, 0.9f}, {8, 66, 0.9f}, {5, 78, 0.9f}});

    // O usuário muda o roteamento no meio da nota: a zona passa a ir para a pista 3 com transposição -7.
    std::vector<RoutingZone> novas;
    novas.push_back(zona("amw-p49-v2", {ControlKind::Key}, {3}, 60, 84, -7));
    router.publish(novas, kConectados);

    // Note off da nota antiga: sai para as pistas e notas do note on original, não para as novas.
    confere(rotear(router, ev(0, ControlKind::Key, 0, 66, 1, 0.0f)),
            {{1, 66, 0.0f}, {2, 66, 0.0f}, {8, 66, 0.0f}, {5, 78, 0.0f}});

    // Nota nova sob a configuração nova usa a regra nova.
    confere(rotear(router, ev(0, ControlKind::Key, 0, 70, 1, 0.9f)), {{3, 63, 0.9f}});
    confere(rotear(router, ev(0, ControlKind::Key, 0, 70, 1, 0.0f)), {{3, 63, 0.0f}});
}

TEST_CASE("zona de dispositivo desconectado fica inativa e volta ao reconectar", "[F8.1]") {
    Router router;
    router.publish(zonasDeTeste(), {{"m-vave-smk37-pro", 1}}); // P49 desconectado
    confere(rotear(router, ev(0, ControlKind::Key, 0, 40, 1, 0.8f)), {});
    confere(rotear(router, ev(1, ControlKind::Key, 0, 30, 1, 0.8f)), {{4, 30, 0.8f}});

    router.publish(zonasDeTeste(), kConectados);
    confere(rotear(router, ev(0, ControlKind::Key, 0, 40, 1, 0.8f)), {{6, 40, 0.8f}});
}

TEST_CASE("canal restringe a zona e canal 0 ou acima de 16 não roteia", "[F8.1]") {
    Router router;
    router.publish({zona("amw-p49-v2", {ControlKind::Key}, {2}, 0, 127, 0, 2)}, kConectados);
    confere(rotear(router, ev(0, ControlKind::Key, 0, 60, 1, 0.8f)), {});
    confere(rotear(router, ev(0, ControlKind::Key, 0, 60, 2, 0.8f)), {{2, 60, 0.8f}});
    confere(rotear(router, ev(0, ControlKind::Key, 0, 60, 0, 0.8f)), {});
    confere(rotear(router, ev(0, ControlKind::Key, 0, 60, 17, 0.8f)), {});
}

TEST_CASE("releaseAll solta todas as notas presas", "[F8.1]") {
    Router router;
    router.publish(zonasDeTeste(), kConectados);
    rotear(router, ev(0, ControlKind::Key, 0, 64, 1, 0.8f));
    rotear(router, ev(0, ControlKind::Key, 0, 40, 1, 0.8f));

    RoutedEvent out[Router::kMaxOutputs];
    const int n = router.releaseAll(out, Router::kMaxOutputs);
    REQUIRE(n == 5); // 4 saídas da nota 64 (incluindo a camada) e 1 da nota 40
    for (int i = 0; i < n; ++i)
        CHECK(out[i].event.value == 0.0f);
    CHECK(router.releaseAll(out, Router::kMaxOutputs) == 0);
}

TEST_CASE("route() não aloca memória na thread de áudio", "[F8.1]") {
    Router router;
    router.publish(zonasDeTeste(), kConectados);
    RoutedEvent out[Router::kMaxOutputs];
    rotear(router, ev(0, ControlKind::Key, 0, 64, 1, 0.8f)); // primeira chamada adota a configuração

    gAlocacoes = 0;
    gContando = true;
    for (int i = 0; i < 6000; ++i) {
        router.route(ev(0, ControlKind::Key, 0, 40 + i % 30, 1, i % 2 == 0 ? 0.8f : 0.0f), out,
                     Router::kMaxOutputs);
        router.route(ev(1, ControlKind::Fader, 0, 0, 1, 0.5f), out, Router::kMaxOutputs);
    }
    gContando = false;
    CHECK(gAlocacoes.load() == 0);
}

TEST_CASE("route() com maxOut menor que o mínimo não escreve nada", "[F8.1]") {
    Router router;
    router.publish(zonasDeTeste(), kConectados);
    RoutedEvent out[Router::kMaxOutputs];
    CHECK(router.route(ev(0, ControlKind::Key, 0, 64, 1, 0.8f), out, Router::kMaxOutputs - 1) == 0);
    CHECK(router.route(ev(0, ControlKind::Key, 0, 64, 1, 0.8f), nullptr, Router::kMaxOutputs) == 0);
}

TEST_CASE("RoutingLoader lê o exemplo do contrato e grava sem perda", "[F8.1]") {
    const auto fixture =
        juce::File(CARTUCHO_SOURCE_DIR).getChildFile("tests/fixtures/routing/roteamento-padrao.json");
    RoutingConfig config;
    REQUIRE(RoutingLoader::loadFile(fixture, config).wasOk());
    REQUIRE(config.zones.size() == 5);
    CHECK(config.zones[2].tracks == std::vector<int>{1, 2, 8});
    CHECK(config.zones[2].noteLow == 60);
    CHECK(config.zones[2].noteHigh == 84);
    CHECK(config.zones[3].kinds == std::vector<ControlKind>{ControlKind::Key, ControlKind::Fader,
                                                            ControlKind::PitchWheel, ControlKind::ModWheel});
    CHECK(config.zones[3].channel == 0);
    REQUIRE(config.controls.size() == 1);
    CHECK(config.controls[0].target == "track.1.volume");

    const auto temp = juce::File::createTempFile(".json");
    REQUIRE(RoutingLoader::saveFile(temp, config).wasOk());
    RoutingConfig recarregado;
    REQUIRE(RoutingLoader::loadFile(temp, recarregado).wasOk());
    CHECK(RoutingLoader::serialize(recarregado) == RoutingLoader::serialize(config));
    temp.deleteFile();
}

TEST_CASE("RoutingLoader grava o roteamento salvo e o roteador o aplica depois de recarregar", "[F8.1]") {
    RoutingConfig config;
    config.zones = {zona("amw-p49-v2", {ControlKind::Key}, {1, 2}, 48, 60, 12, 3)};
    const auto temp = juce::File::createTempFile(".json");
    REQUIRE(RoutingLoader::saveFile(temp, config).wasOk());

    RoutingConfig carregado;
    REQUIRE(RoutingLoader::loadFile(temp, carregado).wasOk());
    temp.deleteFile();

    Router router;
    router.publish(carregado.zones, kConectados);
    confere(rotear(router, ev(0, ControlKind::Key, 0, 50, 3, 0.6f)), {{1, 62, 0.6f}, {2, 62, 0.6f}});
    confere(rotear(router, ev(0, ControlKind::Key, 0, 50, 4, 0.6f)), {});
}

TEST_CASE("RoutingLoader rejeita configurações inválidas com a mensagem do campo", "[F8.1]") {
    struct Caso {
        const char *json;
        const char *trecho;
    };
    const std::vector<Caso> casos = {
        {R"({"schema":"cartucho.routing/2","zones":[]})", "schema"},
        {R"({"schema":"cartucho.routing/1","zones":[{"device":"x","channel":0,"tracks":[1]}]})", "channel"},
        {R"({"schema":"cartucho.routing/1","zones":[{"device":"x","tracks":[9]}]})", "tracks"},
        {R"({"schema":"cartucho.routing/1","zones":[{"tracks":[1]}]})", "device"},
        {R"({"schema":"cartucho.routing/1","zones":[{"device":"x","tracks":[1],"noteLow":70,"noteHigh":60}]})",
         "noteLow"},
        {R"({"schema":"cartucho.routing/1","zones":[{"device":"x","tracks":[1],"kinds":["tecla"]}]})",
         "tecla"},
        {R"({"schema":"cartucho.routing/1","zones":[],"controls":[{"device":"x","control":"k","target":"track.9.volume"}]})",
         "pista"},
    };
    for (const auto &caso : casos) {
        CAPTURE(caso.json);
        RoutingConfig config;
        const auto r = RoutingLoader::parse(caso.json, config);
        CHECK(r.failed());
        CHECK(r.getErrorMessage().contains(caso.trecho));
        CHECK(config.zones.empty()); // out intacto
    }
}
