#include "app/MainWindow.h"
#include "app/ScreenRegistry.h"
#include "ui/FirmwareScreen.h"
#include <catch2/catch_test_macros.hpp>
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
} // namespace

TEST_CASE("Registro expõe telas construídas com o controller único", "[INT]") {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-ui-" + juce::Uuid().toString());
    folder.createDirectory();
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        ScreenRegistry screens;
        REQUIRE(screens.names().contains("about"));
        REQUIRE(screens.names().contains("firmware"));
        CHECK_FALSE(screens.names().contains("stage"));
        CHECK_FALSE(screens.names().contains("routing"));
        CHECK_FALSE(screens.names().contains("setlist"));
        CHECK_FALSE(screens.names().contains("library"));
        CHECK_FALSE(screens.names().contains("monitor"));
        CHECK_FALSE(screens.names().contains("profile"));
        CHECK(screens.create("about", controller) != nullptr);
        CHECK(screens.create("firmware", controller) != nullptr);
    }
    folder.deleteRecursively();
}

TEST_CASE("Inicialização principal abre Firmware sem navegação superior", "[QA][painel]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    for (const int width : {1440, 1280}) {
        const auto folder =
            juce::File::getSpecialLocation(juce::File::tempDirectory)
                .getChildFile("cartucho-main-panel-" + juce::String(width) + "-" + juce::Uuid().toString());
        REQUIRE(folder.createDirectory());
        {
            cartucho::AppController controller(folder, root.getChildFile("assets"),
                                               [] { return cartucho::MidiHub::DeviceList{}; });
            ScreenRegistry screens(false);
            MainComponent main(controller, screens, false);
            main.setSize(width, 800);
            main.resized();

            std::vector<cartucho::ui::FirmwareScreen *> panels;
            findComponents(main, panels);
            REQUIRE(panels.size() == 1);
            CHECK(panels.front()->getWidth() == width);
            CHECK(panels.front()->getHeight() == 800);
        }
        folder.deleteRecursively();
    }
}
