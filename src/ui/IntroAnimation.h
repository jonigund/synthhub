#pragma once
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui {
// Abertura do app: as quatro ondas do ícone cruzam a tela, fecham-se na Esfera de Sinais e ela se abre como
// uma íris, mostrando a tela que está por baixo. Só desenho: não emite som nem espera por nada. A mesma
// animação existe no Android em Abertura.kt.
class IntroAnimation final : public juce::Component {
  public:
    static constexpr double kOpening = 2.2;   // a íris começa a abrir
    static constexpr double kDuration = 2.85; // segundos

    // `content`: a tela que aparece pela íris. `finished` é chamado uma vez, fora do desenho.
    IntroAnimation(juce::Component &content, std::function<void()> finished);

    void advance(double seconds);
    void skip(); // vai direto para a íris
    double position() const noexcept { return time_; }

    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override { skip(); }

    // Altura da onda (0 seno, 1 triângulo, 2 serra, 3 quadrada) de -1 (alto) a 1 (baixo); `x` em períodos.
    static float wave(int index, float x) noexcept;

  private:
    juce::Component &content_;
    std::function<void()> finished_;
    juce::Image revealed_;
    bool capturing_ = false; // a foto de `content` não pode incluir a própria abertura
    double time_ = 0.0, lastFrame_ = 0.0;
    juce::VBlankAttachment vblank_;
};
} // namespace cartucho::ui
