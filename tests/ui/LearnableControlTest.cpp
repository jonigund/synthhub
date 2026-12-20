#include "ui/LearnableControl.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("LearnableControl inicia só após 600 ms, remapeia e esquece", "[ui][learn]") {
    using namespace cartucho::ui;
    bool mapped = false, started = false, cancelled = false, forgotten = false;
    LearnableControl control({[&](const juce::String &) { return mapped; },
                              [&](const juce::String &) {
                                  started = true;
                                  return true;
                              },
                              [&] { cancelled = true; },
                              [&](const juce::String &) {
                                  forgotten = true;
                                  mapped = false;
                                  return true;
                              }});
    control.pointerDown("knob:2", 100);
    control.tick(699);
    CHECK_FALSE(started);
    control.tick(700);
    CHECK(started);
    CHECK(control.state() == LearnableControl::State::Learning);
    control.cancel();
    CHECK(cancelled);
    mapped = true;
    control.pointerDown("knob:2", 800);
    control.tick(1400);
    CHECK(control.state() == LearnableControl::State::Menu);
    control.choose(LearnableControl::MenuAction::Forget);
    CHECK(forgotten);
    CHECK(control.state() == LearnableControl::State::Idle);
}
