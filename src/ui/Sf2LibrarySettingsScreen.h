#pragma once

#include "../sf2/Sf2LibraryStore.h"
#include "design/StageComponents.h"
#include <memory>

namespace cartucho {
class AppController;
}
namespace cartucho::ui {
class Sf2LibrarySettingsScreen final : public juce::Component, private juce::ListBoxModel {
  public:
    explicit Sf2LibrarySettingsScreen(AppController &controller);
    void resized() override;
    void paint(juce::Graphics &) override;

  private:
    juce::Component scrollContent_;
    juce::Viewport scrollViewport_;

    int getNumRows() override;
    void selectedRowsChanged(int lastRowSelected) override;
    void paintListBoxItem(int row, juce::Graphics &, int width, int height, bool selected) override;
    void refresh();
    void chooseFile();
    void selectLibrary(int index);
    juce::String categoryName(int program) const;

    sf2::LibraryStore store_;
    AppController &controller_;
    std::vector<sf2::Entry> entries_;
    std::vector<int> visiblePresets_;
    int selectedLibrary_ = -1;
    int selectedPreset_ = -1;
    juce::ComboBox libraries_;
    juce::TextEditor search_;
    juce::ListBox presets_{"Presets SF2", this};
    design::PrimaryButton add_{juce::String::fromUTF8("Adicionar biblioteca")};
    design::PrimaryButton remove_{juce::String::fromUTF8("Remover")};
    design::PrimaryButton preview_{juce::String::fromUTF8("Pré-escuta")};
    design::PrimaryButton playKeyboard_{juce::String::fromUTF8("Tocar no teclado")};
    juce::Label metadata_, status_;
    std::unique_ptr<juce::FileChooser> chooser_;
};
} // namespace cartucho::ui
