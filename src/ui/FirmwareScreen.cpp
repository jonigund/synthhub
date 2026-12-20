#include "FirmwareScreen.h"
#include "../core/AppDataFolder.h"
#include "../firmware/FirmwareRegistry.h"
#include "AboutScreen.h"
#include "ConnectScreen.h"
#include "FirmwarePacksScreen.h"
#include "Layout.h"
#include "LiveStoreDialog.h"
#include "MapScreen.h"
#include "MidiDeviceFilter.h"
#include "SettingsScreens.h"
#include "Sf2LibrarySettingsScreen.h"
#include "SoundBrowser.h"
#include "Theme.h"
#include "design/ConfirmDialog.h"
#include "design/Tokens.h"
#include <algorithm>

namespace cartucho::ui {

namespace {
juce::String utf8(const char *s);
#if (JUCE_LINUX && !JUCE_ANDROID) || JUCE_MAC
constexpr bool kHasFirmwarePacks = true;
#else
constexpr bool kHasFirmwarePacks = false;
#endif
} // namespace

class FirmwareSettingsDrawer final : public juce::Component {
  public:
    explicit FirmwareSettingsDrawer(AppController &controller, std::function<void()> close)
        : controller_(controller), close_(std::move(close)) {
        setWantsKeyboardFocus(true);
        for (auto [button, title] :
             {std::pair{&audio_, utf8("Áudio")}, std::pair{&controllerButton_, utf8("Controlador")},
              std::pair{&mapping_, utf8("Mapeamento")}, std::pair{&libraries_, utf8("Bibliotecas")},
              std::pair{&about_, utf8("Sobre")}, std::pair{&firmwares_, utf8("Firmwares")}}) {
            button->setButtonText(title);
            button->setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
            button->setColour(juce::TextButton::textColourOffId, design::Tokens::textSecondary);
            button->setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2b2d33));
            button->setColour(juce::TextButton::textColourOnId, design::Tokens::text);
            addAndMakeVisible(*button);
        }
        firmwares_.setVisible(kHasFirmwarePacks);
        firmwares_.onClick = [this] { show("firmwares"); };
        closeButton_.setButtonText(utf8("Fechar  ×"));
        closeButton_.onClick = [this] { close_(); };
        addAndMakeVisible(closeButton_);
        audio_.onClick = [this] { show("audio"); };
        controllerButton_.onClick = [this] { show("controller"); };
        mapping_.onClick = [this] { show("mapping"); };
        libraries_.onClick = [this] { show("libraries"); };
        about_.onClick = [this] { show("about"); };
        show("audio");
    }
    void openMapping() { show("mapping"); }

    void paint(juce::Graphics &g) override {
        design::PaintMeasurement measurement("SettingsDrawer");
        g.fillAll(juce::Colours::black.withAlpha(.66f));
        const auto drawer = drawerBounds();
        design::Tokens::drawPanel(g, drawer.toFloat(), design::Tokens::aluminiumDark, 18);
        design::Tokens::drawBevel(g, drawer.toFloat(), 18);
        g.setColour(design::Tokens::text);
        g.setFont(design::Tokens::titleFont(20, 700));
        g.drawText(utf8("AJUSTES DO SMK-37"),
                   drawer.withTrimmedLeft(22).withTrimmedRight(130).withTrimmedTop(12).withHeight(44),
                   juce::Justification::centredLeft);
    }

    void resized() override {
        const auto drawer = drawerBounds();
        const int margin = 20;
        closeButton_.setBounds(drawer.getRight() - 120, drawer.getY() + 14, 100, 42);
        auto tabs = drawer.withTrimmedLeft(margin).withTrimmedRight(margin).withTrimmedTop(64).withHeight(46);
        const int count = kHasFirmwarePacks ? 6 : 5;
        const int gap = 6, width = (tabs.getWidth() - gap * (count - 1)) / count;
        const bool compactTabs = getWidth() < 700;
        audio_.setButtonText(compactTabs ? utf8("Áudio") : utf8("Áudio"));
        controllerButton_.setButtonText(compactTabs ? utf8("MIDI") : utf8("Controlador"));
        mapping_.setButtonText(compactTabs ? utf8("Mapa") : utf8("Mapeamento"));
        libraries_.setButtonText(compactTabs ? utf8("SF2") : utf8("Bibliotecas"));
        about_.setButtonText(utf8("Sobre"));
        int first = tabs.getX();
        if (kHasFirmwarePacks) {
            firmwares_.setBounds(first, tabs.getY(), width, 44);
            first += width + gap;
        }
        audio_.setBounds(first, tabs.getY(), width, 44);
        controllerButton_.setBounds(audio_.getRight() + gap, tabs.getY(), width, 44);
        mapping_.setBounds(controllerButton_.getRight() + gap, tabs.getY(), width, 44);
        libraries_.setBounds(mapping_.getRight() + gap, tabs.getY(), width, 44);
        about_.setBounds(libraries_.getRight() + gap, tabs.getY(), width, 44);
        if (page_)
            page_->setBounds(drawer.getX() + margin, drawer.getY() + 122, drawer.getWidth() - margin * 2,
                             drawer.getHeight() - 142);
    }

    void mouseDown(const juce::MouseEvent &event) override {
        if (!drawerBounds().toFloat().contains(event.position))
            close_();
    }

    bool keyPressed(const juce::KeyPress &key) override {
        if (key == juce::KeyPress::escapeKey) {
            close_();
            return true;
        }
        return false;
    }

  private:
    juce::Rectangle<int> drawerBounds() const {
        if (Layout::isCompact(getWidth(), getHeight()))
            return {8, 8, juce::jmax(0, getWidth() - 16), juce::jmax(0, getHeight() - 16)};
        const int width = juce::jmin(getWidth(), 620);
        return {getWidth() - width, 0, width, getHeight()};
    }
    void show(const juce::String &id) {
        std::unique_ptr<juce::Component> next;
        if (id == "audio")
            next = std::make_unique<AudioSettingsScreen>(controller_);
        else if (id == "controller")
            next = std::make_unique<ConnectScreen>(controller_);
        else if (id == "mapping")
            next = std::make_unique<MapScreen>(controller_);
        else if (id == "libraries")
            next = std::make_unique<Sf2LibrarySettingsScreen>(controller_);
        else if (id == "firmwares")
            next = std::make_unique<FirmwarePacksScreen>(controller_);
        else
            next = std::make_unique<AboutScreen>();
        audio_.setToggleState(id == "audio", juce::dontSendNotification);
        controllerButton_.setToggleState(id == "controller", juce::dontSendNotification);
        mapping_.setToggleState(id == "mapping", juce::dontSendNotification);
        libraries_.setToggleState(id == "libraries", juce::dontSendNotification);
        about_.setToggleState(id == "about", juce::dontSendNotification);
        firmwares_.setToggleState(id == "firmwares", juce::dontSendNotification);
        if (page_)
            removeChildComponent(page_.get());
        page_ = std::move(next);
        addAndMakeVisible(*page_);
        resized();
    }

    AppController &controller_;
    std::function<void()> close_;
    juce::TextButton audio_, controllerButton_, mapping_, libraries_, about_, firmwares_, closeButton_;
    std::unique_ptr<juce::Component> page_;
};

namespace {
constexpr int kKeyboardFirstNote = 48; // primeira tecla do teclado da tela (C3)
constexpr std::array<int, 18> kButtonVisualOrder{6, 4,  2,  3,  1,  5,  7,  0,  8,
                                                 9, 10, 11, 12, 13, 16, 17, 14, 15};
} // namespace

namespace {
juce::String utf8(const char *s) { return juce::String::fromUTF8(s); }
const std::array<juce::String, 18> &smkButtonNames() {
    static const std::array<juce::String, 18> names{
        "FX",  "SCALE",    "CHORD",   "NOTE REPEAT", "PARA",    "GLOBE",     "PATCH",      "BT", "ARP",
        "SEQ", "SEQ PLAY", "SEQ REC", "OCTAVE-",     "OCTAVE+", "KNOB BANK", "FADER BANK", "<",  ">"};
    return names;
}
void styleLabel(juce::Label &label, float size, juce::Colour colour, bool bold = false) {
    label.setFont(bold ? design::Tokens::titleFont(size, 700) : design::Tokens::bodyFont(size));
    label.setColour(juce::Label::textColourId, colour);
}
void setLabelTextIfChanged(juce::Label &label, const juce::String &text) {
    if (label.getText() != text)
        label.setText(text, juce::dontSendNotification);
}
void addCardValue(design::SectionCard &card, juce::Label &label) {
    label.setJustificationType(juce::Justification::centredLeft);
    styleLabel(label, 13, design::Tokens::textSecondary);
    card.content().addAndMakeVisible(label);
}
ControlKind panelKind(const juce::String &kind) {
    if (kind == "key")
        return ControlKind::Key;
    if (kind == "pad")
        return ControlKind::Pad;
    if (kind == "knob")
        return ControlKind::Knob;
    if (kind == "fader")
        return ControlKind::Fader;
    if (kind == "pitch")
        return ControlKind::PitchWheel;
    if (kind == "mod")
        return ControlKind::ModWheel;
    if (kind == "pedal")
        return ControlKind::Pedal;
    return ControlKind::Button;
}
// Relido a cada abertura da tela: pacotes podem ter sido instalados, atualizados ou removidos.
std::map<juce::String, juce::String> versions;
void reloadVersions() {
    versions.clear();
    for (const auto &firmwareId : cartucho::FirmwareRegistry::instance().ids())
        if (auto firmware = cartucho::FirmwareRegistry::instance().create(firmwareId))
            versions[firmwareId] = firmware->info().version;
}
juce::String versionFor(const juce::String &id) {
    const auto it = versions.find(id);
    return it == versions.end() || it->second.isEmpty() ? juce::String{} : utf8(" · v") + it->second;
}
juce::String noteName(int midi) {
    static constexpr std::array<const char *, 12> names{"C",  "C#", "D",  "D#", "E",  "F",
                                                        "F#", "G",  "G#", "A",  "A#", "B"};
    return utf8(names[static_cast<size_t>(midi % 12)]) + juce::String(midi / 12 - 1);
}
int midiForWhiteIndex(int whiteIndex) {
    static constexpr std::array<int, 7> whitePitchClasses{0, 2, 4, 5, 7, 9, 11};
    return 48 + (whiteIndex / 7) * 12 + whitePitchClasses[static_cast<size_t>(whiteIndex % 7)];
}
} // namespace

class SoundSheetHandle final : public juce::Component {
  public:
    explicit SoundSheetHandle(std::function<void()> dismiss) : dismiss_(std::move(dismiss)) {}
    void mouseDown(const juce::MouseEvent &) override { dismissed_ = false; }
    void mouseDrag(const juce::MouseEvent &event) override {
        if (!dismissed_ && event.getDistanceFromDragStartY() > 64) {
            dismissed_ = true;
            dismiss_();
        }
    }

  private:
    std::function<void()> dismiss_;
    bool dismissed_ = false;
};

juce::String FirmwareScreen::smkButtonName(int index) {
    return juce::isPositiveAndBelow(index, 18) ? smkButtonNames()[static_cast<size_t>(index)]
                                               : juce::String{};
}
int FirmwareScreen::compactPadRow(int index) noexcept {
    return juce::isPositiveAndBelow(index, 16) ? 3 - index / 4 : -1;
}
design::LedButton::Led FirmwareScreen::ledForButton(const cartucho::LedState &state, int index) {
    if (!juce::isPositiveAndBelow(index, 18))
        return design::LedButton::Led::Off;
    const auto bit = uint32_t{1} << index;
    if ((state.buttons & bit) != 0)
        return design::LedButton::Led::On;
    return (state.dimButtons & bit) != 0 ? design::LedButton::Led::Dim : design::LedButton::Led::Off;
}
juce::Colour FirmwareScreen::ledForPad(const cartucho::LedState &state, int index) {
    if (!juce::isPositiveAndBelow(index, 16))
        return design::Tokens::graphite;
    const auto rgb = state.padRgb[static_cast<size_t>(index)];
    return (rgb & 0x00ffffffu) == 0 ? juce::Colours::black
                                    : juce::Colour(static_cast<juce::uint32>(0xff000000u | rgb));
}

FirmwareScreen::FirmwareScreen(AppController &controller) : controller_(controller) {
    setOpaque(true);
    setWantsKeyboardFocus(true);
    styleLabel(shelfTitle_, 11, design::Tokens::textMuted, true);
    shelfTitle_.setText(utf8("ESTANTE"), juce::dontSendNotification);
    styleLabel(title_, 30, design::Tokens::text, true);
    styleLabel(description_, 14, design::Tokens::chrome);
    styleLabel(error_, 12, design::Tokens::warning);
    error_.setVisible(false);
    addAndMakeVisible(shelfTitle_);
    addAndMakeVisible(title_);
    addAndMakeVisible(description_);
    addAndMakeVisible(error_);
    addAndMakeVisible(firmwareGrid_);
    settingsButton_.setTooltip(utf8("Áudio, controlador, mapeamento e sobre"));
    settingsButton_.setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
    settingsButton_.setColour(juce::TextButton::textColourOffId, design::Tokens::text);
    settingsButton_.onClick = [this] { openSettings(false); };
    soundsButton_.setTooltip(utf8("Escolher timbre: busca, favoritos e categorias"));
    soundsButton_.setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
    soundsButton_.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2b2d33));
    soundsButton_.setColour(juce::TextButton::textColourOffId, design::Tokens::text);
    soundsButton_.setColour(juce::TextButton::textColourOnId, design::Tokens::text);
    soundsButton_.onClick = [this] { toggleSounds(); };
    addAndMakeVisible(soundsButton_);
    addAndMakeVisible(settingsButton_);
    for (auto *button : {&liveButton_, &sendToLive_}) {
        button->setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
        button->setColour(juce::TextButton::textColourOffId, design::Tokens::text);
        addAndMakeVisible(*button);
    }
    liveButton_.setComponentID("open-live");
    sendToLive_.setComponentID("send-to-live");
    liveButton_.onClick = [this] {
        if (!Layout::isCompact(getWidth(), getHeight())) {
            if (openLive_)
                openLive_();
            return;
        }
        juce::PopupMenu menu;
        menu.addItem(1, "Abrir Modo Live", static_cast<bool>(openLive_));
        menu.addItem(2, "Enviar para o Live");
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&liveButton_),
                           [safe = juce::Component::SafePointer<FirmwareScreen>(this)](int action) {
                               if (safe == nullptr)
                                   return;
                               if (action == 1 && safe->openLive_)
                                   safe->openLive_();
                               else if (action == 2)
                                   safe->openLiveStore();
                           });
    };
    sendToLive_.onClick = [this] { openLiveStore(); };
    liveStoreViewport_.setScrollBarsShown(true, true);
    mobilePanelViewport_.setScrollBarsShown(true, false);
    mobilePanelViewport_.setSingleStepSizes(44, 44);
    mobilePanelViewport_.setOpaque(false);
    mobilePanelViewport_.setViewedComponent(&panelContent_, false);
    panelContent_.setOpaque(false);
    addAndMakeVisible(mobilePanelViewport_);
    for (auto *label :
         {&controlsKnobsTitle_, &controlsFadersTitle_, &controlsModesTitle_, &controlsTransportTitle_}) {
        styleLabel(*label, 14, design::Tokens::text, true);
        panelContent_.addAndMakeVisible(*label);
    }
    controlsKnobsTitle_.setText(utf8("Knobs K1–K8"), juce::dontSendNotification);
    controlsFadersTitle_.setText(utf8("Faders F1–F4"), juce::dontSendNotification);
    controlsModesTitle_.setText(utf8("Modos"), juce::dontSendNotification);
    controlsTransportTitle_.setText(utf8("Transporte / Oitava"), juce::dontSendNotification);
    compactFirmwareViewport_.setOpaque(false);
    compactFirmwareViewport_.setScrollBarsShown(false, false);
    compactFirmwareViewport_.setViewedComponent(&compactFirmwareContent_, false);
    compactFirmwareContent_.setOpaque(false);
    addAndMakeVisible(compactFirmwareViewport_);
    panelContent_.setInterceptsMouseClicks(false, true);
    firmwareGrid_.setSelectCallback([this](const juce::String &id) {
        juce::String error;
        if (!controller_.setFirmware(1, id, error)) {
            error_.setText(error.isNotEmpty() ? error : utf8("Não foi possível trocar o firmware."),
                           juce::dontSendNotification);
            error_.setVisible(true);
        } else {
            error_.setVisible(false);
        }
        refresh();
    });
    mobileFirmwareSelector_.setTextWhenNothingSelected(utf8("Selecionar firmware"));
    mobileFirmwareSelector_.onChange = [this] {
        const auto id = mobileFirmwareSelector_.getSelectedId();
        if (id <= 0 || id > static_cast<int>(firmwareButtons_.size()))
            return;
        firmwareButtons_[static_cast<size_t>(id - 1)]->onClick();
    };
    addAndMakeVisible(mobileFirmwareSelector_);
    mobileTabs_.setCallback([this](int selected) {
        mobileTabs_.setSelected(selected);
        mobilePanelViewport_.setViewPosition(0, 0);
        resized();
    });
    addAndMakeVisible(mobileTabs_);
    for (auto *button : {&octaveDown_, &octaveUp_}) {
        button->setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
        button->setColour(juce::TextButton::textColourOffId, design::Tokens::text);
        addAndMakeVisible(*button);
    }
    octaveDown_.onClick = [this] {
        keyboardRange_.setValue(juce::jmax(0.0, keyboardRange_.getValue() - 7.0), juce::sendNotification);
    };
    octaveUp_.onClick = [this] {
        keyboardRange_.setValue(juce::jmin(keyboardRange_.getMaximum(), keyboardRange_.getValue() + 7.0),
                                juce::sendNotification);
    };
    keyboardRange_.setSliderStyle(juce::Slider::LinearHorizontal);
    keyboardRange_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    keyboardRange_.setRange(0, 12, 1);
    keyboardRange_.setColour(juce::Slider::trackColourId, design::Tokens::graphiteLight);
    keyboardRange_.setColour(juce::Slider::thumbColourId, design::Tokens::led);
    keyboardRange_.onValueChange = [this] {
        const int first = juce::roundToInt(keyboardRange_.getValue());
        keyboard_->setVisibleWhiteRange(first, keyboardWhiteCount_);
        setLabelTextIfChanged(keyboardRangeLabel_,
                              noteName(midiForWhiteIndex(first)) + " - " +
                                  noteName(midiForWhiteIndex(first + keyboardWhiteCount_ - 1)));
        octaveDown_.setEnabled(first > 0);
        octaveUp_.setEnabled(first < keyboardRange_.getMaximum());
    };
    addAndMakeVisible(keyboardRange_);
    keyboardRangeLabel_.setFont(design::Tokens::valueFont(13, 600));
    keyboardRangeLabel_.setColour(juce::Label::textColourId, design::Tokens::text);
    keyboardRangeLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(keyboardRangeLabel_);
    editMapping_.setCallback([this] { openSettings(true); });
    addAndMakeVisible(editMapping_);
    display_ = std::make_unique<FirmwareDisplay>(controller_);
    display_->onSwipe = [this](int delta) { controller_.stepSound(delta); };
    display_->onTap = [this] { toggleSounds(); };
    addAndMakeVisible(*display_);

    controllerCard_ = std::make_unique<design::SectionCard>(utf8("CONTROLADOR"));
    audioCard_ = std::make_unique<design::SectionCard>(utf8("ÁUDIO"));
    mappingCard_ = std::make_unique<design::SectionCard>(utf8("MAPEAMENTO"));
    addCardValue(*controllerCard_, controllerValue_);
    addCardValue(*audioCard_, audioValue_);
    addCardValue(*mappingCard_, mappingValue_);
    styleLabel(mobileMappingValue_, 12, design::Tokens::textSecondary);
    mobileMappingValue_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(mobileMappingValue_);
    styleLabel(outputIndicator_, 12, design::Tokens::textSecondary);
    outputIndicator_.setJustificationType(juce::Justification::centredLeft);
    outputIndicator_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(outputIndicator_);
    resetMapping_.setColour(juce::TextButton::buttonColourId, design::Tokens::surface);
    resetMapping_.setColour(juce::TextButton::textColourOffId, design::Tokens::warning);
    resetMapping_.onClick = [this] {
        const auto firmware = controller_.activeFirmwareId();
        const auto &info = firmwareMetadata(firmware);
        const auto name = info.name[0] ? juce::String::fromUTF8(info.name) : firmware;
        const auto count = controller_.firmwareMappingsCount(firmware);
        if (count == 0)
            return;
        design::ConfirmDialog::show(this, utf8("Restaurar mapeamento de fábrica?"),
                                    utf8("Isto apaga os ") + juce::String(static_cast<int>(count)) +
                                        utf8(" controles que você mapeou para ") + name +
                                        utf8(". Os outros firmwares não são alterados."),
                                    utf8("Restaurar"), [this, firmware] {
                                        controller_.resetFirmwareMappings(firmware);
                                        refresh();
                                    });
    };
    addAndMakeVisible(*controllerCard_);
    addAndMakeVisible(*audioCard_);
    addAndMakeVisible(*mappingCard_);
    addAndMakeVisible(resetMapping_);

    rebuildFirmwareList();
    configurePanel();
    refresh();
    startTimerHz(30);
}

FirmwareScreen::~FirmwareScreen() { liveStoreViewport_.setViewedComponent(nullptr, false); }

void FirmwareScreen::setOpenLiveCallback(std::function<void()> callback) {
    openLive_ = std::move(callback);
    resized();
}

void FirmwareScreen::openLiveStore() {
    if (liveStore_)
        return;
    if (soundBrowser_)
        toggleSounds();
    settingsDrawer_.reset();
    const auto catalog = controller_.soundCatalog();
    juce::String name;
    if (juce::isPositiveAndBelow(catalog.current, static_cast<int>(catalog.presets.size())))
        name = catalog.presets[static_cast<size_t>(catalog.current)].name;
    liveStore_ = std::make_unique<LiveStoreDialog>(controller_.live(), name);
    liveStore_->onClose = [safe = juce::Component::SafePointer<FirmwareScreen>(this)] {
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->closeLiveStore();
        });
    };
    liveStoreViewport_.setViewedComponent(liveStore_.get(), false);
    addAndMakeVisible(liveStoreViewport_);
    layoutLiveStore();
    liveStore_->grabKeyboardFocus();
}

void FirmwareScreen::closeLiveStore() {
    liveStoreViewport_.setViewedComponent(nullptr, false);
    removeChildComponent(&liveStoreViewport_);
    liveStore_.reset();
    grabKeyboardFocus();
}

void FirmwareScreen::layoutLiveStore() {
    if (!liveStore_)
        return;
    liveStoreViewport_.setBounds(getLocalBounds());
    liveStore_->setSize(juce::jmax(960, liveStoreViewport_.getMaximumVisibleWidth()),
                        juce::jmax(640, liveStoreViewport_.getMaximumVisibleHeight()));
    liveStoreViewport_.toFront(false);
}

void FirmwareScreen::toggleSounds() {
    if (soundBrowser_) {
        if (soundSheetHandle_)
            removeChildComponent(soundSheetHandle_.get());
        soundSheetHandle_.reset();
        removeChildComponent(soundBrowser_.get());
        soundBrowser_.reset();
        soundsButton_.setToggleState(false, juce::dontSendNotification);
        grabKeyboardFocus();
        return;
    }
    soundBrowser_ = std::make_unique<SoundBrowser>(
        controller_,
        cartucho::appDataFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)),
        [this] {
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer<FirmwareScreen>(this)] {
                if (safe != nullptr && safe->soundBrowser_)
                    safe->toggleSounds();
            });
        });
    addAndMakeVisible(*soundBrowser_);
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    const auto sheetBounds = compact ? getLocalBounds() : SoundBrowser::boundsWithin(getLocalBounds());
    soundBrowser_->setBounds(sheetBounds);
    soundBrowser_->toFront(true);
    if (compact) {
        soundSheetHandle_ =
            std::make_unique<SoundSheetHandle>([safe = juce::Component::SafePointer<FirmwareScreen>(this)] {
                juce::MessageManager::callAsync([safe] {
                    if (safe != nullptr && safe->soundBrowser_)
                        safe->toggleSounds();
                });
            });
        addAndMakeVisible(*soundSheetHandle_);
        soundSheetHandle_->setBounds(sheetBounds.getCentreX() - 72, sheetBounds.getY(), 144, 32);
        soundSheetHandle_->toFront(true);
    }
    soundsButton_.setToggleState(true, juce::dontSendNotification);
}

// Chamado na construção e ao fechar os Ajustes: pacotes podem ter sido instalados ou removidos.
void FirmwareScreen::rebuildFirmwareList() {
    reloadVersions();
    firmwareButtons_.clear();
    compactFirmwareChips_.clear();
    mobileFirmwareSelector_.clear(juce::dontSendNotification);
    std::vector<design::FirmwarePadInfo> firmwarePads;
    for (const auto &id : controller_.state().firmwareIds) {
        const auto &metadata = firmwareMetadata(id);
        auto module = cartucho::FirmwareRegistry::instance().create(id);
        const auto info = module ? module->info() : cartucho::FirmwareInfo{id, id, {}, {}, 44100.0};
        const auto name = metadata.name[0] != '\0' ? juce::String::fromUTF8(metadata.name) : id;
        firmwarePads.push_back({id, juce::String::fromUTF8(metadata.shortName), name,
                                juce::String::fromUTF8(metadata.description), "v" + info.version,
                                info.license, metadata.colour});
    }
    firmwareGrid_.setItems(std::move(firmwarePads));
    for (const auto &id : controller_.state().firmwareIds) {
        const auto &metadata = firmwareMetadata(id);
        const auto name = metadata.name[0] != '\0' ? juce::String::fromUTF8(metadata.name) : id;
        auto button = std::make_unique<juce::TextButton>();
        button->setComponentID(id);
        button->setClickingTogglesState(false);
        button->setColour(juce::TextButton::buttonColourId, design::Tokens::surface);
        button->setColour(juce::TextButton::textColourOffId, design::Tokens::text);
        button->onClick = [this, id] {
            juce::String error;
            if (!controller_.setFirmware(1, id, error)) {
                error_.setText(error.isNotEmpty() ? error : utf8("Não foi possível trocar o firmware."),
                               juce::dontSendNotification);
                error_.setVisible(true);
            } else {
                error_.setVisible(false);
            }
            refresh();
        };
        addAndMakeVisible(*button);
        firmwareButtons_.push_back(std::move(button));
        mobileFirmwareSelector_.addItem(name, static_cast<int>(firmwareButtons_.size()));
        auto chip = std::make_unique<juce::TextButton>(name);
        chip->setComponentID(id);
        chip->setClickingTogglesState(true);
        chip->setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
        chip->setColour(juce::TextButton::buttonOnColourId, design::Tokens::accent.withAlpha(.28f));
        chip->setColour(juce::TextButton::textColourOffId, design::Tokens::textSecondary);
        chip->setColour(juce::TextButton::textColourOnId, design::Tokens::text);
        chip->onClick = [this, id] {
            juce::String error;
            if (!controller_.setFirmware(1, id, error)) {
                error_.setText(error.isNotEmpty() ? error : utf8("Não foi possível trocar o firmware."),
                               juce::dontSendNotification);
                error_.setVisible(true);
            } else {
                error_.setVisible(false);
            }
            refresh();
        };
        compactFirmwareContent_.addAndMakeVisible(*chip);
        compactFirmwareChips_.push_back(std::move(chip));
    }
}

void FirmwareScreen::closeSettings() {
    removeChildComponent(settingsDrawer_.get());
    settingsDrawer_.reset();
    rebuildFirmwareList();
    resized();
    refresh();
    grabKeyboardFocus();
}

void FirmwareScreen::openSettings(bool mapping) {
    if (soundBrowser_)
        toggleSounds();
    if (!settingsDrawer_)
        settingsDrawer_ = std::make_unique<FirmwareSettingsDrawer>(controller_, [this] { closeSettings(); });
    addAndMakeVisible(*settingsDrawer_);
    settingsDrawer_->setBounds(getLocalBounds());
    settingsDrawer_->toFront(true);
    if (mapping)
        settingsDrawer_->openMapping();
    settingsDrawer_->grabKeyboardFocus();
}

void FirmwareScreen::configureLearnable(design::Learnable &control, const juce::String &id) {
    control.setMappingTarget(id);
    control.setLearnHooks(
        {[this](const juce::String &target) { return controller_.hasPanelMapping(target); },
         [this](const juce::String &target) {
             const auto split = target.indexOfChar(':');
             if (split < 0)
                 return false;
             const auto kind = target.substring(0, split);
             return controller_.beginPanelLearn(target, panelKind(kind),
                                                target.substring(split + 1).getIntValue());
         },
         [this] { controller_.cancelPanelLearn(); },
         [this](const juce::String &target) { return controller_.forgetPanelMapping(target); },
         [this](const juce::String &) {
             return controller_.panelLearnStatus() == AppController::PanelLearnStatus::Error
                        ? controller_.panelLearnMessage()
                        : juce::String{};
         }});
}

void FirmwareScreen::configurePanel() {
    for (int i = 0; i < 16; ++i) {
        const auto index = static_cast<size_t>(i);
        const auto accent = design::Tokens::track(i / 8);
        pads_[index] = std::make_unique<design::Pad>("P" + juce::String(i + 1), accent);
        configureLearnable(*pads_[index], "pad:" + juce::String(i));
        pads_[index]->setCallback(
            [this, i](float value) { controller_.playFirmwareControl(ControlKind::Pad, i, value); });
        panelContent_.addAndMakeVisible(*pads_[index]);
    }
    for (int i = 0; i < 8; ++i) {
        const auto index = static_cast<size_t>(i);
        knobs_[index] =
            std::make_unique<design::Knob>("K" + juce::String(i + 1), design::Tokens::track(i), 0.5f);
        configureLearnable(*knobs_[index], "knob:" + juce::String(i));
        knobs_[index]->setCallback(
            [this, i](float value) { controller_.playFirmwareControl(ControlKind::Knob, i, value); });
        panelContent_.addAndMakeVisible(*knobs_[index]);
    }
    for (int i = 0; i < 4; ++i) {
        const auto index = static_cast<size_t>(i);
        faders_[index] =
            std::make_unique<design::Fader>(utf8("F") + juce::String(i + 1), design::Tokens::accent, 0.75f);
        configureLearnable(*faders_[index], "fader:" + juce::String(i));
        faders_[index]->setCallback(
            [this, i](float value) { controller_.playFirmwareControl(ControlKind::Fader, i, value); });
        panelContent_.addAndMakeVisible(*faders_[index]);
    }
    for (int i = 0; i < 18; ++i) {
        const auto index = static_cast<size_t>(i);
        buttons_[index] = std::make_unique<design::LedButton>(smkButtonName(i), design::Tokens::accent);
        configureLearnable(*buttons_[index], "button:" + juce::String(i));
        buttons_[index]->setCallback([this, i](bool on) {
            controller_.playFirmwareControl(ControlKind::Button, i, on ? 1.0f : 0.0f);
            if (on)
                juce::Timer::callAfterDelay(120, [controller = &controller_, i] {
                    controller->playFirmwareControl(ControlKind::Button, i, 0.0f);
                });
        });
        panelContent_.addAndMakeVisible(*buttons_[index]);
    }
    wheels_[0] = std::make_unique<design::Fader>("PITCH", design::Tokens::led, 0.5f, 0.5f);
    wheels_[0]->setResetOnRelease(true);
    wheels_[0]->setWheelStyle(true);
    wheels_[1] = std::make_unique<design::Fader>("MOD", design::Tokens::led, 0.0f);
    wheels_[1]->setWheelStyle(true);
    configureLearnable(*wheels_[0], "pitch:0");
    configureLearnable(*wheels_[1], "mod:0");
    wheels_[0]->setCallback([this](float value) {
        controller_.playFirmwareControl(ControlKind::PitchWheel, 0, (value - 0.5f) * 2.0f);
    });
    wheels_[1]->setCallback(
        [this](float value) { controller_.playFirmwareControl(ControlKind::ModWheel, 0, value); });
    panelContent_.addAndMakeVisible(*wheels_[0]);
    panelContent_.addAndMakeVisible(*wheels_[1]);
    keyboard_ = std::make_unique<design::PianoKeyboard>(37, kKeyboardFirstNote);
    configureLearnable(*keyboard_, "key:0");
    keyboard_->setCallback([this](int note, bool down, float velocity) {
        // O board do firmware conta as 37 teclas do SMK-37 a partir de 0; o teclado da tela começa em 48.
        controller_.playFirmwareControl(ControlKind::Key, note - kKeyboardFirstNote, down ? velocity : 0.0f,
                                        false, static_cast<uint8_t>(note));
    });
    panelContent_.addAndMakeVisible(*keyboard_);
    panelTitle_.setText(utf8("M-VAVE · SMK-37"), juce::dontSendNotification);
    panelTitle_.setFont(design::Tokens::valueFont(12, 700));
    panelTitle_.setColour(juce::Label::textColourId, design::Tokens::chrome);
    addAndMakeVisible(panelTitle_);
}

void FirmwareScreen::paint(juce::Graphics &g) {
    design::PaintMeasurement measurement("FirmwareScreen");
    if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop) {
        g.fillAll(design::Tokens::graphite);
        return;
    }
    if (!faceplateImage_.isValid()) {
        g.fillAll(design::Tokens::graphite);
        return;
    }
    g.drawImageAt(faceplateImage_, 0, 0);
}

void FirmwareScreen::rebuildFaceplateCache() {
    const juce::Point<int> size(getWidth(), getHeight());
    if (faceplateImage_.isValid() && faceplateSize_ == size)
        return;
    faceplateSize_ = size;
    faceplateImage_ = juce::Image(juce::Image::RGB, juce::jmax(1, size.x), juce::jmax(1, size.y), true);
    juce::Graphics cached(faceplateImage_);
    drawBackground(cached);
}

void FirmwareScreen::drawBackground(juce::Graphics &g) {
    using design::Tokens;
    g.fillAll(Tokens::background);
    // Moldura do display: vidro preto brilhante num aro rebaixado, como a tela de um sintetizador.
    const auto drawBezel = [&g](juce::Rectangle<float> frame, float radius) {
        g.setColour(juce::Colours::black.withAlpha(.35f));
        g.fillRoundedRectangle(frame.translated(0, 5).expanded(2.0f, 1.0f), radius + 2.0f);
        g.setColour(juce::Colours::black.withAlpha(.7f));
        g.fillRoundedRectangle(frame.translated(0, 2), radius);
        juce::ColourGradient rim(juce::Colour(0xff3a3d44), 0, frame.getY(), juce::Colour(0xff060708), 0,
                                 frame.getBottom(), false);
        g.setGradientFill(rim);
        g.fillRoundedRectangle(frame, radius);
        auto glass = frame.reduced(6.0f);
        g.setColour(Tokens::displayGlass);
        g.fillRoundedRectangle(glass, radius - 3.0f);
        g.setColour(juce::Colours::black);
        g.drawRoundedRectangle(glass, radius - 3.0f, 1.5f);
        g.setColour(juce::Colours::white.withAlpha(.14f));
        g.drawRoundedRectangle(frame.reduced(.5f), radius, 1.0f);
        // Reflexo do vidro: faixa diagonal suave no alto.
        juce::ColourGradient reflection(juce::Colours::white.withAlpha(.045f), glass.getX(), glass.getY(),
                                        juce::Colours::transparentWhite,
                                        glass.getX() + glass.getWidth() * .5f,
                                        glass.getY() + glass.getHeight() * .4f, false);
        g.setGradientFill(reflection);
        g.fillRoundedRectangle(glass, radius - 3.0f);
    };
    if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop) {
        Tokens::drawPanel(g, getLocalBounds().toFloat(), Tokens::aluminiumDark);
        drawBezel(display_->getBounds().toFloat().expanded(8.0f), 10.0f);
        const auto plate = mobilePanelViewport_.getBounds().toFloat().expanded(4);
        g.setColour(juce::Colours::black.withAlpha(.22f));
        g.fillRoundedRectangle(plate, 10.0f);
        return;
    }
    const float w = (float)getWidth(), h = (float)getHeight();
    // Laterais de nogueira e o painel preto fosco entre elas.
    constexpr float cheek = 22.0f;
    Tokens::drawWood(g, {1.0f, 1.0f, cheek, h - 2.0f}, 5.0f);
    Tokens::drawWood(g, {w - cheek - 1.0f, 1.0f, cheek, h - 2.0f}, 5.0f);
    const juce::Rectangle<float> panel(cheek + 2.0f, 0.0f, w - 2 * cheek - 4.0f, h);
    Tokens::drawPanel(g, panel, Tokens::aluminiumDark);
    g.setColour(juce::Colours::white.withAlpha(.07f));
    g.drawLine(panel.getX(), 1.0f, panel.getRight(), 1.0f, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(.8f));
    g.drawLine(panel.getX(), 0.5f, panel.getX(), h, 1.0f);
    g.drawLine(panel.getRight(), 0.5f, panel.getRight(), h, 1.0f);
    // A marca cabe ao lado das ações no cabeçalho largo.
    if (w >= 1000.0f) {
        const float right = w - 90.0f;
        g.setFont(Tokens::titleFont(18.0f, 700).withExtraKerningFactor(.28f));
        g.setColour(Tokens::silk);
        g.drawText("SYNTH HUB", juce::Rectangle<float>(right - 300.0f, 9.0f, 300.0f, 22.0f),
                   juce::Justification::centredRight, false);
        g.setFont(Tokens::valueFont(11.0f, 600).withExtraKerningFactor(.18f));
        g.setColour(Tokens::led);
        g.drawText(utf8("SMK-37 · FIRMWARE HUB"),
                   juce::Rectangle<float>(right - 300.0f, 32.0f, 300.0f, 14.0f),
                   juce::Justification::centredRight, false);
    }
    // Filete separando o cabeçalho e a faixa de programas do painel de controles.
    g.setColour(Tokens::silk.withAlpha(.16f));
    g.drawLine(panel.getX() + 6.0f, 176.0f, panel.getRight() - 6.0f, 176.0f, 1.0f);
    // Seções serigrafadas.
    Tokens::drawSection(g, geo_.wheelsPadsWell.toFloat(), utf8("RODAS  ·  16 PADS"));
    Tokens::drawSection(g, geo_.buttonsWell.toFloat(), utf8("MODOS  ·  SEQUENCIADOR  ·  OITAVA  ·  BANCOS"));
    Tokens::drawSection(g, geo_.knobsWell.toFloat(), utf8("KNOBS  K1 — K8"));
    Tokens::drawSection(g, geo_.fadersWell.toFloat(), utf8("FADERS  F1 — F4"));
    Tokens::drawSection(g, geo_.keyboardWell.toFloat(), utf8("TECLADO  ·  37 TECLAS"));
    drawBezel(geo_.bezel.toFloat(), 12.0f);
}

FirmwareScreen::DesktopGeometry FirmwareScreen::computeDesktopGeometry(int w, int h) {
    DesktopGeometry geo;
    constexpr int margin = 34, gap = 14, labelBand = 26;
    const int boardTop = 186;
    const int keyboardHeight = 88; // teclas altas o bastante para tocar na tela
    const int boardBottom = h - 14 - keyboardHeight - gap;
    const int boardHeight = juce::jmax(300, boardBottom - boardTop);
    geo.keyboardWell = {margin, boardBottom + gap, w - 2 * margin, keyboardHeight};
    // Display: o maior possível (até 480, o dobro do aparelho) que cabe na altura da área central.
    const int displaySide = juce::jlimit(240, 480, boardHeight - 36);
    const int bezelSide = displaySide + 36;
    const int bezelY = boardTop + (boardHeight - bezelSide) / 2;
    // Largura das colunas: pads e knobs ajustam-se ao que sobra ao lado do display.
    const int wheelsBlock = 2 * 42 + 8;
    int pad = juce::jlimit(48, 76, (boardHeight - 6 * 32 - 34 - 16 - labelBand - 8) / 4 - 6);
    int knobCell = 84;
    const int fixed = 2 * margin + 2 * gap + bezelSide;
    for (;; pad -= 2) {
        const int left = wheelsBlock + 12 + 4 * (pad + 6) + 22;
        knobCell = (w - fixed - left - 24) / 4;
        if (knobCell >= 70 || pad <= 48)
            break;
    }
    knobCell = juce::jlimit(62, 92, knobCell);
    const int leftWidth = wheelsBlock + 12 + 4 * (pad + 6) + 22;
    const int rightWidth = 4 * knobCell + 24;
    const int free = w - 2 * margin - leftWidth - rightWidth - bezelSide - 2 * gap;
    const int centreX = margin + leftWidth + gap + juce::jmax(0, free) / 2;
    geo.pad = pad;
    geo.knobCell = knobCell;
    geo.bezel = {centreX, bezelY, bezelSide, bezelSide};
    geo.display = geo.bezel.reduced(18);
    const int padsHeight = labelBand + 4 * (pad + 6) + 8;
    geo.wheelsPadsWell = {margin, boardTop, leftWidth, padsHeight};
    geo.buttonsWell = {margin, boardTop + padsHeight + 10, leftWidth, boardHeight - padsHeight - 10};
    geo.buttonRow = juce::jlimit(30, 42, (geo.buttonsWell.getHeight() - labelBand - 10) / 6);
    geo.knobHeight = juce::jlimit(84, 108, knobCell + 20);
    const int rightX = w - margin - rightWidth;
    const int knobsHeight = labelBand + 2 * geo.knobHeight + 10;
    geo.knobsWell = {rightX, boardTop, rightWidth, knobsHeight};
    geo.fadersWell = {rightX, boardTop + knobsHeight + 10, rightWidth, boardHeight - knobsHeight - 10};
    return geo;
}

bool FirmwareScreen::keyPressed(const juce::KeyPress &key) {
    if (liveStore_ && key == juce::KeyPress::escapeKey) {
        closeLiveStore();
        return true;
    }
    if (soundBrowser_ && key == juce::KeyPress::escapeKey) {
        toggleSounds();
        return true;
    }
    if (settingsDrawer_ && key == juce::KeyPress::escapeKey) {
        closeSettings();
        grabKeyboardFocus();
        return true;
    }
    return false;
}

void FirmwareScreen::refresh() {
    const auto now = juce::Time::getMillisecondCounter();
    for (auto &item : pads_)
        item->tickLearn(now);
    for (auto &item : faders_)
        item->tickLearn(now);
    for (auto &item : knobs_)
        item->tickLearn(now);
    for (auto &item : buttons_)
        item->tickLearn(now);
    for (auto &item : wheels_)
        item->tickLearn(now);
    keyboard_->tickLearn(now);
    const auto state = controller_.state();
    const auto outputName = controller_.audioOutputName();
    const auto outputText = controller_.audioOutputIsBluetooth()
                                ? utf8("Saída Bluetooth")
                                : (outputName.isEmpty() || outputName.containsIgnoreCase("default")
                                       ? utf8("Saída padrão do aparelho")
                                       : outputName);
    setLabelTextIfChanged(outputIndicator_, outputText);
    const auto active = controller_.activeFirmwareId();
    firmwareGrid_.setActive(active);
    const auto &meta = firmwareMetadata(active);
    const auto name = meta.name[0] != '\0' ? juce::String::fromUTF8(meta.name) : active;
    setLabelTextIfChanged(title_, name.isNotEmpty() ? name : utf8("Firmware"));
    for (auto &chip : compactFirmwareChips_)
        chip->setToggleState(chip->getComponentID() == active, juce::dontSendNotification);
    setLabelTextIfChanged(description_, juce::String::fromUTF8(meta.description) + "  ·  " +
                                            firmwareCategoryName(meta.category) + versionFor(active));
    for (size_t i = 0; i < firmwareButtons_.size(); ++i) {
        auto &button = firmwareButtons_[i];
        const auto id = button->getComponentID();
        const auto &item = firmwareMetadata(id);
        const auto itemName = item.name[0] != '\0' ? juce::String::fromUTF8(item.name) : id;
        const auto category = firmwareCategoryName(item.category);
        const auto buttonText = juce::String::fromUTF8("■  ") + itemName + "\n" + category;
        if (button->getButtonText() != buttonText)
            button->setButtonText(buttonText);
        const auto buttonColour = id == active ? item.colour.withAlpha(.20f) : design::Tokens::surface;
        if (button->findColour(juce::TextButton::buttonColourId) != buttonColour)
            button->setColour(juce::TextButton::buttonColourId, buttonColour);
        if (button->findColour(juce::TextButton::textColourOffId) != item.colour)
            button->setColour(juce::TextButton::textColourOffId, item.colour);
        const int selectorId = static_cast<int>(i) + 1;
        if (id == active && mobileFirmwareSelector_.getSelectedId() != selectorId)
            mobileFirmwareSelector_.setSelectedId(selectorId, juce::dontSendNotification);
    }
    const auto device = std::find_if(state.devices.begin(), state.devices.end(), [](const auto &d) {
        return d.connected && d.enabled && isControllerDevice(d);
    });
    controllerCard_->setIndicatorColour(device == state.devices.end() ? design::Tokens::warning
                                                                      : design::Tokens::success);
    const bool bluetooth = controller_.audioOutputIsBluetooth();
    audioCard_->setIndicatorColour(controller_.audioIsActive() && !bluetooth ? design::Tokens::success
                                                                             : design::Tokens::warning);
    setLabelTextIfChanged(controllerValue_, device == state.devices.end()
                                                ? utf8("USB · sem controlador")
                                                : utf8("USB · ") + device->name + utf8(" · conectado"));
    const auto output = controller_.audioOutputName();
    const double latency = controller_.audioLatencyMs();
    setLabelTextIfChanged(audioValue_,
                          bluetooth ? utf8("Bluetooth: atraso alto nas notas · use fone ou caixa com fio")
                                    : utf8("Áudio ") + (output.isNotEmpty() ? output : utf8("indisponível")) +
                                          utf8(" · ") + juce::String(controller_.audioBufferSize()) +
                                          utf8(" amostras · ") +
                                          (latency > 0.0 ? juce::String(latency, 1) + " ms" : utf8("—")));
    const auto firmwareId = controller_.activeFirmwareId();
    const auto mappedCount = controller_.firmwareMappingsCount(firmwareId);
    mappingCard_->setIndicatorColour(mappedCount > 0 ? design::Tokens::success
                                                     : juce::Colours::transparentBlack);
    const auto &firmwareInfo = firmwareMetadata(firmwareId);
    const auto firmwareName = firmwareInfo.name[0] ? juce::String::fromUTF8(firmwareInfo.name) : firmwareId;
    resetMapping_.setEnabled(mappedCount > 0);
    const auto resetText =
        mappedCount > 0
            ? (getWidth() <= 360
                   ? utf8("Restaurar")
                   : (getWidth() < 700 ? utf8("Restaurar fábrica") : utf8("Restaurar mapeamento de fábrica")))
            : (getWidth() <= 360
                   ? utf8("Sem mapas")
                   : (getWidth() < 700 ? utf8("Sem mapeamentos") : utf8("Sem mapeamentos personalizados")));
    if (resetMapping_.getButtonText() != resetText)
        resetMapping_.setButtonText(resetText);
    setLabelTextIfChanged(mappingValue_, firmwareName + utf8(" · ") +
                                             juce::String(static_cast<int>(mappedCount)) +
                                             utf8(" controles"));
    const auto deviceName = device == state.devices.end() ? utf8("Sem controlador") : device->name;
    setLabelTextIfChanged(mobileMappingValue_,
                          deviceName + utf8(" · ") +
                              (bluetooth ? utf8("Bluetooth: atraso alto")
                                         : (output.isNotEmpty() ? output : utf8("sem áudio"))) +
                              utf8(" · ") + firmwareName + utf8(" · ") +
                              juce::String(static_cast<int>(mappedCount)) + utf8(" mapeados"));
    AppController::FirmwarePanelState panel;
    if (controller_.copyFirmwarePanelState(1, panel)) {
        for (int i = 0; i < 16; ++i)
            pads_[static_cast<size_t>(i)]->setActive((panel.pads & (uint32_t{1} << i)) != 0);
        for (int i = 0; i < 8; ++i)
            knobs_[static_cast<size_t>(i)]->setValue(panel.knobs[static_cast<size_t>(i)],
                                                     juce::dontSendNotification);
        for (int i = 0; i < 4; ++i) // faders físicos aparecem na tela (sem reenviar ao firmware)
            if (!faders_[static_cast<size_t>(i)]->isMouseButtonDown())
                faders_[static_cast<size_t>(i)]->setValue(panel.faders[static_cast<size_t>(i)]);
        Framebuffer display;
        cartucho::LedState leds;
        if (controller_.copyFirmwareDisplay(1, display, leds)) {
            for (int i = 0; i < 16; ++i) {
                pads_[static_cast<size_t>(i)]->setLedColour(ledForPad(leds, i));
            }
            for (int i = 0; i < 18; ++i)
                buttons_[static_cast<size_t>(i)]->setLed(ledForButton(leds, i));
            for (int i = 0; i < 37; ++i)
                keyboard_->setLed(kKeyboardFirstNote + i,
                                  ((leds.keys | leds.dimKeys | panel.keys) & (uint64_t{1} << i)) != 0);
        }
    }
}

void FirmwareScreen::timerCallback() {
    static int measuredFrames = 0;
    static double maximumFramePaintMs = 0.0;
    maximumFramePaintMs = juce::jmax(maximumFramePaintMs, design::Tokens::takePaintDuration());
    if (++measuredFrames >= 30) {
        juce::Logger::writeToLog(juce::String::fromUTF8("SMK-37 paint sum maximum/30 frames: ") +
                                 juce::String(maximumFramePaintMs, 3) + " ms");
        measuredFrames = 0;
        maximumFramePaintMs = 0.0;
    }
    refresh();
}

void FirmwareScreen::resized() {
    const int w = getWidth(), h = getHeight();
    error_.setVisible(error_.getText().isNotEmpty());
    const auto formFactor = Layout::formFactorFor(w, h);
    const bool useMobileLayout = formFactor != FormFactor::Desktop;
    liveButton_.setButtonText(useMobileLayout ? "Live" : "Modo Live");
    liveButton_.setEnabled(useMobileLayout || static_cast<bool>(openLive_));
    sendToLive_.setVisible(!useMobileLayout);
    if (useMobileLayout) {
        // MIDI workstation: operation buttons remain visible in every auxiliary view.
        const bool landscape = w > h;
        const int gap = 6;
        const int width = juce::jmax(1, w - 2 * gap);
        display_->setCompactStyle(true);
        for (auto &pad : pads_)
            pad->setCompactStyle(true);
        for (auto &knob : knobs_)
            knob->setCompactStyle(true);
        for (auto &button : buttons_)
            button->setCompactStyle(true);
        for (auto *component : std::initializer_list<juce::Component *>{
                 &title_, &shelfTitle_, &description_, controllerCard_.get(), audioCard_.get(),
                 mappingCard_.get(), &editMapping_, &resetMapping_, &panelTitle_, &firmwareGrid_,
                 &compactFirmwareViewport_, &octaveDown_, &octaveUp_, &keyboardRange_, &keyboardRangeLabel_,
                 &controlsKnobsTitle_, &controlsFadersTitle_, &controlsModesTitle_, &controlsTransportTitle_})
            component->setVisible(false);
        for (auto &button : firmwareButtons_)
            button->setVisible(false);
        for (auto &chip : compactFirmwareChips_)
            chip->setVisible(false);
        for (auto &wheel : wheels_)
            wheel->setVisible(false);

        mobileFirmwareSelector_.setVisible(true);
        mobileFirmwareSelector_.setBounds(gap, gap, width - 220, 40);
        liveButton_.setBounds(w - 214, gap, 62, 40);
        soundsButton_.setVisible(true);
        soundsButton_.setBounds(w - 146, gap, 76, 40);
        settingsButton_.setVisible(true);
        settingsButton_.setBounds(w - 64, gap, 58, 40);
        outputIndicator_.setVisible(true);
        outputIndicator_.setBounds(gap, 48, width / 2, 20);
        mobileMappingValue_.setVisible(true);
        mobileMappingValue_.setBounds(gap + width / 2, 48, width / 2, 20);
        error_.setBounds(gap, 68, width, error_.isVisible() ? 20 : 0);
        const bool shortLandscape = landscape && h < 300;
        if (shortLandscape) {
            outputIndicator_.setVisible(false);
            mobileMappingValue_.setVisible(false);
            error_.setBounds(gap, 48, width, 20);
        }
        const int top = (shortLandscape ? 48 : 70) + (error_.isVisible() ? 20 : 0);
        const int displayWidth = landscape ? juce::jlimit(160, 240, width / 3) : width;
        display_->setVisible(true);
        display_->setBounds(gap, top, displayWidth, landscape ? 48 : 90);
        mobileTabs_.setVisible(true);
        mobileTabs_.setBounds(landscape ? displayWidth + 2 * gap : gap, landscape ? top : top + 94,
                              landscape ? width - displayWidth - gap : width, 40);

        const int panelTop = landscape ? top + 54 : top + 140;
        const int panelHeight = juce::jmax(1, h - panelTop - gap);
        // Two rows in landscape, three in portrait. No scrolling to reach transport.
        const int columns = landscape ? 9 : 6;
        const int rows = 18 / columns;
        const int buttonHeight = 48;
        const int buttonArea = rows * (buttonHeight + gap);
        const int visibleWorkHeight = juce::jmax(1, panelHeight - buttonArea - gap);
        const int workHeight = juce::jmax(landscape ? 112 : 240, visibleWorkHeight);
        mobilePanelViewport_.setVisible(true);
        mobilePanelViewport_.setBounds(gap, panelTop, width, visibleWorkHeight);
        mobilePanelViewport_.setScrollBarsShown(workHeight > visibleWorkHeight, false);
        mobilePanelViewport_.setViewPosition(0, 0);
        panelContent_.setSize(mobilePanelViewport_.getMaximumVisibleWidth(), workHeight);
        const int cell = width / columns;
        for (int slot = 0; slot < 18; ++slot) {
            auto &button = buttons_[static_cast<size_t>(kButtonVisualOrder[static_cast<size_t>(slot)])];
            addAndMakeVisible(*button);
            button->setBounds(gap + (slot % columns) * cell,
                              h - gap - buttonArea + (slot / columns) * (buttonHeight + gap), cell - gap,
                              buttonHeight);
        }
        const int tab = mobileTabs_.selected();
        const bool controls = tab == 0;
        const int controlWidth = panelContent_.getWidth();
        const int knobArea = landscape ? controlWidth * 2 / 3 : controlWidth;
        const int knobHeight = landscape ? workHeight / 2 : workHeight / 3;
        for (int i = 0; i < 8; ++i) {
            knobs_[i]->setVisible(controls);
            knobs_[i]->setBounds((i % 4) * knobArea / 4, (i / 4) * knobHeight, knobArea / 4 - gap,
                                 knobHeight);
        }
        for (int i = 0; i < 4; ++i) {
            faders_[i]->setVisible(controls);
            const int faderArea = landscape ? controlWidth - knobArea : controlWidth;
            faders_[i]->setBounds((landscape ? knobArea : 0) + i * faderArea / 4,
                                  landscape ? 0 : knobHeight * 2, faderArea / 4 - gap,
                                  landscape ? workHeight : workHeight - knobHeight * 2);
        }
        for (int i = 0; i < 16; ++i) {
            pads_[i]->setVisible(tab == 1);
            const int padColumns = landscape ? 8 : 4;
            pads_[i]->setBounds((i % padColumns) * controlWidth / padColumns,
                                (i / padColumns) * workHeight / (16 / padColumns),
                                controlWidth / padColumns - gap, workHeight / (16 / padColumns) - gap);
        }
        keyboard_->setVisible(tab == 2);
        keyboard_->setVisibleWhiteRange(0, landscape ? 22 : 14);
        keyboard_->setBounds(0, 0, controlWidth, workHeight);
        rebuildFaceplateCache();
        if (settingsDrawer_)
            settingsDrawer_->setBounds(getLocalBounds());
        if (soundBrowser_) {
            const auto sheetBounds = getLocalBounds();
            soundBrowser_->setBounds(sheetBounds);
            if (soundSheetHandle_)
                soundSheetHandle_->setBounds(sheetBounds.getCentreX() - 72, sheetBounds.getY(), 144, 32);
        }
        liveButton_.toFront(false);
        if (settingsDrawer_)
            settingsDrawer_->toFront(false);
        if (soundBrowser_)
            soundBrowser_->toFront(false);
        if (soundSheetHandle_)
            soundSheetHandle_->toFront(false);
        layoutLiveStore();
        return;
    }
    for (auto &button : buttons_)
        panelContent_.addAndMakeVisible(*button);
    display_->setCompactStyle(false);
    display_->setVisible(true);
    compactFirmwareViewport_.setVisible(false);
    outputIndicator_.setVisible(false);
    controlsModesTitle_.setVisible(false);
    controlsKnobsTitle_.setVisible(false);
    controlsFadersTitle_.setVisible(false);
    controlsTransportTitle_.setVisible(false);
    for (auto &pad : pads_)
        pad->setCompactStyle(false);
    for (auto &knob : knobs_)
        knob->setCompactStyle(false);
    for (auto &button : buttons_)
        button->setCompactStyle(false);
    octaveDown_.setVisible(false);
    octaveUp_.setVisible(false);
    keyboardRange_.setVisible(false);
    keyboardRangeLabel_.setVisible(false);
    for (auto &chip : compactFirmwareChips_)
        chip->setVisible(false);
    mobileFirmwareSelector_.setVisible(false);
    settingsButton_.setVisible(true);
    soundsButton_.setVisible(true);
    title_.setFont(design::Tokens::titleFont(30.0f, 700));
    mobilePanelViewport_.setVisible(true);
    mobilePanelViewport_.setScrollBarsShown(false, false);
    mobilePanelViewport_.setBounds(0, 0, w, h);
    panelContent_.setSize(w, h);
    firmwareGrid_.setVisible(true);
    firmwareGrid_.setDetailVisible(false);
    mobileTabs_.setVisible(false);
    editMapping_.setLabel(utf8("Editar mapeamento"));
    shelfTitle_.setVisible(true);
    for (auto &button : firmwareButtons_)
        button->setVisible(false);
    controllerCard_->setVisible(true);
    audioCard_->setVisible(true);
    mappingCard_->setVisible(true);
    mobileMappingValue_.setVisible(false);
    resetMapping_.setVisible(true);
    editMapping_.setVisible(true);
    panelTitle_.setVisible(true);
    for (auto &item : pads_)
        item->setVisible(true);
    for (auto &item : faders_)
        item->setVisible(true);
    for (auto &item : knobs_)
        item->setVisible(true);
    for (auto &item : buttons_)
        item->setVisible(true);
    for (auto &item : wheels_)
        item->setVisible(true);
    keyboard_->setVisible(true);
    keyboard_->setVisibleWhiteRange(0, keyboard_->whiteKeyCount());
    shelfTitle_.setVisible(false);
    title_.setVisible(true);
    description_.setVisible(true);
    firmwareGrid_.setVisible(true);
    const bool wideHeader = w >= 1000;
    title_.setBounds(40, 7, w - (wideHeader ? 700 : 540), 30);
    description_.setBounds(40, 36, w - (wideHeader ? 700 : 540), 20);
    error_.setBounds(24, 56, w - 48, 22);
    firmwareGrid_.setBounds(32, 66, w - 64, 66);
    geo_ = computeDesktopGeometry(w, h);
    display_->setBounds(geo_.display);
    settingsButton_.setBounds(w - 76, 6, 46, 46);
    const int actionShift = wideHeader ? 168 : 0;
    soundsButton_.setBounds(w - 482 - actionShift, 9, 88, 40);
    sendToLive_.setBounds(w - 386 - actionShift, 9, 170, 40);
    liveButton_.setBounds(w - 208 - actionShift, 9, 124, 40);
    panelTitle_.setBounds(geo_.bezel.getX() + (geo_.bezel.getWidth() - 260) / 2, geo_.bezel.getY() + 1, 260,
                          16);
    {
        const auto &well = geo_.wheelsPadsWell;
        const int top = well.getY() + 28;
        const int padsHeight = 4 * (geo_.pad + 6) - 6;
        const int wheelX = well.getX() + 12;
        wheels_[0]->setBounds(wheelX, top, 42, padsHeight);
        wheels_[1]->setBounds(wheelX + 46, top, 42, padsHeight);
        const int padX = wheelX + 100;
        for (int i = 0; i < 16; ++i)
            pads_[static_cast<size_t>(i)]->setBounds(padX + (i % 4) * (geo_.pad + 6),
                                                     top + (i / 4) * (geo_.pad + 6), geo_.pad, geo_.pad);
    }
    {
        const auto &well = geo_.knobsWell;
        for (int i = 0; i < 8; ++i)
            knobs_[static_cast<size_t>(i)]->setBounds(well.getX() + 12 + (i % 4) * geo_.knobCell,
                                                      well.getY() + 26 + (i / 4) * geo_.knobHeight,
                                                      geo_.knobCell - 2, geo_.knobHeight - 2);
    }
    {
        const auto &well = geo_.fadersWell;
        for (int i = 0; i < 4; ++i)
            faders_[static_cast<size_t>(i)]->setBounds(well.getX() + 12 + i * geo_.knobCell, well.getY() + 26,
                                                       geo_.knobCell - 2, well.getHeight() - 34);
    }
    {
        const auto &well = geo_.buttonsWell;
        const int columns = 3, cellWidth = (well.getWidth() - 24) / columns;
        for (int slot = 0; slot < 18; ++slot) {
            const int i = kButtonVisualOrder[static_cast<size_t>(slot)];
            // 18 botões em 3 colunas × 6 linhas; a ordem visual vem de kButtonVisualOrder (6 por linha).
            const int column = slot % 6 < 3 ? slot % 6 : (slot % 6) - 3;
            const int row = (slot / 6) * 2 + (slot % 6 < 3 ? 0 : 1);
            buttons_[static_cast<size_t>(i)]->setBounds(well.getX() + 12 + column * cellWidth,
                                                        well.getY() + 26 + row * geo_.buttonRow,
                                                        cellWidth - 4, geo_.buttonRow - 4);
        }
    }
    keyboard_->setBounds(geo_.keyboardWell.reduced(12, 0).withTrimmedTop(24).withTrimmedBottom(10));
    const int statusY = 132;
    const int statusW = (w - 64) / 5;
    controllerCard_->setBounds(32, statusY - 10, statusW - 8, 48);
    audioCard_->setBounds(32 + statusW, statusY - 10, statusW - 8, 48);
    mappingCard_->setBounds(32 + 2 * statusW, statusY - 10, statusW - 8, 48);
    resetMapping_.setBounds(32 + 3 * statusW, statusY - 10, statusW - 8, 48);
    editMapping_.setBounds(32 + 4 * statusW, statusY - 10, statusW - 8, 48);
    for (auto *card : {controllerCard_.get(), audioCard_.get(), mappingCard_.get()})
        card->content().getChildComponent(0)->setBounds(card->content().getLocalBounds().reduced(2));
    controllerValue_.setFont(design::Tokens::bodyFont(13));
    audioValue_.setFont(design::Tokens::bodyFont(13));
    mappingValue_.setFont(design::Tokens::bodyFont(13));
    // SectionCard layouts the mapping summary together with the other status values.
    rebuildFaceplateCache();
    liveButton_.toFront(false);
    sendToLive_.toFront(false);
    if (settingsDrawer_)
        settingsDrawer_->toFront(false);
    if (soundBrowser_) {
        soundBrowser_->setBounds(SoundBrowser::boundsWithin(getLocalBounds()));
        soundBrowser_->toFront(false);
    }
    if (soundSheetHandle_)
        soundSheetHandle_->toFront(false);
    layoutLiveStore();
}

} // namespace cartucho::ui
