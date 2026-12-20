#include "ConfirmDialog.h"
#include "Tokens.h"

namespace cartucho::ui::design {
namespace {
class ConfirmContent final : public juce::Component {
  public:
    ConfirmContent(juce::String title, juce::String message, juce::String confirmText,
                   std::function<void()> confirm)
        : onConfirm_(std::move(confirm)) {
        title_.setText(std::move(title), juce::dontSendNotification);
        title_.setFont(Tokens::titleFont(18.0f, 700));
        title_.setColour(juce::Label::textColourId, Tokens::text);
        message_.setMultiLine(true);
        message_.setReadOnly(true);
        message_.setScrollbarsShown(true);
        message_.setCaretVisible(false);
        message_.setPopupMenuEnabled(false);
        message_.setFont(Tokens::bodyFont(14.0f));
        message_.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        message_.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        message_.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        message_.setColour(juce::TextEditor::textColourId, Tokens::textSecondary);
        message_.setText(std::move(message), juce::dontSendNotification);
        cancel_.setButtonText(juce::String::fromUTF8("Cancelar"));
        cancel_.addShortcut(juce::KeyPress(juce::KeyPress::escapeKey));
        cancel_.setColour(juce::TextButton::buttonColourId, Tokens::surface);
        cancel_.setColour(juce::TextButton::textColourOffId, Tokens::text);
        confirmButton_.setButtonText(std::move(confirmText));
        confirmButton_.setColour(juce::TextButton::buttonColourId, Tokens::warning);
        confirmButton_.setColour(juce::TextButton::textColourOffId, Tokens::graphite);
        cancel_.onClick = [this] { close(0); };
        confirmButton_.onClick = [this] {
            if (onConfirm_)
                onConfirm_();
            close(1);
        };
        addAndMakeVisible(title_);
        addAndMakeVisible(message_);
        addAndMakeVisible(cancel_);
        addAndMakeVisible(confirmButton_);
        setWantsKeyboardFocus(true);
        cancel_.setWantsKeyboardFocus(true);
    }

    void resized() override {
        auto bounds = getLocalBounds().reduced(20);
        title_.setBounds(bounds.removeFromTop(30));
        bounds.removeFromTop(8);
        auto actions = bounds.removeFromBottom(48);
        confirmButton_.setBounds(actions.removeFromRight(116));
        actions.removeFromRight(10);
        cancel_.setBounds(actions.removeFromRight(104));
        bounds.removeFromBottom(8);
        message_.setBounds(bounds);
    }

    void focusCancel() { cancel_.grabKeyboardFocus(); }

  private:
    void close(int result) {
        if (auto *window = findParentComponentOfClass<juce::DialogWindow>())
            window->exitModalState(result);
    }
    std::function<void()> onConfirm_;
    juce::Label title_;
    juce::TextEditor message_;
    juce::TextButton cancel_, confirmButton_;
};
} // namespace

void ConfirmDialog::show(juce::Component *parent, juce::String title, juce::String message,
                         juce::String confirmText, std::function<void()> onConfirm) {
    auto *windowParent = parent != nullptr ? parent->getTopLevelComponent() : nullptr;
    const int width =
        windowParent != nullptr ? juce::jmax(280, juce::jmin(500, windowParent->getWidth() - 32)) : 500;
    constexpr int height = 190;
    auto *dialog = new juce::DialogWindow({}, Tokens::surface, false);
    dialog->setUsingNativeTitleBar(false);
    dialog->setTitleBarHeight(0);
    auto *content = new ConfirmContent(std::move(title), std::move(message), std::move(confirmText),
                                       std::move(onConfirm));
    dialog->setContentOwned(content, true);
    dialog->setResizable(false, false);
    dialog->setSize(width, height);
    if (windowParent != nullptr)
        dialog->centreAroundComponent(windowParent, width, height);
    dialog->enterModalState(true, nullptr, true);
    content->focusCancel();
}

} // namespace cartucho::ui::design
