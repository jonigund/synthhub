#pragma once

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui::design {

class ConfirmDialog final {
  public:
    static void show(juce::Component *parent, juce::String title, juce::String message,
                     juce::String confirmText, std::function<void()> onConfirm);
};

} // namespace cartucho::ui::design
