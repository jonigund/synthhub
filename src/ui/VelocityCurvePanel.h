#pragma once

#include "../core/VelocityCurve.h"
#include "Layout.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui {

// "Resposta das teclas": presets da curva de velocidade, gráfico da curva e calibração pelo toque.
// Vale para qualquer firmware e controlador; salva na pasta do app a cada mudança.
class VelocityCurvePanel final : public juce::Component, private juce::Timer {
  public:
    explicit VelocityCurvePanel(juce::File appFolder);
    ~VelocityCurvePanel() override;
    void paint(juce::Graphics &) override;
    void resized() override;
    // Altura ideal para a largura dada (chips quebram em duas linhas no celular).
    static int preferredHeight(int width) noexcept;
    static int preferredHeight(int width, FormFactor formFactor) noexcept;

  private:
    void timerCallback() override;
    void choose(VelocityCurve::Preset preset);
    void toggleCalibration();
    void refreshButtons();
    juce::Rectangle<float> graphArea() const;

    juce::File appFolder_;
    std::array<juce::TextButton, 5> presets_; // Linear, SMK-37, Leve, Firme, Fixa
    juce::TextButton calibrate_;
    juce::Label hint_;
};

} // namespace cartucho::ui
