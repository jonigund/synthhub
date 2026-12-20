#pragma once
#include <vector>

#include <juce_core/juce_core.h>

#include "core/ControlEvent.h"
#include "profiles/Profile.h"

namespace cartucho {

// Quantidades do painel virtual. São dados: o AutoFit não depende de vboard.
struct VirtualPanel {
    int keys = 37;
    int pads = 16;
    int faders = 4;
    int knobs = 8;
    int buttons = 18;
    // Botões de oitava no painel (0-based): ButtonId::OctDown = 12 e OctUp = 13 em src/vboard/VirtualBoard.h.
    int octaveDown = 12;
    int octaveUp = 13;
};

// Ponto de ligação: um tipo de controle e seu índice dentro do tipo (0-based).
// Na origem é o índice do perfil; no destino é o índice do painel virtual.
struct Endpoint {
    ControlKind kind = ControlKind::Button;
    int index = 0;
    bool operator==(const Endpoint &) const = default;
};

enum class RouteType {
    Direct, // controle → controle do painel, mesmo valor
    Octave, // botão → oitava (octaveStep = -1 ou +1)
    PadHold // controle + pad segurado (modifierPad) → botão do painel
};

struct Route {
    RouteType type = RouteType::Direct;
    Endpoint from;
    Endpoint to;
    int modifierPad = -1; // PadHold: índice 0-based do pad segurado
    int octaveStep = 0;   // Octave: -1 (oitava −) ou +1 (oitava +)
};

// Ajuste da tela Mapear (F4.7). Substitui a rota que sai de `from` e a que já ocupa `to`.
// Com remove = true, só tira a rota de `from`.
struct RouteOverride {
    Endpoint from;
    Endpoint to;
    RouteType type = RouteType::Direct;
    int modifierPad = -1;
    int octaveStep = 0;
    bool remove = false;
};

struct AutoFitResult {
    std::vector<Route> rotas;
    juce::StringArray semControle; // destinos do painel sem nenhuma origem física
    juce::StringArray sobras;      // controles do perfil sem rota: vão para a tela
    int profileKeys = 0;
    int panelKeys = 37;
    // Lista legível, derivada de `rotas`: "Knobs 5–8 → Faders 1–4", "Botão 1 → Oitava -", ...
    juce::StringArray linhas() const;
};

class AutoFit {
  public:
    // Regras, nesta ordem:
    //  2) sem faders, os últimos knobs viram faders (antes dos knobs diretos);
    //  3) teclas faltando: dois botões do perfil viram oitava −/+ (antes dos botões diretos);
    //  1) mesmo tipo e mesmo índice, para pads, faders, knobs, botões e teclas da faixa;
    //  4) botão do painel sem origem: pad 8 segurado + o primeiro controle livre do perfil;
    //  5) o que sobrar do perfil vai para a tela.
    static AutoFitResult run(const Profile &profile, const VirtualPanel &panel);

    // Aplica ajustes sobre um mapa e recalcula sem controle, sobras e linhas.
    static AutoFitResult apply(const Profile &profile, const VirtualPanel &panel, AutoFitResult base,
                               const std::vector<RouteOverride> &ajustes);
};

} // namespace cartucho
