#include "profiles/PanelRouter.h"

#include <algorithm>

namespace cartucho {
namespace {

constexpr int kSemitonesPerOctave = 12;

// Posição do tipo de controle na tabela de busca; -1 se o tipo não é roteável.
int slotIndex(ControlKind kind) {
    switch (kind) {
    case ControlKind::Key:
        return 0;
    case ControlKind::Pad:
        return 1;
    case ControlKind::Fader:
        return 2;
    case ControlKind::Knob:
        return 3;
    case ControlKind::Button:
        return 4;
    default:
        return -1;
    }
}

} // namespace

PanelRouter::PanelRouter(const AutoFitResult &mapa, const Profile &profile, const VirtualPanel &panel)
    : panelKeys_(panel.keys), routes_(mapa.rotas), routeActive_(mapa.rotas.size(), 0) {
    if (profile.keys.count < panel.keys)
        maxShift_ = (panel.keys - profile.keys.count + kSemitonesPerOctave - 1) / kSemitonesPerOctave;
    activeKey_.fill(-1);

    for (size_t r = 0; r < routes_.size(); ++r) {
        const auto &rota = routes_[r];
        const int s = slotIndex(rota.from.kind);
        if (s < 0 || rota.from.index < 0)
            continue;
        auto &table = lookup_[static_cast<size_t>(s)];
        if (static_cast<int>(table.size()) <= rota.from.index)
            table.resize(static_cast<size_t>(rota.from.index) + 1, -1);
        if (table[static_cast<size_t>(rota.from.index)] < 0)
            table[static_cast<size_t>(rota.from.index)] = static_cast<int>(r);
        if (rota.type == RouteType::PadHold && rota.modifierPad >= 0) {
            if (static_cast<int>(modifierPads_.size()) <= rota.modifierPad)
                modifierPads_.resize(static_cast<size_t>(rota.modifierPad) + 1, false);
            modifierPads_[static_cast<size_t>(rota.modifierPad)] = true;
        }
    }
}

int PanelRouter::findRoute(ControlKind kind, int index) const {
    const int s = slotIndex(kind);
    if (s < 0 || index < 0)
        return -1;
    const auto &table = lookup_[static_cast<size_t>(s)];
    if (index >= static_cast<int>(table.size()))
        return -1;
    return table[static_cast<size_t>(index)];
}

ControlEvent PanelRouter::make(ControlKind kind, int index, const ControlEvent &in, float value,
                               bool relative) const {
    ControlEvent ev{};
    ev.device = in.device;
    ev.kind = kind;
    ev.index = static_cast<uint16_t>(index);
    ev.note = in.note;
    ev.channel = in.channel;
    ev.value = value;
    ev.relative = relative;
    ev.sampleOffset = in.sampleOffset;
    return ev;
}

ControlEvent PanelRouter::keyEvent(int panelKey, const ControlEvent &in, float value) const {
    ControlEvent ev = make(ControlKind::Key, panelKey, in, value, false);
    ev.note = static_cast<uint8_t>(kPanelLowestNote + panelKey);
    return ev;
}

// Teclas: a posição do painel é a da rota direta mais o deslocamento de oitava do momento do note on.
// O note off usa a posição guardada nesse momento, então a nota solta sai do mesmo lugar em que entrou.
int PanelRouter::keyRoute(const ControlEvent &in, int route, ControlEvent *out) {
    const int note = in.note & 0x7F;
    int written = 0;

    if (in.value > 0.0f) {
        // Note on repetido sem note off: solta a posição anterior antes de acionar a nova.
        if (activeKey_[note] >= 0) {
            out[written++] = keyEvent(activeKey_[note], in, 0.0f);
            activeKey_[note] = -1;
        }
        const int p = routes_[static_cast<size_t>(route)].to.index + kSemitonesPerOctave * shift_;
        if (p < 0 || p >= panelKeys_)
            return written;
        activeKey_[note] = p;
        out[written++] = keyEvent(p, in, in.value);
        return written;
    }

    if (activeKey_[note] < 0)
        return 0;
    const int p = activeKey_[note];
    activeKey_[note] = -1;
    out[0] = keyEvent(p, in, 0.0f);
    return 1;
}

int PanelRouter::route(const ControlEvent &in, ControlEvent *out, int maxOut) {
    if (out == nullptr || maxOut < 2)
        return 0;

    // Pad modificador (pad 8): quando é usado como "segurado", não dispara o próprio destino.
    if (in.kind == ControlKind::Pad && in.index >= 0 && in.index < static_cast<int>(modifierPads_.size()) &&
        modifierPads_[static_cast<size_t>(in.index)]) {
        modifierHeld_ = in.value > 0.0f;
        return 0;
    }

    const int r = findRoute(in.kind, in.index);
    if (r < 0)
        return 0;
    const Route &rota = routes_[static_cast<size_t>(r)];
    const auto ri = static_cast<size_t>(r);

    switch (rota.type) {
    case RouteType::Direct:
        if (rota.to.kind == ControlKind::Key)
            return keyRoute(in, r, out);
        out[0] = make(rota.to.kind, rota.to.index, in, in.value, in.relative);
        return 1;

    case RouteType::Octave: {
        // Um toque muda a oitava uma vez, mesmo que o botão continue baixo ou a mensagem se repita.
        const bool estavaBaixo = routeActive_[ri] != 0;
        if (in.value > 0.0f && !estavaBaixo) {
            routeActive_[ri] = 1;
            shift_ = std::clamp(shift_ + rota.octaveStep, 0, maxShift_);
        } else if (in.value <= 0.0f) {
            routeActive_[ri] = 0;
        }
        return 0;
    }

    case RouteType::PadHold: {
        const bool estavaBaixo = routeActive_[ri] != 0;
        if (in.value > 0.0f && !estavaBaixo && modifierHeld_) {
            routeActive_[ri] = 1;
            out[0] = make(rota.to.kind, rota.to.index, in, 1.0f, false);
            return 1;
        }
        // Solta o botão do painel mesmo que o modificador já tenha sido solto: nada fica preso.
        if (in.value <= 0.0f && estavaBaixo) {
            routeActive_[ri] = 0;
            out[0] = make(rota.to.kind, rota.to.index, in, 0.0f, false);
            return 1;
        }
        return 0;
    }
    }
    return 0;
}

int PanelRouter::releaseAll(ControlEvent *out, int maxOut) {
    if (out == nullptr)
        return 0;
    ControlEvent base{};
    base.channel = 1;
    int written = 0;
    for (int note = 0; note < kNotes && written < maxOut; ++note) {
        if (activeKey_[note] < 0)
            continue;
        base.note = static_cast<uint8_t>(note);
        out[written++] = keyEvent(activeKey_[note], base, 0.0f);
        activeKey_[note] = -1;
    }
    for (size_t r = 0; r < routes_.size() && written < maxOut; ++r) {
        if (routeActive_[r] == 0 || routes_[r].type != RouteType::PadHold)
            continue;
        routeActive_[r] = 0;
        out[written++] = make(routes_[r].to.kind, routes_[r].to.index, base, 0.0f, false);
    }
    modifierHeld_ = false;
    return written;
}

} // namespace cartucho
