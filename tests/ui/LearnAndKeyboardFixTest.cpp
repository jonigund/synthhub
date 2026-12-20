// Defeitos relatados pelo usuário: o toque longo não fechava e as teclas pretas do teclado da tela
// tocavam sempre a primeira nota.
#include "ui/LearnableControl.h"
#include "ui/design/StageComponents.h"
#include <catch2/catch_test_macros.hpp>

using cartucho::ui::LearnableControl;

namespace {
LearnableControl learner(bool &cancelled, bool mapped = false) {
    LearnableControl::Hooks hooks;
    hooks.isMapped = [mapped](const juce::String &) { return mapped; };
    hooks.start = [](const juce::String &) { return true; };
    hooks.cancel = [&cancelled] { cancelled = true; };
    hooks.forget = [](const juce::String &) { return true; };
    return LearnableControl(hooks);
}
} // namespace

TEST_CASE("Aviso de controle mapeado fecha sozinho", "[UX][aprender]") {
    bool cancelled = false;
    auto learn = learner(cancelled);
    learn.pointerDown("knob:0", 1000);
    learn.tick(1700);
    REQUIRE(learn.state() == LearnableControl::State::Learning);
    learn.pointerUp();
    learn.setResult(true);
    REQUIRE(learn.state() == LearnableControl::State::Learned);
    const auto now = juce::Time::getMillisecondCounter();
    learn.tick(now + 2500);
    CHECK(learn.state() == LearnableControl::State::Idle);
}

TEST_CASE("Tocar de novo cancela o aprendizado e não aciona o controle", "[UX][aprender]") {
    bool cancelled = false;
    auto learn = learner(cancelled);
    learn.pointerDown("pad:3", 0);
    learn.tick(700);
    learn.pointerUp();
    REQUIRE(learn.isLearning());
    CHECK(learn.pointerDown("pad:3", 900));
    CHECK(cancelled);
    CHECK(learn.state() == LearnableControl::State::Idle);
}

TEST_CASE("Aprendizado sem MIDI desiste em 10 s e o aviso some", "[UX][aprender]") {
    bool cancelled = false;
    auto learn = learner(cancelled);
    learn.pointerDown("fader:1", 0);
    learn.tick(700);
    learn.pointerUp();
    learn.tick(11000);
    CHECK(cancelled);
    CHECK(learn.state() == LearnableControl::State::Error);
    learn.tick(13000);
    CHECK(learn.state() == LearnableControl::State::Idle);
}

TEST_CASE("Menu de controle mapeado responde ao toque e fecha", "[UX][aprender]") {
    bool cancelled = false;
    auto learn = learner(cancelled, true);
    learn.pointerDown("button:4", 0);
    learn.tick(700);
    learn.pointerUp();
    REQUIRE(learn.state() == LearnableControl::State::Menu);
    CHECK(learn.pointerDown("button:4", 800, 0.9f)); // terço direito: Cancelar
    CHECK(learn.state() == LearnableControl::State::Idle);
    learn.pointerDown("button:4", 1000);
    learn.tick(1700);
    learn.pointerUp();
    learn.pointerDown("button:4", 1800, 0.5f); // meio: Esquecer
    CHECK(learn.state() == LearnableControl::State::Idle);
    learn.pointerDown("button:4", 2000);
    learn.tick(2700);
    learn.pointerUp();
    learn.pointerDown("button:4", 2800, 0.1f); // esquerda: Remapear
    CHECK(learn.isLearning());
}

TEST_CASE("Arrastar um controle não vira toque longo", "[UX][aprender]") {
    bool cancelled = false;
    auto learn = learner(cancelled);
    learn.pointerDown("fader:0", 0);
    learn.pointerMoved();
    learn.tick(2000);
    CHECK(learn.state() == LearnableControl::State::Holding);
}

TEST_CASE("Cada tecla preta do teclado da tela toca a sua nota", "[UX][teclado]") {
    cartucho::ui::design::PianoKeyboard keyboard(37, 48);
    keyboard.setSize(740, 120); // 22 teclas brancas
    const float kw = 740.0f / 22.0f;
    // Primeira oitava: C#, D#, F#, G#, A# ficam nas divisões após C, D, F, G, A (brancas 0,1,3,4,5).
    const int whiteBefore[5] = {0, 1, 3, 4, 5};
    const int expected[5] = {1, 3, 6, 8, 10};
    for (int octave = 0; octave < 3; ++octave)
        for (int k = 0; k < 5; ++k) {
            const float x = (whiteBefore[k] + 7 * octave + 1) * kw;
            CHECK(keyboard.noteAtPosition({x, 20.0f}) == expected[k] + 12 * octave);
        }
    // Embaixo, no mesmo x, é a tecla branca.
    CHECK(keyboard.noteAtPosition({kw * 1.0f + 2.0f, 110.0f}) == 2);
    CHECK(keyboard.noteAtPosition({kw * 0.5f, 110.0f}) == 0);
    CHECK(keyboard.noteAtPosition({kw * 21.5f, 110.0f}) == 36);
}
