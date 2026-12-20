#pragma once
#include <cstdint>

namespace cartucho {

// Contrato "Evento de controle genérico".
enum class ControlKind { Key, Pad, Fader, Knob, Button, PitchWheel, ModWheel, Pedal, Aftertouch };

struct ControlEvent {
    uint16_t device; // índice do dispositivo no MidiHub
    ControlKind kind;
    uint16_t index;       // número do controle dentro do tipo (pad 0..N-1)
    uint8_t note;         // só para Key e Pad
    uint8_t channel;      // 1..16
    float value;          // 0..1 (absoluto) ou -1..1 (relativo)
    bool relative;        // knob infinito
    int32_t sampleOffset; // posição dentro do bloco de áudio
};

} // namespace cartucho
