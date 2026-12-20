#include "Sf2LibrarySettingsScreen.h"
#include "../app/AppController.h"
#include "../core/AppDataFolder.h"
#include "Layout.h"
#include "design/ConfirmDialog.h"
#include "design/Tokens.h"

namespace cartucho::ui {
namespace {
juce::String text(const char *s) { return juce::String::fromUTF8(s); }
juce::File appFolder() {
    return cartucho::appDataFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory));
}
} // namespace

Sf2LibrarySettingsScreen::Sf2LibrarySettingsScreen(AppController &controller)
    : store_(appFolder()), controller_(controller) {
    for (auto *component :
         {static_cast<juce::Component *>(&libraries_), static_cast<juce::Component *>(&search_),
          static_cast<juce::Component *>(&presets_), static_cast<juce::Component *>(&add_),
          static_cast<juce::Component *>(&remove_), static_cast<juce::Component *>(&preview_),
          static_cast<juce::Component *>(&playKeyboard_), static_cast<juce::Component *>(&metadata_),
          static_cast<juce::Component *>(&status_)})
        addAndMakeVisible(component);
    libraries_.setColour(juce::ComboBox::backgroundColourId, design::Tokens::graphiteMid);
    libraries_.setColour(juce::ComboBox::textColourId, design::Tokens::chrome);
    libraries_.setColour(juce::ComboBox::outlineColourId, design::Tokens::chrome.withAlpha(.16f));
    libraries_.setColour(juce::ComboBox::arrowColourId, design::Tokens::led);
    libraries_.onChange = [this] { selectLibrary(libraries_.getSelectedId() - 1); };
    search_.setTextToShowWhenEmpty(juce::String::fromUTF8("Buscar preset…"), design::Tokens::textMuted);
    search_.setColour(juce::TextEditor::backgroundColourId, design::Tokens::graphiteMid);
    search_.setColour(juce::TextEditor::textColourId, design::Tokens::chrome);
    search_.setColour(juce::TextEditor::outlineColourId, design::Tokens::chrome.withAlpha(.16f));
    search_.onTextChange = [this] {
        visiblePresets_.clear();
        if (selectedLibrary_ >= 0 && selectedLibrary_ < static_cast<int>(entries_.size())) {
            const auto query = search_.getText().trim().toLowerCase();
            const auto &presets = entries_[static_cast<size_t>(selectedLibrary_)].presets;
            for (int i = 0; i < static_cast<int>(presets.size()); ++i)
                if (query.isEmpty() || presets[static_cast<size_t>(i)].name.toLowerCase().contains(query))
                    visiblePresets_.push_back(i);
        }
        presets_.updateContent();
        presets_.repaint();
    };
    presets_.setRowHeight(34);
    presets_.setColour(juce::ListBox::backgroundColourId, design::Tokens::graphite);
    add_.setCallback([this] { chooseFile(); });
    remove_.setCallback([this] {
        if (selectedLibrary_ < 0 || selectedLibrary_ >= static_cast<int>(entries_.size()))
            return;
        const auto file = entries_[static_cast<size_t>(selectedLibrary_)].file;
        design::ConfirmDialog::show(this, text("Remover biblioteca"),
                                    text("Remover esta biblioteca SF2 da pasta do aplicativo?"),
                                    text("Remover"), [this, file] {
                                        juce::String error;
                                        if (!store_.remove(file, error))
                                            status_.setText(error, juce::dontSendNotification);
                                        else
                                            controller_.clearSoundFont();
                                        refresh();
                                    });
    });
    preview_.setCallback([this] {
        if (selectedLibrary_ < 0 || selectedPreset_ < 0) {
            status_.setText(juce::String::fromUTF8("Selecione um preset para pré-escutar."),
                            juce::dontSendNotification);
            return;
        }
        const auto &entry = entries_[static_cast<size_t>(selectedLibrary_)];
        const auto &preset = entry.presets[static_cast<size_t>(selectedPreset_)];
        if (!controller_.previewSoundFont(entry.file, preset.bank, preset.program, 60, 96))
            status_.setText(juce::String::fromUTF8("Não foi possível iniciar a pré-escuta."),
                            juce::dontSendNotification);
        else
            status_.setText(juce::String::fromUTF8("Carregando preset para pré-escuta…"),
                            juce::dontSendNotification);
    });
    playKeyboard_.setCallback([this] {
        if (selectedLibrary_ < 0 || selectedPreset_ < 0) {
            status_.setText(text("Selecione um preset para tocar no teclado."), juce::dontSendNotification);
            return;
        }
        const auto &entry = entries_[static_cast<size_t>(selectedLibrary_)];
        const auto &preset = entry.presets[static_cast<size_t>(selectedPreset_)];
        controller_.loadSoundFont(entry.file, preset.bank, preset.program);
        controller_.playSoundFont();
        status_.setText(juce::String::fromUTF8("Carregando preset no firmware BIBLIOTECA…"),
                        juce::dontSendNotification);
    });
    for (auto *label : {&metadata_, &status_}) {
        label->setFont(design::Tokens::bodyFont(13));
        label->setColour(juce::Label::textColourId, design::Tokens::textSecondary);
        label->setJustificationType(label == &metadata_ ? juce::Justification::topLeft
                                                        : juce::Justification::centredLeft);
    }
    status_.setColour(juce::Label::textColourId, design::Tokens::warning);
    refresh();
}

void Sf2LibrarySettingsScreen::refresh() {
    entries_ = store_.list();
    libraries_.clear(juce::dontSendNotification);
    for (size_t i = 0; i < entries_.size(); ++i) {
        const auto &entry = entries_[i];
        auto name =
            entry.metadata.name.isNotEmpty() ? entry.metadata.name : entry.file.getFileNameWithoutExtension();
        libraries_.addItem(name, static_cast<int>(i + 1));
    }
    const auto last = store_.lastSelected();
    int target = 0;
    for (size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].file.getFileName() == last)
            target = static_cast<int>(i);
    if (!entries_.empty()) {
        libraries_.setSelectedId(target + 1, juce::dontSendNotification);
        selectLibrary(target);
    } else {
        selectedLibrary_ = -1;
        visiblePresets_.clear();
        metadata_.setText(text("Nenhuma biblioteca SF2 adicionada."), juce::dontSendNotification);
        presets_.updateContent();
    }
    remove_.setEnabled(!entries_.empty());
}

void Sf2LibrarySettingsScreen::selectLibrary(int index) {
    selectedLibrary_ = (index >= 0 && index < static_cast<int>(entries_.size())) ? index : -1;
    visiblePresets_.clear();
    selectedPreset_ = -1;
    if (selectedLibrary_ >= 0) {
        const auto &entry = entries_[static_cast<size_t>(selectedLibrary_)];
        store_.setLastSelected(entry.file.getFileName());
        controller_.loadSoundFont(entry.file);
        const auto &m = entry.metadata;
        juce::String details = entry.file.getFileName();
        juce::String provenance;
        if (m.engineer.isNotEmpty())
            provenance += text("Autor: ") + m.engineer;
        if (m.copyright.isNotEmpty()) {
            if (provenance.isNotEmpty())
                provenance += juce::String::fromUTF8(" · ");
            provenance += text("Direitos: ") + m.copyright;
        }
        if (m.comment.isNotEmpty()) {
            if (provenance.isNotEmpty())
                provenance += juce::String::fromUTF8(" · ");
            provenance += m.comment;
        }
        if (provenance.isNotEmpty())
            details += "\n" + provenance.substring(0, 180);
        metadata_.setText(details, juce::dontSendNotification);
        for (int i = 0; i < static_cast<int>(entry.presets.size()); ++i)
            visiblePresets_.push_back(i);
    }
    search_.setText({}, juce::dontSendNotification);
    presets_.updateContent();
    presets_.repaint();
}

void Sf2LibrarySettingsScreen::chooseFile() {
    chooser_ = std::make_unique<juce::FileChooser>(text("Adicionar biblioteca SoundFont SF2"), juce::File{},
                                                   "*.sf2");
    chooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe = juce::Component::SafePointer<Sf2LibrarySettingsScreen>(this)](const juce::FileChooser &fc) {
            if (safe == nullptr || !fc.getResult().existsAsFile())
                return;
            sf2::Entry entry;
            juce::String error;
            if (!safe->store_.add(fc.getResult(), entry, error))
                safe->status_.setText(error, juce::dontSendNotification);
            else
                safe->status_.setText(text("Biblioteca SF2 adicionada."), juce::dontSendNotification);
            safe->refresh();
            safe->chooser_.reset();
        });
}

int Sf2LibrarySettingsScreen::getNumRows() { return static_cast<int>(visiblePresets_.size()); }
void Sf2LibrarySettingsScreen::selectedRowsChanged(int row) {
    selectedPreset_ = row >= 0 && row < static_cast<int>(visiblePresets_.size())
                          ? visiblePresets_[static_cast<size_t>(row)]
                          : -1;
}
void Sf2LibrarySettingsScreen::paintListBoxItem(int row, juce::Graphics &g, int width, int height,
                                                bool selected) {
    if (selected)
        g.fillAll(design::Tokens::surfaceRaised);
    if (row < 0 || row >= static_cast<int>(visiblePresets_.size()) || selectedLibrary_ < 0)
        return;
    const auto &preset = entries_[static_cast<size_t>(selectedLibrary_)]
                             .presets[static_cast<size_t>(visiblePresets_[static_cast<size_t>(row)])];
    if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop) {
        g.setColour(design::Tokens::textSecondary);
        g.setFont(design::Tokens::bodyFont(12));
        g.drawText("B" + juce::String(preset.bank) + " / " + juce::String(preset.program + 1) +
                       juce::String::fromUTF8(" · ") + categoryName(preset.program),
                   8, 2, width - 16, 20, juce::Justification::centredLeft, true);
        g.setColour(design::Tokens::text);
        g.setFont(design::Tokens::bodyFont(14));
        g.drawText(preset.name, 8, 22, width - 16, height - 24, juce::Justification::centredLeft, true);
        return;
    }
    if (width < 360) {
        g.setColour(design::Tokens::text);
        g.setFont(design::Tokens::bodyFont(12));
        g.drawText("B" + juce::String(preset.bank) + " / " + juce::String(preset.program + 1) +
                       juce::String::fromUTF8(" · ") + preset.name,
                   8, 0, width - 16, height, juce::Justification::centredLeft, true);
        return;
    }
    g.setColour(design::Tokens::textSecondary);
    g.setFont(design::Tokens::valueFont(11));
    g.drawText("B" + juce::String(preset.bank) + " / " + juce::String(preset.program + 1), 8, 0, 95, height,
               juce::Justification::centredLeft);
    g.setColour(design::Tokens::text);
    g.setFont(design::Tokens::bodyFont(13));
    g.drawText(categoryName(preset.program), 105, 0, 150, height, juce::Justification::centredLeft);
    g.drawText(preset.name, 260, 0, width - 268, height, juce::Justification::centredLeft, true);
    g.setColour(design::Tokens::border);
    g.drawHorizontalLine(height - 1, 8.0f, static_cast<float>(width - 8));
}

juce::String Sf2LibrarySettingsScreen::categoryName(int program) const {
    static const std::array<juce::String, 16> categories{text("Piano"),
                                                         juce::String::fromUTF8("Percussão cromática"),
                                                         juce::String::fromUTF8("Órgão"),
                                                         text("Guitarra"),
                                                         text("Baixo"),
                                                         text("Cordas"),
                                                         text("Ensemble"),
                                                         text("Metais"),
                                                         text("Palhetas"),
                                                         text("Flauta"),
                                                         text("Lead"),
                                                         text("Pad"),
                                                         text("Efeitos"),
                                                         juce::String::fromUTF8("Étnico"),
                                                         juce::String::fromUTF8("Percussão"),
                                                         text("Efeitos sonoros")};
    return categories[static_cast<size_t>(juce::jlimit(0, 15, program / 8))];
}

void Sf2LibrarySettingsScreen::paint(juce::Graphics &g) {
    if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop) {
        g.fillAll(design::Tokens::background);
        return;
    }
    auto bounds = getLocalBounds().toFloat().reduced(1);
    design::Tokens::drawPanel(g, bounds, design::Tokens::aluminiumDark, 12);
    design::Tokens::drawBevel(g, bounds, 12);
    g.setColour(design::Tokens::graphite.withAlpha(.94f));
    g.fillRoundedRectangle(14, 14, getWidth() - 28.0f, getHeight() - 28.0f, 10);
}
void Sf2LibrarySettingsScreen::resized() {
    const bool compactLayout = Layout::isCompact(getWidth(), getHeight());
    if (compactLayout && scrollViewport_.getParentComponent() == nullptr) {
        while (getNumChildComponents() > 0)
            scrollContent_.addChildComponent(getChildComponent(0));
        scrollViewport_.setViewedComponent(&scrollContent_, false);
        addAndMakeVisible(scrollViewport_);
    } else if (!compactLayout && scrollViewport_.getParentComponent() != nullptr) {
        while (scrollContent_.getNumChildComponents() > 0)
            addChildComponent(scrollContent_.getChildComponent(0));
        removeChildComponent(&scrollViewport_);
    }
    if (compactLayout)
        Layout::fitScrollable(scrollViewport_, scrollContent_, getWidth(), getHeight(), 560);

    if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop) {
        presets_.setRowHeight(56);
        auto area = scrollContent_.getLocalBounds().reduced(16, 12);
        libraries_.setBounds(area.removeFromTop(56));
        area.removeFromTop(8);
        metadata_.setFont(design::Tokens::bodyFont(12));
        metadata_.setBounds(area.removeFromTop(64));
        area.removeFromTop(8);
        search_.setBounds(area.removeFromTop(48));
        area.removeFromTop(8);
        auto actions = area.removeFromBottom(104);
        auto first = actions.removeFromTop(48);
        add_.setLabel(text("Adicionar biblioteca"));
        remove_.setLabel(text("Remover"));
        preview_.setLabel(juce::String::fromUTF8("Pré-escuta"));
        playKeyboard_.setLabel(text("Tocar no teclado"));
        add_.setBounds(first.removeFromLeft(first.getWidth() / 2 - 4));
        first.removeFromLeft(8);
        remove_.setBounds(first);
        actions.removeFromTop(8);
        auto second = actions.removeFromTop(48);
        preview_.setBounds(second.removeFromLeft(second.getWidth() / 2 - 4));
        second.removeFromLeft(8);
        playKeyboard_.setBounds(second);
        status_.setBounds(area.removeFromBottom(28));
        area.removeFromBottom(4);
        presets_.setBounds(area);
        return;
    }
    presets_.setRowHeight(34);
    auto area = getLocalBounds().reduced(30, 24);
    const int buttonHeight = 42;
    libraries_.setBounds(area.removeFromTop(40).removeFromLeft(area.getWidth() - 4));
    area.removeFromTop(8);
    metadata_.setBounds(area.removeFromTop(54));
    area.removeFromTop(6);
    search_.setBounds(area.removeFromTop(36));
    area.removeFromTop(8);
    auto actions = area.removeFromBottom(buttonHeight);
    if (actions.getWidth() < 420) {
        const int gap = 4;
        const int col = (actions.getWidth() - gap * 2) / 3;
        add_.setLabel(text("Adicionar"));
        remove_.setLabel(text("Remover"));
        preview_.setLabel(text("Ouvir"));
        playKeyboard_.setLabel(text("Teclado"));
        add_.setBounds(actions.removeFromLeft(col));
        actions.removeFromLeft(gap);
        remove_.setBounds(actions.removeFromLeft(col));
        actions.removeFromLeft(gap);
        preview_.setBounds(actions.removeFromLeft(col));
        actions.removeFromLeft(gap);
        playKeyboard_.setBounds(actions);
    } else {
        add_.setLabel(text("Adicionar biblioteca"));
        remove_.setLabel(text("Remover"));
        preview_.setLabel(juce::String::fromUTF8("Pré-escuta"));
        playKeyboard_.setLabel(text("Tocar no teclado"));
        add_.setBounds(actions.removeFromLeft(190));
        actions.removeFromLeft(8);
        remove_.setBounds(actions.removeFromLeft(110));
        actions.removeFromLeft(8);
        preview_.setBounds(actions.removeFromLeft(130));
        actions.removeFromLeft(8);
        playKeyboard_.setBounds(actions);
    }
    metadata_.setFont(design::Tokens::bodyFont(getWidth() < 360 ? 10 : 13));
    status_.setBounds(area.removeFromBottom(26));
    presets_.setBounds(area);
}
} // namespace cartucho::ui
