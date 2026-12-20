#include "ConnectScreen.h"
#include "../core/AppDataFolder.h"
#include "MidiDeviceFilter.h"
#include <algorithm>
#include <juce_audio_utils/juce_audio_utils.h>
#if JUCE_IOS
#include "../app/ios/IosMidiPairing.h"
#endif

namespace cartucho::ui {
namespace {
juce::String utf8(const char *text) { return juce::String::fromUTF8(text); }
} // namespace

void ConnectScreen::DeviceRow::paint(juce::Graphics &g) {
    const auto bounds = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(design::Tokens::graphite);
    g.fillRoundedRectangle(bounds, 5.0f);
    g.setColour(design::Tokens::chrome.withAlpha(.16f));
    g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
    const auto led = connected && smk37 ? design::Tokens::success : design::Tokens::warning;
    if (connected)
        design::Tokens::drawLedGlow(g, {21.0f, getHeight() * .5f}, 11.0f, led);
    g.setColour(connected ? led : design::Tokens::graphiteLight);
    g.fillEllipse(16.0f, getHeight() * 0.5f - 5.0f, 10.0f, 10.0f);
    g.setFont(design::Tokens::bodyFont(15.0f, 600));
    g.setColour(design::Tokens::text);
    g.drawText(name, 40, 10, getWidth() - 54 - (several && getHeight() < 96 ? 190 : 0), 22, juce::Justification::centredLeft,
               true);
    g.setFont(design::Tokens::bodyFont(12.0f));
    g.setColour(design::Tokens::textSecondary);
    const int textWidth = getWidth() - 54 - (several && getHeight() < 96 ? 190 : 0);
    g.drawText((compact ? juce::String::fromUTF8(connected ? "USB · Conectado · " : "USB · Sem sinal · ")
                        : juce::String::fromUTF8("USB · ")) +
                   profile + (several && !active ? utf8(" · livre para outros programas") : juce::String{}),
               40, 34, textWidth, 20, juce::Justification::centredLeft, true);
}

void ConnectScreen::DeviceRow::resized() {
    if (getHeight() >= 96)
        choose.setBounds(40, getHeight() - 54, getWidth() - 52, 48);
    else
        choose.setBounds(getWidth() - 186, 18, 176, 32);
}

ConnectScreen::ConnectScreen(AppController &controller) : controller_(controller) {
    viewport_.setViewedComponent(&content_, false);
    viewport_.setScrollBarsShown(true, false);
    viewport_.setOpaque(false);
    content_.setOpaque(false);
    addAndMakeVisible(viewport_);
    title_.setText(utf8("Conecte seu controlador"), juce::dontSendNotification);
    title_.setFont(Theme::displayFont(27.0f, 700));
    title_.setColour(juce::Label::textColourId, Theme::textStrong);
    description_.setText(utf8("Controladores MIDI conectados ao SMK-37."), juce::dontSendNotification);
    description_.setFont(Theme::bodyFont(14.0f));
    description_.setColour(juce::Label::textColourId, Theme::textSecondary);
    count_.setFont(design::Tokens::valueFont(12.0f));
    count_.setColour(juce::Label::textColourId, design::Tokens::led);
    status_.setFont(design::Tokens::bodyFont(13.0f, 600));
    status_.setColour(juce::Label::textColourId, design::Tokens::text);
    unsupported_.setFont(design::Tokens::bodyFont(13.0f));
    unsupported_.setColour(juce::Label::textColourId, design::Tokens::textSecondary);
    for (auto *component : std::array<juce::Component *, 6>{&title_, &description_, &count_, &status_,
                                                            &unsupported_, &bluetoothStatus_})
        content_.addAndMakeVisible(component);
    velocity_ = std::make_unique<VelocityCurvePanel>(
        cartucho::appDataFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)));
    content_.addAndMakeVisible(*velocity_);
    bluetooth_.setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
    bluetooth_.setColour(juce::TextButton::textColourOffId, design::Tokens::text);
    bluetooth_.onClick = [this] {
        juce::RuntimePermissions::request(
            juce::RuntimePermissions::bluetoothMidi,
            [safe = juce::Component::SafePointer<ConnectScreen>(this)](bool granted) {
                if (safe == nullptr)
                    return;
                if (!granted) {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::InfoIcon, utf8("Permissão de Bluetooth necessária"),
                        utf8("Permita o acesso ao Bluetooth para procurar controladores MIDI."));
                    return;
                }
                auto *callback = juce::ModalCallbackFunction::create([](int) {});
                if (!juce::BluetoothMidiDevicePairingDialogue::open(callback))
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::InfoIcon, utf8("Bluetooth MIDI indisponível"),
                        utf8("Este aparelho não oferece o pareamento Bluetooth MIDI."));
            });
    };
    addAndMakeVisible(bluetooth_);
    bluetoothStatus_.setFont(design::Tokens::bodyFont(13.0f));
    bluetoothStatus_.setColour(juce::Label::textColourId, design::Tokens::textSecondary);
    bluetoothStatus_.setText(utf8("Bluetooth MIDI indisponível neste aparelho"), juce::dontSendNotification);
    unsupported_.setText({}, juce::dontSendNotification);
    refresh();
    startTimerHz(2);
}

void ConnectScreen::refresh() {
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    const bool bluetoothAvailable = juce::BluetoothMidiDevicePairingDialogue::isAvailable();
    bluetooth_.setVisible(compact && bluetoothAvailable);
    bluetoothStatus_.setVisible(compact && !bluetoothAvailable);
    const auto controllers = controller_.controllers(); // um item por aparelho físico
    const int connected = static_cast<int>(controllers.size());
    count_.setText(utf8("CONTROLADORES MIDI · ") + juce::String(connected), juce::dontSendNotification);
    const bool smkConnected = std::any_of(controllers.begin(), controllers.end(), [](const auto &device) {
        return device.active && device.name.containsIgnoreCase("smk-37");
    });
    // O título e o resumo contam o que está acontecendo de verdade: nada, SMK-37 ou outro controlador.
    title_.setText(
        compact ? (connected > 0 ? utf8("Controlador conectado") : utf8("Conecte um controlador"))
                : (smkConnected ? utf8("SMK-37 conectado")
                                : (connected > 0 ? utf8("Controlador conectado") : utf8("Conecte o SMK-37"))),
        juce::dontSendNotification);
    title_.setColour(juce::Label::textColourId, connected > 0 ? design::Tokens::success : Theme::textStrong);
    description_.setText(smkConnected
                             ? utf8("Os controles físicos operam o firmware que está na tela.")
                             : (connected > 0
                                    ? utf8("Este não é um SMK-37: mapeie os controles dele por toque longo.")
                                    : utf8("Controladores MIDI conectados aparecem aqui.")),
                         juce::dontSendNotification);
    if (temporaryStatus_.isNotEmpty() && juce::Time::getMillisecondCounter() < temporaryStatusUntil_) {
        status_.setText(temporaryStatus_, juce::dontSendNotification);
    } else {
        temporaryStatus_.clear();
        status_.setText(smkConnected
                            ? utf8("SMK-37 · perfil de fábrica reconhecido")
                            : (connected > 0 ? utf8("Perfil genérico: use o mapeamento por toque longo")
                                             : (compact ? utf8("Conecte um controlador por USB")
                                                        : utf8("Conecte o SMK-37 por USB"))),
                        juce::dontSendNotification);
    }
    while (deviceRows_.size() > controllers.size()) {
        content_.removeChildComponent(deviceRows_.back().get());
        deviceRows_.pop_back();
    }
    while (deviceRows_.size() < controllers.size()) {
        auto row = std::make_unique<DeviceRow>();
        content_.addAndMakeVisible(*row);
        deviceRows_.push_back(std::move(row));
    }
    for (size_t i = 0; i < controllers.size(); ++i) {
        const auto &device = controllers[i];
        const bool smk37 = device.name.containsIgnoreCase("smk-37");
        auto &row = *deviceRows_[i];
        row.name = device.name;
        row.profile = smk37 ? utf8("SMK-37 Pro") : device.profile;
        row.connected = device.connected;
        row.smk37 = smk37;
        row.active = device.active;
        row.id = device.id;
        row.several = controllers.size() > 1;
        row.compact = compact;
        row.choose.setVisible(row.several || compact);
        row.choose.setEnabled(!device.active);
        row.choose.setButtonText(device.active ? utf8("Controlando o app") : utf8("Usar este controlador"));
        row.choose.onClick = [this, id = device.id] { controller_.selectController(id); };
        row.repaint();
    }
    status_.setVisible(!compact || !deviceRows_.empty());
    unsupported_.setVisible(deviceRows_.empty() || !compact);
    resized();
}

void ConnectScreen::timerCallback() { refresh(); }
void ConnectScreen::paint(juce::Graphics &g) {
    design::PaintMeasurement measurement("ConnectScreen");
    auto plate = getLocalBounds().toFloat().reduced(1);
    design::Tokens::drawPanel(g, plate, design::Tokens::aluminiumDark, 12);
    design::Tokens::drawBevel(g, plate, 12);
    g.setColour(design::Tokens::graphite.withAlpha(.96f));
    g.fillRoundedRectangle(plate.reduced(8), 10);
}

void ConnectScreen::resized() {
    viewport_.setBounds(getLocalBounds());
    const auto formFactor = Layout::formFactorFor(getWidth(), getHeight());
    const int width = juce::jmax(1, viewport_.getMaximumVisibleWidth() -
                                        (formFactor == FormFactor::Desktop && getHeight() < 800 ? 8 : 0));
    const bool compact = formFactor != FormFactor::Desktop;
    const bool mobile = compact;
    if (!compact) {
        const int margin = 32;
        int y = 48;
        title_.setBounds(margin, y, width - 2 * margin, 42);
        title_.setJustificationType(juce::Justification::centredLeft);
        y += 48;
        description_.setBounds(margin, y, width - 2 * margin, 42);
        description_.setJustificationType(juce::Justification::centredLeft);
        y += 48;
        y += 10;
        count_.setBounds(margin, y, width - 2 * margin, 22);
        y += 30;
        for (auto &row : deviceRows_) {
            row->setBounds(margin, y, width - 2 * margin, 68);
            y += 76;
        }
        status_.setBounds(margin, y + 4, width - 2 * margin, 46);
        y += 54;
        if (deviceRows_.empty()) {
            status_.setBounds(margin, y + 2, width - 2 * margin, 28);
            y += 38;
            unsupported_.setText(
                utf8("1  Conecte o cabo USB\n2  Ligue o SMK-37\n3  O controlador aparece aqui"),
                juce::dontSendNotification);
            unsupported_.setBounds(margin, y, width - 2 * margin, 88);
            unsupported_.setJustificationType(juce::Justification::centredLeft);
            y += 94;
        }
        y += 8;
        const int curveHeight = VelocityCurvePanel::preferredHeight(width - 2 * margin);
        velocity_->setBounds(margin, y, width - 2 * margin, curveHeight);
        y += curveHeight;
        content_.setSize(width, y + 28);
        return;
    }
    const int margin = mobile ? 20 : 32;
    int y = mobile ? 16 : 48;
    title_.setBounds(margin, y, width - 2 * margin, mobile ? 38 : 42);
    title_.setJustificationType(mobile ? juce::Justification::centred : juce::Justification::centredLeft);
    y += mobile ? 42 : 48;
    description_.setBounds(margin, y, width - 2 * margin, mobile ? 36 : 42);
    description_.setJustificationType(mobile ? juce::Justification::centred
                                             : juce::Justification::centredLeft);
    y += mobile ? 40 : 48;
    count_.setBounds(margin, y, width - 2 * margin, 22);
    y += mobile ? 28 : 30;
    for (auto &row : deviceRows_) {
        row->setBounds(margin, y, width - 2 * margin, compact ? 108 : 68);
        y += compact ? 116 : 76;
    }
    if (deviceRows_.empty() && !compact) {
        status_.setBounds(margin, y + 2, width - 2 * margin, 28);
        y += 38;
    } else if (status_.isVisible()) {
        status_.setBounds(margin, y + 2, width - 2 * margin, compact ? 32 : 46);
        y += compact ? 36 : 54;
    }
    if (deviceRows_.empty()) {
        unsupported_.setText(
            compact ? utf8("1. Conecte o cabo USB.\n2. Autorize o acesso USB quando solicitado.")
                    : utf8("1  Conecte o cabo USB\n2  Ligue o SMK-37\n3  O controlador aparece aqui"),
            juce::dontSendNotification);
        unsupported_.setBounds(margin, y, width - 2 * margin, compact ? 52 : 88);
        unsupported_.setJustificationType(juce::Justification::centredLeft);
        y += compact ? 58 : 94;
    }
    if (compact) {
        if (bluetooth_.isVisible()) {
            bluetooth_.setBounds(margin, y, width - 2 * margin, 48);
            y += 52;
        } else if (bluetoothStatus_.isVisible()) {
            bluetoothStatus_.setBounds(margin, y, width - 2 * margin, 48);
            y += 52;
        }
    }
    y += 8;
    const int curveHeight = VelocityCurvePanel::preferredHeight(width - 2 * margin, formFactor);
    velocity_->setBounds(margin, y, width - 2 * margin, curveHeight);
    y += curveHeight;
    content_.setSize(width, y + 28);
}

} // namespace cartucho::ui
