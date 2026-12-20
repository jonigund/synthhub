#pragma once

#include "../app/AppController.h"
#include "Layout.h"
#include "Theme.h"
#include "VelocityCurvePanel.h"
#include "design/StageComponents.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

namespace cartucho::ui {

class ConnectScreen final : public juce::Component, private juce::Timer {
  public:
    explicit ConnectScreen(AppController &controller);
    void paint(juce::Graphics &g) override;
    void resized() override;

  private:
    struct DeviceRow final : juce::Component {
        DeviceRow() { addChildComponent(choose); }
        void paint(juce::Graphics &g) override;
        void resized() override;
        juce::String name, profile, id;
        bool connected = false, smk37 = false, active = true, several = false, compact = false;
        juce::TextButton choose;
    };
    void timerCallback() override;
    void refresh();
    AppController &controller_;
    juce::Viewport viewport_;
    juce::Component content_;
    juce::Label title_, description_, count_, status_, unsupported_, bluetoothStatus_;
    juce::TextButton bluetooth_{"Parear Bluetooth MIDI"};
    juce::String temporaryStatus_;
    juce::uint32 temporaryStatusUntil_ = 0;
    std::vector<std::unique_ptr<DeviceRow>> deviceRows_;
    std::vector<std::unique_ptr<design::StatusChip>> transportChips_;
    std::unique_ptr<VelocityCurvePanel> velocity_;
};

} // namespace cartucho::ui
