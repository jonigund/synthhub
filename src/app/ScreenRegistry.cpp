#include "ScreenRegistry.h"
#include "../ui/AboutScreen.h"
#include "../ui/ConnectScreen.h"
#include "../ui/FirmwarePacksScreen.h"
#include "../ui/FirmwareScreen.h"
#include "../ui/LiveScreen.h"
#include "../ui/MapScreen.h"
#include "../ui/SettingsScreens.h"
#include "../ui/design/DesignGallery.h"
#include "MainWindow.h"

ScreenRegistry::ScreenRegistry(bool enableMidi) {
    registerScreen("main", [this, enableMidi](cartucho::AppController &controller) {
        return std::make_unique<MainComponent>(controller, *this, enableMidi);
    });
    registerScreen("about",
                   [](cartucho::AppController &) { return std::make_unique<cartucho::ui::AboutScreen>(); });
    registerScreen("settings", [](cartucho::AppController &) {
        return std::make_unique<cartucho::ui::SettingsHomeScreen>();
    });
    registerScreen("audio", [](cartucho::AppController &controller) {
        return std::make_unique<cartucho::ui::AudioSettingsScreen>(controller);
    });
    registerScreen("play", [](cartucho::AppController &controller) {
        return std::make_unique<cartucho::ui::FirmwareScreen>(controller);
    });
    registerScreen("firmware", [](cartucho::AppController &controller) {
        return std::make_unique<cartucho::ui::FirmwareScreen>(controller);
    });
#if (JUCE_LINUX && !JUCE_ANDROID) || JUCE_MAC
    registerScreen("firmwares", [](cartucho::AppController &controller) {
        return std::make_unique<cartucho::ui::FirmwarePacksScreen>(controller);
    });
#endif
    registerScreen("live", [](cartucho::AppController &controller) {
        return std::make_unique<cartucho::ui::LiveScreen>(controller.live());
    });
    registerScreen("connect", [](cartucho::AppController &controller) {
        return std::make_unique<cartucho::ui::ConnectScreen>(controller);
    });
    registerScreen("map", [](cartucho::AppController &controller) {
        return std::make_unique<cartucho::ui::MapScreen>(controller);
    });
    registerScreen("design", [](cartucho::AppController &) {
        return std::make_unique<cartucho::ui::design::DesignGallery>();
    });
}

bool ScreenRegistry::registerScreen(const juce::String &name, Factory factory) {
    if (name.isEmpty() || !factory)
        return false;
    return factories_.emplace(name.toStdString(), std::move(factory)).second;
}

std::unique_ptr<juce::Component> ScreenRegistry::create(const juce::String &name,
                                                        cartucho::AppController &controller) const {
    const auto found = factories_.find(name.toStdString());
    return found == factories_.end() ? nullptr : found->second(controller);
}

juce::StringArray ScreenRegistry::names() const {
    juce::StringArray result;
    for (const auto &[name, factory] : factories_) {
        juce::ignoreUnused(factory);
        result.add(name);
    }
    return result;
}
