#include "LiveStoreDialog.h"
#include "Theme.h"

namespace cartucho::ui {

void LiveStoreDialog::SceneSlot::paintButton(juce::Graphics &g, bool highlighted, bool down) {
    auto bounds = getLocalBounds().toFloat().reduced(1);
    g.setColour(findColour(juce::TextButton::buttonColourId).brighter(highlighted || down ? 0.2f : 0));
    g.fillRoundedRectangle(bounds, 6);
    g.setColour(getToggleState() ? Theme::accent : Theme::border);
    g.drawRoundedRectangle(bounds, 6, getToggleState() ? 2.0f : 1.0f);
    const auto text = getButtonText();
    auto content = getLocalBounds().reduced(6);
    g.setColour(Theme::textSecondary);
    g.setFont(Theme::monoFont(11));
    g.drawText(text.upToFirstOccurrenceOf("\n", false, false), content.removeFromTop(16),
               juce::Justification::centredLeft);
    g.setColour(Theme::text);
    g.setFont(Theme::bodyFont(12, 600));
    g.drawFittedText(text.fromFirstOccurrenceOf("\n", false, false), content,
                     juce::Justification::centredLeft, 2);
}

LiveStoreDialog::LiveStoreDialog(live::LiveBackend &backend, juce::String suggestedName) : backend_(backend) {
    setWantsKeyboardFocus(true);
    title_.setText("Enviar para o Live", juce::dontSendNotification);
    title_.setFont(Theme::displayFont(24));
    addAndMakeVisible(title_);
    addAndMakeVisible(position_);
    addAndMakeVisible(message_);
    name_.setComponentID("live-scene-name");
    name_.setTitle("Nome do som");
    name_.setText(suggestedName);
    name_.setTextToShowWhenEmpty("Nome do som", Theme::textSecondary);
    name_.onTextChange = [this] { cancelReplacement(); };
    name_.onEscapeKey = [this] {
        if (onClose)
            onClose();
    };
    addAndMakeVisible(name_);
    for (int bank = 0; bank < live::kBanks; ++bank)
        for (int option = 0; option < live::kOptions; ++option) {
            auto &slot = slots_[static_cast<size_t>(bank * live::kOptions + option)];
            slot.setComponentID("live-slot-" + juce::String(bank) + "-" + juce::String(option));
            slot.onClick = [this, bank, option] {
                bank_ = bank;
                option_ = option;
                cancelReplacement();
                refresh();
            };
            addAndMakeVisible(slot);
        }
    save_.onClick = [this] { save(); };
    cancel_.onClick = [this] {
        if (onClose)
            onClose();
    };
    replace_.onClick = [this] {
        const auto current = backend_.scene(bank_, option_);
        // A confirmação pertence à cena exibida. Uma atualização externa exige nova confirmação.
        if (!pending_ || !current || current->id != pending_->id || current->name != pending_->name) {
            cancelReplacement();
            save();
            return;
        }
        const auto result = backend_.store(bank_, option_, name_.getText().trim(), true);
        cancelReplacement();
        if (result.failed())
            message_.setText(result.getErrorMessage(), juce::dontSendNotification);
        else if (onClose)
            onClose();
    };
    addAndMakeVisible(save_);
    addAndMakeVisible(cancel_);
    addChildComponent(replace_);
    refresh();
    startTimerHz(10);
}

void LiveStoreDialog::cancelReplacement() {
    pending_.reset();
    replace_.setVisible(false);
    message_.setText({}, juce::dontSendNotification);
}

void LiveStoreDialog::save() {
    if (name_.getText().trim().isEmpty()) {
        message_.setText(juce::String::fromUTF8("Dê um nome ao som."), juce::dontSendNotification);
        return;
    }
    pending_ = backend_.scene(bank_, option_);
    if (pending_) {
        message_.setText(juce::String::fromUTF8("Substituir “") + pending_->name +
                             juce::String::fromUTF8("” nesta posição?"),
                         juce::dontSendNotification);
        replace_.setVisible(true);
        return;
    }
    const auto result = backend_.store(bank_, option_, name_.getText().trim(), false);
    if (result.failed())
        message_.setText(result.getErrorMessage(), juce::dontSendNotification);
    else if (onClose)
        onClose();
}

void LiveStoreDialog::refresh() {
    version_ = backend_.version();
    position_.setText("Banco " + juce::String(bank_ + 1) + juce::String::fromUTF8(" · Opção ") +
                          juce::String(option_ + 1),
                      juce::dontSendNotification);
    for (int bank = 0; bank < live::kBanks; ++bank)
        for (int option = 0; option < live::kOptions; ++option) {
            auto &slot = slots_[static_cast<size_t>(bank * live::kOptions + option)];
            const auto scene = backend_.scene(bank, option);
            const auto address = juce::String(bank + 1) + ":" + juce::String(option + 1);
            slot.setButtonText(address + "\n" + (scene ? scene->name : "Vazia") +
                               (scene && !scene->available ? " (ausente)" : ""));
            slot.setTooltip(slot.getButtonText());
            slot.setColour(juce::TextButton::buttonColourId, scene && scene->available
                                                                 ? juce::Colour(scene->colour).darker(0.7f)
                                                                 : Theme::surface);
            slot.setToggleState(bank == bank_ && option == option_, juce::dontSendNotification);
        }
}

void LiveStoreDialog::timerCallback() {
    if (version_ != backend_.version())
        refresh();
}

void LiveStoreDialog::paint(juce::Graphics &g) { g.fillAll(Theme::background); }

void LiveStoreDialog::resized() {
    auto area = getLocalBounds().reduced(20);
    title_.setBounds(area.removeFromTop(36));
    position_.setBounds(area.removeFromTop(28));
    name_.setBounds(area.removeFromTop(36));
    area.removeFromTop(10);
    auto actions = area.removeFromBottom(36);
    cancel_.setBounds(actions.removeFromRight(110));
    save_.setBounds(actions.removeFromRight(110));
    replace_.setBounds(actions.reduced(4, 0));
    message_.setBounds(area.removeFromBottom(40));
    const float width = area.getWidth() / 8.0f, height = area.getHeight() / 8.0f;
    for (int bank = 0; bank < live::kBanks; ++bank)
        for (int option = 0; option < live::kOptions; ++option)
            slots_[static_cast<size_t>(bank * 8 + option)].setBounds(
                juce::Rectangle<float>(area.getX() + option * width, area.getY() + bank * height, width,
                                       height)
                    .toNearestInt()
                    .reduced(2));
}

} // namespace cartucho::ui
