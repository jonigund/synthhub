#pragma once

#include "design/StageComponents.h"
#include "live/LiveBackend.h"

namespace cartucho::ui {

class LiveScreen final : public juce::Component, private juce::Timer {
  public:
    explicit LiveScreen(live::LiveBackend &backend);
    ~LiveScreen() override;
    void paint(juce::Graphics &) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress &) override;
    void setBackCallback(std::function<void()> callback);

  private:
    class Display;
    class Encoder;
    class PanelButton;
    struct Faceplate final : juce::Component {
        void paint(juce::Graphics &) override;
    };
    void timerCallback() override;
    void refresh();
    live::LiveBackend &backend_;
    juce::Label title_, playing_, position_, error_;
    juce::TextButton borrow_{"Usar pads no instrumento"};
    juce::TextButton back_{"Voltar ao instrumento"};
    std::function<void()> onBack_;
    juce::Viewport viewport_;
    Faceplate panel_;
    std::unique_ptr<Display> display_;
    std::array<std::unique_ptr<design::Pad>, 16> pads_;
    std::array<juce::Label, 16> padNames_;
    std::array<std::unique_ptr<Encoder>, 8> knobs_;
    std::array<std::unique_ptr<design::Fader>, 4> faders_;
    std::array<std::unique_ptr<design::Fader>, 2> wheels_;
    std::array<std::unique_ptr<PanelButton>, 18> buttons_;
    design::PianoKeyboard keyboard_{37, 48};
    std::array<bool, 37> heldKeys_{};
    std::array<bool, 16> heldPads_{};
    std::array<bool, 18> heldButtons_{};
};

} // namespace cartucho::ui
