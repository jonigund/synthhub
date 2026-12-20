#include "profiles/ControlMappings.h"
#include "VelocityCurve.h"

#include <algorithm>

namespace cartucho {
namespace {
constexpr uint8_t kNote = 0x90, kCc = 0xb0, kProgram = 0xc0, kAftertouch = 0xd0, kPitch = 0xe0;

uint8_t familyFor(uint8_t status) noexcept {
    if (status == 0x80 || status == kNote)
        return kNote;
    return status;
}

bool validMessage(const RawMidi &raw) noexcept {
    if (raw.size < 2)
        return false;
    const auto status = static_cast<uint8_t>(raw.bytes[0] & 0xf0);
    return (status == 0x80 || status == kNote || status == kCc || status == kProgram ||
            status == kAftertouch || status == kPitch) &&
           ((status == kProgram || status == kAftertouch) ? raw.size >= 2 : raw.size >= 3);
}

const char *kindName(ControlKind kind) {
    switch (kind) {
    case ControlKind::Key:
        return "key";
    case ControlKind::Pad:
        return "pad";
    case ControlKind::Fader:
        return "fader";
    case ControlKind::Knob:
        return "knob";
    case ControlKind::Button:
        return "button";
    case ControlKind::PitchWheel:
        return "pitchWheel";
    case ControlKind::ModWheel:
        return "modWheel";
    case ControlKind::Pedal:
        return "pedal";
    case ControlKind::Aftertouch:
        return "aftertouch";
    }
    return "button";
}

bool kindFromName(const juce::String &name, ControlKind &out) {
    const auto value = name.toLowerCase();
    if (value == "key")
        out = ControlKind::Key;
    else if (value == "pad")
        out = ControlKind::Pad;
    else if (value == "fader")
        out = ControlKind::Fader;
    else if (value == "knob")
        out = ControlKind::Knob;
    else if (value == "button")
        out = ControlKind::Button;
    else if (value == "pitchwheel")
        out = ControlKind::PitchWheel;
    else if (value == "modwheel")
        out = ControlKind::ModWheel;
    else if (value == "pedal")
        out = ControlKind::Pedal;
    else if (value == "aftertouch")
        out = ControlKind::Aftertouch;
    else
        return false;
    return true;
}

const char *modeName(ControlMappings::Mode mode) {
    switch (mode) {
    case ControlMappings::Mode::Absolute:
        return "absolute";
    case ControlMappings::Mode::RelativeTwos:
        return "relative-twos";
    case ControlMappings::Mode::RelativeBinOffset:
        return "relative-binoffset";
    case ControlMappings::Mode::Auto:
        return "auto";
    }
    return "auto";
}

bool modeFromName(const juce::String &name, ControlMappings::Mode &out) {
    if (name == "absolute")
        out = ControlMappings::Mode::Absolute;
    else if (name == "relative-twos")
        out = ControlMappings::Mode::RelativeTwos;
    else if (name == "relative-binoffset")
        out = ControlMappings::Mode::RelativeBinOffset;
    else if (name == "auto")
        out = ControlMappings::Mode::Auto;
    else
        return false;
    return true;
}

bool integer(const juce::var &value, int &out) {
    if (value.isInt() || value.isInt64()) {
        out = static_cast<int>(static_cast<juce::int64>(value));
        return true;
    }
    return false;
}

bool equivalent(const ControlMappings::Entry &entry, uint8_t family, uint8_t channel,
                uint8_t number) noexcept {
    return entry.family == family && entry.channel == channel && entry.number == number;
}
} // namespace

bool ControlMappings::learn(const juce::String &targetId, ControlKind kind, uint16_t index,
                            const RawMidi &raw) {
    if (targetId.trim().isEmpty() || !validMessage(raw))
        return false;
    const uint8_t status = static_cast<uint8_t>(raw.bytes[0] & 0xf0);
    const uint8_t channel = static_cast<uint8_t>((raw.bytes[0] & 0x0f) + 1);
    const uint8_t family = familyFor(status);
    const uint8_t number = family == kPitch || family == kAftertouch || family == kProgram
                               ? 0
                               : static_cast<uint8_t>(raw.bytes[1] & 0x7f);

    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const Entry &entry) {
                                      return entry.targetId == targetId ||
                                             equivalent(entry, family, channel, number);
                                  }),
                   entries_.end());
    if (entries_.size() >= kMaxMappings)
        return false;
    entries_.push_back({targetId, kind, index, family, channel, number, Mode::Auto});
    return true;
}

bool ControlMappings::forget(const juce::String &targetId) {
    const auto end = std::remove_if(entries_.begin(), entries_.end(),
                                    [&](const Entry &entry) { return entry.targetId == targetId; });
    const bool removed = end != entries_.end();
    entries_.erase(end, entries_.end());
    return removed;
}

bool ControlMappings::contains(const juce::String &targetId) const {
    return std::any_of(entries_.begin(), entries_.end(),
                       [&](const Entry &entry) { return entry.targetId == targetId; });
}

bool ControlMappings::map(const RawMidi &raw, ControlEvent &out, std::array<uint8_t, kMaxMappings> &previous,
                          std::array<bool, kMaxMappings> &hasPrevious) const noexcept {
    if (!validMessage(raw))
        return false;
    const uint8_t status = static_cast<uint8_t>(raw.bytes[0] & 0xf0);
    const uint8_t channel = static_cast<uint8_t>((raw.bytes[0] & 0x0f) + 1);
    const uint8_t family = familyFor(status);
    const uint8_t number = family == kPitch || family == kAftertouch || family == kProgram
                               ? 0
                               : static_cast<uint8_t>(raw.bytes[1] & 0x7f);
    for (size_t i = 0; i < entries_.size(); ++i) {
        const auto &entry = entries_[i];
        if (!equivalent(entry, family, channel, number))
            continue;

        float value = 0.0f;
        bool relative = false;
        uint8_t note = 0;
        if (family == kNote) {
            note = number;
            const uint8_t velocity = static_cast<uint8_t>(raw.bytes[2] & 0x7f);
            value = status == 0x80 || velocity == 0 ? 0.0f : velocity / 127.0f;
        } else if (family == kCc) {
            const uint8_t rawValue = static_cast<uint8_t>(raw.bytes[2] & 0x7f);
            if (entry.kind == ControlKind::Knob) {
                Mode mode = entry.mode;
                if (mode == Mode::Auto) {
                    if (rawValue == 1 || rawValue == 127)
                        mode = Mode::RelativeTwos;
                    else if (rawValue == 63 || rawValue == 65)
                        mode = Mode::RelativeBinOffset;
                    else
                        mode = Mode::Absolute;
                }
                if (mode == Mode::RelativeTwos) {
                    value = rawValue == 1 ? 1.0f : rawValue == 127 ? -1.0f : 0.0f;
                    relative = true;
                } else if (mode == Mode::RelativeBinOffset) {
                    value = rawValue == 65 ? 1.0f : rawValue == 63 ? -1.0f : 0.0f;
                    relative = true;
                } else {
                    value = hasPrevious[i]
                                ? (static_cast<int>(rawValue) - static_cast<int>(previous[i])) / 127.0f
                                : 0.0f;
                    relative = true;
                }
                previous[i] = rawValue;
                hasPrevious[i] = true;
            } else {
                value = rawValue / 127.0f;
            }
        } else if (family == kPitch) {
            const int rawValue =
                static_cast<int>(raw.bytes[1] & 0x7f) | (static_cast<int>(raw.bytes[2] & 0x7f) << 7);
            value = (rawValue - 8192) / 8192.0f;
        } else if (family == kAftertouch) {
            value = (raw.bytes[0] & 0xf0) == kAftertouch && raw.size == 2 ? (raw.bytes[1] & 0x7f) / 127.0f
                                                                          : (raw.bytes[2] & 0x7f) / 127.0f;
        } else if (family == kProgram) {
            value = (raw.bytes[1] & 0x7f) / 127.0f;
        }

        if (entry.kind == ControlKind::Button)
            value = value > 0.0f ? 1.0f : 0.0f;
        if (entry.kind == ControlKind::Key && family == kNote)
            value = VelocityCurve::apply(value); // curva global das teclas (Ajustes > Controlador)
        out = {raw.device, entry.kind, entry.index, note, channel, value, relative, 0};
        return true;
    }
    return false;
}

juce::Result ControlMappings::save(const juce::File &file, const juce::String &deviceIdentity) const {
    auto *root = new juce::DynamicObject();
    root->setProperty("schema", "cartucho.midi-mappings/1");
    root->setProperty("deviceIdentity", deviceIdentity);
    juce::Array<juce::var> items;
    for (const auto &entry : entries_) {
        auto *item = new juce::DynamicObject();
        item->setProperty("targetId", entry.targetId);
        item->setProperty("kind", kindName(entry.kind));
        item->setProperty("index", static_cast<int>(entry.index));
        item->setProperty("family", static_cast<int>(entry.family));
        item->setProperty("channel", static_cast<int>(entry.channel));
        item->setProperty("number", static_cast<int>(entry.number));
        item->setProperty("mode", modeName(entry.mode));
        items.add(juce::var(item));
    }
    root->setProperty("mappings", items);
    file.getParentDirectory().createDirectory();
    return file.replaceWithText(juce::JSON::toString(juce::var(root)))
               ? juce::Result::ok()
               : juce::Result::fail(juce::String::fromUTF8("não foi possível gravar ") +
                                    file.getFullPathName());
}

juce::Result ControlMappings::load(const juce::File &file, const juce::String &deviceIdentity,
                                   ControlMappings &out) {
    if (!file.existsAsFile()) {
        out.entries_.clear();
        return juce::Result::ok();
    }
    juce::var root;
    if (auto result = juce::JSON::parse(file.loadFileAsString(), root); result.failed())
        return result;
    if (!root.isObject() || root["schema"].toString() != "cartucho.midi-mappings/1" ||
        root["deviceIdentity"].toString() != deviceIdentity || !root["mappings"].isArray())
        return juce::Result::fail(
            juce::String::fromUTF8("arquivo de mapeamentos MIDI inválido ou de outro dispositivo"));
    ControlMappings parsed;
    const auto mappings = root["mappings"];
    if (mappings.size() > kMaxMappings)
        return juce::Result::fail("o arquivo excede o limite de controles mapeados");
    for (int i = 0; i < mappings.size(); ++i) {
        const auto item = mappings[i];
        Entry entry;
        int index = 0, family = 0, channel = 0, number = 0;
        if (!item.isObject() || item["targetId"].toString().isEmpty() ||
            !kindFromName(item["kind"].toString(), entry.kind) || !integer(item["index"], index) ||
            !integer(item["family"], family) || !integer(item["channel"], channel) ||
            !integer(item["number"], number) || !modeFromName(item["mode"].toString(), entry.mode) ||
            index < 0 || index > 65535 || family < 0x80 || family > 0xe0 || channel < 1 || channel > 16 ||
            number < 0 || number > 127)
            return juce::Result::fail(juce::String::fromUTF8("entrada MIDI inválida em mappings[") +
                                      juce::String(i) + "]");
        entry.targetId = item["targetId"].toString();
        entry.index = static_cast<uint16_t>(index);
        entry.family = static_cast<uint8_t>(family);
        entry.channel = static_cast<uint8_t>(channel);
        entry.number = static_cast<uint8_t>(number);
        parsed.entries_.push_back(std::move(entry));
    }
    out = std::move(parsed);
    return juce::Result::ok();
}

} // namespace cartucho
