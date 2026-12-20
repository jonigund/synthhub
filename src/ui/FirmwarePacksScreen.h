#pragma once

#include "../app/AppController.h"
#include "design/StageComponents.h"
#include <memory>

namespace cartucho::ui {

// Ajustes > Firmwares (desktop): lista os instalados, adiciona pacotes .shfw (botão ou arrastar) e remove.
class FirmwarePacksScreen final : public juce::Component,
                                  public juce::FileDragAndDropTarget,
                                  private juce::ListBoxModel {
  public:
    explicit FirmwarePacksScreen(AppController &controller);
    void resized() override;
    void paint(juce::Graphics &) override;
    bool isInterestedInFileDrag(const juce::StringArray &files) override;
    void filesDropped(const juce::StringArray &files, int x, int y) override;

    void addPack(const juce::File &file); // mesmo caminho do botão e do arrastar
    juce::String statusText() const { return status_.getText(); }

  private:
    int getNumRows() override { return static_cast<int>(entries_.size()); }
    void paintListBoxItem(int row, juce::Graphics &, int width, int height, bool selected) override;
    void selectedRowsChanged(int row) override;
    void refresh();
    void install(const juce::File &file, bool allowDowngrade);
    void chooseFile();
    void confirmRemoval();

    AppController &controller_;
    std::vector<AppController::FirmwareEntry> entries_;
    juce::ListBox list_{"Firmwares", this};
    juce::Label details_, status_;
    design::PrimaryButton add_{juce::String::fromUTF8("Adicionar firmware…")};
    design::PrimaryButton remove_{juce::String::fromUTF8("Remover")};
    std::unique_ptr<juce::FileChooser> chooser_;
};

} // namespace cartucho::ui
