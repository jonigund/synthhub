#pragma once

#include "../app/AppController.h"
#include "design/StageComponents.h"
#include <memory>
#include <vector>

namespace cartucho::ui {

class MapScreen final : public juce::Component, private juce::Timer {
  public:
    explicit MapScreen(AppController &controller);
    void paint(juce::Graphics &) override;
    void resized() override;

  private:
    struct Row {
        juce::String target;
        juce::Label name, message;
        juce::TextButton edit{juce::String::fromUTF8("Editar")};
        juce::TextButton erase{juce::String::fromUTF8("Remover")};
    };
    void timerCallback() override;
    void rebuild();
    AppController &controller_;
    juce::Viewport viewport_;
    juce::Component content_;
    juce::Label title_, help_, count_, empty_;
    design::PrimaryButton reset_{juce::String::fromUTF8("Restaurar mapeamento de fábrica")};
    std::vector<std::unique_ptr<Row>> rows_;
    juce::String signature_, firmwareId_;
    uint16_t deviceIndex_ = 0;
};

} // namespace cartucho::ui
