#include "app/AppController.h"
#include "firmware/FirmwareRegistry.h"
#include "ui/FirmwareScreen.h"
#include "ui/design/Controls.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <thread>

namespace {
cartucho::ui::design::Knob *findKnob(juce::Component &root) {
    if (auto *knob = dynamic_cast<cartucho::ui::design::Knob *>(&root))
        return knob;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto *knob = findKnob(*root.getChildComponent(i)))
            return knob;
    return nullptr;
}

int findDevice(cartucho::AppController &controller) {
    for (const auto &item : controller.state().devices)
        if (item.name == "Cartucho panel learn test" && item.connected)
            return item.index;
    return -1;
}

bool waitForDevice(cartucho::AppController &controller) {
    for (int attempt = 0; attempt < 250; ++attempt) {
        if (findDevice(controller) >= 0)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

// Só as portas virtuais criadas pelos próprios testes: um teclado real ligado (e tocado) durante os testes
// não pode ser capturado pelo aprendizado, que aceita a primeira mensagem de qualquer aparelho.
cartucho::MidiHub::DeviceList testDevicesOnly() {
    cartucho::MidiHub::DeviceList devices;
    for (const auto &device : juce::MidiInput::getAvailableDevices())
        if (device.name.startsWith("Cartucho "))
            devices.push_back(device);
    return devices;
}

void pump(cartucho::AppController &controller, int attempts = 100) {
    juce::AudioBuffer<float> audio(2, 256);
    for (int attempt = 0; attempt < attempts; ++attempt) {
        audio.clear();
        controller.render(audio);
        controller.tickUi();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void settleScene(cartucho::AppController &controller) {
    juce::AudioBuffer<float> audio(2, 2048);
    for (int i = 0; i < 12; ++i) {
        audio.clear();
        controller.render(audio);
    }
    controller.collectRetired();
}

bool learn(cartucho::AppController &controller, juce::MidiOutput &output, const juce::String &target,
           cartucho::ControlKind kind, int index, const juce::MidiMessage &message) {
    if (!controller.beginPanelLearn(target, kind, index))
        return false;
    output.sendMessageNow(message);
    for (int attempt = 0;
         attempt < 100 && controller.panelLearnStatus() == cartucho::AppController::PanelLearnStatus::Waiting;
         ++attempt) {
        pump(controller, 1);
    }
    return controller.panelLearnStatus() == cartucho::AppController::PanelLearnStatus::Learned;
}

void sendAndPump(cartucho::AppController &controller, juce::MidiOutput &output,
                 const juce::MidiMessage &message);

TEST_CASE("Troca e aprendizado do painel funcionam em todos os firmwares registrados",
          "[app][learn][firmware]") {
    auto output = juce::MidiOutput::createNewDevice("Cartucho panel learn test");
    if (!output)
        SKIP("JUCE MIDI virtual devices are unavailable on this system");
    auto folder = juce::File::createTempFile("cartucho-all-firmware-learn");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           testDevicesOnly);
        if (!waitForDevice(controller))
            SKIP("JUCE did not expose the virtual MIDI input to AppController");
        const auto ids = cartucho::FirmwareRegistry::instance().ids();
        REQUIRE(ids.size() >= 8);
        juce::String error;
        for (const auto &id : ids) {
            INFO("firmware=" << id);
            settleScene(controller);
            REQUIRE(controller.setFirmware(1, id, error));
            controller.prepareForAudio(48000.0, 256);
            REQUIRE(learn(controller, *output, "knob:0", cartucho::ControlKind::Knob, 0,
                          juce::MidiMessage::controllerEvent(1, 17, 32)));
            CHECK(controller.firmwareMappingsCount(id) == 1);
        }
    }
    folder.deleteRecursively();
}

void sendAndPump(cartucho::AppController &controller, juce::MidiOutput &output,
                 const juce::MidiMessage &message) {
    output.sendMessageNow(message);
    pump(controller, 20);
}
} // namespace

TEST_CASE(
    "Aprendizado do painel usa MIDI virtual, persiste por dispositivo e tem prioridade sobre perfil genérico",
    "[app][learn]") {
    auto output = juce::MidiOutput::createNewDevice("Cartucho panel learn test");
    if (!output)
        SKIP("JUCE MIDI virtual devices are unavailable on this system");
    auto folder = juce::File::createTempFile("cartucho-panel-learn");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           testDevicesOnly);
        if (!waitForDevice(controller))
            SKIP("JUCE did not expose the virtual MIDI input to AppController");
        const int device = findDevice(controller);
        juce::String error;
        settleScene(controller);
        REQUIRE(controller.setFirmware(1, "obervave", error));
        controller.prepareForAudio(48000.0, 256);
        // Cada alvo recebe um gesto MIDI distinto: CC para knob, nota para tecla e nota para botão.
        REQUIRE(learn(controller, *output, "knob:2", cartucho::ControlKind::Knob, 2,
                      juce::MidiMessage::controllerEvent(1, 16, 40)));
        REQUIRE(learn(controller, *output, "key:5", cartucho::ControlKind::Key, 5,
                      juce::MidiMessage::noteOn(1, 60, (juce::uint8)90)));
        REQUIRE(learn(controller, *output, "button:4", cartucho::ControlKind::Button, 4,
                      juce::MidiMessage::noteOn(1, 61, (juce::uint8)90)));
        REQUIRE(controller.panelMappingsForDevice(static_cast<uint16_t>(device)).size() == 3);

        // CC 16 é knob 0 no perfil genérico. O aprendido deve controlar o knob 2 do painel e não o knob 0.
        sendAndPump(controller, *output, juce::MidiMessage::controllerEvent(1, 16, 80));
        sendAndPump(controller, *output, juce::MidiMessage::controllerEvent(1, 16, 90));
        cartucho::AppController::FirmwarePanelState state;
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(state.knobs[2] > 0.0f);
        CHECK(state.knobs[0] == 0.0f);

        sendAndPump(controller, *output, juce::MidiMessage::noteOn(1, 60, (juce::uint8)90));
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.keys & (uint64_t{1} << 5)) != 0);
        sendAndPump(controller, *output, juce::MidiMessage::noteOff(1, 60));
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.keys & (uint64_t{1} << 5)) == 0);

        // Nota 61 seria uma tecla no perfil genérico, mas o mapeamento aprendido deve acionar o botão 4.
        sendAndPump(controller, *output, juce::MidiMessage::noteOn(1, 61, (juce::uint8)90));
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.buttons & (1u << 4)) != 0);
        CHECK(state.keys == 0);
        sendAndPump(controller, *output, juce::MidiMessage::noteOff(1, 61));
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.buttons & (1u << 4)) == 0);
    }

    // Novo AppController lê o arquivo ligado à identidade estável do dispositivo virtual.
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           testDevicesOnly);
        REQUIRE(waitForDevice(controller));
        settleScene(controller);
        juce::String error;
        REQUIRE(controller.setFirmware(1, "obervave", error));
        settleScene(controller);
        const int device = findDevice(controller);
        REQUIRE(device >= 0);
        controller.prepareForAudio(48000.0, 256);
        REQUIRE(controller.panelMappingsForDevice(static_cast<uint16_t>(device)).size() == 3);
        sendAndPump(controller, *output, juce::MidiMessage::noteOn(1, 60, (juce::uint8)90));
        cartucho::AppController::FirmwarePanelState state;
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.keys & (uint64_t{1} << 5)) != 0);
        sendAndPump(controller, *output, juce::MidiMessage::noteOff(1, 60));
        REQUIRE(controller.forgetPanelMapping(static_cast<uint16_t>(device), "key:5"));
        CHECK_FALSE(controller.hasPanelMapping("key:5"));
        REQUIRE(controller.panelMappingsForDevice(static_cast<uint16_t>(device)).size() == 2);
    }
    // A exclusão também persiste; o mapeamento apagado não reaparece ao recriar o controlador.
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           testDevicesOnly);
        REQUIRE(waitForDevice(controller));
        settleScene(controller);
        juce::String error;
        REQUIRE(controller.setFirmware(1, "obervave", error));
        settleScene(controller);
        const int device = findDevice(controller);
        REQUIRE(device >= 0);
        CHECK(controller.panelMappingsForDevice(static_cast<uint16_t>(device)).size() == 2);
        CHECK_FALSE(controller.hasPanelMapping("key:5"));
    }
    folder.deleteRecursively();
}

TEST_CASE("Mapeamentos de painel isolam firmware, persistem e resetam somente o firmware selecionado",
          "[app][learn][firmware-mappings]") {
    auto output = juce::MidiOutput::createNewDevice("Cartucho panel learn test");
    if (!output)
        SKIP("JUCE MIDI virtual devices are unavailable on this system");
    auto folder = juce::File::createTempFile("cartucho-firmware-mappings");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           testDevicesOnly);
        REQUIRE(waitForDevice(controller));
        const auto device = static_cast<uint16_t>(findDevice(controller));
        pump(controller, 20);
        juce::String error;
        settleScene(controller);
        REQUIRE(controller.setFirmware(1, "obervave", error));
        controller.prepareForAudio(48000.0, 256);
        REQUIRE(learn(controller, *output, "knob:2", cartucho::ControlKind::Knob, 2,
                      juce::MidiMessage::controllerEvent(1, 16, 40)));
        CHECK(controller.firmwareMappingsCount("obervave") == 1);
        settleScene(controller);
        REQUIRE(controller.setFirmware(1, "skiff", error));
        settleScene(controller);
        CHECK(controller.panelMappingsForDevice(device).empty());
        REQUIRE(learn(controller, *output, "knob:0", cartucho::ControlKind::Knob, 0,
                      juce::MidiMessage::controllerEvent(1, 17, 40)));
        CHECK(controller.firmwareMappingsCount("skiff") == 1);
        settleScene(controller);
        REQUIRE(controller.setFirmware(1, "obervave", error));
        settleScene(controller);
        REQUIRE(controller.panelMappingsForDevice(device).size() == 1);
        CHECK(controller.panelMappingsForDevice(device).front().targetId == "knob:2");
        settleScene(controller);
        REQUIRE(controller.setFirmware(1, "skiff", error));
        CHECK(controller.resetFirmwareMappings("skiff") == 1);
        CHECK(controller.panelMappingsForDevice(device).empty());
        CHECK(controller.firmwareMappingsCount("obervave") == 1);
    }
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           testDevicesOnly);
        REQUIRE(waitForDevice(controller));
        settleScene(controller);
        juce::String error;
        REQUIRE(controller.setFirmware(1, "obervave", error));
        settleScene(controller);
        CHECK(controller.panelMappingsForDevice(static_cast<uint16_t>(findDevice(controller))).size() == 1);
        REQUIRE(controller.setFirmware(1, "skiff", error));
        CHECK(controller.panelMappingsForDevice(static_cast<uint16_t>(findDevice(controller))).empty());
    }
    folder.deleteRecursively();
}

TEST_CASE("Arquivo MIDI legado migra para o firmware ativo e é renomeado", "[app][learn][migration]") {
    auto folder = juce::File::createTempFile("cartucho-firmware-map-migration");
    REQUIRE(folder.createDirectory());
    cartucho::ControlMappings legacy;
    cartucho::RawMidi raw;
    raw.size = 3;
    raw.bytes = {0xb0, 16, 80};
    REQUIRE(legacy.learn("knob:2", cartucho::ControlKind::Knob, 2, raw));
    const auto oldFile = folder.getChildFile("midi-mappings/generic-keyboard.json");
    REQUIRE(legacy.save(oldFile, "generic-keyboard").wasOk());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        CHECK(controller.panelMappingsForDevice(0).size() == 1);
        CHECK(controller.firmwareMappingsCount(controller.activeFirmwareId()) == 1);
        CHECK(oldFile.getSiblingFile("generic-keyboard.migrado").existsAsFile());
    }
    folder.deleteRecursively();
}

TEST_CASE("Toque longo em knob da tela Firmware aprende controle MIDI virtual e opera o board",
          "[app][learn]") {
    auto output = juce::MidiOutput::createNewDevice("Cartucho firmware screen learn test");
    if (!output)
        SKIP("JUCE MIDI virtual devices are unavailable on this system");
    auto folder = juce::File::createTempFile("cartucho-firmware-screen-learn");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           testDevicesOnly);
        for (int attempt = 0; attempt < 250; ++attempt) {
            const auto devices = controller.state().devices;
            if (std::any_of(devices.begin(), devices.end(), [](const auto &item) {
                    return item.name == "Cartucho firmware screen learn test" && item.connected;
                }))
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        int deviceIndex = -1;
        for (const auto &item : controller.state().devices)
            if (item.name == "Cartucho firmware screen learn test" && item.connected)
                deviceIndex = item.index;
        if (deviceIndex < 0)
            SKIP("JUCE did not expose the virtual MIDI input to AppController");

        juce::String error;
        settleScene(controller);
        REQUIRE(controller.setFirmware(1, "obervave", error));
        controller.prepareForAudio(48000.0, 256);
        cartucho::ui::FirmwareScreen screen(controller);
        auto *knob = findKnob(screen);
        REQUIRE(knob != nullptr);
        knob->pointerDownForLearn(100);
        knob->tickLearn(701);
        REQUIRE(controller.panelLearnStatus() == cartucho::AppController::PanelLearnStatus::Waiting);

        output->sendMessageNow(juce::MidiMessage::controllerEvent(1, 16, 48));
        pump(controller, 40);
        CHECK(controller.panelLearnStatus() == cartucho::AppController::PanelLearnStatus::Learned);
        const auto mappings = controller.panelMappingsForDevice(static_cast<uint16_t>(deviceIndex));
        REQUIRE(mappings.size() == 1);
        INFO("mapped target=" << mappings.front().targetId << " index=" << mappings.front().index
                              << " CC=" << static_cast<int>(mappings.front().number));
        sendAndPump(controller, *output, juce::MidiMessage::controllerEvent(1, 16, 80));
        sendAndPump(controller, *output, juce::MidiMessage::controllerEvent(1, 16, 96));
        cartucho::AppController::FirmwarePanelState state;
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(state.knobs[0] > 0.05f);
    }
    folder.deleteRecursively();
}
