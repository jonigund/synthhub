#include "app/AppController.h"
#include "ui/ConnectScreen.h"
#include "ui/FirmwareScreen.h"
#include "ui/Layout.h"
#include <algorithm>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <utility>
#include <vector>

#if JUCE_LINUX
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
#endif

namespace {
template <typename T> void findComponents(juce::Component &root, std::vector<T *> &found) {
    if (auto *component = dynamic_cast<T *>(&root))
        found.push_back(component);
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        findComponents(*root.getChildComponent(i), found);
}

juce::Rectangle<int> boundsInRoot(juce::Component &root, juce::Component &child) {
    return root.getLocalArea(&child, child.getLocalBounds());
}
} // namespace

namespace {
void render(cartucho::AppController &controller) {
    juce::AudioBuffer<float> audio(2, 256);
    audio.clear();
    controller.render(audio);
}

void settleScene(cartucho::AppController &controller) {
    juce::AudioBuffer<float> audio(2, 2048);
    for (int i = 0; i < 12; ++i) {
        audio.clear();
        controller.render(audio);
    }
    controller.collectRetired();
}
} // namespace

TEST_CASE("Nomes impressos dos botões e LEDs do SMK-37 mapeiam para controles", "[UX][painel]") {
    const std::array<const char *, 18> expected{
        "FX",  "SCALE",    "CHORD",   "NOTE REPEAT", "PARA",    "GLOBE",     "PATCH",      "BT", "ARP",
        "SEQ", "SEQ PLAY", "SEQ REC", "OCTAVE-",     "OCTAVE+", "KNOB BANK", "FADER BANK", "<",  ">"};
    for (int i = 0; i < 18; ++i)
        CHECK(cartucho::ui::FirmwareScreen::smkButtonName(i) == expected[static_cast<size_t>(i)]);
    CHECK(cartucho::ui::FirmwareScreen::smkButtonName(-1).isEmpty());
    CHECK(cartucho::ui::FirmwareScreen::smkButtonName(18).isEmpty());

    cartucho::LedState leds;
    leds.buttons = uint32_t{1} << 6;
    leds.dimButtons = uint32_t{1} << 7;
    leds.padRgb[12] = 0x12abef;
    CHECK(cartucho::ui::FirmwareScreen::ledForButton(leds, 6) == cartucho::ui::design::LedButton::Led::On);
    CHECK(cartucho::ui::FirmwareScreen::ledForButton(leds, 7) == cartucho::ui::design::LedButton::Led::Dim);
    CHECK(cartucho::ui::FirmwareScreen::ledForButton(leds, 8) == cartucho::ui::design::LedButton::Led::Off);
    CHECK(cartucho::ui::FirmwareScreen::ledForPad(leds, 12) == juce::Colour(0xff12abef));
    CHECK(cartucho::ui::FirmwareScreen::ledForPad(leds, 11) == juce::Colours::black);
    CHECK(cartucho::ui::FirmwareScreen::ledForPad(leds, 16) == cartucho::ui::design::Tokens::graphite);
}

TEST_CASE("Painel amplia o LCD do SMK-37 de acordo com o espaço", "[UX][painel]") {
    auto folder = juce::File::createTempFile("cartucho-panel-layout");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::FirmwareScreen panel(controller);
        std::vector<cartucho::ui::FirmwareDisplay *> displays;
        findComponents(panel, displays);
        REQUIRE(displays.size() == 1);
        for (const auto [width, height] : {std::pair{1280, 800}, std::pair{1440, 900}}) {
            panel.setSize(width, height);
            panel.resized();
            // O display é quadrado e o maior que cabe: pelo menos o dobro do aparelho (480) quando a janela
            // permite, nunca menos de ~1,9x em 1280x800.
            const int size = displays.front()->getWidth();
            CHECK(size >= 440);
            CHECK(size <= 480);
            CHECK(displays.front()->getHeight() == size);
            CHECK(displays.front()->getRight() <= width);
            CHECK(displays.front()->getBottom() <= height);
        }
    }
    folder.deleteRecursively();
}

TEST_CASE("Mesa MIDI mantém operação acessível em tamanhos compactos", "[UX][painel][responsive]") {
    auto folder = juce::File::createTempFile("mobile-matrix");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::FirmwareScreen panel(controller);
        for (auto size :
             {juce::Point<int>{320, 568}, {360, 640}, {393, 851}, {568, 240}, {640, 284}, {680, 320}}) {
            CAPTURE(size.x, size.y);
            panel.setSize(size.x, size.y);
            std::vector<cartucho::ui::design::SegmentedTabs *> tabs;
            findComponents(panel, tabs);
            REQUIRE(tabs.size() == 1);
            for (int mode = 0; mode < 3; ++mode) {
                tabs.front()->setSelected(mode);
                panel.resized();
                std::vector<cartucho::ui::design::LedButton *> buttons;
                findComponents(panel, buttons);
                REQUIRE(buttons.size() == 18);
                for (auto *button : buttons) {
                    CHECK(button->isVisible());
                    CHECK(panel.getLocalBounds().contains(button->getBounds()));
                    CHECK(button->getHeight() >= 48);
                    CHECK(button->getWidth() >= 44);
                    for (auto *other : buttons)
                        if (other != button)
                            CHECK_FALSE(button->getBounds().intersects(other->getBounds()));
                }
                std::vector<cartucho::ui::design::PianoKeyboard *> keys;
                findComponents(panel, keys);
                REQUIRE(keys.size() == 1);
                CHECK(keys.front()->isVisible() == (mode == 2));
                std::vector<juce::Viewport *> viewports;
                findComponents(panel, viewports);
                for (auto *viewport : viewports)
                    if (viewport->isVisible()) {
                        CHECK(panel.getLocalBounds().contains(viewport->getBounds()));
                        for (auto *button : buttons)
                            CHECK_FALSE(viewport->getBounds().intersects(button->getBounds()));
                        auto *content = viewport->getViewedComponent();
                        REQUIRE(content != nullptr);
                        for (int i = 0; i < content->getNumChildComponents(); ++i) {
                            auto *child = content->getChildComponent(i);
                            if (child->isVisible())
                                CHECK(content->getLocalBounds().contains(child->getBounds()));
                        }
                    }
            }
        }
    }
    folder.deleteRecursively();
}

TEST_CASE("Engrenagem abre as placas de configuração e Esc fecha", "[UX][painel][settings]") {
    auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                      .getChildFile("cartucho-panel-settings-" + juce::Uuid().toString());
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::FirmwareScreen panel(controller);
        panel.setSize(1280, 800);
        panel.resized();
        std::vector<juce::TextButton *> buttons;
        findComponents(panel, buttons);
        const auto gear = std::find_if(buttons.begin(), buttons.end(), [](const auto *button) {
            return button->getButtonText() == juce::String::fromUTF8("⚙");
        });
        REQUIRE(gear != buttons.end());
        (*gear)->triggerClick();
#if JUCE_LINUX
        juce::detail::dispatchNextMessageOnSystemQueue(true);
#endif
        buttons.clear();
        findComponents(panel, buttons);
        const auto controllerTab = std::find_if(buttons.begin(), buttons.end(), [](const auto *button) {
            return button->getButtonText() == juce::String::fromUTF8("Controlador");
        });
        REQUIRE(controllerTab != buttons.end());
        (*controllerTab)->triggerClick();
#if JUCE_LINUX
        juce::detail::dispatchNextMessageOnSystemQueue(true);
#endif
        std::vector<cartucho::ui::ConnectScreen *> connectionPages;
        findComponents(panel, connectionPages);
        REQUIRE(connectionPages.size() == 1);
        CHECK(panel.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
        connectionPages.clear();
        findComponents(panel, connectionPages);
        CHECK(connectionPages.empty());
    }
    folder.deleteRecursively();
}

TEST_CASE("Painel SMK-37 envia pressões e valores ao board da pista de firmware", "[UX][painel]") {
    auto folder = juce::File::createTempFile("cartucho-virtual-panel");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        juce::String error;
        settleScene(controller);
        REQUIRE(controller.setFirmware(1, "obervave", error));
        controller.prepareForAudio(48000.0, 256);
        render(controller);

        cartucho::AppController::FirmwarePanelState state;

        controller.playFirmwareControl(cartucho::ControlKind::Key, 8, .8f, false, 8);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(state.keys != 0);
        controller.playFirmwareControl(cartucho::ControlKind::Key, 8, 0.0f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(state.keys == 0);

        controller.playFirmwareControl(cartucho::ControlKind::Key, 4, .8f, false, 4);
        controller.playFirmwareControl(cartucho::ControlKind::Key, 20, .8f, false, 20);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(std::popcount(state.keys) >= 2);
        controller.playFirmwareControl(cartucho::ControlKind::Key, 4, 0.0f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(state.keys != 0);
        controller.playFirmwareControl(cartucho::ControlKind::Key, 20, 0.0f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(state.keys == 0);

        controller.playFirmwareControl(cartucho::ControlKind::Knob, 0, .8f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK(state.knobs[0] > 0.0f);

        controller.playFirmwareControl(cartucho::ControlKind::Button, 0, 1.0f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.buttons & 1u) != 0);
        controller.playFirmwareControl(cartucho::ControlKind::Button, 0, 0.0f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.buttons & 1u) == 0);

        controller.playFirmwareControl(cartucho::ControlKind::Pad, 0, .8f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.pads & 1u) != 0);
        CHECK(state.padPressure[0] > 0.0f);
        controller.playFirmwareControl(cartucho::ControlKind::Pad, 0, 0.0f);
        render(controller);
        REQUIRE(controller.copyFirmwarePanelState(1, state));
        CHECK((state.pads & 1u) == 0);
    }
    folder.deleteRecursively();
}
