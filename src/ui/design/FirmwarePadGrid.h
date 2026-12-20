#pragma once

#include "Tokens.h"
#include <functional>
#include <memory>
#include <vector>

namespace cartucho::ui::design {

struct FirmwarePadInfo {
    juce::String id, shortName, name, description, version, license;
    juce::Colour colour;
};

class FirmwarePadGrid final : public juce::Component, private juce::Timer {
  public:
    using SelectCallback = std::function<void(const juce::String &)>;
    FirmwarePadGrid();
    ~FirmwarePadGrid() override;
    void setItems(std::vector<FirmwarePadInfo> items);
    void setActive(const juce::String &id);
    void setSelectCallback(SelectCallback callback) { callback_ = std::move(callback); }
    void setDetailVisible(bool visible) {
        detailVisible_ = visible;
        resized();
    }
    void paint(juce::Graphics &) override;
    void resized() override;

  private:
    class Pad;
    void timerCallback() override;
    void showDetail(size_t index);
    std::vector<FirmwarePadInfo> items_;
    std::vector<std::unique_ptr<Pad>> pads_;
    SelectCallback callback_;
    juce::String active_;
    juce::Label detail_;
    int heldIndex_ = -1;
    uint32_t heldAt_ = 0;
    bool detailVisible_ = true;
};
} // namespace cartucho::ui::design
