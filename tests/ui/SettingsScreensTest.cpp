#include "ui/SettingsScreens.h"
#include "ui/Sf2LibrarySettingsScreen.h"
#include "app/AppController.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <vector>

TEST_CASE("Ajustes compactos usam linhas roláveis e seletores de 56 dp", "[ui][settings][compact]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-settings-compact-" + juce::Uuid().toString());
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        cartucho::ui::SettingsHomeScreen home;
        home.setSize(393, 851);
        home.resized();
        juce::Component *back = nullptr;
        for (int i = 0; i < home.getNumChildComponents(); ++i)
            if (dynamic_cast<cartucho::ui::design::PrimaryButton *>(home.getChildComponent(i)) != nullptr)
                back = home.getChildComponent(i);
        REQUIRE(back != nullptr);
        CHECK_FALSE(back->isVisible());
        juce::Viewport *viewport = nullptr;
        for (int i = 0; i < home.getNumChildComponents(); ++i)
            if (auto *candidate = dynamic_cast<juce::Viewport *>(home.getChildComponent(i)))
                viewport = candidate;
        REQUIRE(viewport != nullptr);
        CHECK(viewport->getY() <= 90);
        for (int i = 0; i < home.getNumChildComponents(); ++i)
            if (auto *label = dynamic_cast<juce::Label *>(home.getChildComponent(i));
                label != nullptr && label->getText() == "Ajustes")
                CHECK(label->getBounds().getY() < 20);
        auto *content = viewport->getViewedComponent();
        REQUIRE(content != nullptr);
        int rows = 0;
        std::vector<std::pair<int, juce::String>> compactRows;
        for (int i = 0; i < content->getNumChildComponents(); ++i) {
            auto *button = dynamic_cast<juce::TextButton *>(content->getChildComponent(i));
            if (button != nullptr && button->isVisible()) {
                ++rows;
                CHECK(button->getBounds().getHeight() == 56);
                CHECK((button->getButtonText() == "Áudio" || button->getButtonText() == "Bibliotecas SF2" ||
                       button->getButtonText() == "Sobre e licenças"));
                compactRows.emplace_back(button->getY(), button->getButtonText());
            }
        }
        CHECK(rows == 3);
        std::sort(compactRows.begin(), compactRows.end());
        REQUIRE(compactRows.size() == 3);
        CHECK(compactRows[0].second == "Áudio");
        CHECK(compactRows[1].second == "Bibliotecas SF2");
        CHECK(compactRows[2].second == "Sobre e licenças");

        home.setSize(1280, 800);
        home.resized();
        CHECK(back->isVisible());

        cartucho::ui::AudioSettingsScreen audio(controller);
        audio.setSize(393, 791);
        audio.resized();
        int selectors = 0;
        auto *audioViewport = dynamic_cast<juce::Viewport *>(audio.getChildComponent(0));
        REQUIRE(audioViewport != nullptr);
        auto *audioContent = audioViewport->getViewedComponent();
        REQUIRE(audioContent != nullptr);
        for (int i = 0; i < audioContent->getNumChildComponents(); ++i) {
            auto *child = audioContent->getChildComponent(i);
            if (auto *combo = dynamic_cast<juce::ComboBox *>(child)) {
                ++selectors;
                CHECK(combo->getBounds().getHeight() == 56);
                CHECK_FALSE(combo->getText().containsIgnoreCase("system default"));
            }
            if (auto *segments = dynamic_cast<cartucho::ui::design::SegmentedTabs *>(child))
                CHECK(segments->getBounds().getHeight() == 48);
        }
        CHECK(selectors == 2);
        audio.setSize(600, 180);
        CHECK(audioViewport->getViewedComponent()->getHeight() >= 460);
        CHECK(audioViewport->getVerticalScrollBar().isVisible());
        audioViewport->setViewPosition(0, 10000);
        CHECK(audioViewport->getViewPositionY() > 0);
        cartucho::ui::Sf2LibrarySettingsScreen libraries(controller);
        for (auto size : {juce::Point<int>{320, 480}, {600, 180}, {680, 320}}) {
            libraries.setSize(size.x, size.y);
            auto *viewport = dynamic_cast<juce::Viewport *>(libraries.getChildComponent(0));
            REQUIRE(viewport != nullptr);
            auto *content = viewport->getViewedComponent();
            REQUIRE(content != nullptr);
            for (int i = 0; i < content->getNumChildComponents(); ++i) {
                auto *child = content->getChildComponent(i);
                CHECK(content->getLocalBounds().contains(child->getBounds()));
                CHECK(child->getHeight() > 0);
            }
            viewport->setViewPosition(0, 10000);
            CHECK(viewport->getViewPositionY() > 0);
        }
    }
    folder.deleteRecursively();
}
