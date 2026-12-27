#include "app/AppController.h"
#include "firmware/FirmwareRegistry.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <thread>

using namespace cartucho;

namespace {
float renderRms(AppController &controller, uint8_t note, int targetSlot, uint8_t channel = 1) {
    for (int slot = 1; slot <= 8; ++slot)
        controller.setTrackMuted(slot, slot != targetSlot);
    RawMidi on;
    on.device = 0;
    on.bytes = {static_cast<uint8_t>(0x90 | (channel - 1)), note, 110};
    on.size = 3;
    controller.renderRawMidi(on);
    juce::AudioBuffer<float> buffer(2, 4096);
    buffer.clear();
    controller.render(buffer);
    double sum = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            sum += buffer.getSample(c, i) * buffer.getSample(c, i);
    RawMidi off;
    off.device = 0;
    off.bytes = {static_cast<uint8_t>(0x80 | (channel - 1)), note, 0};
    off.size = 3;
    controller.renderRawMidi(off);
    return static_cast<float>(std::sqrt(sum / (2.0 * buffer.getNumSamples())));
}
} // namespace

TEST_CASE("Música padrão abre somente um firmware", "[QA]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-firmware-default");
    REQUIRE(temporary.createDirectory());
    {
        AppController controller(temporary, root.getChildFile("assets"),
                                 [] { return MidiHub::DeviceList{}; });
        const auto state = controller.state();
        CHECK(state.tracks[0].type == TrackType::Firmware);
        for (size_t slot = 1; slot < state.tracks.size(); ++slot)
            CHECK(state.tracks[slot].type == TrackType::Empty);
    }
    temporary.deleteRecursively();
}

TEST_CASE("AppController aceita um dispositivo MIDI de demonstração sem hardware", "[QA][MIDI]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-demo-controller");
    REQUIRE(temporary.createDirectory());
    {
        AppController controller(temporary, root.getChildFile("assets"), [] {
            return MidiHub::DeviceList{{"USB MIDI Device", "cartucho-demo-smk37"}};
        });
        const auto state = controller.state();
        REQUIRE(state.devices.size() == 1);
        CHECK(state.devices.front().connected);
        CHECK(state.devices.front().name == "USB MIDI Device");
        Profile profile;
        CHECK(controller.profileForDevice(state.devices.front().index, profile));
    }
    temporary.deleteRecursively();
}

TEST_CASE("controller troca OberVave e Snoop37 sem interromper o caminho de áudio", "[F3.3][INT]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-firmware-swap");
    temporary.createDirectory();
    AppController controller(temporary, root.getChildFile("assets"), [] { return MidiHub::DeviceList{}; });
    juce::AudioBuffer<float> buffer(2, 2048);
    for (int i = 0; i < 6; ++i) {
        buffer.clear();
        controller.render(buffer);
    }
    controller.collectRetired();

    juce::String error;
    REQUIRE(controller.setFirmware(1, "snoop37", error));
    for (int i = 0; i < 2; ++i) {
        buffer.clear();
        controller.render(buffer);
    }
    CHECK(controller.state().tracks[0].origin == "snoop37");
    CHECK(renderRms(controller, 60, 1) > 0.001f);

    REQUIRE(controller.setFirmware(1, "obervave", error));
    for (int i = 0; i < 2; ++i) {
        buffer.clear();
        controller.render(buffer);
    }
    CHECK(controller.state().tracks[0].origin == "obervave");
    CHECK(renderRms(controller, 60, 1) > 0.001f);
    controller.collectRetired();
    temporary.deleteRecursively();
}

TEST_CASE("AppController mantém firmware e roteamento ao trocar de música", "[INT][review]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-review-firmware");
    REQUIRE(temporary.createDirectory());
    AppController controller(temporary, root.getChildFile("assets"), [] { return MidiHub::DeviceList{}; });
    CHECK(AppController::genericFirmwarePanelKey(60) == 12);
    Profile generic;
    REQUIRE(controller.profileForDevice(0, generic));
    CHECK(generic.keys.channel == 0);
    CHECK(std::any_of(generic.controls.begin(), generic.controls.end(),
                      [](const auto &c) { return c.msg == ProfileMsg::PitchBend; }));
    CHECK(std::any_of(generic.controls.begin(), generic.controls.end(),
                      [](const auto &c) { return c.kind == ControlKind::Pedal && c.number == 64; }));
    CHECK(std::any_of(generic.controls.begin(), generic.controls.end(),
                      [](const auto &c) { return c.kind == ControlKind::ModWheel; }));
    CHECK(controller.autoFitForDevice(0).profileKeys == 128);

    auto next = controller.currentSetlist().songs.front();
    next.name = "Próxima";
    next.key = "D";
    auto list = controller.currentSetlist();
    list.songs.push_back(next);
    juce::String error;
    REQUIRE(controller.replaceSetlist(list, error));
    REQUIRE(controller.loadSong(1, error));
    CHECK(controller.state().tracks[0].type == TrackType::Firmware);
    CHECK(controller.state().tracks[0].origin == next.tracks[0].firmware);
    Framebuffer display;
    LedState leds;
    CHECK(controller.copyFirmwareDisplay(1, display, leds));
    controller.collectRetired();
    temporary.deleteRecursively();
}

TEST_CASE("controller salva setlist e roteamento no appFolder para reinício", "[INT][review]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-persist");
    temporary.createDirectory();
    {
        AppController controller(temporary, root.getChildFile("assets"),
                                 [] { return MidiHub::DeviceList{}; });
        auto list = controller.currentSetlist();
        list.name = "Persistida";
        REQUIRE(controller.saveSetlist(juce::File("test.json"), list).wasOk());
        auto routing = controller.activeRouting();
        routing.zones.clear();
        REQUIRE(controller.saveRouting(juce::File("default.json"), routing).wasOk());
    }
    {
        AppController controller(temporary, root.getChildFile("assets"),
                                 [] { return MidiHub::DeviceList{}; });
        CHECK(controller.currentSetlist().name == "Persistida");
        CHECK(temporary.getChildFile("routing/default.json").existsAsFile());
        CHECK(controller.state().song.isNotEmpty());
        CHECK(controller.activeRouting().zones.empty());
    }
    temporary.deleteRecursively();
}

TEST_CASE("firmware inválido não altera a música ativa", "[INT][review]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-firmware-fail");
    temporary.createDirectory();
    AppController controller(temporary, root.getChildFile("assets"), [] { return MidiHub::DeviceList{}; });
    const auto before = controller.currentSetlist().songs[0].tracks[0].firmware;
    juce::String error;
    CHECK_FALSE(controller.setFirmware(1, "firmware-inexistente", error));
    CHECK(controller.currentSetlist().songs[0].tracks[0].firmware == before);
    temporary.deleteRecursively();
}

TEST_CASE("próxima música prepara em segundo plano e publica no tick de UI", "[INT][review]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-async-song");
    temporary.createDirectory();
    AppController controller(temporary, root.getChildFile("assets"), [] { return MidiHub::DeviceList{}; });
    auto list = controller.currentSetlist();
    auto next = list.songs.front();
    next.name = juce::String::fromUTF8("Assíncrona");
    list.songs.push_back(next);
    juce::String error;
    REQUIRE(controller.replaceSetlist(list, error));
    REQUIRE(controller.nextSong(error));
    CHECK(controller.state().loadingSong);
    CHECK(controller.state().song != "Assíncrona");
    for (int i = 0; i < 100 && controller.state().loadingSong; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        controller.tickUi();
    }
    CHECK(controller.state().song == juce::String::fromUTF8("Assíncrona"));
    CHECK(controller.currentSongIndex() == 1);
    controller.collectRetired();
    temporary.deleteRecursively();
}

TEST_CASE("controller carrega todos os firmwares registrados, duas voltas seguidas", "[FW][INT]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-todos-firmwares");
    temporary.createDirectory();
    {
        AppController controller(temporary, root.getChildFile("assets"),
                                 [] { return MidiHub::DeviceList{}; });
        juce::AudioBuffer<float> buffer(2, 2048);
        const auto settle = [&] {
            for (int i = 0; i < 12; ++i) {
                buffer.clear();
                controller.render(buffer);
            }
            controller.collectRetired();
        };
        settle();
        for (int round = 0; round < 2; ++round)
            for (const auto &id : cartucho::FirmwareRegistry::instance().ids()) {
                INFO("firmware " << id.toStdString());
                juce::String error;
                const bool loaded = controller.setFirmware(1, id, error);
                INFO(error.toStdString());
                REQUIRE(loaded);
                settle();
                CHECK(controller.state().tracks[0].origin == id);
            }
    }
    temporary.deleteRecursively();
}

TEST_CASE("SMK-37 no perfil genérico toca mesmo com a porta virtual Midi Through presente",
          "[MIDI][regressao]") {
    // Regressão: com dois aparelhos no perfil genérico, só o último da lista era roteado; se fosse a
    // "Midi Through", o SMK-37 aparecia conectado mas não controlava nada.
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    for (const bool throughFirst : {true, false}) {
        auto temporary = juce::File::createTempFile("cartucho-dois-aparelhos");
        REQUIRE(temporary.createDirectory());
        {
            MidiHub::DeviceList list{{"SMK-37 Pro Midi", "smk37-usb"}, {"Midi Through Port-0", "through"}};
            if (throughFirst)
                std::swap(list[0], list[1]);
            AppController controller(temporary, root.getChildFile("assets"), [list] { return list; });
            int smk = -1;
            for (const auto &device : controller.state().devices)
                if (device.name.contains("SMK-37"))
                    smk = device.index;
            INFO("Midi Through primeiro: " << throughFirst << ", índice do SMK-37: " << smk);
            REQUIRE(smk >= 0);
            juce::AudioBuffer<float> buffer(2, 2048);
            for (int i = 0; i < 12; ++i) {
                buffer.clear();
                controller.render(buffer);
            }
            controller.collectRetired();
            const auto rms = [&controller] {
                juce::AudioBuffer<float> audio(2, 4096);
                audio.clear();
                controller.render(audio);
                return audio.getRMSLevel(0, 0, audio.getNumSamples());
            };
            CHECK(rms() < 1.0e-4f); // silêncio antes da nota
            RawMidi on;
            on.device = static_cast<uint16_t>(smk);
            on.bytes = {0x90, 60, 110};
            on.size = 3;
            controller.renderRawMidi(on);
            CHECK(rms() > 0.001f); // a nota do SMK-37 chega ao firmware
        }
        temporary.deleteRecursively();
    }
}

TEST_CASE("SMK-37 com três portas ALSA entra uma vez só, com o perfil próprio", "[MIDI][F4.2]") {
    // Como no Linux: "Private" e "Master" repetem tudo; a terceira porta manda nota 0 ao apertar botões.
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-smk37-portas");
    REQUIRE(temporary.createDirectory());
    {
        const MidiHub::DeviceList list{{"Midi Through Port-0", "14-0"},
                                       {"SMK-37 Pro-Private", "28-0"},
                                       {"SMK-37 Pro-Master", "28-1"},
                                       {"MIDI 3-0-2", "28-2"}};
        AppController controller(temporary, root.getChildFile("assets"), [list] { return list; });
        std::map<juce::String, int> index;
        for (const auto &device : controller.state().devices)
            index[device.name] = device.index;
        Profile profile;
        REQUIRE(controller.profileForDevice(index["SMK-37 Pro-Private"], profile));
        CHECK(profile.id == "m-vave-smk37-pro");
        juce::AudioBuffer<float> buffer(2, 2048);
        for (int i = 0; i < 12; ++i) {
            buffer.clear();
            controller.render(buffer);
        }
        controller.collectRetired();
        // Energia que a nota acrescenta: bloco depois / bloco antes (a cauda da nota anterior só decai).
        const auto added = [&controller](int deviceIndex, uint8_t note) {
            const auto block = [&controller] {
                juce::AudioBuffer<float> audio(2, 4096);
                audio.clear();
                controller.render(audio);
                return audio.getRMSLevel(0, 0, audio.getNumSamples());
            };
            for (int i = 0; i < 4; ++i)
                block();
            const float before = block();
            RawMidi on;
            on.device = static_cast<uint16_t>(deviceIndex);
            on.bytes = {0x90, note, 110};
            on.size = 3;
            controller.renderRawMidi(on);
            const float after = block();
            RawMidi off = on;
            off.bytes = {0x80, note, 0};
            controller.renderRawMidi(off);
            return after / std::max(before, 1.0e-6f);
        };
        CHECK(added(index["SMK-37 Pro-Private"], 60) > 3.0f); // porta mantida: a nota soa
        CHECK(added(index["SMK-37 Pro-Master"], 62) < 1.05f); // espelho: nada novo
        CHECK(added(index["MIDI 3-0-2"], 0) < 1.05f);         // terceira porta: nada novo
    }
    temporary.deleteRecursively();
}

TEST_CASE("K1-K8 e F1-F4 do SMK-37 chegam ao firmware e ao painel", "[MIDI][F4.2]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-smk37-knobs");
    REQUIRE(temporary.createDirectory());
    {
        const MidiHub::DeviceList list{{"SMK-37 Pro-Private", "28-0"}};
        AppController controller(temporary, root.getChildFile("assets"), [list] { return list; });
        const auto device = static_cast<uint16_t>(controller.state().devices.front().index);
        juce::AudioBuffer<float> buffer(2, 512);
        controller.render(buffer);
        controller.collectRetired();
        const auto send = [&](uint8_t status, uint8_t number, uint8_t value) {
            RawMidi raw;
            raw.device = device;
            raw.bytes = {status, number, value};
            raw.size = 3;
            controller.renderRawMidi(raw);
        };
        for (uint8_t k = 0; k < 8; ++k)
            send(0xb5, static_cast<uint8_t>(48 + k), static_cast<uint8_t>(10 + k * 10)); // canal 6
        for (uint8_t f = 0; f < 4; ++f)
            send(0xb0, static_cast<uint8_t>(64 + f), static_cast<uint8_t>(20 + f * 20)); // canal 1
        buffer.clear();
        controller.render(buffer);
        AppController::FirmwarePanelState panel;
        REQUIRE(controller.copyFirmwarePanelState(1, panel));
        for (int k = 0; k < 8; ++k) {
            INFO("K" << k + 1);
            CHECK(panel.knobs[static_cast<size_t>(k)] == Catch::Approx((10 + k * 10) / 127.0f).margin(0.01));
        }
        for (int f = 0; f < 4; ++f) {
            INFO("F" << f + 1);
            CHECK(panel.faders[static_cast<size_t>(f)] == Catch::Approx((20 + f * 20) / 127.0f).margin(0.01));
        }
    }
    temporary.deleteRecursively();
}

TEST_CASE("Com dois controladores só o escolhido controla o app e o outro fica livre", "[MIDI][escolha]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-escolha");
    REQUIRE(temporary.createDirectory());
    // O índice 0 tem sempre o mapeador do teclado virtual da tela; na prática é a "Midi Through" (14-0).
    const MidiHub::DeviceList list{{"Midi Through Port-0", "14-0"},
                                   {"SMK-37 Pro-Private", "28-0"},
                                   {"SMK-37 Pro-Master", "28-1"},
                                   {"Keystation 49", "32-0"}};
    const auto added = [](AppController &controller, int deviceIndex, uint8_t note) {
        const auto block = [&controller] {
            juce::AudioBuffer<float> audio(2, 4096);
            audio.clear();
            controller.render(audio);
            return audio.getRMSLevel(0, 0, audio.getNumSamples());
        };
        for (int i = 0; i < 4; ++i)
            block();
        const float before = block();
        RawMidi on;
        on.device = static_cast<uint16_t>(deviceIndex);
        on.bytes = {0x90, note, 110};
        on.size = 3;
        controller.renderRawMidi(on);
        const float after = block();
        RawMidi off = on;
        off.bytes = {0x80, note, 0};
        controller.renderRawMidi(off);
        return after / std::max(before, 1.0e-6f);
    };
    {
        AppController controller(temporary, root.getChildFile("assets"), [list] { return list; });
        const auto controllers = controller.controllers();
        REQUIRE(controllers.size() ==
                2); // SMK-37 (duas portas = um aparelho) e o Keystation; sem Midi Through
        const auto smk = std::find_if(controllers.begin(), controllers.end(),
                                      [](const auto &c) { return c.name.startsWith("SMK-37"); });
        const auto other = std::find_if(controllers.begin(), controllers.end(),
                                        [](const auto &c) { return c.name == "Keystation 49"; });
        REQUIRE(smk != controllers.end());
        REQUIRE(other != controllers.end());
        CHECK(smk->name == "SMK-37 Pro");
        CHECK(smk->active);         // sem escolha: o SMK-37 controla
        CHECK_FALSE(other->active); // o outro fica livre
        juce::AudioBuffer<float> warm(2, 2048);
        for (int i = 0; i < 12; ++i) {
            warm.clear();
            controller.render(warm);
        }
        controller.collectRetired();
        CHECK(added(controller, smk->index, 60) > 3.0f);
        CHECK(added(controller, other->index, 62) < 1.05f); // aparelho livre: o app ignora

        controller.selectController(other->id);
        const auto after = controller.controllers();
        const auto smk2 = std::find_if(after.begin(), after.end(),
                                       [](const auto &c) { return c.name.startsWith("SMK-37"); });
        const auto other2 =
            std::find_if(after.begin(), after.end(), [](const auto &c) { return c.name == "Keystation 49"; });
        CHECK_FALSE(smk2->active);
        CHECK(other2->active);
        CHECK(added(controller, other2->index, 60) > 3.0f);
        CHECK(added(controller, smk2->index, 64) < 1.05f);
    }
    {
        // A escolha é lembrada na próxima abertura.
        AppController controller(temporary, root.getChildFile("assets"), [list] { return list; });
        const auto controllers = controller.controllers();
        const auto other = std::find_if(controllers.begin(), controllers.end(),
                                        [](const auto &c) { return c.name == "Keystation 49"; });
        REQUIRE(other != controllers.end());
        CHECK(other->active);
    }
    temporary.deleteRecursively();
}

TEST_CASE("Teclado sem perfil segue a nota real nas oitavas e solta a tecla certa", "[MIDI][oitavas]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-oitavas");
    REQUIRE(temporary.createDirectory());
    {
        const MidiHub::DeviceList list{{"Midi Through Port-0", "14-0"}, {"Keystation 61", "32-0"}};
        AppController controller(temporary, root.getChildFile("assets"), [list] { return list; });
        uint16_t keyboard = 0;
        for (const auto &device : controller.state().devices)
            if (device.name == "Keystation 61")
                keyboard = device.index;
        REQUIRE(keyboard > 0);
        const auto blocks = [&controller](int count) {
            juce::AudioBuffer<float> audio(2, 256);
            for (int i = 0; i < count; ++i) {
                audio.clear();
                controller.render(audio);
            }
        };
        const auto send = [&](uint8_t status, uint8_t note) {
            RawMidi raw;
            raw.device = keyboard;
            raw.bytes = {status, note, 100};
            raw.size = 3;
            controller.renderRawMidi(raw);
        };
        const auto keys = [&controller] {
            AppController::FirmwarePanelState panel;
            REQUIRE(controller.copyFirmwarePanelState(1, panel));
            return panel.keys;
        };
        blocks(40);
        controller.collectRetired();
        // C3..C6 (48..84): como sempre, sem mexer na oitava.
        send(0x90, 60);
        blocks(2);
        CHECK(keys() == (uint64_t{1} << 12));
        send(0x80, 60);
        blocks(2);
        CHECK(keys() == 0);
        // C2 (36) está abaixo da janela: a oitava desce uma vez e a tecla 0 toca (nota 36, não 48).
        send(0x90, 36);
        blocks(8);
        CHECK(keys() == (uint64_t{1} << 0));
        // C7 (96) pede +2 oitavas em relação a -1: duas trocas, sem soltar a C2 que continua tocando.
        send(0x90, 96);
        blocks(16);
        CHECK(keys() == ((uint64_t{1} << 0) | (uint64_t{1} << 36)));
        // O note off acerta as mesmas teclas mesmo com a oitava do firmware já trocada.
        send(0x80, 36);
        send(0x80, 96);
        blocks(8);
        CHECK(keys() == 0);
    }
    temporary.deleteRecursively();
}

TEST_CASE("Cada firmware lembra knobs e faders ao trocar e voltar, e depois de reabrir o app",
          "[persistencia]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    auto temporary = juce::File::createTempFile("cartucho-persistencia");
    REQUIRE(temporary.createDirectory());
    const std::array<const char *, 5> firmwares{"atelier", "obervave", "skiff", "x0x", "zen1"};
    {
        AppController controller(temporary, root.getChildFile("assets"));
        const auto settle = [&controller](int blocks) {
            juce::AudioBuffer<float> audio(2, 256);
            for (int i = 0; i < blocks; ++i) {
                audio.clear();
                controller.render(audio);
                if (i % 4 == 0)
                    controller.tickUi();
            }
            controller.collectRetired();
        };
        const auto switchTo = [&](const char *id) {
            juce::String error;
            for (int attempt = 0; attempt < 40; ++attempt) {
                if (controller.setFirmware(1, id, error)) {
                    settle(50);
                    return true;
                }
                settle(20);
            }
            return false;
        };
        for (const char *id : firmwares) {
            INFO(id);
            REQUIRE(switchTo(id));
            for (int k = 0; k < 8; ++k)
                controller.playFirmwareControl(ControlKind::Knob, k, 0.15f + 0.1f * static_cast<float>(k));
            for (int f = 0; f < 4; ++f)
                controller.playFirmwareControl(ControlKind::Fader, f, 0.2f + 0.2f * static_cast<float>(f));
            settle(40);
            REQUIRE(switchTo(std::string(id) == "zen1" ? "obervave" : "zen1"));
            REQUIRE(switchTo(id));
            settle(80);
            AppController::FirmwarePanelState after;
            REQUIRE(controller.copyFirmwarePanelState(1, after));
            for (int k = 0; k < 8; ++k)
                CHECK(after.knobs[static_cast<size_t>(k)] ==
                      Catch::Approx(0.15f + 0.1f * static_cast<float>(k)).margin(0.02f));
            for (int f = 0; f < 4; ++f)
                CHECK(after.faders[static_cast<size_t>(f)] ==
                      Catch::Approx(0.2f + 0.2f * static_cast<float>(f)).margin(0.02f));
        }
        REQUIRE(switchTo("obervave"));
    }
    {
        // Reabrir o app: o OberVave volta com os mesmos ajustes (o arquivo é gravado ao fechar).
        AppController controller(temporary, root.getChildFile("assets"));
        juce::AudioBuffer<float> audio(2, 256);
        const auto run = [&](int blocks) {
            for (int i = 0; i < blocks; ++i) {
                audio.clear();
                controller.render(audio);
                if (i % 4 == 0)
                    controller.tickUi();
            }
            controller.collectRetired();
        };
        run(60);
        juce::String error;
        for (int attempt = 0; attempt < 40 && !controller.setFirmware(1, "obervave", error); ++attempt)
            run(20);
        run(120);
        AppController::FirmwarePanelState panel;
        REQUIRE(controller.copyFirmwarePanelState(1, panel));
        CHECK(controller.activeFirmwareId() == "obervave");
        CHECK(panel.knobs[3] == Catch::Approx(0.45f).margin(0.02f));
        CHECK(panel.faders[2] == Catch::Approx(0.6f).margin(0.02f));
    }
    temporary.deleteRecursively();
}
