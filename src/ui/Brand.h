#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui::brand {
inline constexpr const char *kName = "Synth Hub";
inline constexpr const char *kWordmark = "SYNTH HUB";
juce::Image mark();    // a Esfera de Sinais, sem fundo
juce::Image appIcon(); // ícone com fundo, para a janela
} // namespace cartucho::ui::brand
