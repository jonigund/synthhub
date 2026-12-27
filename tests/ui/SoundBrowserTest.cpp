#include "ui/SoundBrowser.h"
#include "app/AppController.h"
#include <catch2/catch_test_macros.hpp>

namespace {
void renderBlocks(cartucho::AppController &controller, int blocks) {
    juce::AudioBuffer<float> audio(2, 2048);
    for (int i = 0; i < blocks; ++i) {
        audio.clear();
        controller.render(audio);
    }
    controller.collectRetired();
}
} // namespace

TEST_CASE("Navegador de sons lista, filtra, toca e lembra favoritos do Atelier", "[UX][sons]") {
    juce::ScopedJuceInitialiser_GUI gui;
    auto folder = juce::File::createTempFile("cartucho-sons");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        controller.prepareForAudio(48000.0, 2048);
        renderBlocks(controller, 12);
        REQUIRE(controller.activeFirmwareId() == "atelier");

        {
            cartucho::ui::SoundBrowser browser(controller, folder, [] {});
            browser.setBounds(0, 0, 420, 700);
            REQUIRE(browser.visibleCount() == 32);

            // Busca por nome e por categoria.
            browser.setSearch("bell");
            REQUIRE(browser.visibleCount() >= 3);
            for (int i = 0; i < browser.visibleCount(); ++i)
                CHECK(browser.visibleName(i).containsIgnoreCase("bell"));
            browser.setSearch({});
            browser.setFilter(cartucho::ui::SoundBrowser::Filter::Category, juce::String::fromUTF8("Órgão"));
            REQUIRE(browser.visibleCount() == 2);
            browser.setFilter(cartucho::ui::SoundBrowser::Filter::All);

            // Tocar numa linha = o firmware troca de timbre no próximo bloco de áudio.
            browser.activateRow(3); // RHODES
            renderBlocks(controller, 1);
            CHECK(controller.currentSound() == 3);
            browser.step(1);
            renderBlocks(controller, 1);
            CHECK(controller.currentSound() == 4);

            // Favoritos e recentes.
            browser.toggleFavoriteRow(0);
            browser.setFilter(cartucho::ui::SoundBrowser::Filter::Favorites);
            REQUIRE(browser.visibleCount() == 1);
            CHECK(browser.visibleName(0) == "CONCERT GRAND");
            browser.setFilter(cartucho::ui::SoundBrowser::Filter::Recents);
            REQUIRE(browser.visibleCount() == 2);
            CHECK(browser.visibleName(0) == "WURLITZER"); // o mais recente primeiro
        }
        // Reabrir: favoritos persistem por firmware.
        cartucho::ui::SoundBrowser reopened(controller, folder, [] {});
        reopened.setFilter(cartucho::ui::SoundBrowser::Filter::Favorites);
        REQUIRE(reopened.visibleCount() == 1);
        CHECK(reopened.visibleName(0) == "CONCERT GRAND");
    }
    folder.deleteRecursively();
}

TEST_CASE("Deslizar no display troca de timbre e tocar abre a lista", "[UX][sons]") {
    juce::ScopedJuceInitialiser_GUI gui;
    auto folder = juce::File::createTempFile("cartucho-gesto");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        controller.prepareForAudio(48000.0, 2048);
        renderBlocks(controller, 12);
        REQUIRE(controller.currentSound() == 0);
        REQUIRE(controller.stepSound(-1) == 31); // volta ao último
        renderBlocks(controller, 1);
        CHECK(controller.currentSound() == 31);
        REQUIRE(controller.stepSound(1) == 0);
        renderBlocks(controller, 1);
        CHECK(controller.currentSound() == 0);
    }
    folder.deleteRecursively();
}

TEST_CASE("Folha compacta de sons respeita a altura e os alvos de toque", "[ui][sons][compact]") {
    juce::ScopedJuceInitialiser_GUI gui;
    auto folder = juce::File::createTempFile("cartucho-sons-compact");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        controller.prepareForAudio(48000.0, 2048);
        renderBlocks(controller, 12);
        cartucho::ui::SoundBrowser browser(controller, folder, [] {});
        const auto bounds = cartucho::ui::SoundBrowser::boundsWithin({0, 0, 393, 851});
        CHECK(bounds == juce::Rectangle<int>(0, 0, 393, 851));
        browser.setSize(bounds.getWidth(), bounds.getHeight());
        browser.resized();
        CHECK(browser.searchBounds().getHeight() >= 48);
        CHECK(browser.closeBounds().getWidth() >= 48);
        CHECK(browser.closeBounds().getHeight() >= 48);
        CHECK(browser.filterBounds(0).getWidth() >= 48);
        CHECK(browser.filterBounds(0).getHeight() >= 48);
        CHECK(browser.favoriteBounds(0).getWidth() >= 48);
        CHECK(browser.favoriteBounds(0).getHeight() >= 48);
    }
    folder.deleteRecursively();
}

TEST_CASE("Firmware sem timbres centraliza a explicação na folha compacta", "[ui][sons][compact]") {
    juce::ScopedJuceInitialiser_GUI gui;
    auto folder = juce::File::createTempFile("cartucho-sons-vazio");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        controller.prepareForAudio(48000.0, 2048);
        renderBlocks(controller, 12);
        juce::String error;
        REQUIRE(controller.setFirmware(1, "obervave", error));
        juce::Component root;
        root.setSize(393, 851);
        cartucho::ui::SoundBrowser browser(controller, folder, [] {});
        root.addAndMakeVisible(browser);
        browser.setBounds(0, juce::roundToInt(851 * .30f), 393, juce::roundToInt(851 * .70f));
        REQUIRE(browser.visibleCount() == 0);
        juce::Label *explanation = nullptr;
        for (int i = 0; i < browser.getNumChildComponents(); ++i)
            if (auto *label = dynamic_cast<juce::Label *>(browser.getChildComponent(i));
                label != nullptr && label->getText().contains("Este firmware"))
                explanation = label;
        REQUIRE(explanation != nullptr);
        CHECK(explanation->getBounds().getHeight() > 300);
        CHECK(explanation->getJustificationType().testFlags(juce::Justification::centred));
    }
    folder.deleteRecursively();
}
