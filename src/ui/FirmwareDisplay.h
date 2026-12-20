#pragma once

#include "../app/AppController.h"
#include "Theme.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace cartucho::ui {

class FirmwareDisplay final : public juce::Component, private juce::Timer {
  public:
    explicit FirmwareDisplay(AppController &controller, int slot = 1);
    void paint(juce::Graphics &g) override;
    void resized() override;
    void setCompactStyle(bool compact);
    const juce::Image &imageForTesting() const noexcept { return image_; }
    static juce::Colour decodeRgb565(uint16_t pixel) noexcept;
    static void copyPixels(const Framebuffer &framebuffer, juce::Image &image);
    // Gestos no display: deslizar para os lados (delta -1/+1) e tocar. Sem callback, o display ignora o
    // toque.
    std::function<void(int delta)> onSwipe;
    std::function<void()> onTap;
    void mouseUp(const juce::MouseEvent &e) override;

  private:
    void timerCallback() override;
    void updateScaledImage(bool force = false);
    AppController &controller_;
    int slot_;
    juce::Image image_{juce::Image::RGB, Framebuffer::kWidth, Framebuffer::kHeight, true};
    juce::Image scaledImage_;
    int scaledSize_ = 0;
    Framebuffer lastFramebuffer_{};
    bool hasDisplay_ = false;
    bool hasFrame_ = false;
    bool compactStyle_ = false;
};

} // namespace cartucho::ui
