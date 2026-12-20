#pragma once

#include "../midi/MidiHub.h"

namespace cartucho::ui {

// ALSA exposes the non-controller "Midi Through" loopback as a MIDI input.
// Keep it available to the engine, but do not present it as a playable controller.
inline bool isControllerDevice(const cartucho::MidiHub::Device &device) {
    return !device.name.containsIgnoreCase("midi through") && !device.name.containsIgnoreCase("virtual") &&
           !device.name.containsIgnoreCase("loopback");
}

} // namespace cartucho::ui
