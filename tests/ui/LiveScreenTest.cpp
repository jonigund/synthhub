#include "ui/LiveScreen.h"
#include "app/ScreenRegistry.h"
#include "ui/LiveStoreDialog.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <vector>

namespace {
using namespace cartucho;
struct FakeLive final : live::LiveBackend {
    std::array<std::optional<live::SceneInfo>, 64> scenes;
    live::Status state;
    struct Gesture {
        ControlKind kind;
        int index;
        float value;
        bool relative;
    };
    std::vector<Gesture> gestures;
    int stores = 0;
    bool replaced = false;
    uint32_t revision = 0;
    std::optional<Framebuffer> display;
    juce::Result storeResult = juce::Result::ok();
    std::optional<live::SceneInfo> scene(int bank, int option) const override {
        return scenes.at(static_cast<size_t>(bank * 8 + option));
    }
    live::Status status() const override { return state; }
    uint32_t version() const override { return revision; }
    juce::Result store(int bank, int option, const juce::String &name, bool replace) override {
        ++stores;
        replaced = replace;
        if (storeResult.failed())
            return storeResult;
        scenes.at(static_cast<size_t>(bank * 8 + option)) =
            live::SceneInfo{"saved", name, "atelier", "Piano"};
        ++revision;
        return juce::Result::ok();
    }
    juce::Result rename(int, int, const juce::String &) override { return juce::Result::ok(); }
    juce::Result clear(int, int) override { return juce::Result::ok(); }
    juce::Result swap(int, int, int, int) override { return juce::Result::ok(); }
    void setActive(bool active) override {
        state.active = active;
        ++revision;
    }
    void setPadsToFirmware(bool borrowed) override {
        state.padsToFirmware = borrowed;
        ++revision;
    }
    void selectBank(int bank) override {
        state.bank = bank;
        ++revision;
    }
    void selectOption(int option) override {
        const auto chosen = scene(state.bank, option);
        if (chosen && chosen->available) {
            state.playingBank = state.bank;
            state.playingOption = option;
            ++revision;
        }
    }
    void control(ControlKind kind, int index, float value, bool relative) override {
        gestures.push_back({kind, index, value, relative});
        if (kind == ControlKind::Pad && value > 0 && !state.padsToFirmware) {
            if (index < 8)
                selectBank(index);
            else
                selectOption(index - 8);
        }
    }
    bool copyDisplay(Framebuffer &destination) const override {
        if (!display)
            return false;
        destination = *display;
        return true;
    }
    bool copyPanel(live::Panel &) const override { return false; }
};

juce::Component *find(juce::Component &root, const juce::String &id) {
    if (root.getComponentID() == id)
        return &root;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto *result = find(*root.getChildComponent(i), id))
            return result;
    return nullptr;
}

juce::TextButton *button(juce::Component &root, const juce::String &text) {
    if (auto *candidate = dynamic_cast<juce::TextButton *>(&root);
        candidate && candidate->getButtonText() == text)
        return candidate;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto *result = button(*root.getChildComponent(i), text))
            return result;
    return nullptr;
}

juce::MouseEvent event(juce::Component &component) {
    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), {20.0f, 20.0f},
                            juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &component,
                            &component, juce::Time::getCurrentTime(), {20.0f, 20.0f},
                            juce::Time::getCurrentTime(), 1, false);
}

void tap(juce::Component &root, int pad) {
    auto *component = find(root, "live-pad-" + juce::String(pad));
    REQUIRE(component);
    component->mouseDown(event(*component));
    component->mouseUp(event(*component));
}
} // namespace

TEST_CASE("Live envia os pads ao backend, troca apenas opções ocupadas e devolve os pads", "[UX][live]") {
    juce::ScopedJuceInitialiser_GUI gui;
    FakeLive backend;
    backend.scenes[0] = live::SceneInfo{"a", "Piano", "atelier", "Grand"};
    backend.scenes[17] = live::SceneInfo{"b", "Baixo", "skiff", "Bass"};
    {
        cartucho::ui::LiveScreen screen(backend);
        screen.setSize(1280, 720);
        REQUIRE(backend.state.active);
        tap(screen, 8);
        REQUIRE(backend.state.playingBank == 0);
        REQUIRE(backend.state.playingOption == 0);
        tap(screen, 2);
        CHECK(backend.state.bank == 2);
        CHECK(backend.state.playingBank == 0); // navegar por bancos preserva o som
        tap(screen, 8);                        // posição vazia no novo banco
        CHECK(backend.state.playingBank == 0);
        tap(screen, 9);
        CHECK(backend.state.playingBank == 2);
        CHECK(backend.state.playingOption == 1);
        auto *borrow = button(screen, "Usar pads no instrumento");
        REQUIRE(borrow);
        borrow->onClick();
        REQUIRE(backend.state.padsToFirmware);
        const auto count = backend.gestures.size();
        tap(screen, 0);
        tap(screen, 10);
        CHECK(backend.state.bank == 2);
        CHECK(backend.state.playingOption == 1);
        REQUIRE(backend.gestures.size() == count + 4);
        CHECK(backend.gestures[count].kind == ControlKind::Pad);
        CHECK(backend.gestures[count].index == 0);
        CHECK(backend.gestures[count].value > 0);
        CHECK(backend.gestures[count + 1].value == 0);
        borrow = button(screen, "Devolver pads ao Live");
        REQUIRE(borrow);
        borrow->onClick();
        CHECK_FALSE(backend.state.padsToFirmware);
        tap(screen, 0);
        CHECK(backend.state.bank == 0);
        // As duas fileiras de oito mantêm a ordem do aparelho e ficam acessíveis pelo viewport.
        auto *first = find(screen, "live-pad-0");
        for (int i = 0; i < 16; ++i) {
            auto *pad = find(screen, "live-pad-" + juce::String(i));
            REQUIRE(pad);
            CHECK(pad->getY() == first->getY() + (i / 8) * 76);
            CHECK(pad->getX() == first->getX() + (i % 8) * 76);
        }
    }
    CHECK_FALSE(backend.state.active);
    CHECK_FALSE(backend.state.padsToFirmware);
}

TEST_CASE("Enviar para Live exige confirmação ao substituir e mantém a grade 8x8", "[UX][live]") {
    juce::ScopedJuceInitialiser_GUI gui;
    FakeLive backend;
    backend.scenes[0] = live::SceneInfo{"old", "Anterior", "atelier", "Grand"};
    cartucho::ui::LiveStoreDialog dialog(backend, "Novo som");
    dialog.setSize(960, 720);
    bool closed = false;
    dialog.onClose = [&] { closed = true; };
    REQUIRE(button(dialog, "Salvar"));
    button(dialog, "Salvar")->onClick();
    CHECK(backend.stores == 0);
    auto *confirmation = button(dialog, juce::String::fromUTF8("Confirmar substituição"));
    REQUIRE(confirmation);
    REQUIRE(confirmation->isVisible());
    // Se a posição muda durante a confirmação, é preciso confirmar a nova cena.
    backend.scenes[0]->id = "external";
    backend.scenes[0]->name = "Mudou em outro lugar";
    confirmation->onClick();
    CHECK(backend.stores == 0);
    REQUIRE(confirmation->isVisible());
    confirmation->onClick();
    CHECK(backend.stores == 1);
    CHECK(backend.replaced);
    CHECK(closed);
    CHECK(backend.scenes[0]->name == "Novo som");
    CHECK_FALSE(backend.state.active); // salvar não abre o Live nem muda o banco tocado

    for (int bank = 0; bank < 8; ++bank)
        for (int option = 0; option < 8; ++option) {
            auto *slot = find(dialog, "live-slot-" + juce::String(bank) + "-" + juce::String(option));
            REQUIRE(slot);
            CHECK(dialog.getLocalBounds().contains(slot->getBounds()));
        }
}

TEST_CASE("Enviar para Live cancela confirmação ao mudar nome ou posição e mostra falhas", "[UX][live]") {
    juce::ScopedJuceInitialiser_GUI gui;
    FakeLive backend;
    backend.scenes[0] = live::SceneInfo{"a", "Anterior", "atelier", "Grand"};
    cartucho::ui::LiveStoreDialog dialog(backend, "Novo");
    dialog.setSize(960, 720);
    button(dialog, "Salvar")->onClick();
    auto *name = dynamic_cast<juce::TextEditor *>(find(dialog, "live-scene-name"));
    REQUIRE(name);
    name->setText("Novo nome", false);
    name->onTextChange();
    CHECK_FALSE(button(dialog, juce::String::fromUTF8("Confirmar substituição"))->isVisible());
    button(dialog, "Salvar")->onClick();
    auto *slot = dynamic_cast<juce::TextButton *>(find(dialog, "live-slot-7-7"));
    REQUIRE(slot);
    slot->onClick();
    CHECK_FALSE(button(dialog, juce::String::fromUTF8("Confirmar substituição"))->isVisible());
    name->setText("   ", false);
    name->onTextChange();
    button(dialog, "Salvar")->onClick();
    CHECK(backend.stores == 0);
    name->setText("  Novo  ", false);
    name->onTextChange();
    bool closed = false;
    dialog.onClose = [&] { closed = true; };
    backend.storeResult = juce::Result::fail(juce::String::fromUTF8("Sem espaço para salvar."));
    button(dialog, "Salvar")->onClick();
    CHECK(backend.stores == 1);
    CHECK_FALSE(backend.replaced);
    CHECK_FALSE(closed);
    CHECK_FALSE(backend.scenes[63].has_value());
    backend.storeResult = juce::Result::ok();
    button(dialog, "Salvar")->onClick();
    CHECK(closed);
    REQUIRE(backend.scenes[63]);
    CHECK(backend.scenes[63]->name == "Novo");
}

TEST_CASE("Live encaminha teclas, botões momentâneos e encoder sem saturação", "[UX][live]") {
    juce::ScopedJuceInitialiser_GUI gui;
    FakeLive backend;
    {
        cartucho::ui::LiveScreen screen(backend);
        screen.setSize(1280, 720);
        CHECK(backend.gestures.empty()); // atualizar valores do painel não gera gestos
        auto *knob = find(screen, "live-knob-0");
        REQUIRE(knob);
        for (int step = 0; step < 200; ++step)
            REQUIRE(knob->keyPressed(juce::KeyPress(juce::KeyPress::upKey)));
        REQUIRE(backend.gestures.size() == 200);
        for (const auto &gesture : backend.gestures) {
            CHECK(gesture.kind == ControlKind::Knob);
            CHECK(gesture.relative);
            CHECK(gesture.value == 1);
        }
        const auto *knobFace = dynamic_cast<cartucho::ui::design::Knob *>(knob->getChildComponent(0));
        REQUIRE(knobFace);
        const float phase = knobFace->value();
        tap(screen, 0); // atualizar o painel não apaga o giro de um encoder em repouso
        CHECK(knobFace->value() == phase);
        auto *controlButton = find(screen, "live-button-8");
        REQUIRE(controlButton);
        controlButton->mouseDown(event(*controlButton));
        CHECK(backend.gestures.back().kind == ControlKind::Button);
        CHECK(backend.gestures.back().value == 1);
        controlButton->mouseUp(event(*controlButton));
        CHECK(backend.gestures.back().value == 0);
        // Fechar durante uma nota solta a tecla, sem enviar note-off para teclas do aparelho.
        juce::Component *keys = nullptr;
        auto findKeys = [&](auto &&self, juce::Component &root) -> void {
            if (dynamic_cast<cartucho::ui::design::PianoKeyboard *>(&root))
                keys = &root;
            for (int i = 0; i < root.getNumChildComponents(); ++i)
                self(self, *root.getChildComponent(i));
        };
        findKeys(findKeys, screen);
        REQUIRE(keys);
        auto *keyboard = dynamic_cast<cartucho::ui::design::PianoKeyboard *>(keys);
        keyboard->pressPointer(0, 0, 0.8f);
        REQUIRE(backend.gestures.back().kind == ControlKind::Key);
        CHECK(backend.gestures.back().index == 0);
        CHECK(backend.gestures.back().value > 0);
    }
    REQUIRE(backend.gestures.back().kind == ControlKind::Key);
    CHECK(backend.gestures.back().index == 0);
    CHECK(backend.gestures.back().value == 0);
}

TEST_CASE("Live preserva posição de instrumento ausente na grade", "[UX][live]") {
    juce::ScopedJuceInitialiser_GUI gui;
    FakeLive backend;
    backend.scenes[0] = live::SceneInfo{"missing", "Som guardado", "removido", "", 0xffff9a2eu, false};
    cartucho::ui::LiveScreen screen(backend);
    screen.setSize(1280, 720);
    tap(screen, 8);
    CHECK(backend.state.playingOption == -1);
    REQUIRE(backend.scenes[0]);
    CHECK(backend.scenes[0]->name == "Som guardado");
    auto *pad = find(screen, "live-pad-8");
    REQUIRE(pad);
    bool warned = false;
    for (int i = 0; i < pad->getNumChildComponents(); ++i)
        if (auto *label = dynamic_cast<juce::Label *>(pad->getChildComponent(i)))
            warned |= label->getText().contains("Instrumento ausente");
    CHECK(warned);
}

TEST_CASE("Live desenha o display atual mesmo se o contador do novo instrumento for igual", "[UX][live]") {
    juce::ScopedJuceInitialiser_GUI gui;
    FakeLive backend;
    backend.scenes[0] = live::SceneInfo{"a", "Piano de cauda", "atelier", "Grand"};
    backend.scenes[1] =
        live::SceneInfo{"b", juce::String::fromUTF8("Baixo elétrico"), "skiff", "Bass", 0xff7fa8ffu};
    backend.display.emplace();
    backend.display->pixels.fill(0xf800);
    cartucho::ui::LiveScreen screen(backend);
    screen.setSize(1280, 720);
    auto *display = find(screen, "live-display");
    REQUIRE(display);
    auto *keyboard = find(screen, "live-keyboard");
    REQUIRE(keyboard);
    CHECK(keyboard->getHeight() >= 240);
    CHECK(screen.getLocalArea(keyboard, keyboard->getLocalBounds()).getBottom() >= screen.getHeight() - 32);
    auto rendered = display->createComponentSnapshot(display->getLocalBounds());
    CHECK(rendered.getPixelAt(90, 90) == juce::Colours::red);
    backend.display->pixels.fill(0x07e0);
    tap(screen, 8); // atualiza a tela; o contador de escritas permanece zero
    rendered = display->createComponentSnapshot(display->getLocalBounds());
    CHECK(rendered.getPixelAt(90, 90) == juce::Colours::lime);
    backend.state.loading = true;
    const auto savedDisplay = backend.display;
    backend.display.reset();
    tap(screen, 8);
    rendered = display->createComponentSnapshot(display->getLocalBounds());
    CHECK(rendered.getPixelAt(90, 90) == juce::Colours::lime);
    backend.state.loading = false;
    backend.display = savedDisplay;

    const auto snapshotPath = juce::SystemStats::getEnvironmentVariable("CARTUCHO_LIVE_SNAPSHOTS", {});
    if (snapshotPath.isNotEmpty()) {
        juce::File folder(snapshotPath);
        REQUIRE(folder.createDirectory().wasOk());
        auto output = folder.getChildFile("live-screen.png").createOutputStream();
        REQUIRE(output);
        REQUIRE(output->setPosition(0));
        REQUIRE(output->truncate().wasOk());
        REQUIRE(juce::PNGImageFormat().writeImageToStream(
            screen.createComponentSnapshot(screen.getLocalBounds()), *output));
        cartucho::ui::LiveStoreDialog dialog(backend, "Meu piano");
        dialog.setSize(960, 720);
        output = folder.getChildFile("live-store.png").createOutputStream();
        REQUIRE(output);
        REQUIRE(output->setPosition(0));
        REQUIRE(output->truncate().wasOk());
        REQUIRE(juce::PNGImageFormat().writeImageToStream(
            dialog.createComponentSnapshot(dialog.getLocalBounds()), *output));
    }
}

TEST_CASE("Registro liga a tela Live ao motor real do controller", "[UX][live][INT]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto folder = juce::File::createTempFile("live-ui-engine");
    REQUIRE(folder.createDirectory());
    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        juce::AudioBuffer<float> buffer(2, 256);
        for (int i = 0; i < 20; ++i) {
            buffer.clear();
            controller.render(buffer);
            controller.tickUi();
        }
        auto &backend = controller.live();
        cartucho::ui::LiveStoreDialog save(backend, "Piano do palco");
        REQUIRE(button(save, "Salvar"));
        button(save, "Salvar")->onClick();
        REQUIRE(backend.scene(0, 0));
        CHECK(backend.scene(0, 0)->name == "Piano do palco");
        ScreenRegistry screens(false);
        REQUIRE(screens.names().contains("live"));
        auto screen = screens.create("live", controller);
        REQUIRE(dynamic_cast<cartucho::ui::LiveScreen *>(screen.get()));
        CHECK(backend.status().active);
        screen.reset();
        CHECK_FALSE(backend.status().active);
    }
    folder.deleteRecursively();
}

TEST_CASE("Nomes do Live contrastam com pads claros, escuros, acesos e apagados", "[UX][live][contrast]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto luminance = [](juce::Colour colour) {
        const auto channel = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(colour.getFloatRed()) + 0.7152 * channel(colour.getFloatGreen()) +
               0.0722 * channel(colour.getFloatBlue());
    };
    for (uint32_t colour : {0xffb794ffu, 0xffff9a2eu, 0xff3955ffu, 0xff102a44u, 0xff52d12fu, 0xffd61846u,
                            0xffffffffu, 0xff111111u}) {
        for (bool playing : {false, true}) {
            FakeLive backend;
            backend.scenes[0] = live::SceneInfo{"a", "Som", "atelier", "Grand", colour};
            if (playing) {
                backend.state.playingBank = 0;
                backend.state.playingOption = 0;
            }
            cartucho::ui::LiveScreen screen(backend);
            screen.setSize(1280, 800);
            for (int index : {0, 1, 8, 9}) {
                auto *pad = find(screen, "live-pad-" + juce::String(index));
                REQUIRE(pad);
                auto *label = dynamic_cast<juce::Label *>(pad->getChildComponent(0));
                REQUIRE(label);
                const auto foreground = label->findColour(juce::Label::textColourId);
                label->setVisible(false);
                const auto face = pad->createComponentSnapshot(pad->getLocalBounds());
                const auto background = face.getPixelAt(face.getWidth() / 2, face.getHeight() / 2);
                const auto light = juce::jmax(luminance(foreground), luminance(background));
                const auto dark = juce::jmin(luminance(foreground), luminance(background));
                CAPTURE(colour, playing, index, foreground.toString(), background.toString());
                CHECK((light + 0.05) / (dark + 0.05) >= 4.5);
            }
        }
    }
}
