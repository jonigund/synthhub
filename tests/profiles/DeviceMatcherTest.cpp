#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "profiles/DeviceMatcher.h"

using namespace cartucho;

namespace {

// Probe de teste: responde com respostas gravadas e registra os pedidos recebidos.
class ReplayProbe : public IdentityProbe {
  public:
    std::vector<juce::String> outputs;
    std::vector<uint8_t> reply; // resposta gravada; vazia = sem resposta
    int requests = 0;
    std::vector<uint8_t> lastRequest;
    int lastTimeoutMs = -1;

    bool hasOutput(const juce::String &portName) const override {
        for (const auto &o : outputs)
            if (o == portName)
                return true;
        return false;
    }

    std::vector<uint8_t> requestIdentity(const juce::String &, const std::vector<uint8_t> &request,
                                         int timeoutMs) override {
        ++requests;
        lastRequest = request;
        lastTimeoutMs = timeoutMs;
        return reply;
    }
};

// Resposta de identidade gravada no formato Universal Non-Real Time (F0 7E <dev> 06 02 ... F7).
// Os bytes do fabricante (00 20 6B) são de exemplo para o teste, não de um aparelho real.
const std::vector<uint8_t> kReplyAlpha{0xF0, 0x7E, 0x00, 0x06, 0x02, 0x00, 0x20, 0x6B, 0x02,
                                       0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0xF7};
const std::vector<uint8_t> kReplyDesconhecida{0xF0, 0x7E, 0x00, 0x06, 0x02, 0x7D, 0x01, 0x02, 0x03,
                                              0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0xF7};

Profile perfil(const char *id, std::vector<const char *> portPatterns, const char *identity = nullptr) {
    Profile p;
    p.id = id;
    p.name = id;
    for (auto *pattern : portPatterns)
        p.match.portNameContains.add(pattern);
    if (identity != nullptr)
        p.match.identity = juce::String(identity);
    return p;
}

std::vector<Profile> catalogo() {
    return {perfil("alpha", {"Alpha Controller"}, "00 20 6B 02"), perfil("smk37", {"SMK-37"})};
}

} // namespace

TEST_CASE("Resposta de identidade escolhe o perfil certo mesmo com nome de outro perfil", "[F4.3]") {
    ReplayProbe probe;
    probe.outputs = {"SMK-37 MIDI"};
    probe.reply = kReplyAlpha;

    const auto m = DeviceMatcher::match(catalogo(), "SMK-37 MIDI", probe);
    REQUIRE(m.index == 0);
    REQUIRE(m.reason == MatchReason::Identity);
    REQUIRE(probe.requests == 1);
}

TEST_CASE("Sem resposta de identidade, vale o nome da porta", "[F4.3]") {
    ReplayProbe probe;
    probe.outputs = {"SMK-37 MIDI"};
    probe.reply = {};

    const auto m = DeviceMatcher::match(catalogo(), "SMK-37 MIDI", probe);
    REQUIRE(m.index == 1);
    REQUIRE(m.reason == MatchReason::PortName);
}

TEST_CASE("Pedido de identidade padrão é F0 7E 7F 06 01 F7 com espera de 500 ms", "[F4.3]") {
    ReplayProbe probe;
    probe.outputs = {"SMK-37 MIDI"};

    (void)DeviceMatcher::match(catalogo(), "SMK-37 MIDI", probe);
    REQUIRE(probe.requests == 1);
    REQUIRE(probe.lastRequest == std::vector<uint8_t>{0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7});
    REQUIRE(probe.lastTimeoutMs == 500);
}

TEST_CASE("Resposta que não bate com nenhum perfil cai no nome da porta", "[F4.3]") {
    ReplayProbe probe;
    probe.outputs = {"SMK-37 MIDI"};
    probe.reply = kReplyDesconhecida;

    const auto m = DeviceMatcher::match(catalogo(), "SMK-37 MIDI", probe);
    REQUIRE(m.index == 1);
    REQUIRE(m.reason == MatchReason::PortName);
}

TEST_CASE("Sem nenhuma correspondência o resultado é sem perfil", "[F4.3]") {
    ReplayProbe probe;
    probe.outputs = {"Teclado Qualquer"};
    probe.reply = {};

    const auto m = DeviceMatcher::match(catalogo(), "Teclado Qualquer", probe);
    REQUIRE(m.index == -1);
    REQUIRE(m.reason == MatchReason::None);
}

TEST_CASE("Porta sem saída de mesmo nome não recebe pedido de identidade", "[F4.3]") {
    ReplayProbe probe; // nenhuma saída cadastrada
    probe.reply = kReplyAlpha;

    const auto m = DeviceMatcher::match(catalogo(), "SMK-37 MIDI", probe);
    REQUIRE(probe.requests == 0);
    REQUIRE(m.index == 1);
    REQUIRE(m.reason == MatchReason::PortName);
}

TEST_CASE("Nome da porta ignora caixa e aceita trecho", "[F4.3]") {
    const auto m = DeviceMatcher::choose(catalogo(), "smk-37 usb midi", {});
    REQUIRE(m.index == 1);
    REQUIRE(m.reason == MatchReason::PortName);
}

TEST_CASE("Padrão vazio não casa com qualquer porta", "[F4.3]") {
    const std::vector<Profile> vazio{perfil("vazio", {""})};
    const auto m = DeviceMatcher::choose(vazio, "Qualquer porta", {});
    REQUIRE(m.index == -1);
}

TEST_CASE("Identidade compara bytes, ignorando espaços e caixa", "[F4.3]") {
    const std::vector<Profile> p{perfil("alpha", {"Outra"}, "00206b02")};
    const auto m = DeviceMatcher::choose(p, "Porta X", kReplyAlpha);
    REQUIRE(m.index == 0);
    REQUIRE(m.reason == MatchReason::Identity);
}

TEST_CASE("Identidade só casa em fronteira de byte, não no meio de um byte", "[F4.3]") {
    // A resposta tem bytes 6B 02; o texto hex "6B0200" contém "B020", mas isso não é o byte 0xB0 seguido de
    // 0x20.
    const std::vector<Profile> desalinhado{perfil("desalinhado", {"Outra"}, "B0 20")};
    REQUIRE(DeviceMatcher::choose(desalinhado, "Porta X", kReplyAlpha).index == -1);

    const std::vector<Profile> alinhado{perfil("alinhado", {"Outra"}, "6B 02 00 00")};
    REQUIRE(DeviceMatcher::choose(alinhado, "Porta X", kReplyAlpha).index == 0);
}
