#pragma once
#include <cstdint>
#include <vector>

#include <juce_core/juce_core.h>

#include "profiles/Profile.h"

namespace cartucho {

// Pedido de identidade padrão (Universal Non-Real Time): F0 7E 7F 06 01 F7.
inline const std::vector<uint8_t> kIdentityRequest{0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7};
inline constexpr int kIdentityTimeoutMs = 500;

// E/S MIDI injetada: a escolha do perfil não sabe nada de JUCE nem de hardware.
// Chamado fora da thread de áudio.
class IdentityProbe {
  public:
    virtual ~IdentityProbe() = default;
    // Existe uma saída MIDI com este nome?
    virtual bool hasOutput(const juce::String &portName) const = 0;
    // Envia `request` à saída de mesmo nome e espera até `timeoutMs` pela resposta SysEx.
    // Retorna vazio quando não há resposta.
    virtual std::vector<uint8_t> requestIdentity(const juce::String &portName,
                                                 const std::vector<uint8_t> &request, int timeoutMs) = 0;
};

enum class MatchReason { None, Identity, PortName };

struct DeviceMatch {
    int index = -1; // posição em `profiles`; -1 = sem perfil
    MatchReason reason = MatchReason::None;
};

class DeviceMatcher {
  public:
    // Pede identidade só se existir saída com o mesmo nome; depois escolhe com `choose`.
    static DeviceMatch match(const std::vector<Profile> &profiles, const juce::String &portName,
                             IdentityProbe &probe);

    // Lógica pura. Ordem: 1) identidade (bytes da resposta contêm match.identity, em fronteira de byte);
    // 2) nome da porta (contém algum trecho de match.portNameContains, sem diferenciar caixa).
    // Empates valem a ordem de `profiles`. Resposta vazia = sem resposta.
    static DeviceMatch choose(const std::vector<Profile> &profiles, const juce::String &portName,
                              const std::vector<uint8_t> &identityReply);
};

} // namespace cartucho
