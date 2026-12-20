#pragma once

#include "Theme.h"
#include <functional>

namespace cartucho::ui {

// Mouse-independent learnable behavior that any control can embed. The owner forwards pointer
// down/up, polls tick() from its timer, and draws the optional overlay in its own bounds.
class LearnableControl {
  public:
    enum class State { Idle, Holding, Learning, Menu, Learned, Error };
    enum class MenuAction { Remap, Forget, Cancel };
    struct Hooks {
        std::function<bool(const juce::String &)> isMapped;
        std::function<bool(const juce::String &)> start;
        std::function<void()> cancel;
        std::function<bool(const juce::String &)> forget;
        std::function<juce::String(const juce::String &)> error;
    };

    explicit LearnableControl(Hooks hooks = {}) : hooks_(std::move(hooks)) {}
    void setHooks(Hooks hooks) { hooks_ = std::move(hooks); }
    // Retorna true quando o toque foi usado para fechar/cancelar o aprendizado ou escolher no menu: o
    // controle não deve agir nesse toque. xFraction (0..1) escolhe a opção do menu.
    bool pointerDown(juce::String targetId, uint32_t nowMs, float xFraction = -1.0f);
    void pointerUp() noexcept;
    // O dedo se moveu: é um gesto (arrastar fader/knob/teclas), não um toque longo.
    void pointerMoved() noexcept;
    void tick(uint32_t nowMs);
    void choose(MenuAction action);
    void cancel();
    void setResult(bool learned, juce::String message = {});
    void paintOverlay(juce::Graphics &g, juce::Rectangle<float> bounds) const;

    State state() const noexcept { return state_; }
    bool isLearning() const noexcept { return state_ == State::Learning; }
    bool isMapped() const { return hooks_.isMapped && hooks_.isMapped(targetId_); }
    juce::String error() const { return hooks_.error ? hooks_.error(targetId_) : juce::String{}; }
    const juce::String &targetId() const noexcept { return targetId_; }
    const juce::String &message() const noexcept { return message_; }

  private:
    Hooks hooks_;
    State state_ = State::Idle;
    juce::String targetId_, message_;
    uint32_t pressedAt_ = 0;
    uint32_t stateSince_ = 0;
    bool longPressHandled_ = false;
};

} // namespace cartucho::ui
