#pragma once
#include <vector>

#include <juce_core/juce_core.h>

#include "midi/RawMidi.h"
#include "profiles/Profile.h"

namespace cartucho {

// Assistente "Criar perfil" (F4.6), sem tela: cinco passos que transformam mensagens MIDI de um
// controlador em um Profile validado pelo ProfileLoader.
//   Teclas: tocar a tecla mais grave e a mais aguda (ou pular).
//   Pads, faders, knobs e botões: cada controle que se mexe vira um item, na ordem em que aparece.
//
// Um knob é marcado infinito quando seus valores oscilam em torno de 1 e 127 (complemento de dois,
// "relative-twos") ou de 63 e 65 ("relative-binoffset"). Caso contrário é absoluto.
//
// Thread de controle: não é chamada pela thread de áudio.
class LearnSession {
  public:
    enum class Step { Keys, Pads, Faders, Knobs, Buttons, Done };

    LearnSession(juce::String profileId, juce::String name, juce::String portName);

    Step step() const noexcept { return step_; }
    // Recebe uma mensagem do passo atual. Retorna true se acrescentou tecla ou controle novo.
    bool feed(const RawMidi &raw);
    // Vai para o próximo passo. No passo de teclas exige duas teclas diferentes, a menos que skip = true.
    juce::Result nextStep(bool skip = false);
    // Quantidade de controles aprendidos em cada passo, e de teclas (0 se nenhuma).
    int controlCount() const noexcept { return static_cast<int>(controls_.size()); }
    int keyCount() const noexcept;

    // Monta o Profile e valida com ProfileLoader. Pode ser chamado a qualquer momento.
    juce::Result buildProfile(Profile &out) const;
    // Grava o perfil como cartucho.profile/1 (JSON) e confere relendo com ProfileLoader.
    juce::Result saveProfile(const juce::File &file) const;

  private:
    struct KnobStats {
        int samples = 0;
        int ones = 0; // 1 ou 127
        int bins = 0; // 63 ou 65
        bool has1 = false;
        bool has127 = false;
        bool has63 = false;
        bool has65 = false;
    };
    struct Learned {
        ControlKind kind = ControlKind::Button;
        juce::String id;
        ProfileMsg msg = ProfileMsg::Cc;
        uint8_t channel = 1;
        uint8_t number = 0;
        ControlMode mode = ControlMode::Absolute;
        KnobStats stats;
    };

    static ControlMode knobMode(const KnobStats &stats) noexcept;
    Learned *find(ProfileMsg msg, uint8_t channel, uint8_t number);
    int countOf(ControlKind kind) const noexcept;
    juce::String idFor(ControlKind kind) const;
    juce::String serialize() const;

    juce::String profileId_;
    juce::String name_;
    juce::String portName_;
    Step step_ = Step::Keys;
    int lowest_ = -1;
    int highest_ = -1;
    uint8_t keyChannel_ = 1;
    std::vector<Learned> controls_;
};

} // namespace cartucho
