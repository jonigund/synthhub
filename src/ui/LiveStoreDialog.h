#pragma once

#include "live/LiveBackend.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui {

class LiveStoreDialog final : public juce::Component, private juce::Timer {
  public:
    explicit LiveStoreDialog(live::LiveBackend &backend, juce::String suggestedName = {});
    void paint(juce::Graphics &) override;
    void resized() override;
    std::function<void()> onClose;

  private:
    struct SceneSlot final : juce::TextButton {
        void paintButton(juce::Graphics &, bool highlighted, bool down) override;
    };
    void timerCallback() override;
    void refresh();
    void save();
    void cancelReplacement();
    live::LiveBackend &backend_;
    juce::Label title_, position_, message_;
    juce::TextEditor name_;
    juce::TextButton save_{"Salvar"}, cancel_{"Cancelar"},
        replace_{juce::String::fromUTF8("Confirmar substituição")};
    std::array<SceneSlot, live::kBanks * live::kOptions> slots_;
    int bank_ = 0, option_ = 0;
    std::optional<live::SceneInfo> pending_;
    uint32_t version_ = 0;
};

} // namespace cartucho::ui
