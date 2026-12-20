#pragma once
#include "../audio/AudioEngine.h"
#include "../ui/CartuchoLookAndFeel.h"
#include "../ui/IntroAnimation.h"
#include "../ui/Layout.h"
#include "../ui/Theme.h"
#include "AppController.h"
#include "ScreenRegistry.h"
#include <array>
#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>
#include <vector>

class MainWindow final : public juce::DocumentWindow {
  public:
    MainWindow(const juce::String &title, std::unique_ptr<juce::Component> content, int width, int height);
    void closeButtonPressed() override;
};

class MainComponent final : public juce::Component, private juce::Timer {
  public:
    MainComponent(cartucho::AppController &controller, ScreenRegistry &screens,
                  const juce::String &initialScreen, bool enableHardware = true);
    MainComponent(cartucho::AppController &controller, ScreenRegistry &screens, bool enableHardware);
    ~MainComponent() override;
    // Abertura por cima da tela já pronta; o áudio e o MIDI funcionam desde o começo.
    void playIntro();
    void paint(juce::Graphics &graphics) override;
    void resized() override;

  private:
    cartucho::ui::CartuchoLookAndFeel lookAndFeel_;
    cartucho::AppController &controller_;
    ScreenRegistry &screens_;
    std::vector<std::unique_ptr<juce::TextButton>> navigationButtons_;
    juce::Component compactNavigation_;
    std::array<std::unique_ptr<juce::TextButton>, 4> compactDestinations_;
    juce::Label audioStatus_;
    juce::TextButton retryAudio_;
    std::unique_ptr<juce::Component> currentScreen_;
    std::unique_ptr<cartucho::ui::IntroAnimation> intro_;
    juce::String currentScreenName_;
    void showScreen(const juce::String &name);
    void tryStartAudio();
    void timerCallback() override;
};
