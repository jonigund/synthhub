#pragma once
#include "StageComponents.h"
namespace cartucho::ui::design {
class DesignGallery final : public juce::Component {
  public:
    DesignGallery();
    ~DesignGallery() override;
    void paint(juce::Graphics &) override;
    void resized() override;

  private:
    juce::Viewport viewport_;
    class Content;
    std::unique_ptr<Content> content_;
};
} // namespace cartucho::ui::design
