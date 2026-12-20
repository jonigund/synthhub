#include "profiles/AutoFit.h"

#include <algorithm>
#include <optional>

namespace cartucho {
namespace {

constexpr int kHoldPadIndex = 7; // "Pad 8" (0-based) segurado para simular botões
constexpr int kSemitonesPerOctave = 12;

enum class Slot { Key, Pad, Fader, Knob, Button };

// Literais com acento precisam de fromUTF8 (String(const char*) lê Latin-1).
juce::String utf8(const char *text) { return juce::String::fromUTF8(text); }

juce::String plural(Slot s) {
    switch (s) {
    case Slot::Key:
        return utf8("Teclas");
    case Slot::Pad:
        return "Pads";
    case Slot::Fader:
        return "Faders";
    case Slot::Knob:
        return "Knobs";
    case Slot::Button:
        return utf8("Botões");
    }
    return {};
}

juce::String singular(Slot s) {
    switch (s) {
    case Slot::Key:
        return "Tecla";
    case Slot::Pad:
        return "Pad";
    case Slot::Fader:
        return "Fader";
    case Slot::Knob:
        return "Knob";
    case Slot::Button:
        return utf8("Botão");
    }
    return {};
}

// Intervalo com índices 0-based, mostrados a partir de 1: "Knobs 5–8" ou "Knob 5".
juce::String rangeLabel(Slot s, int from, int to) {
    if (from == to)
        return singular(s) + " " + juce::String(from + 1);
    return plural(s) + " " + juce::String(from + 1) + utf8("–") + juce::String(to + 1);
}

// Índices consecutivos viram intervalos: {0, 1, 2, 5} → "Knobs 1–3, Knob 6".
juce::String rangesOf(Slot s, const std::vector<int> &indices) {
    juce::String out;
    size_t i = 0;
    while (i < indices.size()) {
        size_t j = i;
        while (j + 1 < indices.size() && indices[j + 1] == indices[j] + 1)
            ++j;
        if (out.isNotEmpty())
            out += ", ";
        out += rangeLabel(s, indices[i], indices[j]);
        i = j + 1;
    }
    return out;
}

std::optional<Slot> slotOf(ControlKind kind) {
    switch (kind) {
    case ControlKind::Key:
        return Slot::Key;
    case ControlKind::Pad:
        return Slot::Pad;
    case ControlKind::Fader:
        return Slot::Fader;
    case ControlKind::Knob:
        return Slot::Knob;
    case ControlKind::Button:
        return Slot::Button;
    default:
        return std::nullopt;
    }
}

juce::String nomeDe(const Endpoint &e) {
    const auto s = slotOf(e.kind);
    return s ? rangeLabel(*s, e.index, e.index) : juce::String("?");
}

// Marca os destinos ocupados por rotas e as teclas alcançadas pela oitava.
void derive(const Profile &profile, const VirtualPanel &panel, AutoFitResult &r) {
    const int n = static_cast<int>(profile.controls.size());
    r.profileKeys = profile.keys.count;
    r.panelKeys = panel.keys;
    r.semControle.clear();
    r.sobras.clear();

    std::vector<bool> usado(static_cast<size_t>(n), false);
    std::vector<bool> tKey(static_cast<size_t>(panel.keys), false);
    std::vector<bool> tPad(static_cast<size_t>(panel.pads), false);
    std::vector<bool> tFader(static_cast<size_t>(panel.faders), false);
    std::vector<bool> tKnob(static_cast<size_t>(panel.knobs), false);
    std::vector<bool> tButton(static_cast<size_t>(panel.buttons), false);
    bool temOitava = false;

    auto marca = [](std::vector<bool> &v, int i) {
        if (i >= 0 && i < static_cast<int>(v.size()))
            v[static_cast<size_t>(i)] = true;
    };

    for (const auto &rota : r.rotas) {
        for (int c = 0; c < n; ++c)
            if (profile.controls[c].kind == rota.from.kind && profile.controls[c].index == rota.from.index)
                usado[static_cast<size_t>(c)] = true;
        if (rota.type == RouteType::PadHold) {
            for (int c = 0; c < n; ++c)
                if (profile.controls[c].kind == ControlKind::Pad &&
                    profile.controls[c].index == rota.modifierPad)
                    usado[static_cast<size_t>(c)] = true;
        }
        switch (rota.to.kind) {
        case ControlKind::Key:
            marca(tKey, rota.to.index);
            break;
        case ControlKind::Pad:
            marca(tPad, rota.to.index);
            break;
        case ControlKind::Fader:
            marca(tFader, rota.to.index);
            break;
        case ControlKind::Knob:
            marca(tKnob, rota.to.index);
            break;
        case ControlKind::Button:
            marca(tButton, rota.to.index);
            break;
        default:
            break;
        }
        temOitava = temOitava || rota.type == RouteType::Octave;
    }

    // Teclas do painel que a oitava alcança: as que o teclado físico não cobre.
    if (temOitava)
        for (int k = profile.keys.count; k < panel.keys; ++k)
            marca(tKey, k);

    if (profile.keys.count > panel.keys)
        r.sobras.add(rangeLabel(Slot::Key, panel.keys, profile.keys.count - 1));

    for (const auto kind : {ControlKind::Pad, ControlKind::Fader, ControlKind::Knob, ControlKind::Button}) {
        std::vector<int> sobrando;
        for (int c = 0; c < n; ++c)
            if (profile.controls[c].kind == kind && !usado[static_cast<size_t>(c)])
                sobrando.push_back(profile.controls[c].index);
        std::sort(sobrando.begin(), sobrando.end());
        if (!sobrando.empty())
            r.sobras.add(rangesOf(*slotOf(kind), sobrando));
    }
    for (int c = 0; c < n; ++c)
        if (!usado[static_cast<size_t>(c)] && !slotOf(profile.controls[c].kind).has_value())
            r.sobras.add(profile.controls[c].id);

    auto semNaoMarcados = [](const std::vector<bool> &t) {
        std::vector<int> v;
        for (size_t i = 0; i < t.size(); ++i)
            if (!t[i])
                v.push_back(static_cast<int>(i));
        return v;
    };
    struct Grupo {
        Slot slot;
        const std::vector<bool> *marcas;
    };
    const Grupo grupos[] = {{Slot::Key, &tKey},
                            {Slot::Pad, &tPad},
                            {Slot::Fader, &tFader},
                            {Slot::Knob, &tKnob},
                            {Slot::Button, &tButton}};
    for (const auto &g : grupos) {
        const auto v = semNaoMarcados(*g.marcas);
        if (!v.empty())
            r.semControle.add(rangesOf(g.slot, v));
    }
}

// Agrupa rotas diretas consecutivas do mesmo tipo: "Knobs 5–8 → Faders 1–4".
void linhasDe(const AutoFitResult &r, juce::StringArray &out) {
    const auto &rotas = r.rotas;
    size_t i = 0;
    while (i < rotas.size()) {
        const auto &rota = rotas[i];
        if (rota.type == RouteType::Direct) {
            size_t j = i;
            while (j + 1 < rotas.size() && rotas[j + 1].type == RouteType::Direct &&
                   rotas[j + 1].from.kind == rota.from.kind && rotas[j + 1].to.kind == rota.to.kind &&
                   rotas[j + 1].from.index == rotas[j].from.index + 1 &&
                   rotas[j + 1].to.index == rotas[j].to.index + 1)
                ++j;
            const auto sf = slotOf(rota.from.kind);
            const auto st = slotOf(rota.to.kind);
            if (sf && st)
                out.add(rangeLabel(*sf, rota.from.index, rotas[j].from.index) + utf8(" → ") +
                        rangeLabel(*st, rota.to.index, rotas[j].to.index));
            i = j + 1;
            continue;
        }
        if (rota.type == RouteType::Octave) {
            out.add(nomeDe(rota.from) + utf8(" → ") + (rota.octaveStep < 0 ? "Oitava -" : "Oitava +"));
        } else {
            out.add(utf8("Pad 8 segurado + ") + nomeDe(rota.from) + utf8(" → ") + nomeDe(rota.to));
        }
        ++i;
    }
    if (r.profileKeys < r.panelKeys)
        for (const auto &rota : rotas)
            if (rota.type == RouteType::Octave) {
                out.add(rangeLabel(Slot::Key, r.profileKeys, r.panelKeys - 1) +
                        utf8(" → alcançadas pela oitava"));
                break;
            }
}

} // namespace

juce::StringArray AutoFitResult::linhas() const {
    juce::StringArray out;
    linhasDe(*this, out);
    if (!semControle.isEmpty())
        out.add(utf8("Sem controle físico: ") + semControle.joinIntoString(", "));
    if (!sobras.isEmpty())
        out.add(utf8("Vai para a tela: ") + sobras.joinIntoString(", "));
    return out;
}

AutoFitResult AutoFit::run(const Profile &profile, const VirtualPanel &panel) {
    const auto &controls = profile.controls;
    const int n = static_cast<int>(controls.size());
    std::vector<bool> used(static_cast<size_t>(n), false);

    // Controles do perfil de um tipo, ordenados pelo índice do tipo.
    auto listOf = [&](ControlKind kind) {
        std::vector<int> v;
        for (int i = 0; i < n; ++i)
            if (controls[i].kind == kind)
                v.push_back(i);
        std::stable_sort(v.begin(), v.end(),
                         [&](int a, int b) { return controls[a].index < controls[b].index; });
        return v;
    };
    auto pads = listOf(ControlKind::Pad);
    auto faders = listOf(ControlKind::Fader);
    auto knobs = listOf(ControlKind::Knob);
    auto buttons = listOf(ControlKind::Button);

    std::vector<bool> takenKey(static_cast<size_t>(panel.keys), false);
    std::vector<bool> takenPad(static_cast<size_t>(panel.pads), false);
    std::vector<bool> takenFader(static_cast<size_t>(panel.faders), false);
    std::vector<bool> takenKnob(static_cast<size_t>(panel.knobs), false);
    std::vector<bool> takenButton(static_cast<size_t>(panel.buttons), false);

    AutoFitResult r;
    auto &rotas = r.rotas;

    // Regra 2: sem faders, os últimos knobs viram faders (antes dos knobs diretos).
    if (faders.empty() && !knobs.empty()) {
        const int m = std::min(panel.faders, static_cast<int>(knobs.size()));
        const int inicio = static_cast<int>(knobs.size()) - m;
        for (int j = 0; j < m; ++j) {
            const int c = knobs[static_cast<size_t>(inicio + j)];
            used[static_cast<size_t>(c)] = true;
            takenFader[static_cast<size_t>(j)] = true;
            rotas.push_back(
                {RouteType::Direct, {ControlKind::Knob, controls[c].index}, {ControlKind::Fader, j}});
        }
        knobs.resize(static_cast<size_t>(inicio));
    }

    // Regra 3: teclas. A faixa do perfil entra direto; faltando teclas, dois botões viram oitava −/+.
    const int nKeys = profile.keys.count;
    const int diretas = std::min(nKeys, panel.keys);
    for (int i = 0; i < diretas; ++i)
        rotas.push_back({RouteType::Direct, {ControlKind::Key, i}, {ControlKind::Key, i}});
    if (nKeys >= 1 && nKeys < panel.keys && buttons.size() >= 2 && panel.octaveDown < panel.buttons &&
        panel.octaveUp < panel.buttons) {
        const int a = buttons[0];
        const int b = buttons[1];
        used[static_cast<size_t>(a)] = true;
        used[static_cast<size_t>(b)] = true;
        takenButton[static_cast<size_t>(panel.octaveDown)] = true;
        takenButton[static_cast<size_t>(panel.octaveUp)] = true;
        rotas.push_back({RouteType::Octave,
                         {ControlKind::Button, controls[a].index},
                         {ControlKind::Button, panel.octaveDown},
                         -1,
                         -1});
        rotas.push_back({RouteType::Octave,
                         {ControlKind::Button, controls[b].index},
                         {ControlKind::Button, panel.octaveUp},
                         -1,
                         +1});
        buttons.erase(buttons.begin(), buttons.begin() + 2);
    }

    // Regra 1: mesmo tipo e mesmo índice.
    for (const int c : pads) {
        const int i = controls[c].index;
        if (i < panel.pads && !takenPad[static_cast<size_t>(i)]) {
            used[static_cast<size_t>(c)] = true;
            takenPad[static_cast<size_t>(i)] = true;
            rotas.push_back({RouteType::Direct, {ControlKind::Pad, i}, {ControlKind::Pad, i}});
        }
    }
    for (const int c : faders) {
        const int i = controls[c].index;
        if (i < panel.faders && !takenFader[static_cast<size_t>(i)]) {
            used[static_cast<size_t>(c)] = true;
            takenFader[static_cast<size_t>(i)] = true;
            rotas.push_back({RouteType::Direct, {ControlKind::Fader, i}, {ControlKind::Fader, i}});
        }
    }
    for (const int c : knobs) {
        const int i = controls[c].index;
        if (i < panel.knobs && !takenKnob[static_cast<size_t>(i)]) {
            used[static_cast<size_t>(c)] = true;
            takenKnob[static_cast<size_t>(i)] = true;
            rotas.push_back({RouteType::Direct, {ControlKind::Knob, i}, {ControlKind::Knob, i}});
        }
    }
    for (const int c : buttons) {
        const int i = controls[c].index;
        if (i < panel.buttons && !takenButton[static_cast<size_t>(i)]) {
            used[static_cast<size_t>(c)] = true;
            takenButton[static_cast<size_t>(i)] = true;
            rotas.push_back({RouteType::Direct, {ControlKind::Button, i}, {ControlKind::Button, i}});
        }
    }

    // Regra 4: botão do painel sem origem vira "pad 8 segurado + controle livre".
    int segurar = -1;
    for (const int c : pads)
        if (controls[c].index == kHoldPadIndex) {
            segurar = c;
            break;
        }
    for (int b = 0; b < panel.buttons && segurar >= 0; ++b) {
        if (takenButton[static_cast<size_t>(b)])
            continue;
        int livre = -1;
        for (int c = 0; c < n && livre < 0; ++c)
            if (!used[static_cast<size_t>(c)] && c != segurar && slotOf(controls[c].kind).has_value())
                livre = c;
        if (livre < 0)
            break;
        used[static_cast<size_t>(livre)] = true;
        takenButton[static_cast<size_t>(b)] = true;
        rotas.push_back({RouteType::PadHold,
                         {controls[livre].kind, controls[livre].index},
                         {ControlKind::Button, b},
                         kHoldPadIndex,
                         0});
    }

    // Regra 5 (sobras, sem controle) é calculada a partir das rotas.
    derive(profile, panel, r);
    return r;
}

AutoFitResult AutoFit::apply(const Profile &profile, const VirtualPanel &panel, AutoFitResult base,
                             const std::vector<RouteOverride> &ajustes) {
    auto &rotas = base.rotas;
    for (const auto &a : ajustes) {
        rotas.erase(
            std::remove_if(rotas.begin(), rotas.end(),
                           [&](const Route &r) { return r.from == a.from || (!a.remove && r.to == a.to); }),
            rotas.end());
        if (!a.remove)
            rotas.push_back(Route{a.type, a.from, a.to, a.modifierPad, a.octaveStep});
    }
    derive(profile, panel, base);
    return base;
}

} // namespace cartucho
