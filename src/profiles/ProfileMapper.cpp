#include "profiles/ProfileMapper.h"
#include "VelocityCurve.h"

namespace cartucho {
namespace {

constexpr uint8_t kStatusNoteOff = 0x80;
constexpr uint8_t kStatusNoteOn = 0x90;
constexpr uint8_t kStatusControlChange = 0xB0;
constexpr uint8_t kStatusPitchBend = 0xE0;
constexpr uint8_t kStatusMask = 0xF0;

// Bytes de dados de mensagens de canal têm o bit 7 zerado.
bool dataOk(const RawMidi &raw) { return ((raw.bytes[1] | raw.bytes[2]) & 0x80) == 0; }

} // namespace

ProfileMapper::ProfileMapper(const Profile &profile, uint16_t device)
    : device_(device), keys_(profile.keys), controls_(profile.controls), ccTable_(kChannels * kNumbers),
      noteTable_(kChannels * kNumbers, -1), pitchTable_(kChannels, -1), msb_(controls_.size(), 0),
      lsb_(controls_.size(), 0) {
    // O primeiro controle que reivindica uma chave vence; duplicatas não causam erro aqui.
    for (size_t i = 0; i < controls_.size(); ++i) {
        const auto &c = controls_[i];
        if (c.channel == 0) {
            const auto ci = static_cast<int16_t>(i);
            if (c.msg == ProfileMsg::PitchBend) {
                for (int ch = 0; ch < kChannels; ++ch)
                    if (pitchTable_[ch] < 0)
                        pitchTable_[ch] = ci;
            } else if (c.msg == ProfileMsg::Cc) {
                for (int ch = 0; ch < kChannels; ++ch) {
                    const int slot = ch * kNumbers + c.number;
                    if (ccTable_[slot].control < 0)
                        ccTable_[slot] = CcEntry{ci, false};
                    if (c.mode == ControlMode::FourteenBit && c.number + 32 < kNumbers) {
                        const int lsbSlot = ch * kNumbers + c.number + 32;
                        if (ccTable_[lsbSlot].control < 0)
                            ccTable_[lsbSlot] = CcEntry{ci, true};
                    }
                }
            } else if (c.msg == ProfileMsg::Note) {
                for (int ch = 0; ch < kChannels; ++ch) {
                    const int slot = ch * kNumbers + c.number;
                    if (noteTable_[slot] < 0)
                        noteTable_[slot] = ci;
                }
            }
            continue;
        }
        const int ch = c.channel - 1;
        if (ch < 0 || ch >= kChannels)
            continue;
        const auto ci = static_cast<int16_t>(i);
        const int slot = ch * kNumbers + c.number;
        switch (c.msg) {
        case ProfileMsg::Cc:
            if (ccTable_[slot].control < 0)
                ccTable_[slot] = CcEntry{ci, false};
            // 14 bits: a metade LSB é o controlador número + 32 (convenção MIDI).
            if (c.mode == ControlMode::FourteenBit && c.number + 32 < kNumbers) {
                const int lsbSlot = ch * kNumbers + c.number + 32;
                if (ccTable_[lsbSlot].control < 0)
                    ccTable_[lsbSlot] = CcEntry{ci, true};
            }
            break;
        case ProfileMsg::Note:
            if (noteTable_[slot] < 0)
                noteTable_[slot] = ci;
            break;
        case ProfileMsg::PitchBend:
            if (pitchTable_[ch] < 0)
                pitchTable_[ch] = ci;
            break;
        }
    }
}

bool ProfileMapper::map(const RawMidi &raw, ControlEvent &out) {
    if (raw.device != device_ || raw.size < 2)
        return false;
    const uint8_t status = raw.bytes[0];
    if ((status & 0x80) == 0)
        return false;
    const auto channel = static_cast<uint8_t>((status & 0x0F) + 1);

    switch (status & kStatusMask) {
    case kStatusNoteOff:
        return raw.size >= 3 && dataOk(raw) && mapNote(channel, raw.bytes[1], 0, false, out);
    case kStatusNoteOn:
        return raw.size >= 3 && dataOk(raw) && mapNote(channel, raw.bytes[1], raw.bytes[2], true, out);
    case kStatusControlChange:
        return raw.size >= 3 && dataOk(raw) && mapCc(channel, raw.bytes[1], raw.bytes[2], out);
    case kStatusPitchBend: {
        if (raw.size < 3 || !dataOk(raw))
            return false;
        // Pitch bend: LSB em bytes[1], MSB em bytes[2].
        const auto raw14 = static_cast<uint16_t>(raw.bytes[1] | (raw.bytes[2] << 7));
        return mapPitch(channel, raw14, out);
    }
    default:
        return false;
    }
}

bool ProfileMapper::mapCc(uint8_t channel, uint8_t number, uint8_t value, ControlEvent &out) {
    const auto entry = ccTable_[(channel - 1) * kNumbers + number];
    if (entry.control < 0)
        return false;
    const auto idx = static_cast<size_t>(entry.control);
    const auto &c = controls_[idx];

    switch (c.mode) {
    case ControlMode::Absolute:
        out = makeEvent(c, channel, 0, value / 127.0f, false);
        return true;
    case ControlMode::RelativeTwos: {
        // Complemento de dois: 1..63 incrementa, 65..127 decrementa (127 = -1).
        const int delta = value < 64 ? value : value - 128;
        out = makeEvent(c, channel, 0, delta / 64.0f, true);
        return true;
    }
    case ControlMode::RelativeBinOffset:
        // Offset binário: 64 é parado.
        out = makeEvent(c, channel, 0, (value - 64) / 64.0f, true);
        return true;
    case ControlMode::FourteenBit:
        if (entry.lsb)
            lsb_[idx] = value;
        else
            msb_[idx] = value;
        // Cada metade emite o valor combinado mais recente; a ordem MSB/LSB não importa.
        out = makeEvent(c, channel, 0, ((msb_[idx] << 7) | lsb_[idx]) / 16383.0f, false);
        return true;
    }
    return false;
}

bool ProfileMapper::mapNote(uint8_t channel, uint8_t note, uint8_t velocity, bool noteOn, ControlEvent &out) {
    // Note on com velocity 0 é note off.
    const bool sounding = noteOn && velocity > 0;
    const float value = sounding ? velocity / 127.0f : 0.0f;

    const int16_t ci = noteTable_[(channel - 1) * kNumbers + note];
    if (ci >= 0) {
        out = makeEvent(controls_[static_cast<size_t>(ci)], channel, note, value, false);
        return true;
    }

    // Teclas: faixa de notas e canal do bloco "keys" do perfil.
    const int offset = static_cast<int>(note) - static_cast<int>(keys_.lowestNote);
    if ((keys_.channel == 0 || channel == keys_.channel) && offset >= 0 && offset < keys_.count) {
        out = ControlEvent{};
        out.device = device_;
        out.kind = ControlKind::Key;
        out.index = static_cast<uint16_t>(offset);
        out.note = note;
        out.channel = channel;
        out.value = VelocityCurve::apply(value); // curva global das teclas (Ajustes > Controlador)
        out.relative = false;
        out.sampleOffset = 0;
        return true;
    }
    return false;
}

bool ProfileMapper::mapPitch(uint8_t channel, uint16_t raw14, ControlEvent &out) {
    const int16_t ci = pitchTable_[channel - 1];
    if (ci < 0)
        return false;
    // Centro 8192 = 0; extremos -1 e 8191/8192.
    const float value = (static_cast<int>(raw14) - 8192) / 8192.0f;
    out = makeEvent(controls_[static_cast<size_t>(ci)], channel, 0, value, false);
    return true;
}

ControlEvent ProfileMapper::makeEvent(const ProfileControl &c, uint8_t channel, uint8_t note, float value,
                                      bool relative) const {
    ControlEvent ev{};
    ev.device = device_;
    ev.kind = c.kind;
    ev.index = c.index;
    ev.note = note;
    ev.channel = channel;
    ev.value = value;
    ev.relative = relative;
    ev.sampleOffset = 0; // o bloco de áudio preenche a posição depois
    return ev;
}

} // namespace cartucho
