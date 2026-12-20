#include "firmware/snoop37/Snoop37Module.h"
#include "firmware/snoop37/host/Snoop37Host.h"
#include <catch2/catch_test_macros.hpp>

extern "C" void fw_snoop37_snoop37_host_inputs_copy(Snoop37HostInput *);

TEST_CASE("Snoop37 forwards every SMK-37 panel control to the upstream app", "[F3.2][snoop37][controls]") {
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    cartucho::Snoop37Module module;
    module.init(board, flash);

    board.setKey(12, 0.8f);
    board.setPad(5, 0.65f);
    constexpr int knobForRole[7] = {5, 6, 7, 0, 1, 2, 3};
    for (int role = 0; role < 7; ++role)
        board.setKnob(knobForRole[role], 2.0f + role, true);
    for (int fader = 0; fader < cartucho::VirtualBoard::kFaderCount; ++fader)
        board.setFader(fader, 0.2f + 0.1f * fader);
    board.setWheel(cartucho::Wheel::Pitch, -0.75f);
    board.setWheel(cartucho::Wheel::Mod, 0.25f);
    board.setPedal(0.6f);
    board.setKnob(4, 0.4f, false);
    board.setButton(cartucho::ButtonId::Home, true);
    board.setButton(cartucho::ButtonId::Play, true);
    float left[128]{};
    float right[128]{};
    module.processBlock(left, right, 128);

    Snoop37HostInput received{};
    fw_snoop37_snoop37_host_inputs_copy(&received);
    CHECK(received.keys == (uint64_t{1} << 12));
    CHECK(received.keyVelocity[12] == 101);
    CHECK(received.pads == (uint16_t{1} << 5));
    CHECK(received.padVelocity[5] == 82);
    for (int role = 0; role < 7; ++role)
        CHECK(received.encoderRoleDelta[role] == 2 + role);
    CHECK(received.faders[0] == 25);
    CHECK(received.faders[1] == 38);
    CHECK(received.faders[2] == 50);
    CHECK(received.faders[3] == 63);
    CHECK(received.wheels[0] == 128);
    CHECK(received.wheels[1] == 577); // para cima = leitura menor (WheelReading.h)
    CHECK(received.pedal == 613);
    CHECK(received.master == 409);
    CHECK((received.buttons & (uint32_t{1} << 12)) != 0);
    CHECK((received.buttons & (uint32_t{1} << 16)) != 0);
}
