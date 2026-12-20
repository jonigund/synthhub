#include "profiles/LearnSession.h"

#include <map>

#include "profiles/ProfileLoader.h"

namespace cartucho {
namespace {

constexpr uint8_t kNoteOn = 0x90;
constexpr uint8_t kControlChange = 0xB0;

const char *kindName(ControlKind kind) {
    switch (kind) {
    case ControlKind::Pad:
        return "pad";
    case ControlKind::Fader:
        return "fader";
    case ControlKind::Knob:
        return "knob";
    default:
        return "button";
    }
}

const char *modeName(ControlMode mode) {
    switch (mode) {
    case ControlMode::RelativeTwos:
        return "relative-twos";
    case ControlMode::RelativeBinOffset:
        return "relative-binoffset";
    default:
        return "absolute";
    }
}

} // namespace

LearnSession::LearnSession(juce::String profileId, juce::String name, juce::String portName)
    : profileId_(std::move(profileId)), name_(std::move(name)), portName_(std::move(portName)) {}

ControlMode LearnSession::knobMode(const KnobStats &stats) noexcept {
    // Oscila em torno de 1 e 127 (complemento de dois) ou de 63 e 65 (offset binário); ≥ 90% das leituras.
    if (stats.samples >= 2 && stats.has1 && stats.has127 && stats.ones * 10 >= stats.samples * 9)
        return ControlMode::RelativeTwos;
    if (stats.samples >= 2 && stats.has63 && stats.has65 && stats.bins * 10 >= stats.samples * 9)
        return ControlMode::RelativeBinOffset;
    return ControlMode::Absolute;
}

LearnSession::Learned *LearnSession::find(ProfileMsg msg, uint8_t channel, uint8_t number) {
    for (auto &c : controls_) {
        if (c.msg == msg && c.channel == channel && c.number == number)
            return &c;
    }
    return nullptr;
}

int LearnSession::countOf(ControlKind kind) const noexcept {
    int n = 0;
    for (const auto &c : controls_)
        n += c.kind == kind ? 1 : 0;
    return n;
}

juce::String LearnSession::idFor(ControlKind kind) const {
    const int n = countOf(kind) + 1;
    switch (kind) {
    case ControlKind::Pad:
        return "pad" + juce::String(n);
    case ControlKind::Fader:
        return "fader" + juce::String(n);
    case ControlKind::Knob:
        return "knob" + juce::String(n);
    default:
        return "botao" + juce::String(n);
    }
}

int LearnSession::keyCount() const noexcept { return lowest_ < 0 ? 0 : highest_ - lowest_ + 1; }

bool LearnSession::feed(const RawMidi &raw) {
    if (raw.size < 3 || step_ == Step::Done)
        return false;
    const auto status = static_cast<uint8_t>(raw.bytes[0] & 0xF0);
    const auto channel = static_cast<uint8_t>((raw.bytes[0] & 0x0F) + 1);
    const auto data1 = static_cast<uint8_t>(raw.bytes[1] & 0x7F);
    const auto data2 = static_cast<uint8_t>(raw.bytes[2] & 0x7F);

    switch (step_) {
    case Step::Keys: {
        if (status != kNoteOn || data2 == 0)
            return false;
        if (lowest_ < 0)
            keyChannel_ = channel;
        const bool novo = lowest_ < 0 || data1 < lowest_ || data1 > highest_;
        if (lowest_ < 0 || data1 < lowest_)
            lowest_ = data1;
        if (highest_ < 0 || data1 > highest_)
            highest_ = data1;
        return novo;
    }

    case Step::Pads: {
        if (status != kNoteOn || data2 == 0 || find(ProfileMsg::Note, channel, data1) != nullptr)
            return false;
        controls_.push_back({ControlKind::Pad,
                             idFor(ControlKind::Pad),
                             ProfileMsg::Note,
                             channel,
                             data1,
                             ControlMode::Absolute,
                             {}});
        return true;
    }

    case Step::Faders:
    case Step::Buttons: {
        if (status != kControlChange || find(ProfileMsg::Cc, channel, data1) != nullptr)
            return false;
        const ControlKind kind = step_ == Step::Faders ? ControlKind::Fader : ControlKind::Button;
        controls_.push_back({kind, idFor(kind), ProfileMsg::Cc, channel, data1, ControlMode::Absolute, {}});
        return true;
    }

    case Step::Knobs: {
        if (status != kControlChange)
            return false;
        Learned *knob = find(ProfileMsg::Cc, channel, data1);
        if (knob == nullptr) {
            controls_.push_back({ControlKind::Knob,
                                 idFor(ControlKind::Knob),
                                 ProfileMsg::Cc,
                                 channel,
                                 data1,
                                 ControlMode::Absolute,
                                 {}});
            knob = &controls_.back();
            // A primeira leitura já conta para a detecção.
        } else if (knob->kind != ControlKind::Knob) {
            return false;
        }
        KnobStats &s = knob->stats;
        s.samples++;
        if (data2 == 1 || data2 == 127) {
            s.ones++;
            (data2 == 1 ? s.has1 : s.has127) = true;
        }
        if (data2 == 63 || data2 == 65) {
            s.bins++;
            (data2 == 63 ? s.has63 : s.has65) = true;
        }
        knob->mode = knobMode(s);
        return knob->stats.samples == 1;
    }

    case Step::Done:
        break;
    }
    return false;
}

juce::Result LearnSession::nextStep(bool skip) {
    if (step_ == Step::Done)
        return juce::Result::fail(juce::String::fromUTF8("o assistente já terminou"));
    if (step_ == Step::Keys && !skip && (lowest_ < 0 || lowest_ == highest_))
        return juce::Result::fail(juce::String::fromUTF8(
            "toque a tecla mais grave e a mais aguda (duas teclas diferentes), ou pule este passo"));
    step_ = static_cast<Step>(static_cast<int>(step_) + 1);
    return juce::Result::ok();
}

juce::String LearnSession::serialize() const {
    auto *root = new juce::DynamicObject();
    root->setProperty("schema", "cartucho.profile/1");
    root->setProperty("id", profileId_);
    root->setProperty("name", name_);

    auto *match = new juce::DynamicObject();
    juce::Array<juce::var> ports;
    ports.add(portName_);
    match->setProperty("portNameContains", ports);
    match->setProperty("identity", juce::var());
    root->setProperty("match", juce::var(match));

    auto *keys = new juce::DynamicObject();
    keys->setProperty("count", keyCount());
    keys->setProperty("lowestNote", lowest_ < 0 ? 0 : lowest_);
    keys->setProperty("channel", static_cast<int>(keyChannel_));
    root->setProperty("keys", juce::var(keys));

    std::map<ControlKind, int> indices;
    juce::Array<juce::var> items;
    for (const auto &c : controls_) {
        auto *item = new juce::DynamicObject();
        item->setProperty("id", c.id);
        item->setProperty("kind", kindName(c.kind));
        item->setProperty("index", indices[c.kind]++);
        item->setProperty("msg", c.msg == ProfileMsg::Note ? "note" : "cc");
        item->setProperty("channel", static_cast<int>(c.channel));
        item->setProperty("number", static_cast<int>(c.number));
        if (c.kind == ControlKind::Fader || c.kind == ControlKind::Knob)
            item->setProperty("mode", modeName(c.mode));
        items.add(juce::var(item));
    }
    root->setProperty("controls", items);
    root->setProperty("feedback", juce::var());
    return juce::JSON::toString(juce::var(root));
}

juce::Result LearnSession::buildProfile(Profile &out) const { return ProfileLoader::parse(serialize(), out); }

juce::Result LearnSession::saveProfile(const juce::File &file) const {
    Profile check;
    const juce::String json = serialize();
    if (auto r = ProfileLoader::parse(json, check); r.failed())
        return r;
    file.getParentDirectory().createDirectory();
    if (!file.replaceWithText(json))
        return juce::Result::fail(juce::String::fromUTF8("não foi possível gravar ") +
                                  file.getFullPathName());
    return ProfileLoader::loadFile(file, check);
}

} // namespace cartucho
