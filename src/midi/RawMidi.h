#pragma once
#include <array>
#include <cstdint>

namespace cartucho {

// Mensagem MIDI curta (1 a 3 bytes) como sai do MidiHub. SysEx não passa por esta fila.
struct RawMidi {
    uint16_t device = 0;            // índice do dispositivo no MidiHub
    std::array<uint8_t, 3> bytes{}; // status, dado 1, dado 2
    uint8_t size = 0;               // 1..3
    double timestamp = 0.0;         // segundos, relógio do juce::MidiMessage
};

} // namespace cartucho
