#include "profiles/ProfileLoader.h"

#include <cmath>
#include <map>

namespace cartucho {
namespace {

constexpr const char *kSchema = "cartucho.profile/1";

// String(const char*) do JUCE lê o literal como Latin-1; acentos precisam de fromUTF8.
juce::String u8(const char *text) { return juce::String::fromUTF8(text); }

juce::Result fail(const juce::String &message) { return juce::Result::fail(message); }

juce::String join(const juce::String &path, const char *name) {
    return path.isEmpty() ? juce::String(name) : path + "." + name;
}

// JSON null chega como var "void"; para campos obrigatórios conta como ausente.
bool hasValue(const juce::var &v) { return !v.isVoid() && !v.isUndefined(); }

juce::Result getRequired(const juce::var &obj, const char *name, const juce::String &path, juce::var &out) {
    const auto *dyn = obj.getDynamicObject();
    if (dyn == nullptr || !dyn->hasProperty(name) || !hasValue(dyn->getProperty(name)))
        return fail(u8("Campo obrigatório ausente: ") + join(path, name) + ".");
    out = dyn->getProperty(name);
    return juce::Result::ok();
}

juce::Result getString(const juce::var &obj, const char *name, const juce::String &path, juce::String &out) {
    juce::var v;
    if (auto r = getRequired(obj, name, path, v); r.failed())
        return r;
    if (!v.isString() || v.toString().isEmpty())
        return fail("\"" + join(path, name) + "\"" + u8(" deve ser um texto não vazio."));
    out = v.toString();
    return juce::Result::ok();
}

// Aceita inteiro JSON e número com parte fracionária zero (ex.: 36.0); recusa o resto.
bool asWhole(const juce::var &v, juce::int64 &out) {
    if (v.isInt() || v.isInt64()) {
        out = static_cast<juce::int64>(v);
        return true;
    }
    if (v.isDouble()) {
        const double d = v;
        if (std::isfinite(d) && std::floor(d) == d) {
            out = static_cast<juce::int64>(d);
            return true;
        }
    }
    return false;
}

juce::Result getInt(const juce::var &obj, const char *name, const juce::String &path, juce::int64 min,
                    juce::int64 max, juce::int64 &out) {
    juce::var v;
    if (auto r = getRequired(obj, name, path, v); r.failed())
        return r;
    const auto where = "\"" + join(path, name) + "\"";
    juce::int64 n = 0;
    if (!asWhole(v, n))
        return fail(where + u8(" deve ser um número inteiro; valor recebido: ") + v.toString() + ".");
    if (n < min || n > max)
        return fail(where + " deve estar entre " + juce::String(min) + " e " + juce::String(max) +
                    "; valor recebido: " + juce::String(n) + ".");
    out = n;
    return juce::Result::ok();
}

juce::Result getObject(const juce::var &obj, const char *name, const juce::String &path, juce::var &out) {
    if (auto r = getRequired(obj, name, path, out); r.failed())
        return r;
    if (out.getDynamicObject() == nullptr)
        return fail("\"" + join(path, name) + "\" deve ser um objeto JSON.");
    return juce::Result::ok();
}

bool parseKind(const juce::String &text, ControlKind &out) {
    static const std::map<juce::String, ControlKind> kinds{{"key", ControlKind::Key},
                                                           {"pad", ControlKind::Pad},
                                                           {"fader", ControlKind::Fader},
                                                           {"knob", ControlKind::Knob},
                                                           {"button", ControlKind::Button},
                                                           {"pitchWheel", ControlKind::PitchWheel},
                                                           {"modWheel", ControlKind::ModWheel},
                                                           {"pedal", ControlKind::Pedal},
                                                           {"aftertouch", ControlKind::Aftertouch}};
    const auto it = kinds.find(text);
    if (it == kinds.end())
        return false;
    out = it->second;
    return true;
}

bool parseMsg(const juce::String &text, ProfileMsg &out) {
    if (text == "note")
        out = ProfileMsg::Note;
    else if (text == "cc")
        out = ProfileMsg::Cc;
    else if (text == "pitchbend")
        out = ProfileMsg::PitchBend;
    else
        return false;
    return true;
}

bool parseMode(const juce::String &text, ControlMode &out) {
    if (text == "absolute")
        out = ControlMode::Absolute;
    else if (text == "relative-twos")
        out = ControlMode::RelativeTwos;
    else if (text == "relative-binoffset")
        out = ControlMode::RelativeBinOffset;
    else if (text == "14bit")
        out = ControlMode::FourteenBit;
    else
        return false;
    return true;
}

juce::Result parseControl(const juce::var &item, int position, ProfileControl &out) {
    const auto path = "controls[" + juce::String(position) + "]";
    if (item.getDynamicObject() == nullptr)
        return fail(path + " deve ser um objeto JSON.");

    ProfileControl c;

    juce::String id;
    if (auto r = getString(item, "id", path, id); r.failed())
        return r;
    c.id = id;

    juce::String kindText;
    if (auto r = getString(item, "kind", path, kindText); r.failed())
        return r;
    if (!parseKind(kindText, c.kind))
        return fail("Tipo de controle desconhecido \"" + kindText + "\" em " + join(path, "kind") +
                    ". Aceitos: key, pad, fader, knob, button, pitchWheel, modWheel, pedal, aftertouch.");

    juce::int64 n = 0;
    if (auto r = getInt(item, "index", path, 0, 65535, n); r.failed())
        return r;
    c.index = static_cast<uint16_t>(n);

    juce::String msgText;
    if (auto r = getString(item, "msg", path, msgText); r.failed())
        return r;
    if (!parseMsg(msgText, c.msg))
        return fail("\"" + join(path, "msg") + "\" deve ser note, cc ou pitchbend; valor recebido: \"" +
                    msgText + "\".");

    if (auto r = getInt(item, "channel", path, 1, 16, n); r.failed())
        return r;
    c.channel = static_cast<uint8_t>(n);

    // Pitch bend não tem número de controlador; se vier, ainda é validado.
    if (c.msg == ProfileMsg::PitchBend && !hasValue(item.getDynamicObject()->getProperty("number"))) {
        c.number = 0;
    } else {
        if (auto r = getInt(item, "number", path, 0, 127, n); r.failed())
            return r;
        c.number = static_cast<uint8_t>(n);
    }

    const bool needsMode = c.kind == ControlKind::Fader || c.kind == ControlKind::Knob;
    if (needsMode || item.getDynamicObject()->hasProperty("mode")) {
        juce::String modeText;
        if (auto r = getString(item, "mode", path, modeText); r.failed())
            return r;
        if (!parseMode(modeText, c.mode))
            return fail("\"" + join(path, "mode") + "\" deve ser absolute, relative-twos, " +
                        "relative-binoffset ou 14bit; valor recebido: \"" + modeText + "\".");
    }

    // 14 bits: a metade LSB é number + 32, então o número precisa caber em 0..31.
    if (c.mode == ControlMode::FourteenBit && c.msg == ProfileMsg::Cc && c.number > 31)
        return fail("\"" + join(path, "number") +
                    "\" deve estar entre 0 e 31 para mode 14bit (a metade LSB " +
                    "usa number + 32); valor recebido: " + juce::String(c.number) + ".");

    out = c;
    return juce::Result::ok();
}

} // namespace

juce::Result ProfileLoader::parse(const juce::String &json, Profile &out) {
    juce::var root;
    if (auto parsed = juce::JSON::parse(json, root); parsed.failed())
        return fail(u8("JSON inválido: ") + parsed.getErrorMessage());
    if (root.getDynamicObject() == nullptr)
        return fail("O perfil deve ser um objeto JSON.");

    Profile p;

    juce::String schema;
    if (auto r = getString(root, "schema", "", schema); r.failed())
        return r;
    if (schema != kSchema)
        return fail("Schema \"" + schema + u8("\" não suportado; esperado \"") + kSchema + "\".");

    if (auto r = getString(root, "id", "", p.id); r.failed())
        return r;
    if (auto r = getString(root, "name", "", p.name); r.failed())
        return r;

    // match
    juce::var match;
    if (auto r = getObject(root, "match", "", match); r.failed())
        return r;
    juce::var ports;
    if (auto r = getRequired(match, "portNameContains", "match", ports); r.failed())
        return r;
    if (!ports.isArray())
        return fail("\"match.portNameContains\" deve ser uma lista de textos.");
    for (int i = 0; i < ports.size(); ++i) {
        if (!ports[i].isString())
            return fail("\"match.portNameContains[" + juce::String(i) + "]\" deve ser texto.");
        p.match.portNameContains.add(ports[i].toString());
    }
    const auto *matchObj = match.getDynamicObject();
    if (matchObj->hasProperty("identity") && hasValue(matchObj->getProperty("identity"))) {
        if (!matchObj->getProperty("identity").isString())
            return fail("\"match.identity\" deve ser texto ou null.");
        p.match.identity = matchObj->getProperty("identity").toString();
    }

    // keys
    juce::var keys;
    if (auto r = getObject(root, "keys", "", keys); r.failed())
        return r;
    juce::int64 n = 0;
    if (auto r = getInt(keys, "count", "keys", 0, 128, n); r.failed())
        return r;
    p.keys.count = static_cast<int>(n);
    if (auto r = getInt(keys, "lowestNote", "keys", 0, 127, n); r.failed())
        return r;
    p.keys.lowestNote = static_cast<uint8_t>(n);
    if (auto r = getInt(keys, "channel", "keys", 1, 16, n); r.failed())
        return r;
    p.keys.channel = static_cast<uint8_t>(n);

    // controls
    juce::var controls;
    if (auto r = getRequired(root, "controls", "", controls); r.failed())
        return r;
    if (!controls.isArray())
        return fail("\"controls\" deve ser uma lista.");
    std::map<juce::String, int> idsVistos;
    for (int i = 0; i < controls.size(); ++i) {
        ProfileControl c;
        if (auto r = parseControl(controls[i], i, c); r.failed())
            return r;
        if (auto it = idsVistos.find(c.id); it != idsVistos.end())
            return fail("Id de controle repetido: \"" + c.id + "\" em controls[" + juce::String(i) +
                        u8("] (já usado em controls[") + juce::String(it->second) + "]).");
        idsVistos.emplace(c.id, i);
        p.controls.push_back(c);
    }

    p.feedback = root.getDynamicObject()->getProperty("feedback");

    out = p;
    return juce::Result::ok();
}

juce::Result ProfileLoader::loadFile(const juce::File &file, Profile &out) {
    if (!file.existsAsFile())
        return fail(u8("Arquivo de perfil não encontrado: ") + file.getFullPathName());
    return parse(file.loadFileAsString(), out);
}

} // namespace cartucho
