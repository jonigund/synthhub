#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <atomic>
#include <cstdlib>
#include <new>
#include <vector>

#include "PerfilFixture.h"
#include "midi/RawMidi.h"
#include "profiles/ProfileLoader.h"
#include "profiles/ProfileMapper.h"

using namespace cartucho;

// Contagem de alocações globais: só conta enquanto gContandoAlocacoes estiver ligado (teste "map() não
// aloca").
std::atomic<bool> gContandoAlocacoes{false};
std::atomic<long> gAlocacoesContadas{0};

void *operator new(std::size_t tamanho) {
    if (gContandoAlocacoes.load())
        gAlocacoesContadas.fetch_add(1);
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

constexpr const char *kPerfilJson = R"({
  "schema": "cartucho.profile/1", "id": "mapa-teste", "name": "Mapa de teste",
  "match": {"portNameContains": ["Teste"], "identity": null},
  "keys": {"count": 37, "lowestNote": 48, "channel": 1},
  "controls": [
    {"id": "pad1", "kind": "pad", "index": 0, "msg": "note", "channel": 10, "number": 36},
    {"id": "fader1", "kind": "fader", "index": 0, "msg": "cc", "channel": 1, "number": 20, "mode": "absolute"},
    {"id": "knob1", "kind": "knob", "index": 0, "msg": "cc", "channel": 1, "number": 21, "mode": "absolute"},
    {"id": "knob2", "kind": "knob", "index": 1, "msg": "cc", "channel": 1, "number": 22, "mode": "relative-twos"},
    {"id": "knob3", "kind": "knob", "index": 2, "msg": "cc", "channel": 1, "number": 23, "mode": "relative-binoffset"},
    {"id": "fader14", "kind": "fader", "index": 1, "msg": "cc", "channel": 2, "number": 5, "mode": "14bit"},
    {"id": "roda", "kind": "pitchWheel", "index": 0, "msg": "pitchbend", "channel": 1},
    {"id": "botaoNota", "kind": "button", "index": 1, "msg": "note", "channel": 3, "number": 10}
  ],
  "feedback": null
})";

Profile perfilTeste() {
    Profile p;
    const auto r = ProfileLoader::parse(juce::String(kPerfilJson), p);
    REQUIRE(r.wasOk());
    return p;
}

RawMidi mensagem(std::vector<uint8_t> bytes, uint16_t device = 0) {
    RawMidi raw;
    raw.device = device;
    raw.size = static_cast<uint8_t>(bytes.size());
    for (size_t i = 0; i < bytes.size() && i < 3; ++i)
        raw.bytes[i] = bytes[i];
    return raw;
}

struct Caso {
    const char *nome;
    std::vector<uint8_t> bytes;
    uint16_t device = 0;
    bool geraEvento;
    ControlKind kind = ControlKind::Key;
    uint16_t index = 0;
    uint8_t note = 0;
    uint8_t channel = 1;
    float value = 0.0f;
    bool relative = false;
};

// Uma linha por combinação de mensagem e modo. Cada linha usa um mapper novo.
const std::vector<Caso> kTabela{
    // CC absoluto
    {"CC absoluto 0 vira 0", {0xB0, 20, 0}, 0, true, ControlKind::Fader, 0, 0, 1, 0.0f, false},
    {"CC absoluto 127 vira 1", {0xB0, 20, 127}, 0, true, ControlKind::Fader, 0, 0, 1, 1.0f, false},
    {"CC absoluto 64 vira 64/127", {0xB0, 21, 64}, 0, true, ControlKind::Knob, 0, 0, 1, 64 / 127.0f, false},
    {"CC em canal errado não casa", {0xB1, 20, 64}, 0, false},
    {"CC de número desconhecido não casa", {0xB0, 99, 64}, 0, false},
    {"CC de outro dispositivo não casa", {0xB0, 20, 64}, 5, false},
    // relative-twos (complemento de dois)
    {"relative-twos incremento 1 vira +1/64",
     {0xB0, 22, 1},
     0,
     true,
     ControlKind::Knob,
     1,
     0,
     1,
     1 / 64.0f,
     true},
    {"relative-twos 63 vira 63/64", {0xB0, 22, 63}, 0, true, ControlKind::Knob, 1, 0, 1, 63 / 64.0f, true},
    {"relative-twos 127 vira -1/64", {0xB0, 22, 127}, 0, true, ControlKind::Knob, 1, 0, 1, -1 / 64.0f, true},
    {"relative-twos 65 vira -63/64", {0xB0, 22, 65}, 0, true, ControlKind::Knob, 1, 0, 1, -63 / 64.0f, true},
    {"relative-twos 64 vira -1", {0xB0, 22, 64}, 0, true, ControlKind::Knob, 1, 0, 1, -1.0f, true},
    // relative-binoffset (64 = parado)
    {"relative-binoffset 64 vira 0", {0xB0, 23, 64}, 0, true, ControlKind::Knob, 2, 0, 1, 0.0f, true},
    {"relative-binoffset 65 vira +1/64",
     {0xB0, 23, 65},
     0,
     true,
     ControlKind::Knob,
     2,
     0,
     1,
     1 / 64.0f,
     true},
    {"relative-binoffset 63 vira -1/64",
     {0xB0, 23, 63},
     0,
     true,
     ControlKind::Knob,
     2,
     0,
     1,
     -1 / 64.0f,
     true},
    {"relative-binoffset 0 vira -1", {0xB0, 23, 0}, 0, true, ControlKind::Knob, 2, 0, 1, -1.0f, true},
    {"relative-binoffset 127 vira 63/64",
     {0xB0, 23, 127},
     0,
     true,
     ControlKind::Knob,
     2,
     0,
     1,
     63 / 64.0f,
     true},
    // 14 bits: uma mensagem sozinha usa o outro byte como 0
    {"14 bits só MSB 64 vira 8192/16383",
     {0xB1, 5, 64},
     0,
     true,
     ControlKind::Fader,
     1,
     0,
     2,
     8192 / 16383.0f,
     false},
    {"14 bits só LSB 37 vira 127/16383",
     {0xB1, 37, 127},
     0,
     true,
     ControlKind::Fader,
     1,
     0,
     2,
     127 / 16383.0f,
     false},
    {"14 bits MSB 127 vira 16256/16383",
     {0xB1, 5, 127},
     0,
     true,
     ControlKind::Fader,
     1,
     0,
     2,
     16256 / 16383.0f,
     false},
    // pitch bend (-1..1, centro 8192)
    {"pitch bend centro vira 0", {0xE0, 0x00, 0x40}, 0, true, ControlKind::PitchWheel, 0, 0, 1, 0.0f, false},
    {"pitch bend máximo vira 8191/8192",
     {0xE0, 0x7F, 0x7F},
     0,
     true,
     ControlKind::PitchWheel,
     0,
     0,
     1,
     8191 / 8192.0f,
     false},
    {"pitch bend mínimo vira -1",
     {0xE0, 0x00, 0x00},
     0,
     true,
     ControlKind::PitchWheel,
     0,
     0,
     1,
     -1.0f,
     false},
    {"pitch bend em canal errado não casa", {0xE1, 0x00, 0x40}, 0, false},
    // pads por nota
    {"pad nota 36 canal 10 velocity 100 vira 100/127",
     {0x99, 36, 100},
     0,
     true,
     ControlKind::Pad,
     0,
     36,
     10,
     100 / 127.0f,
     false},
    {"pad note on velocity 0 é note off", {0x99, 36, 0}, 0, true, ControlKind::Pad, 0, 36, 10, 0.0f, false},
    {"pad note off 0x89 vira 0", {0x89, 36, 64}, 0, true, ControlKind::Pad, 0, 36, 10, 0.0f, false},
    {"pad em canal errado não casa", {0x91, 36, 100}, 0, false},
    // teclado: faixa de notas do perfil
    {"tecla 60 vira Key 12", {0x90, 60, 127}, 0, true, ControlKind::Key, 12, 60, 1, 1.0f, false},
    {"tecla mínima 48 vira Key 0", {0x90, 48, 64}, 0, true, ControlKind::Key, 0, 48, 1, 64 / 127.0f, false},
    {"tecla máxima 84 vira Key 36", {0x90, 84, 127}, 0, true, ControlKind::Key, 36, 84, 1, 1.0f, false},
    {"tecla abaixo da faixa não casa", {0x90, 47, 100}, 0, false},
    {"tecla acima da faixa não casa", {0x90, 85, 100}, 0, false},
    // botão por nota
    {"botão por nota 10 canal 3 vira Button 1",
     {0x92, 10, 127},
     0,
     true,
     ControlKind::Button,
     1,
     10,
     3,
     1.0f,
     false},
    // mensagens que não são de controle
    {"mensagem curta demais não casa", {0x90, 60}, 0, false},
    {"program change não casa", {0xC0, 5}, 0, false},
};

} // namespace

TEST_CASE("Tabela de mapeamento: cada mensagem e modo vira o evento esperado", "[F4.4]") {
    const auto perfil = perfilTeste();
    for (const auto &c : kTabela) {
        INFO("caso: " << c.nome);
        ProfileMapper mapper(perfil, 0);
        ControlEvent ev{};
        const bool gerou = mapper.map(mensagem(c.bytes, c.device), ev);
        REQUIRE(gerou == c.geraEvento);
        if (!c.geraEvento)
            continue;
        REQUIRE(ev.kind == c.kind);
        REQUIRE(ev.index == c.index);
        REQUIRE(ev.note == c.note);
        REQUIRE(ev.channel == c.channel);
        REQUIRE(ev.relative == c.relative);
        REQUIRE_THAT(ev.value, Catch::Matchers::WithinAbs(c.value, 1e-5));
        REQUIRE(ev.device == 0);
    }
}

TEST_CASE("14 bits: MSB depois LSB chega ao valor cheio", "[F4.4]") {
    const auto perfil = perfilTeste();
    ProfileMapper mapper(perfil, 0);
    ControlEvent ev{};

    REQUIRE(mapper.map(mensagem({0xB1, 5, 0x40}), ev)); // MSB 64
    REQUIRE_THAT(ev.value, Catch::Matchers::WithinAbs(8192 / 16383.0f, 1e-5));

    REQUIRE(mapper.map(mensagem({0xB1, 37, 0x10}), ev)); // LSB 16 (número MSB + 32)
    REQUIRE_THAT(ev.value, Catch::Matchers::WithinAbs((64 * 128 + 16) / 16383.0f, 1e-5));
    REQUIRE(ev.kind == ControlKind::Fader);
    REQUIRE(ev.index == 1);
    REQUIRE_FALSE(ev.relative);
}

TEST_CASE("14 bits: LSB primeiro e MSB depois também chega ao valor cheio", "[F4.4]") {
    const auto perfil = perfilTeste();
    ProfileMapper mapper(perfil, 0);
    ControlEvent ev{};

    REQUIRE(mapper.map(mensagem({0xB1, 37, 0x7F}), ev)); // LSB 127
    REQUIRE(mapper.map(mensagem({0xB1, 5, 0x01}), ev));  // MSB 1
    REQUIRE_THAT(ev.value, Catch::Matchers::WithinAbs((1 * 128 + 127) / 16383.0f, 1e-5));
}

TEST_CASE("map() não aloca memória na thread de áudio", "[F4.4]") {
    const auto perfil = perfilTeste();
    ProfileMapper mapper(perfil, 0);

    // Mensagens preparadas antes de começar a contagem.
    const std::array<RawMidi, 6> entrada{
        mensagem({0xB0, 22, 1}),   mensagem({0xB1, 5, 64}), mensagem({0xE0, 0, 0x40}),
        mensagem({0x99, 36, 100}), mensagem({0x90, 60, 0}), mensagem({0xB0, 99, 1}),
    };

    ControlEvent ev{};
    long eventos = 0;
    gAlocacoesContadas.store(0);
    gContandoAlocacoes.store(true);
    for (int i = 0; i < 1000; ++i)
        for (const auto &raw : entrada)
            eventos += mapper.map(raw, ev) ? 1 : 0;
    gContandoAlocacoes.store(false);

    REQUIRE(eventos > 0);
    REQUIRE(gAlocacoesContadas.load() == 0);
}

TEST_CASE("O contador de alocações do teste de map() detecta alocações de verdade", "[F4.4]") {
    gAlocacoesContadas.store(0);
    gContandoAlocacoes.store(true);
    auto *vetor = new std::vector<int>(100, 7);
    gContandoAlocacoes.store(false);
    const long contadas = gAlocacoesContadas.load();
    delete vetor;
    REQUIRE(contadas >= 2); // o objeto e o buffer do vetor
}
