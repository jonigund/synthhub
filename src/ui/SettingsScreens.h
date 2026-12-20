#pragma once

#include "../app/AppController.h"
#include "design/Controls.h"
#include "design/StageComponents.h"
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace cartucho::ui {

class SettingsHomeScreen final : public juce::Component {
  public:
    using OpenCallback = std::function<void(const juce::String &)>;
    SettingsHomeScreen();
    ~SettingsHomeScreen() override;
    void setOpenCallback(OpenCallback callback) { open_ = std::move(callback); }
    void setBackCallback(std::function<void()> callback) { back_.setCallback(std::move(callback)); }
    void resized() override;
    void paint(juce::Graphics &) override;

  private:
    struct Card;
    juce::Label title_, subtitle_;
    design::PrimaryButton back_{juce::String::fromUTF8("‹  Palco")};
    juce::Viewport viewport_;
    juce::Component content_;
    OpenCallback open_;
    std::vector<std::unique_ptr<Card>> cards_;
    bool compactLayout_ = false;
};

class SettingsDetailScreen final : public juce::Component {
  public:
    SettingsDetailScreen(juce::String title, std::unique_ptr<juce::Component> screen,
                         std::function<void()> back);
    void resized() override;
    void paint(juce::Graphics &) override;

  private:
    std::unique_ptr<juce::Component> screen_;
    design::PrimaryButton back_{juce::String::fromUTF8("‹  Ajustes")};
    juce::Label title_;
};

class AudioSettingsScreen final : public juce::Component, private juce::Timer {
  public:
    explicit AudioSettingsScreen(AppController &controller);
    void resized() override;
    void paint(juce::Graphics &) override;

  private:
    juce::Component scrollContent_;
    juce::Viewport scrollViewport_;

    void refresh();
    void timerCallback() override { refresh(); }
    AppController &controller_;
    juce::Label outputLabel_, rateLabel_, bufferLabel_, latency_, warning_, status_;
    juce::ComboBox output_, rate_;
    juce::StringArray outputNames_;
    design::SegmentedTabs buffers_{{"64", "128", "256", "512"}};
    design::PrimaryButton startAudio_{juce::String::fromUTF8("Iniciar áudio")};
    juce::Colour outputIndicator_;
};

} // namespace cartucho::ui
