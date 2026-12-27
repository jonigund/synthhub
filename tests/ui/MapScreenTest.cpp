#include "ui/MapScreen.h"
#include "profiles/ControlMappings.h"
#include "ui/MidiDeviceFilter.h"
#include <catch2/catch_test_macros.hpp>

#if JUCE_LINUX
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
#endif

namespace {
void click(juce::Button &button) {
    button.triggerClick();
#if JUCE_LINUX
    juce::detail::dispatchNextMessageOnSystemQueue(true);
#else
    if (auto *manager = juce::MessageManager::getInstanceWithoutCreating())
        manager->runDispatchLoopUntil(2);
#endif
}
} // namespace

TEST_CASE("Mapear não inventa controlador nem habilita rotas sem MIDI conectado", "[QA]") {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-map-ui-" + juce::Uuid().toString());
    folder.createDirectory();
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::MapScreen screen(controller);
        screen.setSize(390, 844);
        screen.resized();
        juce::ComboBox *destination = nullptr;
        for (int i = 0; i < screen.getNumChildComponents() && destination == nullptr; ++i) {
            auto *viewport = dynamic_cast<juce::Viewport *>(screen.getChildComponent(i));
            if (viewport && viewport->getViewedComponent()) {
                auto *content = viewport->getViewedComponent();
                for (int j = 0; j < content->getNumChildComponents(); ++j)
                    if (auto *combo = dynamic_cast<juce::ComboBox *>(content->getChildComponent(j));
                        combo && combo->getNumItems() > 1) {
                        destination = combo;
                        break;
                    }
            }
        }
        CHECK(destination == nullptr);
        cartucho::ui::design::PrimaryButton *reset = nullptr;
        for (int i = 0; i < screen.getNumChildComponents(); ++i) {
            auto *viewport = dynamic_cast<juce::Viewport *>(screen.getChildComponent(i));
            if (!viewport)
                continue;
            auto *content = viewport->getViewedComponent();
            for (int j = 0; j < content->getNumChildComponents(); ++j)
                if (auto *button =
                        dynamic_cast<cartucho::ui::design::PrimaryButton *>(content->getChildComponent(j));
                    button)
                    reset = button;
        }
        REQUIRE(reset != nullptr);
        CHECK_FALSE(reset->isEnabled());
        // Nenhum ajuste gravado, para firmware nenhum.
        CHECK(folder.getChildFile("overrides")
                  .findChildFiles(juce::File::findFiles, false, "*.json")
                  .isEmpty());
    }
    folder.deleteRecursively();
}

TEST_CASE("A conexão oculta o dispositivo de loopback MIDI Through", "[QA][MIDI]") {
    const cartucho::MidiHub::Device loopback{0, "Midi Through Port-0", "loopback", true};
    const cartucho::MidiHub::Device controller{1, "BK492 MIDI 1", "keyboard", true};
    CHECK_FALSE(cartucho::ui::isControllerDevice(loopback));
    CHECK(cartucho::ui::isControllerDevice(controller));
}

TEST_CASE("Mapear lista e permite esquecer controles aprendidos", "[ui][map][learn]") {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-map-learn-ui-" + juce::Uuid().toString());
    REQUIRE(folder.createDirectory());
    cartucho::ControlMappings learned;
    cartucho::RawMidi raw;
    raw.device = 0;
    raw.bytes = {0xb0, 22, 64};
    raw.size = 3;
    REQUIRE(learned.learn("knob:2", cartucho::ControlKind::Knob, 2, raw));
    REQUIRE(
        learned.save(folder.getChildFile("midi-mappings/generic-keyboard.json"), "generic-keyboard").wasOk());
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::MapScreen screen(controller);
        screen.setSize(1440, 900);
        screen.resized();
        juce::Label *mapping = nullptr;
        juce::TextButton *forget = nullptr;
        for (int i = 0; i < screen.getNumChildComponents(); ++i) {
            auto *viewport = dynamic_cast<juce::Viewport *>(screen.getChildComponent(i));
            if (!viewport || !viewport->getViewedComponent())
                continue;
            auto *content = viewport->getViewedComponent();
            for (int j = 0; j < content->getNumChildComponents(); ++j) {
                auto *child = content->getChildComponent(j);
                if (auto *label = dynamic_cast<juce::Label *>(child); label && label->getText() == "KNOB 3")
                    mapping = label;
                if (auto *button = dynamic_cast<juce::TextButton *>(child);
                    button && button->getButtonText() == "Apagar")
                    forget = button;
            }
        }
        REQUIRE(mapping != nullptr);
        REQUIRE(forget != nullptr);
        click(*forget);
        CHECK(controller.panelMappingsForDevice(0).empty());
    }
    folder.deleteRecursively();
}

TEST_CASE("Mapa compacto mede editar, remover e limpar com alvos de 48 dp", "[ui][map][compact]") {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-map-compact-ui-" + juce::Uuid().toString());
    REQUIRE(folder.createDirectory());
    cartucho::ControlMappings learned;
    cartucho::RawMidi raw;
    raw.device = 0;
    raw.bytes = {0xb0, 22, 64};
    raw.size = 3;
    REQUIRE(learned.learn("knob:2", cartucho::ControlKind::Knob, 2, raw));
    REQUIRE(
        learned.save(folder.getChildFile("midi-mappings/generic-keyboard.json"), "generic-keyboard").wasOk());
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::MapScreen screen(controller);
        screen.setSize(393, 851);
        screen.resized();
        juce::TextButton *edit = nullptr, *remove = nullptr;
        cartucho::ui::design::PrimaryButton *clear = nullptr;
        for (int i = 0; i < screen.getNumChildComponents(); ++i) {
            auto *viewport = dynamic_cast<juce::Viewport *>(screen.getChildComponent(i));
            if (viewport == nullptr || viewport->getViewedComponent() == nullptr)
                continue;
            auto *content = viewport->getViewedComponent();
            for (int j = 0; j < content->getNumChildComponents(); ++j) {
                auto *child = content->getChildComponent(j);
                if (auto *button = dynamic_cast<juce::TextButton *>(child)) {
                    if (button->getButtonText() == "Editar")
                        edit = button;
                    else if (button->getButtonText() == "Remover")
                        remove = button;
                }
                if (auto *button = dynamic_cast<cartucho::ui::design::PrimaryButton *>(child))
                    clear = button;
            }
        }
        REQUIRE(edit != nullptr);
        REQUIRE(remove != nullptr);
        REQUIRE(clear != nullptr);
        CHECK(edit->getBounds().getWidth() >= 48);
        CHECK(edit->getBounds().getHeight() >= 48);
        CHECK(remove->getBounds().getWidth() >= 48);
        CHECK(remove->getBounds().getHeight() >= 48);
        CHECK(clear->getBounds().getWidth() >= 48);
        CHECK(clear->getBounds().getHeight() >= 48);
    }
    folder.deleteRecursively();
}

TEST_CASE("Mapa sem controles explica como criar o primeiro mapeamento", "[ui][map][compact]") {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-map-empty-ui-" + juce::Uuid().toString());
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::MapScreen screen(controller);
        screen.setSize(393, 851);
        screen.resized();

        juce::Label *instructions = nullptr;
        cartucho::ui::design::PrimaryButton *clear = nullptr;
        for (int i = 0; i < screen.getNumChildComponents(); ++i) {
            auto *viewport = dynamic_cast<juce::Viewport *>(screen.getChildComponent(i));
            if (viewport == nullptr || viewport->getViewedComponent() == nullptr)
                continue;
            auto *content = viewport->getViewedComponent();
            for (int j = 0; j < content->getNumChildComponents(); ++j) {
                auto *child = content->getChildComponent(j);
                if (auto *label = dynamic_cast<juce::Label *>(child);
                    label != nullptr && label->getText().contains("Conecte seu controlador"))
                    instructions = label;
                if (auto *button = dynamic_cast<cartucho::ui::design::PrimaryButton *>(child))
                    clear = button;
            }
        }
        REQUIRE(instructions != nullptr);
        CHECK(instructions->getText().contains("toque e segure"));
        CHECK(instructions->getText().contains("Mova o controle"));
        CHECK(instructions->getHeight() > 300);
        REQUIRE(clear != nullptr);
        CHECK_FALSE(clear->isVisible());
    }
    folder.deleteRecursively();
}
