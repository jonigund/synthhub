#include "FirmwarePacksScreen.h"
#include "design/ConfirmDialog.h"
#include "design/Tokens.h"

namespace cartucho::ui {
FirmwarePacksScreen::FirmwarePacksScreen(AppController &controller) : controller_(controller) {
    addAndMakeVisible(list_);
    addAndMakeVisible(details_);
    addAndMakeVisible(status_);
    addAndMakeVisible(add_);
    addAndMakeVisible(remove_);
    list_.setRowHeight(48);
    list_.setColour(juce::ListBox::backgroundColourId, design::Tokens::graphite);
    for (auto *label : {&details_, &status_}) {
        label->setFont(design::Tokens::bodyFont(13));
        label->setColour(juce::Label::textColourId, design::Tokens::textSecondary);
    }
    details_.setJustificationType(juce::Justification::topLeft);
    status_.setColour(juce::Label::textColourId, design::Tokens::warning);
    add_.setCallback([this] { chooseFile(); });
    remove_.setCallback([this] { confirmRemoval(); });
    add_.setEnabled(controller_.packsConfigured());
    if (!controller_.packsConfigured())
        status_.setText(
            juce::String::fromUTF8("Este app não tem chave de pacotes: não é possível adicionar firmwares."),
            juce::dontSendNotification);
    refresh();
}

void FirmwarePacksScreen::refresh() {
    entries_ = controller_.firmwareEntries();
    list_.deselectAllRows();
    list_.updateContent();
    list_.repaint();
    selectedRowsChanged(-1);
}

void FirmwarePacksScreen::selectedRowsChanged(int row) {
    const bool valid = row >= 0 && row < static_cast<int>(entries_.size());
    remove_.setEnabled(valid && entries_[static_cast<size_t>(row)].packaged);
    if (!valid) {
        details_.setText(
            juce::String::fromUTF8(
                "Selecione um firmware. Para adicionar, use o botão ou arraste um arquivo .shfw."),
            juce::dontSendNotification);
        return;
    }
    const auto &e = entries_[static_cast<size_t>(row)];
    auto info = e.name + " " + e.version + juce::String::fromUTF8("\nLicença: ") + e.license;
    info += e.commercialUse ? juce::String::fromUTF8("\nUso comercial: permitido pela licença")
                            : juce::String::fromUTF8("\nUso comercial: NÃO permitido");
    if (!e.packaged)
        info += juce::String::fromUTF8("\nVem com o app; não pode ser removido.");
    else
        info += juce::String::fromUTF8("\nCódigo-fonte: ") +
                (e.sourceUrl.isEmpty() ? juce::String::fromUTF8("não informado") : e.sourceUrl);
    details_.setText(info, juce::dontSendNotification);
}

void FirmwarePacksScreen::paintListBoxItem(int row, juce::Graphics &g, int width, int height, bool selected) {
    if (row < 0 || row >= static_cast<int>(entries_.size()))
        return;
    const auto &e = entries_[static_cast<size_t>(row)];
    if (selected)
        g.fillAll(design::Tokens::surfaceRaised);
    g.setColour(design::Tokens::text);
    g.setFont(design::Tokens::bodyFont(15, 600));
    g.drawText(e.name, 12, 4, width - 24, 22, juce::Justification::centredLeft, true);
    g.setColour(design::Tokens::textSecondary);
    g.setFont(design::Tokens::bodyFont(12));
    auto line = "v" + e.version + juce::String::fromUTF8(" · ") + e.license + juce::String::fromUTF8(" · ") +
                (e.packaged ? juce::String::fromUTF8("Pacote") : juce::String::fromUTF8("Embutido"));
    if (e.active)
        line += juce::String::fromUTF8(" · em uso");
    g.drawText(line, 12, 26, width - 24, 18, juce::Justification::centredLeft, true);
    g.setColour(design::Tokens::border);
    g.drawHorizontalLine(height - 1, 8.0f, static_cast<float>(width - 8));
}

void FirmwarePacksScreen::install(const juce::File &file, bool allowDowngrade) {
    const auto result = controller_.installFirmwarePack(file, allowDowngrade);
    status_.setText(result.wasOk() ? juce::String::fromUTF8(
                                         "Firmware instalado. Se ele estava em uso, a versão nova vale na "
                                         "próxima troca.")
                                   : result.getErrorMessage(),
                    juce::dontSendNotification);
    refresh();
}

void FirmwarePacksScreen::addPack(const juce::File &file) {
    if (!controller_.firmwarePackIsDowngrade(file)) {
        install(file, false);
        return;
    }
    design::ConfirmDialog::show(
        this, juce::String::fromUTF8("Versão mais antiga"),
        juce::String::fromUTF8("Este pacote é mais antigo que o instalado. Instalar assim mesmo?"),
        juce::String::fromUTF8("Instalar"), [safe = juce::Component::SafePointer(this), file] {
            if (safe != nullptr)
                safe->install(file, true);
        });
}

bool FirmwarePacksScreen::isInterestedInFileDrag(const juce::StringArray &files) {
    return controller_.packsConfigured() && files.size() == 1 && files[0].endsWithIgnoreCase(".shfw");
}

void FirmwarePacksScreen::filesDropped(const juce::StringArray &files, int, int) {
    if (isInterestedInFileDrag(files))
        addPack(juce::File(files[0]));
}

void FirmwarePacksScreen::chooseFile() {
    chooser_ = std::make_unique<juce::FileChooser>(juce::String::fromUTF8("Adicionar firmware"), juce::File{},
                                                   "*.shfw");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer(this)](const juce::FileChooser &fc) {
                              if (safe != nullptr && fc.getResult().existsAsFile())
                                  safe->addPack(fc.getResult());
                          });
}

void FirmwarePacksScreen::confirmRemoval() {
    const int row = list_.getSelectedRow();
    if (row < 0 || row >= static_cast<int>(entries_.size()) || !entries_[static_cast<size_t>(row)].packaged)
        return;
    const auto id = entries_[static_cast<size_t>(row)].id;
    design::ConfirmDialog::show(
        this, juce::String::fromUTF8("Remover firmware"),
        juce::String::fromUTF8("Remover este pacote do app? Os ajustes salvos são mantidos."),
        juce::String::fromUTF8("Remover"), [safe = juce::Component::SafePointer(this), id] {
            if (safe == nullptr)
                return;
            const auto result = safe->controller_.removeFirmwarePack(id);
            safe->status_.setText(result.wasOk() ? juce::String::fromUTF8("Firmware removido.")
                                                 : result.getErrorMessage(),
                                  juce::dontSendNotification);
            safe->refresh();
        });
}

void FirmwarePacksScreen::paint(juce::Graphics &g) { g.fillAll(design::Tokens::background); }

void FirmwarePacksScreen::resized() {
    auto area = getLocalBounds().reduced(24, 16);
    auto actions = area.removeFromBottom(44);
    add_.setBounds(actions.removeFromLeft(juce::jmin(220, actions.getWidth() / 2 - 4)));
    actions.removeFromLeft(8);
    remove_.setBounds(actions.removeFromLeft(juce::jmin(130, actions.getWidth())));
    area.removeFromBottom(8);
    status_.setBounds(area.removeFromBottom(40));
    details_.setBounds(area.removeFromBottom(100));
    area.removeFromBottom(8);
    list_.setBounds(area);
}

} // namespace cartucho::ui
