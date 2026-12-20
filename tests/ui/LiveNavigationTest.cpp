#include "app/MainWindow.h"
#include "ui/FirmwareScreen.h"
#include "ui/LiveScreen.h"
#include "ui/LiveStoreDialog.h"
#include <catch2/catch_test_macros.hpp>

#if JUCE_LINUX
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
#elif JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#endif

#if JUCE_LINUX || JUCE_MAC
namespace {
template <typename T> T *first(juce::Component &root) {
    if (auto *found = dynamic_cast<T *>(&root))
        return found;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto *found = first<T>(*root.getChildComponent(i)))
            return found;
    return nullptr;
}

juce::Component *identified(juce::Component &root, const juce::String &id) {
    if (root.getComponentID() == id)
        return &root;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto *found = identified(*root.getChildComponent(i), id))
            return found;
    return nullptr;
}

juce::TextButton *named(juce::Component &root, const juce::String &text) {
    if (auto *button = dynamic_cast<juce::TextButton *>(&root); button && button->getButtonText() == text)
        return button;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto *found = named(*root.getChildComponent(i), text))
            return found;
    return nullptr;
}

void messages() {
#if JUCE_LINUX
    for (int i = 0; i < 128; ++i)
        if (!juce::detail::dispatchNextMessageOnSystemQueue(true))
            break;
#else
    for (int i = 0; i < 8; ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
#endif
}

void render(cartucho::AppController &controller, int blocks) {
    juce::AudioBuffer<float> audio(2, 256);
    for (int i = 0; i < blocks; ++i) {
        audio.clear();
        controller.render(audio);
        controller.tickUi();
    }
}

void settle(cartucho::AppController &controller) {
    for (int i = 0; i < 4000 && controller.live().status().loading; ++i) {
        render(controller, 1);
        juce::Thread::sleep(1);
    }
    REQUIRE_FALSE(controller.live().status().loading);
    // O callback consome a publicação da pista e aplica as posições restauradas.
    render(controller, 4);
}

void pad(juce::Component &root, int index) {
    auto *component = identified(root, "live-pad-" + juce::String(index));
    REQUIRE(component);
    const auto now = juce::Time::getCurrentTime();
    juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(), {20, 20},
                           juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, component, component,
                           now, {20, 20}, now, 1, false);
    component->mouseDown(event);
    component->mouseUp(event);
}

void snapshot(juce::Component &root, const juce::String &name) {
    const auto path = juce::SystemStats::getEnvironmentVariable("CARTUCHO_LIVE_SNAPSHOTS", {});
    if (path.isEmpty())
        return;
    juce::Thread::sleep(50);
    messages();
    juce::File folder(path);
    REQUIRE(folder.createDirectory());
    auto stream = folder.getChildFile(name).createOutputStream();
    REQUIRE(stream);
    REQUIRE(stream->setPosition(0));
    REQUIRE(stream->truncate().wasOk());
    REQUIRE(juce::PNGImageFormat().writeImageToStream(root.createComponentSnapshot(root.getLocalBounds()),
                                                      *stream));
}
} // namespace

TEST_CASE("Painel principal envia som ao Live, abre a cena e volta ao instrumento", "[UX][live][INT]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::createTempFile("live-navigation");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        render(controller, 20);
        controller.playFirmwareControl(cartucho::ControlKind::Knob, 0, 0.375f);
        render(controller, 4);
        cartucho::AppController::FirmwarePanelState normalPanel;
        REQUIRE(controller.copyFirmwarePanelState(1, normalPanel));
        const auto normalFirmware = controller.activeFirmwareId();
        const int normalSound = controller.currentSound();
        ScreenRegistry screens(false);
        MainComponent main(controller, screens, false);
        main.setSize(1280, 800);
        main.setVisible(true);
        auto *send = dynamic_cast<juce::TextButton *>(identified(main, "send-to-live"));
        REQUIRE(send);
        REQUIRE(send->isVisible());
        REQUIRE(main.getComponentAt(main.getLocalPoint(send, send->getLocalBounds().getCentre())) == send);
        snapshot(main, "main-with-live.png");
        send->onClick();
        auto *dialog = first<cartucho::ui::LiveStoreDialog>(main);
        REQUIRE(dialog);
        auto *slot = dynamic_cast<juce::TextButton *>(identified(*dialog, "live-slot-7-7"));
        REQUIRE(slot);
        slot->onClick();
        auto *name = dynamic_cast<juce::TextEditor *>(identified(*dialog, "live-scene-name"));
        REQUIRE(name);
        name->setText("Meu som de palco", false);
        snapshot(main, "live-send-entry.png");
        REQUIRE(named(*dialog, "Salvar"));
        named(*dialog, "Salvar")->onClick();
        messages();
        CHECK(first<cartucho::ui::LiveStoreDialog>(main) == nullptr);
        REQUIRE(controller.live().scene(7, 7));
        CHECK(controller.live().scene(7, 7)->name == "Meu som de palco");
        auto *open = dynamic_cast<juce::TextButton *>(identified(main, "open-live"));
        REQUIRE(open);
        REQUIRE(open->isEnabled());
        REQUIRE(main.getComponentAt(main.getLocalPoint(open, open->getLocalBounds().getCentre())) == open);
        open->onClick();
        open->onClick(); // duas mensagens de navegação não devem abrir e fechar o modo por acidente
        messages();
        REQUIRE(first<cartucho::ui::LiveScreen>(main));
        REQUIRE(controller.live().status().active);
        pad(main, 7);
        pad(main, 15);
        settle(controller);
        CHECK(controller.live().status().playingBank == 7);
        CHECK(controller.live().status().playingOption == 7);
        controller.live().control(cartucho::ControlKind::Knob, 0, 8, true);
        render(controller, 4);
        snapshot(main, "live-navigation.png");
        main.setSize(640, 480);
        auto *compactLive = first<cartucho::ui::LiveScreen>(main);
        REQUIRE(compactLive);
        auto *liveViewport = first<juce::Viewport>(*compactLive);
        REQUIRE(liveViewport);
        liveViewport->setViewPosition(10000, 0);
        snapshot(main, "live-navigation-compact.png");
        main.setSize(1280, 800);
        auto *back = dynamic_cast<juce::TextButton *>(identified(main, "leave-live"));
        REQUIRE(back);
        REQUIRE(back->isVisible());
        back->onClick();
        messages();
        settle(controller);
        REQUIRE(first<cartucho::ui::FirmwareScreen>(main));
        CHECK(first<cartucho::ui::LiveScreen>(main) == nullptr);
        CHECK_FALSE(controller.live().status().active);
        CHECK(controller.activeFirmwareId() == normalFirmware);
        CHECK(controller.currentSound() == normalSound);
        cartucho::AppController::FirmwarePanelState restoredPanel;
        REQUIRE(controller.copyFirmwarePanelState(1, restoredPanel));
        CHECK(restoredPanel.knobs == normalPanel.knobs);
        open = dynamic_cast<juce::TextButton *>(identified(main, "open-live"));
        REQUIRE(open);
        open->onClick();
        messages();
        auto *live = first<cartucho::ui::LiveScreen>(main);
        REQUIRE(live);
        REQUIRE(live->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
        messages();
        CHECK(first<cartucho::ui::FirmwareScreen>(main));
        CHECK_FALSE(controller.live().status().active);
    }
    folder.deleteRecursively();
}

TEST_CASE("Grade de envio ao Live permite rolar e cancelar em janela compacta", "[UX][live][responsive]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::createTempFile("live-send-scroll");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        render(controller, 20);
        ScreenRegistry screens(false);
        MainComponent main(controller, screens, false);
        main.setSize(1280, 800);
        auto *send = dynamic_cast<juce::TextButton *>(identified(main, "send-to-live"));
        REQUIRE(send);
        send->onClick();
        main.setSize(568, 320);
        auto *dialog = first<cartucho::ui::LiveStoreDialog>(main);
        REQUIRE(dialog);
        auto *viewport = dynamic_cast<juce::Viewport *>(dialog->getParentComponent()->getParentComponent());
        REQUIRE(viewport);
        CHECK(dialog->getWidth() >= 960);
        CHECK(dialog->getHeight() >= 640);
        viewport->setViewPosition(10000, 10000);
        CHECK(viewport->getViewPositionX() > 0);
        CHECK(viewport->getViewPositionY() > 0);
        auto *cancel = named(*dialog, "Cancelar");
        REQUIRE(cancel);
        CHECK(main.getLocalBounds().contains(main.getLocalArea(cancel, cancel->getLocalBounds())));
        cancel->onClick();
        messages();
        CHECK(first<cartucho::ui::LiveStoreDialog>(main) == nullptr);
        CHECK_FALSE(controller.live().scene(0, 0));
        main.setSize(1280, 800);
        send = dynamic_cast<juce::TextButton *>(identified(main, "send-to-live"));
        REQUIRE(send);
        send->onClick();
        dialog = first<cartucho::ui::LiveStoreDialog>(main);
        REQUIRE(dialog);
        auto *name = dynamic_cast<juce::TextEditor *>(identified(*dialog, "live-scene-name"));
        REQUIRE(name);
        REQUIRE(name->onEscapeKey);
        name->onEscapeKey();
        messages();
        CHECK(first<cartucho::ui::LiveStoreDialog>(main) == nullptr);
        send->onClick();
        auto *firmware = first<cartucho::ui::FirmwareScreen>(main);
        REQUIRE(firmware);
        REQUIRE(firmware->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
        CHECK(first<cartucho::ui::LiveStoreDialog>(main) == nullptr);
    }
    folder.deleteRecursively();
}
#endif
