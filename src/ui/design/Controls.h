#pragma once
#include "../LearnableControl.h"
#include "Tokens.h"
#include <functional>

namespace cartucho::ui::design {

class Learnable : private juce::Timer {
  public:
    virtual ~Learnable() = default;
    void setMappingTarget(juce::String id) { mappingTarget_ = std::move(id); }
    const juce::String &mappingTarget() const noexcept { return mappingTarget_; }
    void setLearnHooks(LearnableControl::Hooks hooks) { learn_.setHooks(std::move(hooks)); }
    // true: o toque só fechou/cancelou o aprendizado ou escolheu no menu; o controle não deve agir.
    bool pointerDownForLearn(uint32_t nowMs, juce::String target = {}) {
        float xFraction = -1.0f;
        auto *component = dynamic_cast<juce::Component *>(this);
        if (component != nullptr && component->getWidth() > 0)
            xFraction = static_cast<float>(component->getMouseXYRelative().x) /
                        static_cast<float>(component->getWidth());
        const bool consumed =
            learn_.pointerDown(target.isNotEmpty() ? std::move(target) : mappingTarget_, nowMs, xFraction);
        if (component != nullptr)
            component->repaint();
        if (learn_.state() != LearnableControl::State::Idle)
            startTimerHz(30);
        return consumed;
    }
    void pointerMovedForLearn(float distance) {
        if (distance > 6.0f)
            learn_.pointerMoved();
    }
    bool pointerUpForLearn() {
        learn_.tick(juce::Time::getMillisecondCounter());
        const bool consume = learn_.state() != LearnableControl::State::Holding;
        learn_.pointerUp();
        if (learn_.state() == LearnableControl::State::Idle)
            stopTimer();
        if (auto *component = dynamic_cast<juce::Component *>(this))
            component->repaint();
        return consume;
    }
    void tickLearn(uint32_t nowMs) {
        const auto previousState = learn_.state();
        learn_.tick(nowMs);
        if (learn_.isLearning() && learn_.isMapped())
            learn_.setResult(true);
        else if (learn_.isLearning()) {
            const auto error = learn_.error();
            if (error.isNotEmpty())
                learn_.setResult(false, error);
        }
        // O timer segue até voltar ao normal: os avisos e o menu fecham sozinhos pelo tempo.
        if (learn_.state() == LearnableControl::State::Idle)
            stopTimer();
        if (previousState != learn_.state())
            if (auto *component = dynamic_cast<juce::Component *>(this))
                component->repaint();
    }
    void cancelLearn() { learn_.cancel(); }
    bool isLearning() const noexcept { return learn_.isLearning(); }
    bool consumeClick() const noexcept { return learn_.state() != LearnableControl::State::Holding; }

  protected:
    juce::String mappingTarget_;
    LearnableControl learn_;

  private:
    void timerCallback() override { tickLearn(juce::Time::getMillisecondCounter()); }
};

class Fader final : public juce::Component, public Learnable {
  public:
    using Callback = std::function<void(float)>;
    Fader(juce::String label, juce::Colour colour, float value = 0.75f, float defaultValue = 0.75f);
    void setValue(float value, juce::NotificationType notify = juce::dontSendNotification);
    float value() const noexcept { return value_; }
    void setCompactStyle(bool compact) {
        if (compactStyle_ != compact) {
            compactStyle_ = compact;
            repaint();
        }
    }
    void setResetOnRelease(bool reset) noexcept { resetOnRelease_ = reset; }
    // Desenha como roda de pitch/modulação (cilindro estriado) em vez de fader.
    void setWheelStyle(bool wheel) {
        wheel_ = wheel;
        repaint();
    }
    void setCallback(Callback callback) { callback_ = std::move(callback); }
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseEnter(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    void focusGained(juce::Component::FocusChangeType) override;
    void focusLost(juce::Component::FocusChangeType) override;
    bool keyPressed(const juce::KeyPress &) override;

  private:
    void setFromY(float y, bool fine);
    juce::String label_;
    juce::Colour colour_;
    float value_, defaultValue_;
    Callback callback_;
    bool dragging_ = false, hover_ = false, focused_ = false, resetOnRelease_ = false, wheel_ = false;
    bool compactStyle_ = false;
};

class Knob final : public juce::Component, public Learnable {
  public:
    using Callback = std::function<void(float)>;
    Knob(juce::String label, juce::Colour colour, float value = 0.5f, bool relative = false);
    void setCallback(Callback callback) { callback_ = std::move(callback); }
    void setValue(float value, juce::NotificationType notify = juce::sendNotification);
    float value() const noexcept { return value_; }
    void setCompactStyle(bool compact) {
        if (compactStyle_ != compact) {
            compactStyle_ = compact;
            repaint();
        }
    }
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
    void mouseEnter(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    bool keyPressed(const juce::KeyPress &) override;

  private:
    void change(float delta);
    juce::String label_;
    juce::Colour colour_;
    float value_, defaultValue_;
    bool relative_;
    Callback callback_;
    float lastY_ = 0;
    bool dragging_ = false, hover_ = false, compactStyle_ = false;
};

class Pad final : public juce::Component, public Learnable {
  public:
    using Callback = std::function<void(float)>;
    Pad(juce::String label, juce::Colour colour);
    void setCallback(Callback callback) { callback_ = std::move(callback); }
    void setActive(bool active);
    void setLedColour(juce::Colour colour);
    juce::Colour labelColour() const;
    void setCompactStyle(bool compact) {
        if (compactStyle_ != compact) {
            compactStyle_ = compact;
            repaint();
        }
    }
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseEnter(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;

  private:
    juce::String label_;
    juce::Colour colour_;
    Callback callback_;
    bool active_ = false, pressed_ = false, hover_ = false, compactStyle_ = false;
    juce::Colour idle_;  // cor da luz de espera (quando o firmware não acende o pad)
    bool ledOn_ = false; // o firmware está acendendo este pad
};

class LedButton final : public juce::Component, public Learnable {
  public:
    enum class Led { Off, Dim, On };
    using Callback = std::function<void(bool)>;
    explicit LedButton(juce::String label, juce::Colour colour = Tokens::sine);
    void setLed(Led led);
    void setCompactStyle(bool compact) {
        if (compactStyle_ != compact) {
            compactStyle_ = compact;
            repaint();
        }
    }
    Led led() const noexcept { return led_; }
    void setCallback(Callback callback) { callback_ = std::move(callback); }
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseEnter(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    bool keyPressed(const juce::KeyPress &) override;

  private:
    void toggle();
    juce::String label_;
    juce::Colour colour_;
    Led led_ = Led::Off;
    Callback callback_;
    bool pressed_ = false, hover_ = false, compactStyle_ = false;
};

} // namespace cartucho::ui::design
