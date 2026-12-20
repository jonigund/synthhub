#pragma once
#include <cstdint>
#include <vector>

#include "core/ControlEvent.h"
#include "midi/RawMidi.h"
#include "profiles/Profile.h"

namespace cartucho {

// Converte MIDI bruto de um dispositivo em ControlEvent, segundo o perfil dele.
// Tabelas de busca são montadas no construtor (fora da thread de áudio); map() não aloca.
class ProfileMapper {
  public:
    ProfileMapper(const Profile &profile, uint16_t device);

    // [audio-thread] Retorna true e preenche `out` se a mensagem casa com um controle do perfil
    // (ou uma tecla da faixa de keys). Mensagens de outro dispositivo, curtas demais ou sem
    // correspondência retornam false.
    bool map(const RawMidi &raw, ControlEvent &out);

  private:
    struct CcEntry {
        int16_t control = -1; // posição em controls_; -1 = nenhum
        bool lsb = false;     // true quando é a metade LSB de um controle 14 bits
    };

    static constexpr int kChannels = 16;
    static constexpr int kNumbers = 128;

    bool mapCc(uint8_t channel, uint8_t number, uint8_t value, ControlEvent &out);
    bool mapNote(uint8_t channel, uint8_t note, uint8_t velocity, bool noteOn, ControlEvent &out);
    bool mapPitch(uint8_t channel, uint16_t raw14, ControlEvent &out);
    ControlEvent makeEvent(const ProfileControl &c, uint8_t channel, uint8_t note, float value,
                           bool relative) const;

    uint16_t device_;
    ProfileKeys keys_;
    std::vector<ProfileControl> controls_;
    std::vector<CcEntry> ccTable_;    // [canal * 128 + número]
    std::vector<int16_t> noteTable_;  // [canal * 128 + nota]
    std::vector<int16_t> pitchTable_; // [canal]
    std::vector<uint8_t> msb_;        // estado por controle 14 bits
    std::vector<uint8_t> lsb_;        // estado por controle 14 bits
};

} // namespace cartucho
