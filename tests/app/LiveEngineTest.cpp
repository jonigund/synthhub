// Modo Live dentro do app: cenas, troca de som, pads e volta ao normal.
#include "../sf2/SyntheticSf2.h"
#include "app/AppController.h"
#include "firmware/FirmwareRegistry.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdlib>
#include <new>

using namespace cartucho;

namespace {
thread_local bool countAllocations = false;
thread_local size_t allocations = 0;
} // namespace

void *operator new(std::size_t size) {
    if (countAllocations)
        ++allocations;
    if (void *memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc();
}
void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

namespace {
constexpr int kBlock = 256;

struct Pasta {
    juce::File file = juce::File::createTempFile("cartucho-live");
    Pasta() { REQUIRE(file.createDirectory()); }
    ~Pasta() { file.deleteRecursively(); }
};

struct Palco {
    AppController app;
    juce::AudioBuffer<float> buffer{2, kBlock};
    std::vector<float> gravado; // canal esquerdo
    size_t alocacoes = 0;
    uint16_t aparelho = 0;

    explicit Palco(const juce::File &folder, const char *porta = nullptr)
        : app(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"), [porta] {
              return porta == nullptr ? MidiHub::DeviceList{} : MidiHub::DeviceList{{porta, "teste-usb"}};
          }) {
        for (const auto &d : app.state().devices)
            if (d.connected)
                aparelho = d.index;
        roda(20);
    }
    live::LiveBackend &live() { return app.live(); }
    void bloco() {
        buffer.clear();
        allocations = 0;
        countAllocations = true;
        app.render(buffer);
        countAllocations = false;
        alocacoes += allocations;
        gravado.insert(gravado.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + kBlock);
    }
    void roda(int blocos) {
        for (int i = 0; i < blocos; ++i) {
            bloco();
            app.tickUi();
        }
    }
    // Espera a troca terminar, inclusive cargas em outra thread.
    bool espera(int blocos = 4000) {
        for (int i = 0; i < blocos; ++i) {
            if (!live().status().loading)
                return true;
            roda(1);
            juce::Thread::sleep(1);
        }
        return false;
    }
    bool firmware(const juce::String &id) {
        juce::String error;
        for (int i = 0; i < 60; ++i) {
            if (app.setFirmware(1, id, error)) {
                roda(40);
                return app.activeFirmwareId() == id;
            }
            roda(20);
        }
        return false;
    }
    void midi(uint8_t status, uint8_t numero, uint8_t valor) {
        RawMidi raw;
        raw.device = aparelho;
        raw.bytes = {status, numero, valor};
        raw.size = 3;
        app.renderRawMidi(raw);
    }
    void tecla(int indice, bool apertada) {
        live().control(ControlKind::Key, indice, apertada ? 0.8f : 0.0f, false);
    }
    std::vector<float> trecho(size_t desde) const {
        return {gravado.begin() + static_cast<std::ptrdiff_t>(desde), gravado.end()};
    }
    std::vector<float> nota(int blocos = 80) {
        const auto inicio = gravado.size();
        tecla(12, true);
        roda(blocos);
        tecla(12, false);
        return trecho(inicio);
    }
};

float pico(const std::vector<float> &x) {
    float maior = 0;
    for (const float v : x)
        maior = std::max(maior, std::abs(v));
    return maior;
}
float diferenca(const std::vector<float> &a, const std::vector<float> &b) {
    float maior = a.size() == b.size() ? 0.0f : 99.0f;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        maior = std::max(maior, std::abs(a[i] - b[i]));
    return maior;
}
// Maior salto entre amostras vizinhas: um estalo aparece aqui.
float salto(const std::vector<float> &x) {
    float maior = 0;
    for (size_t i = 1; i < x.size(); ++i)
        maior = std::max(maior, std::abs(x[i] - x[i - 1]));
    return maior;
}
} // namespace

TEST_CASE("Live: a cena traz de volta o mesmo som, de qualquer firmware", "[live]") {
    const Pasta pasta;
    Palco palco(pasta.file);
    const juce::StringArray ids = FirmwareRegistry::instance().ids();
    int option = 0;
    std::vector<juce::String> guardados;
    for (const auto &id : ids) {
        if (id == "sf2player" || option == live::kOptions)
            continue;
        INFO(id);
        REQUIRE(palco.firmware(id));
        for (int k = 0; k < 4; ++k)
            palco.live().control(ControlKind::Knob, k, 0.3f + 0.1f * static_cast<float>(k), false);
        palco.live().control(ControlKind::Fader, 1, 0.6f, false);
        palco.roda(40);
        const auto result = palco.live().store(2, option, {}, false);
        INFO(result.getErrorMessage());
        REQUIRE(result.wasOk());
        const auto info = palco.live().scene(2, option);
        REQUIRE(info.has_value());
        CHECK(info->firmware == id);
        CHECK(info->available);
        CHECK(info->name.isNotEmpty());
        guardados.push_back(id);
        ++option;
    }
    REQUIRE(guardados.size() >= 7);
    const auto normal = palco.app.activeFirmwareId();

    palco.live().setActive(true);
    palco.live().selectBank(2);
    CHECK(palco.app.activeFirmwareId() == normal); // abrir e escolher banco não mudam o som
    const auto toca = [&](int i) {
        palco.live().selectOption(i);
        REQUIRE(palco.espera());
        CHECK(palco.live().status().playingBank == 2);
        CHECK(palco.live().status().playingOption == i);
        CHECK(palco.app.activeFirmwareId() == guardados[static_cast<size_t>(i)]);
        palco.roda(1000); // a anterior termina: até 5 s
        return palco.nota();
    };
    std::vector<std::vector<float>> primeira;
    for (int i = 0; i < option; ++i)
        primeira.push_back(toca(i));
    for (int i = option; --i >= 0;) { // outra ordem: nada da cena anterior pode sobrar
        INFO(guardados[static_cast<size_t>(i)]);
        const auto segunda = toca(i);
        CHECK(diferenca(primeira[static_cast<size_t>(i)], segunda) == 0.0f);
        if (guardados[static_cast<size_t>(i)] == "atelier")
            CHECK(pico(segunda) > 0.005f);
    }
    CHECK(palco.alocacoes == 0);
}

TEST_CASE("Live: a nota presa segue inteira na troca e termina sozinha", "[live]") {
    // A mesma sessão com e sem a troca. O som novo fica calado (ninguém toca nele), então a diferença entre
    // as duas é exatamente o que a troca fez com a nota antiga.
    const auto sessao = [](bool troca, size_t &fimDaPresa, float &sobra, bool &terminou) {
        const Pasta pasta;
        Palco palco(pasta.file, "SMK-37 Pro Midi");
        REQUIRE(palco.firmware("skiff"));
        REQUIRE(palco.live().store(0, 1, "Outro", false).wasOk());
        REQUIRE(palco.firmware("atelier"));
        palco.live().setActive(true);
        palco.gravado.clear();
        palco.midi(0x90, 60, 100);
        palco.roda(40);
        if (troca) {
            palco.live().selectOption(1);
            REQUIRE(palco.app.activeFirmwareId() == "skiff");
        }
        palco.roda(200); // a tecla continua presa: mais de 1 s
        fimDaPresa = palco.gravado.size();
        palco.midi(0x80, 60, 0); // a tecla é do som antigo, e é ele que precisa saber que ela subiu
        palco.roda(static_cast<int>(48000 * 6 / kBlock));
        sobra = pico(std::vector<float>(palco.gravado.end() - 4800, palco.gravado.end()));
        terminou = palco.live().store(0, 2, "Livre", false).wasOk();
        CHECK(palco.alocacoes == 0);
        return palco.gravado;
    };
    size_t fim = 0;
    float sobra = 0, ignorado = 0;
    bool terminou = false;
    const auto com = sessao(true, fim, sobra, terminou);
    const auto sem = sessao(false, fim, ignorado, terminou);
    const std::vector<float> comPresa(com.begin(), com.begin() + static_cast<std::ptrdiff_t>(fim)),
        semPresa(sem.begin(), sem.begin() + static_cast<std::ptrdiff_t>(fim));
    CHECK(pico(semPresa) > 0.005f);
    CHECK(diferenca(comPresa, semPresa) < 1.0e-6f);
    CHECK(salto(com) <= salto(sem) * 1.02f);
    CHECK(sobra < 1.0e-4f);
}

TEST_CASE("Live: trocar entre dois sons do mesmo firmware não estala", "[live]") {
    const Pasta pasta;
    Palco palco(pasta.file);
    REQUIRE(palco.firmware("atelier"));
    palco.app.selectSound(0);
    palco.roda(20);
    REQUIRE(palco.live().store(0, 0, "Um", false).wasOk());
    palco.app.selectSound(9);
    palco.roda(20);
    REQUIRE(palco.live().store(0, 1, "Dois", false).wasOk());
    palco.live().setActive(true);
    palco.live().selectOption(0);
    REQUIRE(palco.espera());
    palco.roda(20);
    palco.tecla(12, true);
    const auto antes = palco.gravado.size();
    palco.roda(60);
    const float normal = salto(palco.trecho(antes));
    palco.live().selectOption(1);
    const auto inicio = palco.gravado.size();
    REQUIRE(palco.espera());
    const auto demora = palco.gravado.size() - inicio;
    INFO("troca em " << demora << " amostras");
    CHECK(demora <= 48000 / 25); // até 40 ms com a interface a cada bloco
    palco.roda(60);
    CHECK(palco.app.currentSound() == 9);
    CHECK(salto(palco.trecho(inicio)) <= normal * 1.1f);
    palco.tecla(12, false);
    palco.roda(20);
    CHECK(pico(palco.nota()) > 0.005f); // e o novo toca
    CHECK(palco.alocacoes == 0);
}

TEST_CASE("Live: cenas não mudam o instrumento normal e sair devolve o que havia", "[live]") {
    const Pasta pasta;
    Palco palco(pasta.file);
    REQUIRE(palco.firmware("atelier"));
    palco.app.selectSound(7);
    palco.roda(10);
    REQUIRE(palco.live().store(0, 0, "Guardado", false).wasOk());
    palco.app.selectSound(3);
    palco.live().control(ControlKind::Fader, 0, 0.4f, false);
    palco.roda(60);
    AppController::FirmwarePanelState antes;
    REQUIRE(palco.app.copyFirmwarePanelState(1, antes));

    palco.live().setActive(true);
    palco.live().selectOption(0);
    REQUIRE(palco.espera());
    palco.roda(40);
    CHECK(palco.app.currentSound() == 7);
    palco.app.selectSound(12); // mexer na cena não a regrava nem chega ao normal
    palco.live().control(ControlKind::Fader, 0, 0.9f, false);
    palco.roda(60);

    juce::String error;
    CHECK_FALSE(palco.app.loadSong(0, error));
    CHECK(error.isNotEmpty());

    palco.live().setActive(false);
    REQUIRE(palco.espera());
    palco.roda(80);
    CHECK(palco.app.activeFirmwareId() == "atelier");
    CHECK(palco.app.currentSound() == 3);
    AppController::FirmwarePanelState depois;
    REQUIRE(palco.app.copyFirmwarePanelState(1, depois));
    CHECK(depois.faders[0] == Catch::Approx(antes.faders[0]).margin(0.001));
    CHECK(palco.live().status().playingOption == -1);
    CHECK(palco.app.loadSong(0, error));

    palco.live().setActive(true);
    palco.live().selectOption(0);
    REQUIRE(palco.espera());
    palco.roda(40);
    CHECK(palco.app.currentSound() == 7);

    // Escolher um instrumento no menu também sai do modo, para o estado normal dele.
    REQUIRE(palco.app.setFirmware(1, "obervave", error));
    REQUIRE(palco.espera());
    palco.roda(40);
    CHECK_FALSE(palco.live().status().active);
    CHECK(palco.app.activeFirmwareId() == "obervave");
    REQUIRE(palco.firmware("atelier"));
    CHECK(palco.app.currentSound() == 3);
}

TEST_CASE("Live: os pads do teclado escolhem banco e opção, ou voltam ao firmware", "[live]") {
    const Pasta pasta;
    Palco palco(pasta.file, "SMK-37 Pro Midi");
    REQUIRE(palco.firmware("obervave"));
    REQUIRE(palco.live().store(3, 2, "Ober", false).wasOk());
    REQUIRE(palco.firmware("atelier"));
    const auto pad = [&](int indice, bool apertado) { // canal 10
        constexpr uint8_t notas[16]{40, 41, 42, 43, 36, 37, 38, 39, 48, 49, 50, 51, 44, 45, 46, 47};
        palco.midi(apertado ? 0x99 : 0x89, notas[indice], apertado ? 100 : 0);
        palco.roda(1);
    };
    const auto noPainel = [&] {
        live::Panel painel;
        REQUIRE(palco.live().copyPanel(painel));
        return painel.pads;
    };
    pad(5, true);
    CHECK(noPainel() == (1u << 5)); // fora do modo, o pad é do firmware
    palco.live().setActive(true);
    pad(5, false);
    CHECK(noPainel() == 0); // apertado antes de abrir o modo: o soltar chega, e não escolhe banco
    CHECK(palco.live().status().bank == 0);

    const auto antes = palco.app.currentSound();
    pad(3, true);
    pad(3, false);
    CHECK(palco.live().status().bank == 3);
    CHECK(palco.app.currentSound() == antes);
    pad(8 + 6, true); // opção vazia: nada acontece
    pad(8 + 6, false);
    CHECK(palco.app.activeFirmwareId() == "atelier");
    CHECK(palco.live().status().error.isEmpty());
    pad(8 + 2, true);
    pad(8 + 2, false);
    REQUIRE(palco.espera());
    CHECK(palco.app.activeFirmwareId() == "obervave");
    CHECK(noPainel() == 0);

    palco.live().setPadsToFirmware(true);
    pad(1, true);
    CHECK(noPainel() == (1u << 1));
    CHECK(palco.live().status().bank == 3);
    pad(1, false);
    palco.live().setPadsToFirmware(false);
    palco.live().control(ControlKind::Pad, 4, 1.0f, false); // os da tela seguem a mesma regra
    palco.live().control(ControlKind::Pad, 4, 0.0f, false);
    palco.roda(2);
    CHECK(palco.live().status().bank == 4);
    CHECK(noPainel() == 0);
}

TEST_CASE("Live: a grade sobrevive ao fechar e recusa arquivos estragados", "[live]") {
    const Pasta pasta;
    juce::String id;
    {
        Palco palco(pasta.file);
        REQUIRE(palco.firmware("atelier"));
        palco.app.selectSound(5);
        palco.roda(10);
        REQUIRE(palco.live().store(1, 1, juce::String::fromUTF8("Órgão de palco"), false).wasOk());
        CHECK(palco.live().store(1, 1, "Por cima", false).failed());
        REQUIRE(palco.live().store(1, 2, "Segundo", false).wasOk());
        REQUIRE(palco.live().swap(1, 1, 7, 7).wasOk());
        REQUIRE(palco.live().rename(1, 2, "Outro nome").wasOk());
        REQUIRE(palco.live().store(1, 3, "Some", false).wasOk());
        REQUIRE(palco.live().clear(1, 3).wasOk());
        CHECK(palco.live().clear(1, 3).failed());
        id = palco.live().scene(1, 2)->id;
        CHECK(pasta.file.getChildFile("live").findChildFiles(juce::File::findFiles, false, "*.cena").size() ==
              2);
    }
    pasta.file.getChildFile("live").getChildFile(id + ".cena").replaceWithText("estragado");
    {
        Palco palco(pasta.file);
        CHECK_FALSE(palco.live().scene(1, 1).has_value());
        REQUIRE(palco.live().scene(7, 7).has_value());
        CHECK(palco.live().scene(7, 7)->name == juce::String::fromUTF8("Órgão de palco"));
        CHECK(palco.live().scene(1, 2)->name == "Outro nome");
        palco.live().setActive(true);
        palco.live().selectBank(1);
        palco.live().selectOption(2);
        CHECK(palco.live().status().error.isNotEmpty());
        CHECK_FALSE(palco.live().status().loading);
        palco.live().selectBank(7);
        palco.live().selectOption(7);
        REQUIRE(palco.espera());
        CHECK(palco.live().status().error.isEmpty());
        CHECK(palco.app.currentSound() == 5);
    }
    const auto grade = pasta.file.getChildFile("live/grade.json");
    grade.replaceWithText("{ isto não é json");
    {
        Palco palco(pasta.file);
        CHECK(palco.live().status().error.isNotEmpty());
        CHECK(grade.getSiblingFile("grade-ilegivel.json").existsAsFile());
    }
}

TEST_CASE("Live: trocas muito rápidas ficam com a última, sem nota presa", "[live]") {
    const Pasta pasta;
    Palco palco(pasta.file);
    const char *ids[]{"atelier", "obervave", "atelier", "skiff", "x0x"};
    for (int i = 0; i < 5; ++i) {
        REQUIRE(palco.firmware(ids[i]));
        REQUIRE(palco.live().store(0, i, {}, false).wasOk());
    }
    palco.live().setActive(true);
    for (int i = 0; i < 150; ++i) {
        palco.tecla(i % 37, true);
        palco.live().selectOption((i * 3) % 5);
        palco.roda(i % 4);
        palco.tecla(i % 37, false);
    }
    palco.live().selectOption(0);
    REQUIRE(palco.espera());
    palco.roda(static_cast<int>(48000 * 8 / kBlock));
    CHECK(palco.app.activeFirmwareId() == "atelier");
    const auto inicio = palco.gravado.size();
    palco.roda(40);
    CHECK(pico(palco.trecho(inicio)) < 1.0e-4f);
    CHECK(palco.alocacoes == 0);
    palco.live().setActive(false);
    REQUIRE(palco.espera());
    CHECK(palco.app.activeFirmwareId() == "x0x");
}

TEST_CASE("Live: cenas de bibliotecas SF2 diferentes, e a biblioteca normal volta", "[live][sf2]") {
    const Pasta pasta;
    const auto folder = pasta.file.getChildFile("soundfonts");
    REQUIRE(folder.createDirectory());
    const auto grave = synth({}, {}, loopedSine(44100, 220.0), 24),
               agudo = synth({}, {}, loopedSine(44100, 880.0), 24);
    REQUIRE(folder.getChildFile("Grave.sf2").replaceWithData(grave.data(), grave.size()));
    REQUIRE(folder.getChildFile("Agudo.sf2").replaceWithData(agudo.data(), agudo.size()));
    Palco palco(pasta.file);
    const auto biblioteca = [&](const char *name) {
        REQUIRE(palco.app.loadSoundFont(folder.getChildFile(juce::String(name) + ".sf2")));
        for (int i = 0; i < 2000; ++i) {
            palco.roda(1);
            juce::Thread::sleep(1);
            const auto catalogo = palco.app.soundCatalog();
            if (!catalogo.presets.empty() && catalogo.presets[0].source == name)
                return true;
        }
        return false;
    };
    REQUIRE(palco.firmware("sf2player"));
    REQUIRE(biblioteca("Grave"));
    palco.app.selectSound(2);
    palco.roda(60);
    REQUIRE(palco.live().store(0, 0, "Grave 2", false).wasOk());
    REQUIRE(biblioteca("Agudo"));
    palco.app.selectSound(20); // fora dos 16 que carregam de saída
    for (int i = 0; i < 200; ++i) {
        palco.roda(1);
        juce::Thread::sleep(1);
    }
    REQUIRE(palco.live().store(0, 1, "Agudo 20", false).wasOk());
    palco.app.selectSound(4);
    palco.roda(60);

    const auto confere = [&](const char *name, int sound) {
        REQUIRE(palco.espera());
        palco.roda(40);
        CHECK(palco.app.activeFirmwareId() == "sf2player");
        CHECK(palco.app.currentSound() == sound);
        CHECK(palco.app.soundCatalog().presets[0].source == name);
        CHECK(pico(palco.nota(20)) > 0.001f);
    };
    palco.live().setActive(true);
    for (int volta = 0; volta < 3; ++volta) {
        palco.live().selectOption(0);
        confere("Grave", 2);
        palco.live().selectOption(1);
        confere("Agudo", 20);
    }
    palco.live().selectOption(0);
    confere("Grave", 2);
    palco.live().setActive(false);
    confere("Agudo", 4); // o normal não foi tocado pelas cenas

    // Saindo para outro instrumento, a biblioteca volta depois, sem atrasar o som.
    REQUIRE(palco.firmware("atelier"));
    palco.live().setActive(true);
    palco.live().selectOption(0);
    confere("Grave", 2);
    palco.live().setActive(false);
    REQUIRE(palco.espera());
    CHECK(palco.app.activeFirmwareId() == "atelier");
    for (int i = 0; i < 2500; ++i) {
        palco.roda(1);
        if (i % 4 == 0)
            juce::Thread::sleep(1);
    }
    REQUIRE(palco.firmware("sf2player"));
    confere("Agudo", 4);

    REQUIRE(folder.getChildFile("Grave.sf2").deleteFile());
    CHECK_FALSE(palco.live().scene(0, 0)->available);
    palco.live().setActive(true);
    palco.live().selectOption(0);
    CHECK(palco.live().status().error.isNotEmpty());
    confere("Agudo", 4);
}

TEST_CASE("Live: um passo de knob na tela é um passo pequeno em qualquer firmware", "[live]") {
    const Pasta pasta;
    Palco palco(pasta.file);
    live::Panel painel;
    for (const char *id : {"atelier", "obervave"}) {
        INFO(id);
        REQUIRE(palco.firmware(id));
        palco.live().control(ControlKind::Knob, 4, 0.5f, false);
        palco.live().control(ControlKind::Knob, 3, 0.5f, false);
        palco.roda(10);
        juce::Thread::sleep(350);
        for (int i = 0; i < 8; ++i) // vários passos antes de o áudio ler o primeiro
            palco.live().control(ControlKind::Knob, 4, 1.0f, true);
        palco.roda(2);
        REQUIRE(palco.live().copyPanel(painel));
        CHECK(painel.knobs[4] == Catch::Approx(0.625f).margin(0.01));
        palco.live().control(ControlKind::Knob, 3, -2.0f, true);
        palco.roda(2);
        REQUIRE(palco.live().copyPanel(painel));
        if (juce::String(id) == "atelier")
            CHECK(painel.knobs[3] == Catch::Approx(0.46875f).margin(0.01));
        else
            CHECK(painel.knobs[3] == 0.0f); // encoder em repouso
    }
}
