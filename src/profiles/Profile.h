#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include <juce_core/juce_core.h>

#include "core/ControlEvent.h"

namespace cartucho {

// Mensagem MIDI que identifica um controle no formato cartucho.profile/1.
enum class ProfileMsg { Note, Cc, PitchBend };

// Modo de leitura de faders e knobs (contrato "Perfil de controlador").
enum class ControlMode { Absolute, RelativeTwos, RelativeBinOffset, FourteenBit };

struct ProfileControl {
    juce::String id;
    ControlKind kind = ControlKind::Button;
    uint16_t index = 0;
    ProfileMsg msg = ProfileMsg::Cc;
    uint8_t channel = 1; // 1..16
    uint8_t number = 0;  // 0..127; sem efeito em pitch bend
    ControlMode mode = ControlMode::Absolute;
};

struct ProfileKeys {
    int count = 0;          // 0..128 (0 = controlador sem teclas)
    uint8_t lowestNote = 0; // 0..127
    uint8_t channel = 1;    // 1..16
};

struct ProfileMatch {
    juce::StringArray portNameContains;
    std::optional<juce::String> identity; // null no JSON; texto quando presente
};

struct Profile {
    juce::String id;
    juce::String name;
    ProfileMatch match;
    ProfileKeys keys;
    std::vector<ProfileControl> controls;
    juce::var feedback; // preservado como veio; ainda não interpretado
};

} // namespace cartucho
