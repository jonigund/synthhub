#include "ui/FirmwareScreen.h"
#include "ui/design/FirmwarePadGrid.h"
#include "ui/design/StageComponents.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace cartucho::ui::design;

TEST_CASE("Design fader and knob publish bounded values and mapping hooks", "[DESIGN]") {
    Fader fader("VOL", Tokens::sine, .5f, .25f);
    int changes = 0;
    fader.setCallback([&](float value) {
        ++changes;
        CHECK((value >= 0 && value <= 1));
    });
    fader.setValue(.9f, juce::sendNotification);
    CHECK(fader.value() == Catch::Approx(.9f));
    CHECK(changes == 1);
    bool started = false;
    fader.setMappingTarget("track.1.volume");
    fader.setLearnHooks({{},
                         [&](const juce::String &id) {
                             started = id == "track.1.volume";
                             return true;
                         },
                         {},
                         {}});
    fader.pointerDownForLearn(100);
    fader.tickLearn(1000);
    CHECK(started);
    CHECK(fader.isLearning());
    fader.cancelLearn();
    CHECK_FALSE(fader.isLearning());

    Knob knob("CUT", Tokens::triangle, .5f, true);
    int knobChanges = 0;
    knob.setCallback([&](float) { ++knobChanges; });
    knob.setValue(.7f);
    CHECK(knob.value() == Catch::Approx(.7f));
    CHECK(knobChanges == 1);
}

TEST_CASE("Piano keyboard tracks separate pointer holds and callbacks", "[DESIGN]") {
    PianoKeyboard keyboard(37, 48);
    juce::Array<int> notesOn, notesOff;
    keyboard.setCallback([&](int note, bool on, float velocity) {
        if (on) {
            notesOn.add(note);
            CHECK(velocity >= .05f);
        } else
            notesOff.add(note);
    });
    keyboard.pressPointer(0, 0, .3f);
    keyboard.pressPointer(1, 4, .8f);
    CHECK(notesOn.size() == 2);
    keyboard.releasePointer(0);
    CHECK(notesOff.size() == 1);
    keyboard.releasePointer(1);
    CHECK(notesOff.size() == 2);
}

TEST_CASE("Piano compact range supports octave navigation, glissando and releasing outside", "[DESIGN][UI]") {
    PianoKeyboard keyboard(37, 48);
    keyboard.setSize(360, 180);
    keyboard.setVisibleWhiteRange(0, 9);
    CHECK(keyboard.visibleWhiteCount() == 9);
    CHECK(keyboard.noteAtPosition({10.0f, 170.0f}) == 0);
    CHECK(keyboard.noteAtPosition({40.0f, 20.0f}) == 1); // tecla preta C♯

    std::vector<std::pair<int, bool>> events;
    keyboard.setCallback([&](int note, bool down, float velocity) {
        events.emplace_back(note, down);
        if (down)
            CHECK(velocity >= 30.0f / 127.0f);
    });
    keyboard.setVisibleWhiteRange(7, 9);
    CHECK(keyboard.noteAtPosition({10.0f, 170.0f}) == 12); // C4
    keyboard.movePointer(0, {10.0f, 170.0f}, 30.0f / 127.0f);
    keyboard.movePointer(0, {100.0f, 170.0f}, .8f); // arrastou até E4
    keyboard.movePointer(0, {-1.0f, 170.0f}, .8f);  // saiu do teclado: solta E4
    REQUIRE(events.size() == 4);
    CHECK(events[0].first == 60);
    CHECK(events[0].second);
    CHECK(events[1].first == 60);
    CHECK_FALSE(events[1].second);
    CHECK(events[2].first == 64);
    CHECK(events[2].second);
    CHECK(events[3].first == 64);
    CHECK_FALSE(events[3].second);
}

TEST_CASE("Pads compactos seguem a orientação do teclado físico", "[DESIGN][UI]") {
    CHECK(cartucho::ui::FirmwareScreen::compactPadRow(0) == 3); // P1 embaixo
    CHECK(cartucho::ui::FirmwareScreen::compactPadRow(3) == 3);
    CHECK(cartucho::ui::FirmwareScreen::compactPadRow(12) == 0); // P13 em cima
    CHECK(cartucho::ui::FirmwareScreen::compactPadRow(15) == 0);
    CHECK(cartucho::ui::FirmwareScreen::compactPadRow(16) == -1);
}

TEST_CASE("Pad callback reports strike velocity by vertical position", "[DESIGN]") {
    Pad pad("KICK", Tokens::pulse);
    pad.setSize(100, 100);
    float velocity = 0;
    pad.setCallback([&](float v) { velocity = v; });
    juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), {50, 20},
                       juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &pad, &pad,
                       juce::Time::getCurrentTime(), {50, 20}, juce::Time::getCurrentTime(), 1, false);
    pad.mouseDown(e);
    CHECK(velocity == Catch::Approx(.8f));
}

TEST_CASE("Design fader drag, double click reset and knob vertical drag respond", "[DESIGN]") {
    auto makeEvent = [](juce::Component &component, juce::Point<float> position) {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), position,
                                juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &component,
                                &component, now, position, now, 1, false);
    };
    Fader fader("VOL", Tokens::sine, .5f, .25f);
    fader.setSize(72, 240);
    float lastValue = 0;
    fader.setCallback([&](float value) { lastValue = value; });
    auto down = makeEvent(fader, {36, 60});
    fader.mouseDown(down);
    fader.mouseDrag(makeEvent(fader, {36, 50}));
    CHECK(lastValue > .5f);
    fader.mouseDoubleClick(makeEvent(fader, {36, 50}));
    CHECK(fader.value() == Catch::Approx(.25f));

    Knob knob("CUT", Tokens::triangle, .4f);
    knob.setCompactStyle(true);
    int changes = 0;
    knob.setCallback([&](float) { ++changes; });
    knob.mouseDown(makeEvent(knob, {40, 60}));
    knob.mouseDrag(makeEvent(knob, {40, 40}));
    CHECK(knob.value() > .4f);
    CHECK(changes == 1);
    knob.setValue(.8f);
    knob.mouseDoubleClick(makeEvent(knob, {40, 40}));
    CHECK(knob.value() == Catch::Approx(.4f));
}

TEST_CASE("Firmware pad grid selects firmware and keeps phone targets large", "[DESIGN]") {
    FirmwarePadGrid grid;
    grid.setItems({{"skiff", "SKIFF", "Skiff", "Groovebox", "v1", "GPL", Tokens::flow},
                   {"zen1", "ZEN-1", "ZEN-1", "Synth", "v1", "MIT", Tokens::sine}});
    grid.setSize(340, 180);
    grid.resized();
    CHECK(grid.getNumChildComponents() == 3); // dois pads e o painel de detalhe
    juce::String selected;
    grid.setSelectCallback([&](const juce::String &id) { selected = id; });
    auto *pad = grid.getChildComponent(2);
    REQUIRE(pad != nullptr);
    const auto now = juce::Time::getCurrentTime();
    const auto event = juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), {20.0f, 20.0f},
                                        juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, pad, pad,
                                        now, {20, 20}, now, 1, false);
    pad->mouseDown(event);
    pad->mouseUp(event);
    CHECK(selected == "zen1");
    CHECK(pad->getWidth() >= 56);
}

TEST_CASE("Pad avisa a soltura ao firmware para o passo poder ser desligado", "[DESIGN][UX]") {
    Pad pad("P4", Tokens::pulse);
    pad.setSize(100, 100);
    std::vector<float> events;
    pad.setCallback([&](float v) { events.push_back(v); });
    juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), {50, 20},
                       juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &pad, &pad,
                       juce::Time::getCurrentTime(), {50, 20}, juce::Time::getCurrentTime(), 1, false);
    pad.mouseDown(e);
    pad.mouseUp(e);
    pad.mouseDown(e);
    pad.mouseUp(e);
    REQUIRE(events.size() == 4);
    CHECK(events[0] > 0.0f);
    CHECK(events[1] == 0.0f); // soltou: o firmware vê o fim do toque
    CHECK(events[2] > 0.0f);
    CHECK(events[3] == 0.0f);
}

TEST_CASE("Refazer a lista de firmwares mantém o destaque do que está em uso", "[UX][design]") {
    juce::ScopedJuceInitialiser_GUI gui;
    const std::vector<FirmwarePadInfo> items{{"a", "A", "A", {}, {}, {}, juce::Colours::red},
                                             {"b", "B", "B", {}, {}, {}, juce::Colours::blue}};
    const auto image = [](FirmwarePadGrid &grid) {
        return grid.createComponentSnapshot(grid.getLocalBounds());
    };
    const auto same = [](const juce::Image &x, const juce::Image &y) {
        for (int j = 0; j < x.getHeight(); ++j)
            for (int i = 0; i < x.getWidth(); ++i)
                if (x.getPixelAt(i, j) != y.getPixelAt(i, j))
                    return false;
        return true;
    };
    FirmwarePadGrid grid;
    grid.setSize(600, 60);
    grid.setItems(items);
    const auto none = image(grid);
    grid.setActive("b");
    const auto active = image(grid);
    REQUIRE_FALSE(same(none, active));
    // É o que a tela faz ao fechar os Ajustes, depois de instalar ou remover um pacote.
    grid.setItems(items);
    grid.setActive("b");
    CHECK(same(active, image(grid)));
}
