#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "core/ControlEvent.h"
#include "profiles/AutoFit.h"
#include "profiles/Profile.h"

namespace cartucho {

// Aplica o mapa do AutoFit a ControlEvents do controlador e produz os do painel virtual.
// Estado mantido: deslocamento de oitava, pad modificador, rotas de pad segurado ativas e,
// para cada nota do teclado, o índice do painel que ela acionou (a nota solta sai do mesmo lugar,
// mesmo que a oitava tenha mudado antes do note off).
// Construtor e releaseAll podem alocar; route() não aloca nem usa mutex.
class PanelRouter {
  public:
    // Nota MIDI da tecla 0 do painel (C3; o painel vai de C3 a C6).
    static constexpr int kPanelLowestNote = 48;

    PanelRouter(const AutoFitResult &mapa, const Profile &profile, const VirtualPanel &panel);

    // [audio-thread] Escreve em out[0..1] e retorna quantos eventos saíram (0..2). Exige maxOut >= 2.
    int route(const ControlEvent &in, ControlEvent *out, int maxOut);

    // Note off de tudo que ainda está preso e solta os botões de pad segurado (ex.: troca de música).
    int releaseAll(ControlEvent *out, int maxOut);

    // Deslocamento de oitava atual, em oitavas (0 = sem deslocamento).
    int shift() const { return shift_; }

  private:
    static constexpr int kNotes = 128;
    int findRoute(ControlKind kind, int index) const;

    int keyRoute(const ControlEvent &in, int route, ControlEvent *out);
    ControlEvent make(ControlKind kind, int index, const ControlEvent &in, float value, bool relative) const;
    ControlEvent keyEvent(int panelKey, const ControlEvent &in, float value) const;

    int panelKeys_;
    int maxShift_ = 0;
    int shift_ = 0;
    bool modifierHeld_ = false;
    std::vector<Route> routes_;
    std::array<std::vector<int>, 5> lookup_; // [tipo de controle da origem][índice] → rota, -1 = nenhuma
    std::vector<bool> modifierPads_;
    std::vector<uint8_t> routeActive_;    // PadHold e Octave: botão/gesto em andamento
    std::array<int, kNotes> activeKey_{}; // por nota MIDI do teclado: índice do painel, -1 = solta
};

} // namespace cartucho
