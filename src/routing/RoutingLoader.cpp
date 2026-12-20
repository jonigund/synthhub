#include "routing/RoutingLoader.h"

#include <cmath>

#include "routing/ParameterTargets.h"

namespace cartucho {
namespace {

juce::Result fail(const juce::String &message) { return juce::Result::fail(message); }

bool asInt(const juce::var &value, int &out) {
    if (value.isInt() || value.isInt64()) {
        out = static_cast<int>(static_cast<juce::int64>(value));
        return true;
    }
    if (value.isDouble()) {
        const double d = value;
        if (d == std::floor(d) && d > -1e9 && d < 1e9) {
            out = static_cast<int>(d);
            return true;
        }
    }
    return false;
}

// Campo opcional com inteiro entre lo e hi; ausente vale `fallback`.
juce::Result optionalInt(const juce::var &object, const char *field, int lo, int hi, int fallback,
                         const juce::String &where, int &out) {
    const juce::var value = object[field];
    out = fallback;
    if (value.isVoid())
        return juce::Result::ok();
    int number = 0;
    if (!asInt(value, number) || number < lo || number > hi)
        return fail(where + "." + field + " deve ser um inteiro entre " + juce::String(lo) + " e " +
                    juce::String(hi) + ".");
    out = number;
    return juce::Result::ok();
}

ControlKind singleKind(const juce::String &name, bool &ok) {
    const auto text = name.toLowerCase();
    ok = true;
    if (text == "key")
        return ControlKind::Key;
    if (text == "pad")
        return ControlKind::Pad;
    if (text == "fader")
        return ControlKind::Fader;
    if (text == "knob")
        return ControlKind::Knob;
    if (text == "button")
        return ControlKind::Button;
    if (text == "pitchwheel")
        return ControlKind::PitchWheel;
    if (text == "modwheel")
        return ControlKind::ModWheel;
    if (text == "pedal")
        return ControlKind::Pedal;
    if (text == "aftertouch")
        return ControlKind::Aftertouch;
    ok = false;
    return ControlKind::Key;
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
    return "key";
}

juce::Result parseZone(const juce::var &zoneVar, int index, RoutingZone &zone) {
    const juce::String where = "zones[" + juce::String(index) + "]";
    if (!zoneVar.isObject())
        return fail(where + " deve ser um objeto.");

    zone = RoutingZone{};
    zone.device = zoneVar["device"].toString();
    if (zone.device.isEmpty())
        return fail(where + juce::String::fromUTF8(".device é obrigatório (id do perfil do controlador)."));

    const juce::var channel = zoneVar["channel"];
    if (channel.isVoid() || channel.toString() == "any") {
        zone.channel = 0;
    } else {
        int number = 0;
        if (!asInt(channel, number) || number < 1 || number > 16)
            return fail(where + juce::String::fromUTF8(".channel deve ser \"any\" ou um número de 1 a 16."));
        zone.channel = number;
    }

    if (auto r = optionalInt(zoneVar, "noteLow", 0, 127, 0, where, zone.noteLow); r.failed())
        return r;
    if (auto r = optionalInt(zoneVar, "noteHigh", 0, 127, 127, where, zone.noteHigh); r.failed())
        return r;
    if (zone.noteLow > zone.noteHigh)
        return fail(where + juce::String::fromUTF8(".noteLow não pode ser maior que noteHigh."));
    if (auto r = optionalInt(zoneVar, "transpose", -48, 48, 0, where, zone.transpose); r.failed())
        return r;

    const juce::var kinds = zoneVar["kinds"];
    zone.kinds.clear();
    if (kinds.isVoid()) {
        zone.kinds = {ControlKind::Key};
    } else {
        if (auto r = RoutingLoader::kindsFromNames(kinds, zone.kinds); r.failed())
            return fail(where + ".kinds: " + r.getErrorMessage());
    }

    const juce::var tracks = zoneVar["tracks"];
    if (!tracks.isArray() || tracks.size() == 0)
        return fail(where + ".tracks deve ser uma lista com pelo menos uma pista (1 a 8).");
    zone.tracks.clear();
    for (int i = 0; i < tracks.size(); ++i) {
        int track = 0;
        if (!asInt(tracks[i], track) || track < 1 || track > Router::kMaxTracks)
            return fail(where + ".tracks[" + juce::String(i) + "] deve ser uma pista de 1 a 8.");
        zone.tracks.push_back(track);
    }
    return juce::Result::ok();
}

juce::Result parseControl(const juce::var &itemVar, int index, ControlBinding &binding) {
    const juce::String where = "controls[" + juce::String(index) + "]";
    if (!itemVar.isObject())
        return fail(where + " deve ser um objeto.");
    binding.device = itemVar["device"].toString();
    binding.control = itemVar["control"].toString();
    binding.target = itemVar["target"].toString();
    if (binding.device.isEmpty())
        return fail(where + juce::String::fromUTF8(".device é obrigatório."));
    if (binding.control.isEmpty())
        return fail(where + juce::String::fromUTF8(".control é obrigatório."));
    ParamSpec spec;
    if (auto r = ParameterTargets::parseTarget(binding.target, spec); r.failed())
        return fail(where + ".target: " + r.getErrorMessage());
    return juce::Result::ok();
}

} // namespace

juce::Result RoutingLoader::kindsFromNames(const juce::var &list, std::vector<ControlKind> &out) {
    if (!list.isArray() || list.size() == 0)
        return fail("deve ser uma lista com pelo menos um tipo.");
    std::vector<ControlKind> parsed;
    for (int i = 0; i < list.size(); ++i) {
        const juce::String name = list[i].toString();
        if (name.toLowerCase() == "wheel") {
            parsed.push_back(ControlKind::PitchWheel);
            parsed.push_back(ControlKind::ModWheel);
            continue;
        }
        bool ok = false;
        const ControlKind kind = singleKind(name, ok);
        if (!ok)
            return fail("tipo desconhecido \"" + name + "\".");
        parsed.push_back(kind);
    }
    out = parsed;
    return juce::Result::ok();
}

juce::Result RoutingLoader::parse(const juce::String &json, RoutingConfig &out) {
    juce::var root;
    if (auto r = juce::JSON::parse(json, root); r.failed())
        return fail(juce::String::fromUTF8("JSON inválido: ") + r.getErrorMessage());
    if (!root.isObject())
        return fail("A raiz do arquivo deve ser um objeto JSON.");
    if (root["schema"].toString() != kSchema)
        return fail("schema deve ser \"cartucho.routing/1\".");

    const juce::var zonesVar = root["zones"];
    if (!zonesVar.isArray())
        return fail("zones deve ser uma lista.");

    RoutingConfig config;
    for (int i = 0; i < zonesVar.size(); ++i) {
        RoutingZone zone;
        if (auto r = parseZone(zonesVar[i], i, zone); r.failed())
            return r;
        config.zones.push_back(zone);
    }

    const juce::var controlsVar = root["controls"];
    if (!controlsVar.isVoid()) {
        if (!controlsVar.isArray())
            return fail("controls deve ser uma lista.");
        for (int i = 0; i < controlsVar.size(); ++i) {
            ControlBinding binding;
            if (auto r = parseControl(controlsVar[i], i, binding); r.failed())
                return r;
            config.controls.push_back(binding);
        }
    }

    out = config;
    return juce::Result::ok();
}

juce::Result RoutingLoader::loadFile(const juce::File &file, RoutingConfig &out) {
    if (!file.existsAsFile())
        return fail(juce::String::fromUTF8("arquivo de roteamento não encontrado: ") +
                    file.getFullPathName());
    return parse(file.loadFileAsString(), out);
}

juce::String RoutingLoader::serialize(const RoutingConfig &config) {
    auto *root = new juce::DynamicObject();
    root->setProperty("schema", kSchema);

    juce::Array<juce::var> zones;
    for (const auto &zone : config.zones) {
        auto *z = new juce::DynamicObject();
        z->setProperty("device", zone.device);
        if (zone.channel == 0)
            z->setProperty("channel", "any");
        else
            z->setProperty("channel", zone.channel);
        z->setProperty("noteLow", zone.noteLow);
        z->setProperty("noteHigh", zone.noteHigh);
        z->setProperty("transpose", zone.transpose);

        juce::Array<juce::var> kinds;
        for (ControlKind kind : zone.kinds)
            kinds.add(juce::String(kindName(kind)));
        z->setProperty("kinds", kinds);

        juce::Array<juce::var> tracks;
        for (int track : zone.tracks)
            tracks.add(track);
        z->setProperty("tracks", tracks);
        zones.add(juce::var(z));
    }
    root->setProperty("zones", zones);

    juce::Array<juce::var> controls;
    for (const auto &binding : config.controls) {
        auto *c = new juce::DynamicObject();
        c->setProperty("device", binding.device);
        c->setProperty("control", binding.control);
        c->setProperty("target", binding.target);
        controls.add(juce::var(c));
    }
    root->setProperty("controls", controls);

    return juce::JSON::toString(juce::var(root));
}

juce::Result RoutingLoader::saveFile(const juce::File &file, const RoutingConfig &config) {
    file.getParentDirectory().createDirectory();
    if (!file.replaceWithText(serialize(config)))
        return fail(juce::String::fromUTF8("não foi possível gravar ") + file.getFullPathName());
    return juce::Result::ok();
}

} // namespace cartucho
