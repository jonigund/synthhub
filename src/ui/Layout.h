#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui {

enum class LayoutMode { Mobile, Desktop };

// Formato de tela. Desktop = o projeto atual do Linux/macOS (não pode mudar). As duas formas "Compact" são o
// projeto para celular/tablet: retrato (empilhado) e paisagem (teclado embaixo,
// painel ao lado).
enum class FormFactor { Desktop, CompactPortrait, CompactLandscape };

class Layout final {
  public:
    static constexpr int mobileBreakpoint = 700;
    static LayoutMode modeForWidth(int width) noexcept {
        return width < mobileBreakpoint ? LayoutMode::Mobile : LayoutMode::Desktop;
    }
    static bool isMobile(int width) noexcept { return modeForWidth(width) == LayoutMode::Mobile; }

    // Aparelho de toque: Android/iOS, ou SYNTHHUB_TOUCH=1 no ambiente (permite revisar o projeto de celular
    // no Linux com xvfb). Em aparelho de toque a forma é sempre Compact, qualquer que seja o tamanho da
    // janela.
    static bool isTouchDevice() noexcept;
    static FormFactor formFactorFor(int width, int height) noexcept;
    static bool isCompact(int width, int height) noexcept {
        return formFactorFor(width, height) != FormFactor::Desktop;
    }

    // Alvo mínimo de toque (px lógicos = dp) e texto mínimo legível no projeto Compact.
    static constexpr int minTouchTarget = 48;
    static constexpr float minFontSize = 12.0f;

    // Keeps a single-column screen legible and scrollable when its content is taller than the window.
    static void fitScrollable(juce::Viewport &viewport, juce::Component &content, int width, int height,
                              int contentHeight);
};

} // namespace cartucho::ui
