#pragma once
#include "AppController.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <memory>
#include <string>

class ScreenRegistry final {
  public:
    using Factory = std::function<std::unique_ptr<juce::Component>(cartucho::AppController &)>;

    explicit ScreenRegistry(bool enableMidi = false);
    bool registerScreen(const juce::String &name, Factory factory);
    std::unique_ptr<juce::Component> create(const juce::String &name,
                                            cartucho::AppController &controller) const;
    juce::StringArray names() const;

  private:
    std::map<std::string, Factory> factories_;
};
