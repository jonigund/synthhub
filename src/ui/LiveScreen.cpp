#include "LiveScreen.h"
#include "Theme.h"
#include <cmath>

namespace cartucho::ui {

void LiveScreen::Faceplate::paint(juce::Graphics &g) {
    auto bounds = getLocalBounds().toFloat().reduced(1);
    design::Tokens::drawPanel(g, bounds, design::Tokens::aluminiumDark, 16);
    g.setColour(design::Tokens::border);
    g.drawRoundedRectangle(bounds, 16, 1);
    const auto bottom = static_cast<float>(getHeight() - 8);
    for (auto point : {juce::Point<float>{8, 8}, {1192, 8}, {8, bottom}, {1192, bottom}})
        design::Tokens::drawScrew(g, point, 2.5f);
    g.setColour(design::Tokens::graphite);
    g.fillRoundedRectangle(108, 2, 192, 192, 8);
    g.fillRoundedRectangle(304, 98, 614, 158, 8);
}

class LiveScreen::Display final : public juce::Component {
  public:
    void update(live::LiveBackend &backend) {
        Framebuffer frame;
        const bool available = backend.copyDisplay(frame);
        if (!available && available_ && backend.status().loading)
            return;
        if (available && (!available_ || frame.writes != writes_ || frame.pixels != pixels_)) {
            for (int y = 0; y < Framebuffer::kHeight; ++y)
                for (int x = 0; x < Framebuffer::kWidth; ++x) {
                    const auto pixel = frame.pixels[static_cast<size_t>(y * Framebuffer::kWidth + x)];
                    image_.setPixelAt(
                        x, y,
                        juce::Colour::fromRGB(static_cast<juce::uint8>(((pixel >> 11) & 31) * 255 / 31),
                                              static_cast<juce::uint8>(((pixel >> 5) & 63) * 255 / 63),
                                              static_cast<juce::uint8>((pixel & 31) * 255 / 31)));
                }
            writes_ = frame.writes;
            pixels_ = frame.pixels;
            repaint();
        }
        if (available_ != available) {
            available_ = available;
            repaint();
        }
    }
    void paint(juce::Graphics &g) override {
        g.fillAll(juce::Colours::black);
        if (available_)
            g.drawImage(image_, getLocalBounds().toFloat());
        else {
            g.setColour(Theme::textSecondary);
            g.setFont(Theme::bodyFont(15));
            g.drawFittedText("Escolha um som", getLocalBounds().reduced(10), juce::Justification::centred, 2);
        }
    }

  private:
    juce::Image image_{juce::Image::RGB, Framebuffer::kWidth, Framebuffer::kHeight, true};
    uint64_t writes_ = 0;
    std::array<uint16_t, Framebuffer::kWidth * Framebuffer::kHeight> pixels_{};
    bool available_ = false;
};

// Encoder infinito: passos inteiros, sem saturar ao chegar às pontas de um valor normalizado.
class LiveScreen::Encoder final : public juce::Component {
  public:
    Encoder(int index, live::LiveBackend &backend)
        : index_(index), backend_(backend), knob_("K" + juce::String(index + 1), Theme::accent) {
        knob_.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(knob_);
        setWantsKeyboardFocus(true);
        setTitle("Knob " + juce::String(index + 1));
        setComponentID("live-knob-" + juce::String(index));
    }
    void resized() override { knob_.setBounds(getLocalBounds()); }
    void setValue(float value) {
        phase_ = value;
        knob_.setValue(value);
    }
    void mouseDown(const juce::MouseEvent &e) override {
        lastY_ = e.position.y;
        remainder_ = 0;
    }
    void mouseDrag(const juce::MouseEvent &e) override {
        remainder_ += (lastY_ - e.position.y) / 4.0f;
        lastY_ = e.position.y;
        const auto steps = static_cast<int>(remainder_);
        remainder_ -= static_cast<float>(steps);
        turn(steps);
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &wheel) override {
        const float delta = wheel.deltaY != 0 ? wheel.deltaY : wheel.deltaX;
        if (delta != 0)
            turn(delta > 0 ? 1 : -1);
    }
    bool keyPressed(const juce::KeyPress &key) override {
        if (key == juce::KeyPress::upKey || key == juce::KeyPress::rightKey) {
            turn(1);
            return true;
        }
        if (key == juce::KeyPress::downKey || key == juce::KeyPress::leftKey) {
            turn(-1);
            return true;
        }
        return false;
    }

  private:
    void turn(int steps) {
        if (steps != 0) {
            phase_ += static_cast<float>(steps) / 64.0f;
            phase_ -= std::floor(phase_);
            knob_.setValue(phase_);
            backend_.control(ControlKind::Knob, index_, static_cast<float>(steps), true);
        }
    }
    int index_;
    live::LiveBackend &backend_;
    design::Knob knob_;
    float lastY_ = 0, remainder_ = 0, phase_ = 0.5f;
};

class LiveScreen::PanelButton final : public juce::Component {
  public:
    explicit PanelButton(juce::String name) : button_(std::move(name)) {
        button_.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(button_);
        setWantsKeyboardFocus(true);
    }
    void resized() override { button_.setBounds(getLocalBounds()); }
    void setLed(design::LedButton::Led led) { button_.setLed(led); }
    void mouseDown(const juce::MouseEvent &) override {
        if (onPress)
            onPress(true);
    }
    void mouseUp(const juce::MouseEvent &) override {
        if (onPress)
            onPress(false);
    }
    bool keyPressed(const juce::KeyPress &key) override {
        if (key != juce::KeyPress::spaceKey && key != juce::KeyPress::returnKey)
            return false;
        if (onPress) {
            onPress(true);
            onPress(false);
        }
        return true;
    }
    std::function<void(bool)> onPress;

  private:
    design::LedButton button_;
};

LiveScreen::LiveScreen(live::LiveBackend &backend) : backend_(backend) {
    title_.setText(juce::String::fromUTF8("Modo Live · SMK-37"), juce::dontSendNotification);
    title_.setFont(Theme::displayFont(24));
    for (auto *label : {&title_, &playing_, &position_, &error_}) {
        label->setColour(juce::Label::textColourId, Theme::text);
        addAndMakeVisible(*label);
    }
    playing_.setFont(Theme::bodyFont(18, 600));
    error_.setColour(juce::Label::textColourId, Theme::warning);
    borrow_.onClick = [this] {
        backend_.setPadsToFirmware(!backend_.status().padsToFirmware);
        refresh();
    };
    addAndMakeVisible(borrow_);
    back_.setComponentID("leave-live");
    back_.onClick = [this] {
        if (onBack_)
            onBack_();
    };
    addChildComponent(back_);
    viewport_.setViewedComponent(&panel_, false);
    addAndMakeVisible(viewport_);
    display_ = std::make_unique<Display>();
    display_->setComponentID("live-display");
    panel_.addAndMakeVisible(*display_);
    for (int i = 0; i < 16; ++i) {
        auto &pad = pads_[static_cast<size_t>(i)];
        pad = std::make_unique<design::Pad>(juce::String{}, Theme::accent);
        pad->setComponentID("live-pad-" + juce::String(i));
        pad->setCallback([this, i](float value) {
            heldPads_[static_cast<size_t>(i)] = value > 0;
            backend_.control(ControlKind::Pad, i, value, false);
            refresh();
        });
        panel_.addAndMakeVisible(*pad);
        auto &label = padNames_[static_cast<size_t>(i)];
        label.setInterceptsMouseClicks(false, false);
        label.setJustificationType(juce::Justification::centred);
        label.setFont(Theme::bodyFont(12, 600));
        label.setColour(juce::Label::textColourId, Theme::text);
        pad->addAndMakeVisible(label);
    }
    for (int i = 0; i < 8; ++i) {
        knobs_[static_cast<size_t>(i)] = std::make_unique<Encoder>(i, backend_);
        panel_.addAndMakeVisible(*knobs_[static_cast<size_t>(i)]);
    }
    for (int i = 0; i < 4; ++i) {
        auto &fader = faders_[static_cast<size_t>(i)];
        fader = std::make_unique<design::Fader>("F" + juce::String(i + 1), Theme::accent);
        fader->setComponentID("live-fader-" + juce::String(i));
        fader->setCallback([this, i](float value) { backend_.control(ControlKind::Fader, i, value, false); });
        panel_.addAndMakeVisible(*fader);
    }
    for (int i = 0; i < 2; ++i) {
        auto &wheel = wheels_[static_cast<size_t>(i)];
        wheel = std::make_unique<design::Fader>(i == 0 ? "PITCH" : "MOD", Theme::accent, i == 0 ? 0.5f : 0.0f,
                                                i == 0 ? 0.5f : 0.0f);
        wheel->setWheelStyle(true);
        wheel->setResetOnRelease(i == 0);
        wheel->setCallback([this, i](float value) {
            backend_.control(i == 0 ? ControlKind::PitchWheel : ControlKind::ModWheel, 0,
                             i == 0 ? value * 2.0f - 1.0f : value, false);
        });
        panel_.addAndMakeVisible(*wheel);
    }
    constexpr std::array<const char *, 18> names{
        "FX",  "SCALE",     "CHORD",    "NOTE\nREPEAT", "PARA",    "GLOBE",     "PATCH",      "BT", "ARP",
        "SEQ", "SEQ\nPLAY", "SEQ\nREC", "OCTAVE-",      "OCTAVE+", "KNOB BANK", "FADER BANK", "<",  ">"};
    for (int i = 0; i < 18; ++i) {
        auto &button = buttons_[static_cast<size_t>(i)];
        button = std::make_unique<PanelButton>(juce::String::fromUTF8(names[static_cast<size_t>(i)]));
        button->setComponentID("live-button-" + juce::String(i));
        button->onPress = [this, i](bool down) {
            heldButtons_[static_cast<size_t>(i)] = down;
            backend_.control(ControlKind::Button, i, down ? 1.0f : 0.0f, false);
        };
        panel_.addAndMakeVisible(*button);
    }
    keyboard_.setComponentID("live-keyboard");
    keyboard_.setVisibleWhiteRange(0, keyboard_.whiteKeyCount());
    keyboard_.setCallback([this](int note, bool down, float velocity) {
        heldKeys_[static_cast<size_t>(note - 48)] = down;
        backend_.control(ControlKind::Key, note - 48, down ? velocity : 0.0f, false);
    });
    panel_.addAndMakeVisible(keyboard_);
    backend_.setActive(true);
    refresh();
    startTimerHz(30);
}

LiveScreen::~LiveScreen() {
    stopTimer();
    // Fechar a tela deve soltar o que foi tocado nela antes de devolver o painel normal.
    for (int i = 0; i < 37; ++i)
        if (heldKeys_[static_cast<size_t>(i)])
            backend_.control(ControlKind::Key, i, 0, false);
    for (int i = 0; i < 16; ++i)
        if (heldPads_[static_cast<size_t>(i)])
            backend_.control(ControlKind::Pad, i, 0, false);
    for (int i = 0; i < 18; ++i)
        if (heldButtons_[static_cast<size_t>(i)])
            backend_.control(ControlKind::Button, i, 0, false);
    backend_.setPadsToFirmware(false);
    backend_.setActive(false);
}

void LiveScreen::timerCallback() { refresh(); }

void LiveScreen::refresh() {
    const auto state = backend_.status();
    const auto playing = state.playingBank >= 0 && state.playingOption >= 0
                             ? backend_.scene(state.playingBank, state.playingOption)
                             : std::nullopt;
    playing_.setText(playing ? playing->name : "Nenhum som selecionado", juce::dontSendNotification);
    position_.setText(
        "Banco mostrado: " + juce::String(state.bank + 1) + juce::String::fromUTF8(" · Tocando: ") +
            (playing ? "banco " + juce::String(state.playingBank + 1) + juce::String::fromUTF8(", opção ") +
                           juce::String(state.playingOption + 1)
                     : juce::String::fromUTF8("—")) +
            (state.loading ? juce::String::fromUTF8(" · Carregando…") : ""),
        juce::dontSendNotification);
    error_.setText(state.error, juce::dontSendNotification);
    borrow_.setButtonText(state.padsToFirmware ? "Devolver pads ao Live" : "Usar pads no instrumento");
    live::Panel panel;
    const bool hasPanel = backend_.copyPanel(panel);
    for (int i = 0; i < 8; ++i) {
        bool occupied = false;
        for (int option = 0; option < 8; ++option)
            occupied |= backend_.scene(i, option).has_value();
        auto &bankPad = *pads_[static_cast<size_t>(i)];
        auto &optionPad = *pads_[static_cast<size_t>(i + 8)];
        const auto scene = backend_.scene(state.bank, i);
        padNames_[static_cast<size_t>(i)].setText(state.padsToFirmware ? "P" + juce::String(i + 1)
                                                                       : "Banco " + juce::String(i + 1),
                                                  juce::dontSendNotification);
        padNames_[static_cast<size_t>(i + 8)].setText(
            state.padsToFirmware
                ? "P" + juce::String(i + 9)
                : juce::String(i + 1) + juce::String::fromUTF8(" · ") + (scene ? scene->name : "Vazia") +
                      (scene && !scene->available ? "\nInstrumento ausente" : ""),
            juce::dontSendNotification);
        if (state.padsToFirmware) {
            for (int index : {i, i + 8}) {
                pads_[static_cast<size_t>(index)]->setLedColour(
                    hasPanel ? juce::Colour(0xff000000u | panel.leds.padRgb[static_cast<size_t>(index)])
                             : juce::Colours::black);
                pads_[static_cast<size_t>(index)]->setActive(hasPanel && (panel.pads & (1u << index)) != 0);
            }
        } else {
            bankPad.setLedColour(occupied ? Theme::accent : juce::Colours::black);
            bankPad.setActive(state.bank == i);
            optionPad.setLedColour(scene && scene->available ? juce::Colour(scene->colour)
                                                             : juce::Colours::black);
            optionPad.setActive(state.playingBank == state.bank && state.playingOption == i);
        }
        padNames_[static_cast<size_t>(i)].setColour(juce::Label::textColourId, bankPad.labelColour());
        padNames_[static_cast<size_t>(i + 8)].setColour(juce::Label::textColourId, optionPad.labelColour());
    }
    for (int i = 0; i < 37; ++i)
        keyboard_.setLed(i + 48, hasPanel && (panel.keys & (uint64_t{1} << i)) != 0);
    for (int i = 0; i < 8; ++i)
        if (hasPanel &&
            (i == 4 || (playing && (playing->firmware == "atelier" || playing->firmware == "sf2player"))))
            knobs_[static_cast<size_t>(i)]->setValue(panel.knobs[static_cast<size_t>(i)]);
    for (int i = 0; i < 4; ++i)
        faders_[static_cast<size_t>(i)]->setValue(hasPanel ? panel.faders[static_cast<size_t>(i)] : 0);
    for (int i = 0; i < 18; ++i)
        buttons_[static_cast<size_t>(i)]->setLed(
            hasPanel && (panel.leds.buttons & (1u << i))      ? design::LedButton::Led::On
            : hasPanel && (panel.leds.dimButtons & (1u << i)) ? design::LedButton::Led::Dim
                                                              : design::LedButton::Led::Off);
    display_->update(backend_);
}

void LiveScreen::paint(juce::Graphics &g) { g.fillAll(Theme::background); }

void LiveScreen::setBackCallback(std::function<void()> callback) {
    onBack_ = std::move(callback);
    back_.setVisible(static_cast<bool>(onBack_));
    resized();
}

bool LiveScreen::keyPressed(const juce::KeyPress &key) {
    if (key == juce::KeyPress::escapeKey && onBack_) {
        onBack_();
        return true;
    }
    return false;
}

void LiveScreen::resized() {
    auto area = getLocalBounds().reduced(20);
    auto heading = area.removeFromTop(36);
    if (getWidth() < 760 && back_.isVisible()) {
        back_.setButtonText("Voltar");
        back_.setBounds(heading.removeFromLeft(84));
        heading.removeFromLeft(8);
        borrow_.setBounds(heading);
        title_.setBounds(area.removeFromTop(32));
    } else {
        if (back_.isVisible()) {
            back_.setButtonText("Voltar ao instrumento");
            back_.setBounds(heading.removeFromLeft(200));
            heading.removeFromLeft(12);
        }
        borrow_.setBounds(heading.removeFromRight(230));
        title_.setBounds(heading);
    }
    playing_.setBounds(area.removeFromTop(28));
    position_.setBounds(area.removeFromTop(24));
    error_.setBounds(area.removeFromTop(24));
    viewport_.setBounds(area);
    const int horizontalScroll = viewport_.getWidth() < 1200 ? viewport_.getScrollBarThickness() : 0;
    panel_.setSize(1200, juce::jmax(460, viewport_.getHeight() - horizontalScroll));
    // Disposição do aparelho: third_party/firmwares/skiff/design/mockups/smk37_pads_A.png.
    for (int i = 0; i < 2; ++i)
        wheels_[static_cast<size_t>(i)]->setBounds(8 + i * 48, 24, 44, 190);
    display_->setBounds(114, 8, 180, 180);
    for (int i = 0; i < 8; ++i)
        knobs_[static_cast<size_t>(i)]->setBounds(310 + i * 76, 0, 72, 100);
    for (int i = 0; i < 16; ++i) {
        auto &pad = *pads_[static_cast<size_t>(i)];
        pad.setBounds(310 + (i % 8) * 76, 104 + (i / 8) * 76, 70, 70);
        padNames_[static_cast<size_t>(i)].setBounds(pad.getLocalBounds().reduced(4));
    }
    for (int i = 0; i < 4; ++i)
        faders_[static_cast<size_t>(i)]->setBounds(928 + i * 66, 8, 62, 120);
    // Seis botões sob o display; doze sob os faders, como no painel físico.
    constexpr std::array<int, 6> left{14, 15, 16, 17, 12, 13};
    constexpr std::array<int, 12> right{8, 3, 1, 2, 5, 7, 6, 4, 0, 9, 10, 11};
    for (int i = 0; i < 6; ++i)
        buttons_[static_cast<size_t>(left[static_cast<size_t>(i)])]->setBounds(114 + (i % 2) * 92,
                                                                               196 + (i / 2) * 34, 88, 30);
    for (int i = 0; i < 12; ++i)
        buttons_[static_cast<size_t>(right[static_cast<size_t>(i)])]->setBounds(924 + (i % 6) * 44,
                                                                                160 + (i / 6) * 48, 42, 44);
    keyboard_.setBounds(8, 310, 1180, panel_.getHeight() - 320);
}

} // namespace cartucho::ui
