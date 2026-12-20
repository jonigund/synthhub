#include "ui/ConnectScreen.h"
#include "app/AppController.h"
#include "ui/VelocityCurvePanel.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Conexão compacta rola e mantém a curva tátil em 48 dp", "[ui][connect][compact]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-connect-compact-" + juce::Uuid().toString());
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::ConnectScreen screen(controller);
        screen.setSize(393, 851);
        screen.resized();

        juce::Viewport *viewport = nullptr;
        for (int i = 0; i < screen.getNumChildComponents(); ++i)
            if (auto *candidate = dynamic_cast<juce::Viewport *>(screen.getChildComponent(i)))
                viewport = candidate;
        REQUIRE(viewport != nullptr);
        REQUIRE(viewport->getViewedComponent() != nullptr);
        CHECK(viewport->getViewedComponent()->getHeight() <= viewport->getHeight());

        cartucho::ui::VelocityCurvePanel *curve = nullptr;
        auto *content = viewport->getViewedComponent();
        for (int i = 0; i < content->getNumChildComponents(); ++i)
            if (auto *candidate =
                    dynamic_cast<cartucho::ui::VelocityCurvePanel *>(content->getChildComponent(i)))
                curve = candidate;
        REQUIRE(curve != nullptr);
        REQUIRE(curve->getHeight() == cartucho::ui::VelocityCurvePanel::preferredHeight(
                                          curve->getWidth(), cartucho::ui::FormFactor::CompactPortrait));
        int touchButtons = 0;
        for (int i = 0; i < curve->getNumChildComponents(); ++i) {
            auto *button = dynamic_cast<juce::TextButton *>(curve->getChildComponent(i));
            if (button != nullptr && button->isVisible()) {
                ++touchButtons;
                CHECK(button->getBounds().getWidth() >= 48);
                CHECK(button->getBounds().getHeight() >= 48);
            }
        }
        CHECK(touchButtons == 6);
        CHECK(curve->getBottom() <= content->getHeight());
    }
    folder.deleteRecursively();
}
