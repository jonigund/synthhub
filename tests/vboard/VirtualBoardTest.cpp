#include "vboard/VirtualBoard.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("VirtualBoard preserves key presses and releases", "[F2.2]") {
    cartucho::VirtualBoard board;
    board.setKey(12, 0.8f);
    board.setKey(12, 0.75f); // re-strike while held must remain observable as an event
    board.setKey(12, 0.0f);
    REQUIRE(board.keysHeld() == 0);
    REQUIRE(board.takeKeyHits() == (uint64_t{1} << 12));
    cartucho::ControlEvent event{};
    REQUIRE(board.popEvent(event));
    REQUIRE(event.value == Catch::Approx(0.8f));
    REQUIRE(board.popEvent(event));
    REQUIRE(event.value == Catch::Approx(0.75f));
    REQUIRE(board.popEvent(event));
    REQUIRE(event.value == 0.0f);
}

TEST_CASE("VirtualBoard stores controller values and display and LED writes", "[F2.2]") {
    cartucho::VirtualBoard board;
    board.setPad(3, 0.6f);
    board.setFader(2, 0.4f);
    board.setKnob(6, 0.25f, false);
    board.setWheel(cartucho::Wheel::Pitch, -0.5f);
    board.setWheel(cartucho::Wheel::Mod, 0.75f);
    board.setPedal(0.9f);
    board.setButton(cartucho::ButtonId::Left, true);
    board.setPadRgb(3, 0x12, 0x34, 0x56);
    board.setDisplayPixel(7, 9, 0xf800);
    REQUIRE(board.padPressure(3) == Catch::Approx(0.6f));
    REQUIRE(board.fader(2) == Catch::Approx(0.4f));
    REQUIRE(board.knob(6) == Catch::Approx(0.25f));
    REQUIRE(board.wheel(cartucho::Wheel::Pitch) == Catch::Approx(-0.5f));
    REQUIRE(board.wheel(cartucho::Wheel::Mod) == Catch::Approx(0.75f));
    REQUIRE(board.pedal() == Catch::Approx(0.9f));
    REQUIRE(board.buttonsHeld() != 0);
    REQUIRE(board.leds().padRgb[3] == 0x123456);
    REQUIRE(board.display().pixels[9 * 240 + 7] == 0xf800);
    REQUIRE(board.display().writes == 1);
}

TEST_CASE("VirtualBoard converts all knob roles, master and the 30 Hz board clock", "[F2.2][F2.4]") {
    cartucho::VirtualBoard board;
    board.setKnob(0, 2.0f, true);
    board.setKnob(3, -1.0f, true);
    board.setKnob(4, 0.8f, false);
    board.setKnob(5, 3.0f, true);
    board.setKnob(6, -2.0f, true);
    board.setKnob(7, 1.0f, true);
    REQUIRE(board.takeEncoderDelta(3) == 2);
    REQUIRE(board.takeEncoderDelta(6) == -1);
    REQUIRE(board.takeEncoderDelta(0) == 3);
    REQUIRE(board.takeEncoderDelta(1) == -2);
    REQUIRE(board.takeEncoderDelta(2) == 1);
    REQUIRE(board.takeEncoderDelta(4) == 0);
    REQUIRE(board.masterRaw() == 3277);
    board.setWheel(cartucho::Wheel::Pitch, -0.5f);
    int32_t pitch = 0, mod = 0;
    REQUIRE(board.takeWheelValues(pitch, mod));
    REQUIRE(pitch == -64);
    REQUIRE(mod == 0);
    REQUIRE_FALSE(board.takeWheelValues(pitch, mod));
    for (int i = 0; i < 30; ++i)
        board.advanceUiTick();
    REQUIRE(board.timeMs() == 1000);
    cartucho::VirtualBoard otherBoard;
    REQUIRE(otherBoard.timeMs() == 0);
}
