#include "MainWindow.h"
#include "../ui/Brand.h"
#include "../ui/FirmwareScreen.h"
#include "../ui/LiveScreen.h"
#include "../ui/SettingsScreens.h"

namespace {
juce::String utf8(const char *text) { return juce::String::fromUTF8(text); }
juce::String screenLabel(const juce::String &name) {
    if (name == "play")
        return utf8("Firmware");
    if (name == "connect")
        return utf8("Conexão");
    if (name == "map")
        return utf8("Mapear");
    if (name == "about")
        return utf8("Sobre");
    if (name == "settings")
        return utf8("Ajustes");
    if (name == "firmwares")
        return utf8("Firmwares");
    if (name == "audio")
        return utf8("Áudio");
    return name;
}
} // namespace

MainComponent::MainComponent(cartucho::AppController &controller, ScreenRegistry &screens,
                             const juce::String &initialScreen, bool enableHardware)
    : controller_(controller), screens_(screens) {
    setOpaque(true);
    setLookAndFeel(&lookAndFeel_);
    audioStatus_.setFont(cartucho::ui::Theme::bodyFont(13.0f));
    audioStatus_.setColour(juce::Label::textColourId, cartucho::ui::Theme::warning);
    addAndMakeVisible(audioStatus_);
    retryAudio_.onClick = [this] { tryStartAudio(); };
    retryAudio_.setButtonText(utf8("Tentar áudio novamente"));
    addAndMakeVisible(retryAudio_);
    compactNavigation_.setOpaque(false);
    const std::array<juce::String, 4> labels{juce::String::fromUTF8("\xe2\x99\xaa\nTocar"),
                                             juce::String::fromUTF8("\xe2\x8c\x96\nMapa"),
                                             juce::String::fromUTF8("\xe2\x87\x84\nConex\xc3\xa3o"),
                                             juce::String::fromUTF8("\xe2\x9a\x99\nAjustes")};
    constexpr std::array<const char *, 4> screensForDestination{"firmware", "map", "connect", "settings"};
    for (size_t i = 0; i < compactDestinations_.size(); ++i) {
        auto button = std::make_unique<juce::TextButton>(labels[i]);
        button->setComponentID(screensForDestination[i]);
        button->setClickingTogglesState(false);
        button->setColour(juce::TextButton::buttonColourId, cartucho::ui::Theme::background);
        button->setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2b2d33));
        button->setColour(juce::TextButton::textColourOffId, cartucho::ui::Theme::textSecondary);
        button->setColour(juce::TextButton::textColourOnId, cartucho::ui::Theme::text);
        button->onClick = [this, screen = juce::String(screensForDestination[i])] { showScreen(screen); };
        compactNavigation_.addAndMakeVisible(*button);
        compactDestinations_[i] = std::move(button);
    }
    addChildComponent(compactNavigation_);
    audioStatus_.setVisible(false);
    retryAudio_.setVisible(false);
    showScreen(initialScreen);
    if (!currentScreen_)
        showScreen("firmware");
    if (enableHardware)
        tryStartAudio();
    startTimerHz(30);
}

void MainComponent::tryStartAudio() {
    if (controller_.startAudio()) {
        audioStatus_.setVisible(false);
        retryAudio_.setVisible(false);
    } else {
        audioStatus_.setText(utf8("Não foi possível iniciar o áudio. Verifique a saída de som."),
                             juce::dontSendNotification);
        audioStatus_.setColour(juce::Label::textColourId, cartucho::ui::Theme::warning);
        audioStatus_.setVisible(true);
        retryAudio_.setVisible(true);
    }
    resized();
}

MainComponent::MainComponent(cartucho::AppController &controller, ScreenRegistry &screens,
                             bool enableHardware)
    : MainComponent(controller, screens, "firmware", enableHardware) {}

void MainComponent::playIntro() {
    intro_ = std::make_unique<cartucho::ui::IntroAnimation>(
        *this, [safe = juce::Component::SafePointer<MainComponent>(this)] {
            if (safe != nullptr)
                safe->intro_.reset();
        });
    addAndMakeVisible(*intro_);
    resized();
}

MainComponent::~MainComponent() {
    stopTimer();
    setLookAndFeel(nullptr);
    currentScreen_.reset();
}

void MainComponent::showScreen(const juce::String &name) {
    if (currentScreen_ && currentScreenName_ == name)
        return;
    auto next = screens_.create(name, controller_);
    if (!next)
        return;
    if (auto *firmware = dynamic_cast<cartucho::ui::FirmwareScreen *>(next.get())) {
        firmware->setOpenLiveCallback([safe = juce::Component::SafePointer<MainComponent>(this)] {
            juce::MessageManager::callAsync([safe] {
                if (safe != nullptr)
                    safe->showScreen("live");
            });
        });
    }
    if (auto *live = dynamic_cast<cartucho::ui::LiveScreen *>(next.get())) {
        live->setBackCallback([safe = juce::Component::SafePointer<MainComponent>(this)] {
            juce::MessageManager::callAsync([safe] {
                if (safe != nullptr)
                    safe->showScreen("firmware");
            });
        });
    }
    if (auto *settings = dynamic_cast<cartucho::ui::SettingsHomeScreen *>(next.get())) {
        settings->setOpenCallback(
            [safe = juce::Component::SafePointer<MainComponent>(this)](const juce::String &target) {
                juce::MessageManager::callAsync([safe, target] {
                    if (safe != nullptr)
                        safe->showScreen(target);
                });
            });
        settings->setBackCallback([safe = juce::Component::SafePointer<MainComponent>(this)] {
            juce::MessageManager::callAsync([safe] {
                if (safe != nullptr)
                    safe->showScreen("firmware");
            });
        });
    }
    const bool compact = cartucho::ui::Layout::isTouchDevice() ||
                         (getWidth() > 0 && getWidth() < cartucho::ui::Layout::mobileBreakpoint);
    if (name != "settings" && name != "play" && name != "firmware" && name != "live" && name != "design" &&
        !compact) {
        next = std::make_unique<cartucho::ui::SettingsDetailScreen>(
            screenLabel(name), std::move(next), [safe = juce::Component::SafePointer<MainComponent>(this)] {
                juce::MessageManager::callAsync([safe] {
                    if (safe != nullptr)
                        safe->showScreen("settings");
                });
            });
    }
    if (currentScreen_)
        removeChildComponent(currentScreen_.get());
    currentScreen_ = std::move(next);
    currentScreenName_ = name;
    addAndMakeVisible(*currentScreen_);
    for (size_t i = 0; i < compactDestinations_.size(); ++i) {
        const bool selected = compactDestinations_[i]->getComponentID() == name ||
                              ((name == "play" || name == "live") && i == 0);
        compactDestinations_[i]->setToggleState(selected, juce::dontSendNotification);
    }
    resized();
}

void MainComponent::timerCallback() {
    const auto state = controller_.state();
    if (state.cpu > 0.0f)
        audioStatus_.setTooltip("CPU " + juce::String(state.cpu * 100.0f, 1) + "%");
}

void MainComponent::paint(juce::Graphics &graphics) { graphics.fillAll(cartucho::ui::Theme::background); }

void MainComponent::resized() {
    auto bounds = getLocalBounds();
#if JUCE_ANDROID
    if (const auto *display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        // O JUCE desenha atrás da barra de status; há aparelhos que informam recuo zero, daí o mínimo.
        bounds = bounds.withTrimmedTop(juce::jmax(36, display->safeAreaInsets.getTop()))
                     .withTrimmedBottom(display->safeAreaInsets.getBottom())
                     .withTrimmedLeft(display->safeAreaInsets.getLeft())
                     .withTrimmedRight(display->safeAreaInsets.getRight());
#endif
    const auto formFactor = cartucho::ui::Layout::formFactorFor(bounds.getWidth(), bounds.getHeight());
    const bool compact = formFactor != cartucho::ui::FormFactor::Desktop;
    compactNavigation_.setVisible(compact);
    if (compact) {
        if (formFactor == cartucho::ui::FormFactor::CompactPortrait) {
            const int navHeight = 64;
            auto nav = bounds.removeFromBottom(navHeight);
            compactNavigation_.setBounds(nav);
            const int itemWidth = nav.getWidth() / static_cast<int>(compactDestinations_.size());
            for (size_t i = 0; i < compactDestinations_.size(); ++i)
                compactDestinations_[i]->setBounds(static_cast<int>(i) * itemWidth, 0, itemWidth,
                                                   nav.getHeight());
        } else {
            const int navWidth = 72;
            auto nav = bounds.removeFromLeft(navWidth);
            compactNavigation_.setBounds(nav);
            const int itemHeight = nav.getHeight() / static_cast<int>(compactDestinations_.size());
            for (size_t i = 0; i < compactDestinations_.size(); ++i)
                compactDestinations_[i]->setBounds(0, static_cast<int>(i) * itemHeight, nav.getWidth(),
                                                   itemHeight);
        }
    }
    if (audioStatus_.isVisible()) {
        audioStatus_.setBounds(bounds.removeFromTop(28));
        retryAudio_.setBounds(bounds.removeFromTop(34).withSizeKeepingCentre(200, 30));
    }
    if (currentScreen_)
        currentScreen_->setBounds(bounds);
    if (compact)
        compactNavigation_.toFront(false);
    if (intro_) {
        intro_->setBounds(getLocalBounds());
        intro_->toFront(false);
    }
}

MainWindow::MainWindow(const juce::String &title, std::unique_ptr<juce::Component> content, int width,
                       int height)
    : DocumentWindow(title, cartucho::ui::Theme::background, allButtons) {
#if JUCE_ANDROID
    setUsingNativeTitleBar(false);
    setTitleBarHeight(0);
    setFullScreen(true);
#else
    setUsingNativeTitleBar(true);
#endif
    setIcon(cartucho::ui::brand::appIcon());
    setContentOwned(content.release(), false);
#if !JUCE_ANDROID
    setContentComponentSize(width, height);
#else
    juce::ignoreUnused(width, height);
#endif
    setVisible(true);
    if (auto *peer = getPeer())
        peer->setIcon(cartucho::ui::brand::appIcon()); // ícone na barra de tarefas (Linux)
}

void MainWindow::closeButtonPressed() { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
