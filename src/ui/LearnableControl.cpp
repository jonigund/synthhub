#include "LearnableControl.h"

namespace cartucho::ui {

namespace {
constexpr uint32_t kLongPressMs = 600;
constexpr uint32_t kLearnTimeoutMs = 10000; // sem mensagem MIDI: desiste e avisa
constexpr uint32_t kResultVisibleMs = 1800; // "Controle mapeado" / erro somem sozinhos
constexpr uint32_t kMenuTimeoutMs = 8000;
} // namespace

bool LearnableControl::pointerDown(juce::String targetId, uint32_t nowMs, float xFraction) {
    switch (state_) {
    case State::Learning:
        cancel(); // tocar de novo cancela
        return true;
    case State::Learned:
    case State::Error:
        state_ = State::Idle; // tocar fecha o aviso
        message_.clear();
        return true;
    case State::Menu:
        choose(xFraction < 0.0f || xFraction >= 2.0f / 3.0f ? MenuAction::Cancel
               : xFraction < 1.0f / 3.0f                    ? MenuAction::Remap
                                                            : MenuAction::Forget);
        stateSince_ = nowMs;
        return true;
    case State::Idle:
    case State::Holding:
        break;
    }
    targetId_ = std::move(targetId);
    pressedAt_ = nowMs;
    longPressHandled_ = false;
    message_.clear();
    state_ = State::Holding;
    stateSince_ = nowMs;
    return false;
}

void LearnableControl::pointerMoved() noexcept {
    if (state_ == State::Holding)
        longPressHandled_ = true;
}

void LearnableControl::pointerUp() noexcept {
    if (state_ == State::Holding)
        state_ = State::Idle;
}

void LearnableControl::tick(uint32_t nowMs) {
    const uint32_t elapsed = nowMs - stateSince_;
    switch (state_) {
    case State::Learning:
        if (elapsed >= kLearnTimeoutMs) {
            if (hooks_.cancel)
                hooks_.cancel();
            state_ = State::Error;
            message_ = juce::String::fromUTF8("Nenhum controle recebido: toque longo para tentar de novo");
            stateSince_ = nowMs;
        }
        return;
    case State::Learned:
    case State::Error:
        if (elapsed >= kResultVisibleMs) {
            state_ = State::Idle;
            message_.clear();
        }
        return;
    case State::Menu:
        if (elapsed >= kMenuTimeoutMs) {
            state_ = State::Idle;
            message_.clear();
        }
        return;
    case State::Idle:
        return;
    case State::Holding:
        break;
    }
    if (longPressHandled_ || nowMs - pressedAt_ < kLongPressMs)
        return;
    longPressHandled_ = true;
    stateSince_ = nowMs;
    if (hooks_.isMapped && hooks_.isMapped(targetId_)) {
        state_ = State::Menu;
        message_ = juce::String::fromUTF8("Remapear   ·   Esquecer   ·   Cancelar");
    } else if (hooks_.start && hooks_.start(targetId_)) {
        state_ = State::Learning;
        message_ = juce::String::fromUTF8("Mexa um controle no seu teclado… (Esc cancela)");
    } else {
        state_ = State::Error;
        message_ = juce::String::fromUTF8("Conecte um teclado MIDI para aprender");
    }
}

void LearnableControl::choose(MenuAction action) {
    if (state_ != State::Menu)
        return;
    switch (action) {
    case MenuAction::Remap:
        stateSince_ = juce::Time::getMillisecondCounter();
        if (hooks_.start && hooks_.start(targetId_)) {
            state_ = State::Learning;
            message_ = juce::String::fromUTF8("Mexa um controle no seu teclado… (Esc cancela)");
        } else {
            state_ = State::Error;
            message_ = juce::String::fromUTF8("Conecte um teclado MIDI para aprender");
        }
        break;
    case MenuAction::Forget:
        if (hooks_.forget && hooks_.forget(targetId_)) {
            state_ = State::Idle;
            message_.clear();
        } else {
            state_ = State::Error;
            message_ = juce::String::fromUTF8("Não foi possível esquecer o mapeamento");
            stateSince_ = juce::Time::getMillisecondCounter();
        }
        break;
    case MenuAction::Cancel:
        state_ = State::Idle;
        message_.clear();
        break;
    }
}

void LearnableControl::cancel() {
    if (state_ == State::Learning && hooks_.cancel)
        hooks_.cancel();
    state_ = State::Idle;
    message_.clear();
    longPressHandled_ = true;
}

void LearnableControl::setResult(bool learned, juce::String message) {
    if (state_ != State::Learning)
        return;
    state_ = learned ? State::Learned : State::Error;
    stateSince_ = juce::Time::getMillisecondCounter();
    message_ = message.isNotEmpty() ? std::move(message)
                                    : (learned ? juce::String::fromUTF8("Controle mapeado")
                                               : juce::String::fromUTF8("Não foi possível mapear"));
}

void LearnableControl::paintOverlay(juce::Graphics &g, juce::Rectangle<float> bounds) const {
    if (state_ == State::Idle || state_ == State::Holding)
        return;
    const auto accent = state_ == State::Error ? Theme::coral : Theme::yellow;
    if (state_ == State::Learning || state_ == State::Learned)
        g.setColour(accent.withAlpha(0.9f));
    else
        g.setColour(Theme::periwinkle.withAlpha(0.9f));
    g.drawRoundedRectangle(bounds.reduced(1), 7.0f, 2.0f);
    auto hint = bounds.withHeight(36.0f).withY(bounds.getBottom() - 36.0f).reduced(4.0f, 2.0f);
    if (state_ == State::Menu)
        hint = bounds.withHeight(40.0f).withY(bounds.getBottom() - 40.0f).reduced(3.0f, 2.0f);
    g.setColour(Theme::background.withAlpha(0.94f));
    g.fillRoundedRectangle(hint, 6.0f);
    g.setColour(accent);
    g.setFont(Theme::bodyFont(11.0f, 600));
    g.drawFittedText(message_, hint.toNearestInt(), juce::Justification::centred, 2);
}

} // namespace cartucho::ui
