#include "MapScreen.h"
#include "FirmwareMetadata.h"
#include "FirmwareScreen.h"
#include "Layout.h"
#include "MidiDeviceFilter.h"
#include "design/ConfirmDialog.h"
#include "design/Tokens.h"

namespace cartucho::ui {
namespace {
juce::String utf8(const char *s) { return juce::String::fromUTF8(s); }
juce::String targetName(const juce::String &id) {
    const auto colon = id.indexOfChar(':');
    const auto kind = id.substring(0, colon);
    const int index = id.substring(colon + 1).getIntValue();
    if (kind == "button" && index >= 0 && index < 18)
        return FirmwareScreen::smkButtonName(index);
    if (kind == "knob")
        return "KNOB " + juce::String(index + 1);
    if (kind == "fader")
        return "FADER " + juce::String(index + 1);
    if (kind == "pad")
        return "PAD " + juce::String(index + 1);
    if (kind == "pitch")
        return "PITCH";
    if (kind == "mod")
        return "MOD";
    if (kind == "key")
        return "TECLADO";
    return id;
}
juce::String midiName(const ControlMappings::Entry &entry) {
    if (entry.family == 0x90)
        return "Nota " + juce::String(entry.number);
    if (entry.family == 0xb0)
        return "CC " + juce::String(entry.number);
    if (entry.family == 0xc0)
        return "Program change";
    if (entry.family == 0xd0)
        return "Aftertouch";
    if (entry.family == 0xe0)
        return "Pitch bend";
    return "MIDI";
}
} // namespace

MapScreen::MapScreen(AppController &controller) : controller_(controller) {
    viewport_.setViewedComponent(&content_, false);
    viewport_.setScrollBarsShown(true, false);
    viewport_.setOpaque(false);
    addAndMakeVisible(viewport_);
    for (auto *label : {&title_, &help_, &count_, &empty_})
        content_.addAndMakeVisible(label);
    title_.setFont(design::Tokens::titleFont(20, 700));
    title_.setColour(juce::Label::textColourId, design::Tokens::text);
    help_.setFont(design::Tokens::bodyFont(13));
    help_.setColour(juce::Label::textColourId, design::Tokens::textSecondary);
    help_.setText(utf8("Segure qualquer controle por meio segundo e mexa no seu teclado."),
                  juce::dontSendNotification);
    count_.setFont(design::Tokens::valueFont(12));
    count_.setColour(juce::Label::textColourId, design::Tokens::led);
    empty_.setFont(design::Tokens::bodyFont(14));
    empty_.setColour(juce::Label::textColourId, design::Tokens::textSecondary);
    empty_.setText(utf8("Nenhum controle mapeado."), juce::dontSendNotification);
    reset_.setCallback([this] {
        const int count = controller_.firmwareMappingsCount(firmwareId_);
        if (count <= 0 || firmwareId_.isEmpty())
            return;
        const auto &meta = firmwareMetadata(firmwareId_);
        const auto name = meta.name[0] ? juce::String::fromUTF8(meta.name) : firmwareId_;
        const auto firmware = firmwareId_;
        design::ConfirmDialog::show(this, utf8("Restaurar mapeamento de fábrica?"),
                                    utf8("Isto apaga os ") + juce::String(count) +
                                        utf8(" controles que você mapeou para ") + name +
                                        utf8(". Os outros firmwares não são alterados."),
                                    utf8("Restaurar"), [this, firmware] {
                                        controller_.resetFirmwareMappings(firmware);
                                        signature_.clear();
                                        rebuild();
                                    });
    });
    content_.addAndMakeVisible(reset_);
    rebuild();
    startTimerHz(2);
}

void MapScreen::rebuild() {
    const auto state = controller_.state();
    firmwareId_ = state.tracks[0].origin;
    deviceIndex_ = 0;
    for (const auto &device : state.devices)
        if (device.connected && device.enabled && isControllerDevice(device)) {
            deviceIndex_ = static_cast<uint16_t>(device.index);
            break;
        }
    auto mappings = controller_.panelMappingsForDevice(deviceIndex_);
    juce::String sig = firmwareId_ + ":" + juce::String(controller_.firmwareMappingsCount(firmwareId_));
    for (const auto &m : mappings)
        sig << m.targetId << m.family << m.number << m.channel;
    if (sig == signature_)
        return;
    signature_ = sig;
    for (auto &row : rows_) {
        content_.removeChildComponent(&row->name);
        content_.removeChildComponent(&row->message);
        content_.removeChildComponent(&row->edit);
        content_.removeChildComponent(&row->erase);
    }
    rows_.clear();
    const auto &meta = firmwareMetadata(firmwareId_);
    title_.setText(utf8("Mapeamento · ") + (meta.name[0] ? juce::String::fromUTF8(meta.name) : firmwareId_),
                   juce::dontSendNotification);
    count_.setText(juce::String(mappings.size()) + utf8(" CONTROLES MAPEADOS"), juce::dontSendNotification);
    reset_.setEnabled(controller_.firmwareMappingsCount(firmwareId_) > 0);
    for (const auto &mapping : mappings) {
        auto row = std::make_unique<Row>();
        row->target = mapping.targetId;
        row->name.setText(targetName(mapping.targetId), juce::dontSendNotification);
        row->name.setFont(design::Tokens::bodyFont(13, 600));
        row->name.setColour(juce::Label::textColourId, design::Tokens::text);
        row->message.setText(midiName(mapping) + utf8("  ·  CH ") + juce::String(mapping.channel),
                             juce::dontSendNotification);
        row->message.setFont(design::Tokens::valueFont(12));
        row->message.setColour(juce::Label::textColourId, design::Tokens::led);
        row->edit.setColour(juce::TextButton::buttonColourId, design::Tokens::graphite);
        row->edit.setColour(juce::TextButton::textColourOffId, design::Tokens::text);
        const auto editTarget = mapping.targetId;
        row->edit.onClick = [this, editTarget] {
            const auto colon = editTarget.indexOfChar(':');
            const auto kindName = editTarget.substring(0, colon);
            const int index = editTarget.substring(colon + 1).getIntValue();
            ControlKind kind = ControlKind::Button;
            if (kindName == "knob")
                kind = ControlKind::Knob;
            else if (kindName == "fader")
                kind = ControlKind::Fader;
            else if (kindName == "pad")
                kind = ControlKind::Pad;
            else if (kindName == "pitch")
                kind = ControlKind::PitchWheel;
            else if (kindName == "mod")
                kind = ControlKind::ModWheel;
            else if (kindName == "key")
                kind = ControlKind::Key;
            controller_.beginPanelLearn(editTarget, kind, index);
            help_.setText(utf8("Mova o controle físico para atualizar este mapeamento."),
                          juce::dontSendNotification);
        };
        row->erase.setColour(juce::TextButton::buttonColourId, design::Tokens::graphite);
        row->erase.setColour(juce::TextButton::textColourOffId, design::Tokens::pulse);
        row->erase.setButtonText(utf8("Apagar"));
        const auto target = mapping.targetId;
        row->erase.onClick = [this, target] {
            controller_.forgetPanelMapping(deviceIndex_, target);
            signature_.clear();
            rebuild();
        };
        content_.addAndMakeVisible(row->name);
        content_.addAndMakeVisible(row->message);
        content_.addAndMakeVisible(row->edit);
        content_.addAndMakeVisible(row->erase);
        rows_.push_back(std::move(row));
    }
    resized();
}

void MapScreen::timerCallback() { rebuild(); }
void MapScreen::paint(juce::Graphics &g) {
    auto r = getLocalBounds().toFloat().reduced(1);
    design::Tokens::drawPanel(g, r, design::Tokens::aluminiumDark, 12);
    design::Tokens::drawBevel(g, r, 12);
    g.setColour(design::Tokens::graphite.withAlpha(.94f));
    g.fillRoundedRectangle(r.reduced(8), 8);
}
void MapScreen::resized() {
    viewport_.setBounds(getLocalBounds());
    const int w = viewport_.getMaximumVisibleWidth(), margin = 20;
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    if (compact) {
        help_.setText(utf8("Como criar um mapeamento"), juce::dontSendNotification);
        const auto &meta = firmwareMetadata(firmwareId_);
        title_.setText(utf8("Mapa · ") + (meta.name[0] ? juce::String::fromUTF8(meta.name) : firmwareId_),
                       juce::dontSendNotification);
        int y = 16;
        title_.setBounds(margin, y, w - 2 * margin, 32);
        title_.setFont(design::Tokens::titleFont(20, 700));
        y += 36;
        help_.setBounds(margin, y, w - 2 * margin, 40);
        help_.setFont(design::Tokens::bodyFont(14));
        y += 44;
        count_.setBounds(margin, y, w - 2 * margin, 24);
        y += 30;
        empty_.setVisible(rows_.empty());
        if (rows_.empty()) {
            empty_.setText(utf8("1. Conecte seu controlador MIDI.\n2. Em Tocar, toque e segure um controle.\n"
                                "3. Mova o controle no aparelho MIDI para salvar."),
                           juce::dontSendNotification);
            empty_.setJustificationType(juce::Justification::centred);
            const int instructionHeight = juce::jmax(176, viewport_.getMaximumVisibleHeight() - y - 20);
            empty_.setBounds(margin, y, w - 2 * margin, instructionHeight);
            reset_.setVisible(false);
            content_.setSize(w, juce::jmax(y + instructionHeight, viewport_.getMaximumVisibleHeight()));
            return;
        }
        empty_.setText(utf8("Nenhum controle mapeado."), juce::dontSendNotification);
        empty_.setJustificationType(juce::Justification::centredLeft);
        reset_.setVisible(true);
        for (auto &row : rows_) {
            row->name.setFont(design::Tokens::bodyFont(14, 600));
            row->message.setFont(design::Tokens::bodyFont(12));
            row->name.setBounds(margin + 12, y + 2, w - 2 * margin - 188, 24);
            row->message.setBounds(margin + 12, y + 27, w - 2 * margin - 188, 22);
            row->edit.setVisible(true);
            row->edit.setBounds(w - margin - 168, y + 4, 68, 48);
            row->erase.setButtonText(utf8("Remover"));
            row->erase.setBounds(w - margin - 96, y + 4, 92, 48);
            y += 56;
        }
        reset_.setLabel(utf8("Limpar mapa"));
        reset_.setBounds(margin, y + 12, w - 2 * margin, 48);
        content_.setSize(w, y + 72);
        return;
    }
    int y = 18;
    title_.setFont(design::Tokens::titleFont(20, 700));
    help_.setFont(design::Tokens::bodyFont(13));
    empty_.setText(utf8("Nenhum controle mapeado."), juce::dontSendNotification);
    empty_.setJustificationType(juce::Justification::centredLeft);
    reset_.setVisible(true);
    const auto &meta = firmwareMetadata(firmwareId_);
    title_.setText(utf8("Mapeamento · ") + (meta.name[0] ? juce::String::fromUTF8(meta.name) : firmwareId_),
                   juce::dontSendNotification);
    help_.setText(utf8("Segure qualquer controle por meio segundo e mexa no seu teclado."),
                  juce::dontSendNotification);
    reset_.setLabel(utf8("Restaurar mapeamento de fábrica"));
    title_.setBounds(margin, y, w - 2 * margin, 32);
    y += 36;
    help_.setBounds(margin, y, w - 2 * margin, 28);
    y += 32;
    count_.setBounds(margin, y, w - 2 * margin, 24);
    y += 30;
    empty_.setVisible(rows_.empty());
    if (rows_.empty()) {
        empty_.setBounds(margin, y, w - 2 * margin, 42);
        y += 48;
    }
    for (auto &row : rows_) {
        row->edit.setVisible(false);
        row->erase.setButtonText(utf8("Apagar"));
        row->name.setBounds(margin + 12, y + 4, w - 2 * margin - 130, 22);
        row->message.setBounds(margin + 12, y + 27, w - 2 * margin - 130, 20);
        row->erase.setBounds(w - margin - 100, y + 9, 88, 36);
        y += 60;
    }
    reset_.setBounds(margin, y + 8, w - 2 * margin, 44);
    content_.setSize(w, y + 64);
}
} // namespace cartucho::ui
