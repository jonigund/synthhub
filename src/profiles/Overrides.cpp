#include "profiles/Overrides.h"

namespace cartucho {
namespace {

juce::Result fail(const juce::String &message) { return juce::Result::fail(message); }

// Nomes de tipo como no perfil (contrato cartucho.profile/1), sem os atalhos do roteamento.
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
    const auto text = name.toLowerCase();
    if (text == "key")
        out = ControlKind::Key;
    else if (text == "pad")
        out = ControlKind::Pad;
    else if (text == "fader")
        out = ControlKind::Fader;
    else if (text == "knob")
        out = ControlKind::Knob;
    else if (text == "button")
        out = ControlKind::Button;
    else if (text == "pitchwheel")
        out = ControlKind::PitchWheel;
    else if (text == "modwheel")
        out = ControlKind::ModWheel;
    else if (text == "pedal")
        out = ControlKind::Pedal;
    else if (text == "aftertouch")
        out = ControlKind::Aftertouch;
    else
        return false;
    return true;
}

bool asInt(const juce::var &value, int &out) {
    if (value.isInt() || value.isInt64()) {
        out = static_cast<int>(static_cast<juce::int64>(value));
        return true;
    }
    if (value.isDouble()) {
        const double d = value;
        if (d == static_cast<double>(static_cast<int>(d))) {
            out = static_cast<int>(d);
            return true;
        }
    }
    return false;
}

juce::String sanitize(const juce::String &text) {
    juce::String out;
    for (int i = 0; i < text.length(); ++i) {
        const auto c = text[i];
        const bool seguro = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                            c == '-' || c == '_';
        out += seguro ? juce::String::charToString(c) : juce::String("_");
    }
    return out;
}

juce::Result parseEndpoint(const juce::var &value, const juce::String &where, Endpoint &out) {
    if (!value.isObject())
        return fail(where + " deve ser um objeto com kind e index.");
    if (!kindFromName(value["kind"].toString(), out.kind))
        return fail(where + ".kind desconhecido: \"" + value["kind"].toString() + "\".");
    if (!asInt(value["index"], out.index) || out.index < 0)
        return fail(where + ".index deve ser um inteiro maior ou igual a 0.");
    return juce::Result::ok();
}

} // namespace

juce::File Overrides::fileFor(const juce::File &appFolder, const juce::String &firmware,
                              const juce::String &profileId) {
    return appFolder.getChildFile("overrides")
        .getChildFile(sanitize(firmware) + "__" + sanitize(profileId) + ".json");
}

juce::Result Overrides::load(const juce::File &file, std::vector<RouteOverride> &out) {
    if (!file.existsAsFile()) {
        out.clear();
        return juce::Result::ok();
    }

    juce::var root;
    if (auto r = juce::JSON::parse(file.loadFileAsString(), root); r.failed())
        return fail(juce::String::fromUTF8("ajustes inválidos em ") + file.getFileName() + ": " +
                    r.getErrorMessage());
    if (!root.isObject() || root["schema"].toString() != kSchema)
        return fail("schema de ajustes deve ser \"cartucho.overrides/1\".");

    std::vector<RouteOverride> lidos;
    const juce::var lista = root["ajustes"];
    if (!lista.isArray())
        return fail("ajustes deve ser uma lista.");
    for (int i = 0; i < lista.size(); ++i) {
        const juce::String where = "ajustes[" + juce::String(i) + "]";
        const juce::var item = lista[i];
        if (!item.isObject())
            return fail(where + " deve ser um objeto.");

        RouteOverride ajuste;
        if (auto r = parseEndpoint(item["from"], where + ".from", ajuste.from); r.failed())
            return r;
        if (auto r = parseEndpoint(item["to"], where + ".to", ajuste.to); r.failed())
            return r;

        const juce::String tipo = item["type"].isVoid() ? juce::String("direct") : item["type"].toString();
        if (tipo == "direct") {
            ajuste.type = RouteType::Direct;
        } else if (tipo == "octave") {
            ajuste.type = RouteType::Octave;
            if (!asInt(item["octaveStep"], ajuste.octaveStep) ||
                (ajuste.octaveStep != -1 && ajuste.octaveStep != 1))
                return fail(where + ".octaveStep deve ser -1 ou 1.");
        } else if (tipo == "padHold") {
            ajuste.type = RouteType::PadHold;
            if (!asInt(item["modifierPad"], ajuste.modifierPad) || ajuste.modifierPad < 0)
                return fail(where + ".modifierPad deve ser um inteiro maior ou igual a 0.");
        } else {
            return fail(where + ".type deve ser direct, octave ou padHold; valor recebido: \"" + tipo +
                        "\".");
        }

        ajuste.remove = static_cast<bool>(item["remove"]);
        lidos.push_back(ajuste);
    }
    out = lidos;
    return juce::Result::ok();
}

juce::String Overrides::serialize(const juce::String &firmware, const juce::String &profileId,
                                  const std::vector<RouteOverride> &ajustes) {
    auto *root = new juce::DynamicObject();
    root->setProperty("schema", kSchema);
    root->setProperty("firmware", firmware);
    root->setProperty("profile", profileId);

    juce::Array<juce::var> lista;
    for (const auto &ajuste : ajustes) {
        auto *item = new juce::DynamicObject();

        auto *from = new juce::DynamicObject();
        from->setProperty("kind", kindName(ajuste.from.kind));
        from->setProperty("index", ajuste.from.index);
        item->setProperty("from", juce::var(from));

        auto *to = new juce::DynamicObject();
        to->setProperty("kind", kindName(ajuste.to.kind));
        to->setProperty("index", ajuste.to.index);
        item->setProperty("to", juce::var(to));

        switch (ajuste.type) {
        case RouteType::Direct:
            item->setProperty("type", "direct");
            break;
        case RouteType::Octave:
            item->setProperty("type", "octave");
            item->setProperty("octaveStep", ajuste.octaveStep);
            break;
        case RouteType::PadHold:
            item->setProperty("type", "padHold");
            item->setProperty("modifierPad", ajuste.modifierPad);
            break;
        }
        item->setProperty("remove", ajuste.remove);
        lista.add(juce::var(item));
    }
    root->setProperty("ajustes", lista);
    return juce::JSON::toString(juce::var(root));
}

juce::Result Overrides::save(const juce::File &file, const juce::String &firmware,
                             const juce::String &profileId, const std::vector<RouteOverride> &ajustes) {
    file.getParentDirectory().createDirectory();
    if (!file.replaceWithText(serialize(firmware, profileId, ajustes)))
        return fail(juce::String::fromUTF8("não foi possível gravar ") + file.getFullPathName());
    return juce::Result::ok();
}

juce::Result Overrides::applyFor(const juce::File &appFolder, const juce::String &firmware,
                                 const Profile &profile, const VirtualPanel &panel, AutoFitResult &out) {
    std::vector<RouteOverride> ajustes;
    if (auto r = load(fileFor(appFolder, firmware, profile.id), ajustes); r.failed())
        return r;
    out = AutoFit::apply(profile, panel, AutoFit::run(profile, panel), ajustes);
    return juce::Result::ok();
}

} // namespace cartucho
