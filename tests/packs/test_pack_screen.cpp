#include "app/AppController.h"
#include "packs/PackFormat.h"
#include "packs/shfw_abi.h"
#include "ui/FirmwarePacksScreen.h"
#include "ui/FirmwareScreen.h"
#include "ui/SettingsScreens.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <functional>

using namespace cartucho;

TEST_CASE("Tela de firmwares: adicionar, recusar e remover sem reiniciar", "[packs][ui]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::createTempFile("shfw-tela");
    REQUIRE(folder.createDirectory());
    packs::SecretSeed seed{};
    seed.fill(5);
    const auto key = packs::publicKeyFor(seed);
    packs::Manifest m;
    m.id = "pacoteteste"; // id diferente do embutido
    m.name = "Pacote de teste";
    m.version = "2.0";
    m.license = "GPL-3.0-only";
    m.platform = packs::currentPlatform();
    m.keyId = "teste";
    m.library = "lib/fw.so";
    m.abiMajor = SHFW_ABI_MAJOR;
    m.maxInstances = 2;
    const std::vector<packs::PackFile> files{{"lib/fw.so", juce::MemoryBlock("x", 1)}};
    const auto newer = folder.getChildFile("novo.shfw");
    const auto older = folder.getChildFile("antigo.shfw");
    const auto broken = folder.getChildFile("ruim.shfw");
    REQUIRE(packs::writePack(m, files, seed, newer).wasOk());
    m.version = "1.0";
    REQUIRE(packs::writePack(m, files, seed, older).wasOk());
    broken.replaceWithText("lixo");
    {
        AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                 [] { return MidiHub::DeviceList{}; });
        {
            ui::FirmwarePacksScreen screen(controller);
            CHECK(screen.statusText().isNotEmpty()); // sem chave: avisa
        }
        controller.configurePacks("teste", juce::String::toHexString(key.data(), 32, 0));
        const auto count = controller.firmwareEntries().size();
        ui::FirmwarePacksScreen screen(controller);
        screen.setSize(900, 640);
        screen.addPack(broken);
        CHECK(screen.statusText().isNotEmpty());
        CHECK(controller.firmwareEntries().size() == count);
        screen.addPack(newer);
        CHECK(controller.state().firmwareIds.contains("pacoteteste"));
        CHECK(controller.firmwareEntries().size() == count + 1);
        CHECK(controller.firmwarePackIsDowngrade(older));
        CHECK(controller.installFirmwarePack(older).failed());
        if (const char *shot = std::getenv("SHFW_SHOT")) {
            juce::FileOutputStream stream{juce::File(shot)};
            juce::PNGImageFormat().writeImageToStream(screen.createComponentSnapshot(screen.getLocalBounds()),
                                                      stream);
        }
        CHECK(controller.removeFirmwarePack("atelier").failed());
        CHECK(controller.removeFirmwarePack("pacoteteste").wasOk());
        CHECK_FALSE(controller.state().firmwareIds.contains("pacoteteste"));
    }
    folder.deleteRecursively();
}

TEST_CASE("O cartão Firmwares dos Ajustes abre a tela de pacotes", "[packs][ui]") {
    juce::ScopedJuceInitialiser_GUI gui;
    ui::SettingsHomeScreen home;
    juce::String opened;
    home.setOpenCallback([&opened](const juce::String &target) { opened = target; });
    home.setSize(1280, 800);
    const std::function<juce::Button *(juce::Component &)> find = [&find](juce::Component &parent) {
        for (auto *child : parent.getChildren()) {
            if (auto *button = dynamic_cast<juce::Button *>(child))
                if (button->getButtonText().startsWith("Firmwares"))
                    return button;
            if (auto *found = find(*child))
                return found;
        }
        return static_cast<juce::Button *>(nullptr);
    };
    auto *card = find(home);
    REQUIRE(card != nullptr);
    card->onClick();
    CHECK(opened == "firmwares");
}

// Regressão: a tela existia, mas o ⚙ da tela principal não levava até ela.
TEST_CASE("O ⚙ da tela principal leva aos Firmwares e a lista se atualiza ao fechar", "[packs][ui]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::createTempFile("shfw-gaveta");
    REQUIRE(folder.createDirectory());
    packs::SecretSeed seed{};
    seed.fill(5);
    const auto key = packs::publicKeyFor(seed);
    packs::Manifest m;
    m.id = "gavetapack";
    m.name = "Pacote de teste";
    m.version = "1.0";
    m.license = "GPL-3.0-only";
    m.platform = packs::currentPlatform();
    m.keyId = "teste";
    m.library = "lib/fw.so";
    m.abiMajor = SHFW_ABI_MAJOR;
    m.maxInstances = 2;
    const auto pack = folder.getChildFile("p.shfw");
    REQUIRE(packs::writePack(m, {{"lib/fw.so", juce::MemoryBlock("x", 1)}}, seed, pack).wasOk());
    {
        AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                 [] { return MidiHub::DeviceList{}; });
        controller.configurePacks("teste", juce::String::toHexString(key.data(), 32, 0));
        ui::FirmwareScreen screen(controller);
        screen.setSize(1280, 800);
        const std::function<juce::Component *(juce::Component &, std::function<bool(juce::Component &)>)>
            find = [&find](juce::Component &parent,
                           std::function<bool(juce::Component &)> match) -> juce::Component * {
            for (auto *child : parent.getChildren()) {
                if (match(*child))
                    return child;
                if (auto *found = find(*child, match))
                    return found;
            }
            return nullptr;
        };
        const auto click = [&](const char *text) {
            auto *button = dynamic_cast<juce::Button *>(find(screen, [text](juce::Component &c) {
                auto *b = dynamic_cast<juce::Button *>(&c);
                return b != nullptr && c.isVisible() && b->getButtonText() == juce::String::fromUTF8(text);
            }));
            INFO(text);
            REQUIRE(button != nullptr);
            REQUIRE(button->onClick);
            button->onClick();
        };
        const auto listed = [&] {
            return find(screen, [](juce::Component &c) { return c.getComponentID() == "gavetapack"; }) !=
                   nullptr;
        };
        click("⚙");
        click("Firmwares");
        auto *packsScreen = dynamic_cast<ui::FirmwarePacksScreen *>(find(screen, [](juce::Component &c) {
            return dynamic_cast<ui::FirmwarePacksScreen *>(&c) != nullptr;
        }));
        REQUIRE(packsScreen != nullptr);
        packsScreen->addPack(pack);
        CHECK_FALSE(listed());
        click("Fechar  ×");
        CHECK(listed());
        REQUIRE(controller.removeFirmwarePack("gavetapack").wasOk());
        click("⚙");
        click("Fechar  ×");
        CHECK_FALSE(listed());
    }
    folder.deleteRecursively();
}
