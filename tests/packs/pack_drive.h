#pragma once
#include "vboard/VirtualBoard.h"

namespace cartucho {
// Mesma sequência de eventos para os dois: teclas, pads, knobs, faders, rodas, botões e pedal.
inline void drive(VirtualBoard &b, int block) {
    if (block % 40 == 0)
        b.setKey((block / 40 * 5) % 37, 0.8f);
    if (block % 40 == 25)
        b.setKey((block / 40 * 5) % 37, 0.0f);
    if (block % 97 == 3)
        b.setPad((block / 97) % 16, 0.9f);
    if (block % 97 == 9)
        b.setPad((block / 97) % 16, 0.0f);
    if (block % 113 == 0)
        b.setKnob((block / 113) % 8, float(block % 7) / 7.0f, false);
    if (block % 131 == 0)
        b.setFader((block / 131) % 4, float(block % 5) / 5.0f);
    if (block == 300)
        b.setWheel(Wheel::Pitch, 0.5f);
    if (block == 340)
        b.setWheel(Wheel::Pitch, 0.0f);
    if (block == 400)
        b.setPedal(1.0f);
    if (block == 600)
        b.setPedal(0.0f);
    if (block % 211 == 100)
        b.setButton(ButtonId::Arp, true);
    if (block % 211 == 104)
        b.setButton(ButtonId::Arp, false);
}
} // namespace cartucho
