#pragma once
#include "Controls.h"

namespace cartucho::ui::design {

class StatusChip final : public juce::Component {
  public:
    explicit StatusChip(juce::String text, juce::Colour dot = {});
    void setText(juce::String text) {
        text_ = std::move(text);
        repaint();
    }
    void setDot(juce::Colour dot) {
        dot_ = dot;
        repaint();
    }
    void setPill(bool pill) {
        pill_ = pill;
        repaint();
    }
    void paint(juce::Graphics &) override;

  private:
    juce::String text_;
    juce::Colour dot_;
    bool pill_ = true;
};

class SegmentedTabs final : public juce::Component, public Learnable {
  public:
    using Callback = std::function<void(int)>;
    explicit SegmentedTabs(juce::StringArray labels);
    void setSelected(int index);
    int selected() const noexcept { return selected_; }
    void setCallback(Callback cb) { callback_ = std::move(cb); }
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;

  private:
    juce::StringArray labels_;
    int selected_ = 0;
    Callback callback_;
};

class PrimaryButton final : public juce::Component, public Learnable {
  public:
    explicit PrimaryButton(juce::String label);
    void setLabel(juce::String label) {
        label_ = std::move(label);
        repaint();
    }
    void setCallback(std::function<void()> cb) { callback_ = std::move(cb); }
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseEnter(const juce::MouseEvent &) override;
    void mouseExit(const juce::MouseEvent &) override;
    bool keyPressed(const juce::KeyPress &) override;

  private:
    juce::String label_;
    std::function<void()> callback_;
    bool down_ = false, hover_ = false;
};

class SectionCard final : public juce::Component {
  public:
    explicit SectionCard(juce::String title);
    void resized() override;
    void paint(juce::Graphics &) override;
    juce::Component &content() noexcept { return content_; }
    void setIndicatorColour(juce::Colour colour);

  private:
    juce::String title_;
    juce::Colour indicator_;
    juce::Component content_;
};

class PianoKeyboard final : public juce::Component, public Learnable {
  public:
    using Callback = std::function<void(int, bool, float)>;
    explicit PianoKeyboard(int keyCount = 37, int firstMidiNote = 48);
    void setCallback(Callback cb) { callback_ = std::move(cb); }
    void setLed(int note, bool on);
    void setVisibleWhiteRange(int firstWhite, int whiteCount);
    int firstVisibleWhite() const noexcept { return firstVisibleWhite_; }
    int visibleWhiteCount() const noexcept { return visibleWhiteCount_; }
    int whiteKeyCount() const noexcept;
    void pressPointer(int pointerId, int note, float velocity = 1.0f);
    void movePointer(int pointerId, juce::Point<float> position, float velocity = 1.0f);
    void releasePointer(int pointerId);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;

  private:
    int noteAt(juce::Point<float>) const;

  public:
    int noteAtPosition(juce::Point<float> p) const { return noteAt(p); } // teste e acessibilidade

  private:
    bool isBlack(int note) const;
    void changeNote(int note, bool on, float velocity = 1);
    void repaintNote(int note);
    int keyCount_, firstNote_;
    int firstVisibleWhite_ = 0, visibleWhiteCount_ = 10;
    Callback callback_;
    std::array<int, 10> held_{{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1}};
    std::array<uint8_t, 88> noteHolds_{};
    std::array<bool, 128> leds_{};
};

} // namespace cartucho::ui::design
