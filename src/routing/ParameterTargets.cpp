#include "routing/ParameterTargets.h"

#include <algorithm>

namespace cartucho {
namespace {

float clampTo(float value, float lo, float hi) { return std::clamp(value, lo, hi); }

} // namespace

juce::Result ParameterTargets::parseTarget(const juce::String &text, ParamSpec &out) {
    const auto parts = juce::StringArray::fromTokens(text, ".", "");
    if (text == "setlist.next") {
        out = ParamSpec{ParamTarget::SetlistNext, 0};
        return juce::Result::ok();
    }

    // track.N.<atributo>, com atributo volume, pan, mute ou send.reverb.
    const bool isTrack = parts.size() >= 3 && parts[0] == "track";
    if (!isTrack)
        return juce::Result::fail("alvo desconhecido \"" + text + "\".");
    const bool digits = parts[1].isNotEmpty() && parts[1].containsOnly("0123456789");
    const int track = digits ? parts[1].getIntValue() : 0;
    if (track < 1 || track > 8)
        return juce::Result::fail("a pista em \"" + text + "\" deve ser de 1 a 8.");

    const juce::String attribute = parts.size() == 3 ? parts[2] : parts[2] + "." + parts[3];
    if (parts.size() == 3 && attribute == "volume")
        out = ParamSpec{ParamTarget::TrackVolume, track};
    else if (parts.size() == 3 && attribute == "pan")
        out = ParamSpec{ParamTarget::TrackPan, track};
    else if (parts.size() == 3 && attribute == "mute")
        out = ParamSpec{ParamTarget::TrackMute, track};
    else if (parts.size() == 4 && attribute == "send.reverb")
        out = ParamSpec{ParamTarget::TrackReverbSend, track};
    else
        return juce::Result::fail("atributo desconhecido em \"" + text + "\".");
    return juce::Result::ok();
}

juce::Result ParameterTargets::build(const std::vector<ControlBinding> &controls,
                                     const std::map<juce::String, const Profile *> &profiles,
                                     const std::map<juce::String, uint16_t> &devices) {
    std::vector<Binding> next;
    for (const auto &control : controls) {
        ParamSpec spec;
        if (auto r = parseTarget(control.target, spec); r.failed())
            return r;

        const auto profile = profiles.find(control.device);
        if (profile == profiles.end() || profile->second == nullptr)
            return juce::Result::fail("controle \"" + control.control + "\": perfil \"" + control.device +
                                      juce::String::fromUTF8("\" não carregado."));
        const ProfileControl *found = nullptr;
        for (const auto &c : profile->second->controls) {
            if (c.id == control.control)
                found = &c;
        }
        if (found == nullptr)
            return juce::Result::fail("controle \"" + control.control +
                                      juce::String::fromUTF8("\" não existe no perfil \"") + control.device +
                                      "\".");

        const auto device = devices.find(control.device);
        if (device == devices.end())
            continue; // controlador desconectado: o vínculo volta quando ele for publicado de novo

        Binding b;
        b.device = device->second;
        b.kind = found->kind;
        b.index = found->index;
        b.spec = spec;
        next.push_back(b);
    }
    controlBindings_ = next;
    publish(std::move(next));
    return juce::Result::ok();
}

void ParameterTargets::add(uint16_t device, ControlKind kind, uint16_t index, ParamSpec spec) {
    Binding b;
    b.device = device;
    b.kind = kind;
    b.index = index;
    b.spec = spec;
    controlBindings_.push_back(b);
    publish(controlBindings_);
}

void ParameterTargets::clear() {
    controlBindings_.clear();
    publish({});
}

ParameterTargets::~ParameterTargets() {
    delete pending_.exchange(nullptr);
    delete current_;
    for (auto &slot : retired_)
        delete slot.exchange(nullptr);
}

void ParameterTargets::publish(std::vector<Binding> bindings) {
    auto *next = new Configuration{std::move(bindings)};
    auto *replaced = pending_.exchange(next, std::memory_order_acq_rel);
    delete replaced; // pending configurations were never visible to audio
}

void ParameterTargets::collectRetired() noexcept {
    for (auto &slot : retired_)
        delete slot.exchange(nullptr, std::memory_order_acq_rel);
}

int ParameterTargets::size() const noexcept { return static_cast<int>(controlBindings_.size()); }

// [audio-thread]
void ParameterTargets::handle(const ControlEvent &event, ParameterSink &sink) {
    size_t retiredSlot = retired_.size();
    if (current_ != nullptr) {
        for (size_t i = 0; i < retired_.size(); ++i) {
            if (retired_[i].load(std::memory_order_acquire) == nullptr) {
                retiredSlot = i;
                break;
            }
        }
        if (retiredSlot == retired_.size()) {
            // Wait for the control thread to reclaim an older version; never leak or delete on audio.
        } else if (auto *next = pending_.exchange(nullptr, std::memory_order_acq_rel)) {
            retired_[retiredSlot].store(current_, std::memory_order_release);
            current_ = next;
        }
    } else if (auto *next = pending_.exchange(nullptr, std::memory_order_acq_rel)) {
        current_ = next;
    }
    if (current_ == nullptr)
        return;
    for (auto &b : current_->bindings) {
        if (b.device != event.device || b.kind != event.kind || b.index != event.index)
            continue;

        const bool rising = event.value > 0.5f && !b.high;
        b.high = event.value > 0.5f;

        switch (b.spec.target) {
        case ParamTarget::TrackVolume:
            if (!b.initialized) {
                b.value = sink.getTrackVolume(b.spec.track);
                b.initialized = true;
            }
            b.value = event.relative ? clampTo(b.value + event.value, 0.0f, 1.0f)
                                     : clampTo(event.value, 0.0f, 1.0f);
            sink.setTrackVolume(b.spec.track, b.value);
            break;
        case ParamTarget::TrackPan:
            if (!b.initialized)
                b.initialized = true;
            b.value = event.relative ? clampTo(b.value + event.value, -1.0f, 1.0f)
                                     : clampTo(event.value * 2.0f - 1.0f, -1.0f, 1.0f);
            sink.setTrackPan(b.spec.track, b.value);
            break;
        case ParamTarget::TrackReverbSend:
            if (!b.initialized)
                b.initialized = true;
            b.value = event.relative ? clampTo(b.value + event.value, 0.0f, 1.0f)
                                     : clampTo(event.value, 0.0f, 1.0f);
            sink.setTrackReverbSend(b.spec.track, b.value);
            break;
        case ParamTarget::TrackMute:
            if (rising) {
                b.muted = !b.muted;
                sink.setTrackMuted(b.spec.track, b.muted);
            }
            break;
        case ParamTarget::SetlistNext:
            if (rising)
                sink.requestNextSong();
            break;
        }
    }
}

} // namespace cartucho
