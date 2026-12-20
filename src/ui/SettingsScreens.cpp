#include "SettingsScreens.h"
#include "Layout.h"
#include "design/Tokens.h"
#include <cmath>

namespace cartucho::ui {

struct SettingsHomeScreen::Card final : juce::TextButton {
    Card(juce::String title, juce::String description, juce::String screen)
        : juce::TextButton(title), destination(std::move(screen)), detail(std::move(description)) {
        setClickingTogglesState(false);
        setColour(juce::TextButton::buttonColourId, design::Tokens::surface);
        setColour(juce::TextButton::textColourOffId, design::Tokens::text);
        setColour(juce::TextButton::buttonOnColourId, design::Tokens::surfaceRaised);
    }
    void paintButton(juce::Graphics &g, bool hovered, bool down) override {
        if (compactRow) {
            auto bounds = getLocalBounds().toFloat().reduced(1);
            g.setColour(down || hovered ? design::Tokens::surfaceRaised : design::Tokens::surface);
            g.fillRoundedRectangle(bounds, 10);
            g.setColour(hovered ? design::Tokens::accent : design::Tokens::border);
            g.drawRoundedRectangle(bounds, 10, 1);
            g.setColour(design::Tokens::text);
            g.setFont(design::Tokens::bodyFont(15, 600));
            g.drawText(getButtonText(), 14, 5, getWidth() - 28, 23, juce::Justification::centredLeft, true);
            g.setColour(design::Tokens::textSecondary);
            g.setFont(design::Tokens::bodyFont(12));
            g.drawText(detail, 14, 28, getWidth() - 28, 22, juce::Justification::centredLeft, true);
            return;
        }
        auto bounds = getLocalBounds().toFloat().reduced(1);
        g.setColour(down || hovered ? design::Tokens::surfaceRaised : design::Tokens::surface);
        g.fillRoundedRectangle(bounds, 18);
        g.setColour(hovered ? design::Tokens::accent : design::Tokens::border);
        g.drawRoundedRectangle(bounds, 18, hovered ? 2.0f : 1.0f);
        g.setColour(design::Tokens::accent);
        g.fillRoundedRectangle(14, 16, 4, getHeight() - 32.0f, 2);
        g.setFont(design::Tokens::titleFont(18));
        g.setColour(design::Tokens::text);
        g.drawText(getButtonText(), 30, 18, getWidth() - 48, 26, juce::Justification::centredLeft);
        g.setFont(design::Tokens::bodyFont(13));
        g.setColour(design::Tokens::textSecondary);
        g.drawFittedText(detail, {30, 50, getWidth() - 48, getHeight() - 58}, juce::Justification::topLeft,
                         2);
    }
    juce::String destination, detail;
    bool compactRow = false;
};

SettingsHomeScreen::SettingsHomeScreen() {
    title_.setText(juce::String::fromUTF8("Ajustes"), juce::dontSendNotification);
    title_.setFont(design::Tokens::titleFont(30));
    title_.setColour(juce::Label::textColourId, design::Tokens::text);
    subtitle_.setText(juce::String::fromUTF8("Configure seu palco e seus controladores."),
                      juce::dontSendNotification);
    subtitle_.setFont(design::Tokens::bodyFont(14));
    subtitle_.setColour(juce::Label::textColourId, design::Tokens::textSecondary);
    addAndMakeVisible(title_);
    addAndMakeVisible(subtitle_);
    addAndMakeVisible(back_);
    viewport_.setViewedComponent(&content_, false);
    viewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport_);
    const std::array<std::array<const char *, 3>, 9> entries{{
        {{"Firmwares / biblioteca", "Instale e escolha instrumentos", "library"}},
        {{"Conex\u00e3o", "Conecte controladores MIDI", "connect"}},
        {{"Mapeamento", "Aprenda controles por toque longo", "map"}},
        {{"Roteamento", "Distribua teclas e pads pelas pistas", "routing"}},
        {{"Setlist", "Organize m\u00fasicas para tocar", "setlist"}},
        {{"Monitor MIDI", "Veja as mensagens recebidas", "monitor"}},
        {{"Criar perfil", "Descubra os controles do teclado", "profile"}},
        {{"\u00c1udio", "Sa\u00edda, taxa e tamanho do buffer", "audio"}},
        {{"Sobre", "Vers\u00f5es, licen\u00e7as e cr\u00e9ditos", "about"}},
    }};
    for (const auto &entry : entries) {
        auto card = std::make_unique<Card>(juce::String::fromUTF8(entry[0]), juce::String::fromUTF8(entry[1]),
                                           entry[2]);
        card->onClick = [this, target = card->destination] {
            // No desktop, o cartão "Firmwares / biblioteca" abre a tela de pacotes.
            if (open_)
                open_(target == "library" && !compactLayout_ ? juce::String("firmwares") : target);
        };
        content_.addAndMakeVisible(*card);
        cards_.push_back(std::move(card));
    }
}
SettingsHomeScreen::~SettingsHomeScreen() = default;

void SettingsHomeScreen::paint(juce::Graphics &g) { g.fillAll(design::Tokens::background); }
void SettingsHomeScreen::resized() {
    auto bounds = getLocalBounds().reduced(getWidth() < 700 ? 18 : 32);
    back_.setBounds(bounds.removeFromTop(44).removeFromLeft(112));
    title_.setBounds(bounds.removeFromTop(40));
    subtitle_.setBounds(bounds.removeFromTop(34));
    viewport_.setBounds(bounds);
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    if (compact) {
        compactLayout_ = true;
        int width = viewport_.getMaximumVisibleWidth();
        back_.setVisible(false);
        title_.setFont(design::Tokens::titleFont(22));
        subtitle_.setFont(design::Tokens::bodyFont(14));
        back_.setBounds(getWidth() - 128, 4, 110, 48);
        title_.setText(juce::String::fromUTF8("Ajustes"), juce::dontSendNotification);
        title_.setBounds(18, 8, getWidth() - 164, 34);
        subtitle_.setText(juce::String::fromUTF8("Áudio, bibliotecas e informações do aplicativo."),
                          juce::dontSendNotification);
        subtitle_.setBounds(18, 48, getWidth() - 36, 24);
        viewport_.setBounds(16, 82, getWidth() - 32, juce::jmax(0, getHeight() - 96));
        width = viewport_.getMaximumVisibleWidth();
        for (auto &card : cards_) {
            const bool shown = card->destination == "audio" || card->destination == "library" ||
                               card->destination == "about";
            card->setVisible(shown);
            card->compactRow = true;
            if (card->destination == "library") {
                card->setButtonText(juce::String::fromUTF8("Bibliotecas SF2"));
                card->detail = juce::String::fromUTF8("Adicionar e escolher bancos SoundFont");
            } else if (card->destination == "audio") {
                card->setButtonText(juce::String::fromUTF8("Áudio"));
                card->detail = juce::String::fromUTF8("Saída, taxa e tamanho do buffer");
            } else if (card->destination == "about") {
                card->setButtonText(juce::String::fromUTF8("Sobre e licenças"));
                card->detail = juce::String::fromUTF8("Versões, licenças e créditos");
            }
        }
        // A ordem compacta segue as seções do contrato: Áudio, Bibliotecas SF2 e Sobre.
        const std::array<const char *, 3> compactOrder{{"audio", "library", "about"}};
        for (int row = 0; row < static_cast<int>(compactOrder.size()); ++row)
            for (auto &card : cards_)
                if (card->destination == compactOrder[static_cast<size_t>(row)])
                    card->setBounds(0, row * 64, width, 56);
        content_.setSize(width, static_cast<int>(compactOrder.size()) * 64);
        return;
    }
    if (compactLayout_) {
        back_.setVisible(true);
        title_.setText(juce::String::fromUTF8("Ajustes"), juce::dontSendNotification);
        title_.setFont(design::Tokens::titleFont(30));
        subtitle_.setText(juce::String::fromUTF8("Configure seu palco e seus controladores."),
                          juce::dontSendNotification);
        subtitle_.setFont(design::Tokens::bodyFont(14));
        for (auto &card : cards_) {
            card->setVisible(true);
            card->compactRow = false;
            if (card->destination == "library") {
                card->setButtonText(juce::String::fromUTF8("Firmwares / biblioteca"));
                card->detail = juce::String::fromUTF8("Instale e escolha instrumentos");
            } else if (card->destination == "audio") {
                card->setButtonText(juce::String::fromUTF8("Áudio"));
                card->detail = juce::String::fromUTF8("Saída, taxa e tamanho do buffer");
            } else if (card->destination == "about") {
                card->setButtonText(juce::String::fromUTF8("Sobre"));
                card->detail = juce::String::fromUTF8("Versões, licenças e créditos");
            }
        }
        viewport_.setBounds(bounds);
        compactLayout_ = false;
    }
    const int width = juce::jmax(1, viewport_.getMaximumVisibleWidth() - 8);
    const int columns = width >= 900 ? 3 : width >= 580 ? 2 : 1;
    const int gap = 12;
    const int cardWidth = (width - gap * (columns - 1)) / columns;
    const int cardHeight = width < 580 ? 92 : 116;
    const int rows = (static_cast<int>(cards_.size()) + columns - 1) / columns;
    for (int i = 0; i < static_cast<int>(cards_.size()); ++i)
        cards_[static_cast<size_t>(i)]->setBounds((i % columns) * (cardWidth + gap),
                                                  (i / columns) * (cardHeight + gap), cardWidth, cardHeight);
    content_.setSize(width, rows * (cardHeight + gap));
}

SettingsDetailScreen::SettingsDetailScreen(juce::String title, std::unique_ptr<juce::Component> screen,
                                           std::function<void()> back)
    : screen_(std::move(screen)) {
    title_.setText(juce::String::fromUTF8("· ") + title, juce::dontSendNotification);
    title_.setFont(design::Tokens::titleFont(17));
    title_.setColour(juce::Label::textColourId, design::Tokens::text);
    back_.setCallback(std::move(back));
    addAndMakeVisible(back_);
    addAndMakeVisible(title_);
    addAndMakeVisible(*screen_);
}
void SettingsDetailScreen::paint(juce::Graphics &g) { g.fillAll(design::Tokens::background); }
void SettingsDetailScreen::resized() {
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    if (compact) {
        back_.setBounds(12, 8, 112, 48);
        title_.setBounds(136, 8, getWidth() - 148, 48);
        screen_->setBounds(0, 60, getWidth(), juce::jmax(0, getHeight() - 60));
        return;
    }
    back_.setBounds(16, 8, 112, 42);
    title_.setBounds(140, 8, getWidth() - 156, 42);
    screen_->setBounds(0, 58, getWidth(), juce::jmax(0, getHeight() - 58));
}

AudioSettingsScreen::AudioSettingsScreen(AppController &controller) : controller_(controller) {
    outputIndicator_ = design::Tokens::warning;
    outputLabel_.setText(juce::String::fromUTF8("Sa\u00edda de \u00e1udio"), juce::dontSendNotification);
    rateLabel_.setText(juce::String::fromUTF8("Taxa de amostragem"), juce::dontSendNotification);
    bufferLabel_.setText(juce::String::fromUTF8("Buffer \u00b7 aplicado na hora"),
                         juce::dontSendNotification);
    for (auto *label : {&outputLabel_, &rateLabel_, &bufferLabel_}) {
        label->setFont(design::Tokens::bodyFont(14, 600));
        label->setColour(juce::Label::textColourId, design::Tokens::text);
        addAndMakeVisible(label);
    }
    for (auto *label : {&latency_, &warning_, &status_}) {
        label->setFont(design::Tokens::bodyFont(13));
        label->setColour(juce::Label::textColourId, design::Tokens::textSecondary);
        addAndMakeVisible(label);
    }
    warning_.setColour(juce::Label::textColourId, design::Tokens::warning);
    for (auto *combo : {&output_, &rate_}) {
        combo->setColour(juce::ComboBox::backgroundColourId, design::Tokens::graphiteMid);
        combo->setColour(juce::ComboBox::textColourId, design::Tokens::chrome);
        combo->setColour(juce::ComboBox::outlineColourId, design::Tokens::chrome.withAlpha(.16f));
        combo->setColour(juce::ComboBox::arrowColourId, design::Tokens::led);
        combo->setColour(juce::ComboBox::focusedOutlineColourId, design::Tokens::accent);
    }
    output_.onChange = [this] {
        auto name = output_.getText();
        if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop &&
            name == juce::String::fromUTF8("Saída padrão do aparelho")) {
            for (const auto &candidate : outputNames_)
                if (candidate.containsIgnoreCase("system default") || candidate.equalsIgnoreCase("default")) {
                    name = candidate;
                    break;
                }
        }
        if (output_.getSelectedId() > 0 && !controller_.setAudioOutput(name))
            status_.setText(juce::String::fromUTF8("A sa\u00edda n\u00e3o aceitou a altera\u00e7\u00e3o."),
                            juce::dontSendNotification);
        refresh();
    };
    rate_.addItem("44.100 Hz", 1);
    rate_.addItem("48.000 Hz", 2);
    rate_.addItem("88.200 Hz", 3);
    rate_.addItem("96.000 Hz", 4);
    rate_.addItem(juce::String::fromUTF8("—"), 5);
    rate_.onChange = [this] {
        static constexpr double rates[]{44100.0, 48000.0, 88200.0, 96000.0};
        if (rate_.getSelectedId() >= 1 && rate_.getSelectedId() <= 4 &&
            !controller_.setAudioSampleRate(rates[rate_.getSelectedId() - 1]))
            status_.setText(juce::String::fromUTF8("Taxa indispon\u00edvel nesta sa\u00edda."),
                            juce::dontSendNotification);
        refresh();
    };
    buffers_.setCallback([this](int index) {
        constexpr int sizes[]{64, 128, 256, 512};
        if (!controller_.setAudioBuffer(sizes[index]))
            status_.setText(juce::String::fromUTF8("Buffer indispon\u00edvel nesta sa\u00edda."),
                            juce::dontSendNotification);
        else
            status_.setText(juce::String::fromUTF8("Buffer aplicado."), juce::dontSendNotification);
        refresh();
    });
    startAudio_.setCallback([this] {
        if (controller_.startAudio())
            status_.setText(juce::String::fromUTF8("Áudio iniciado."), juce::dontSendNotification);
        else
            status_.setText(juce::String::fromUTF8("Não foi possível iniciar o áudio."),
                            juce::dontSendNotification);
        refresh();
    });
    addAndMakeVisible(startAudio_);
    for (auto *component : {static_cast<juce::Component *>(&output_), static_cast<juce::Component *>(&rate_),
                            static_cast<juce::Component *>(&buffers_)})
        addAndMakeVisible(component);
    refresh();
    startTimerHz(2);
}
void AudioSettingsScreen::refresh() {
    const auto names = controller_.audioOutputNames();
    outputNames_ = names;
    const auto selected = controller_.audioOutputName();
    const bool active = controller_.audioIsActive();
    const auto nextIndicator = active ? design::Tokens::success : design::Tokens::warning;
    if (outputIndicator_ != nextIndicator) {
        outputIndicator_ = nextIndicator;
        repaint();
    }
    const int placeholder = active ? 0 : 1;
    if (output_.getNumItems() != names.size() + placeholder || (active && output_.getText() != selected)) {
        output_.clear(juce::dontSendNotification);
        if (!active)
            output_.addItem(juce::String::fromUTF8("Nenhuma saída ativa"), 1);
        const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
        for (int i = 0; i < names.size(); ++i) {
            auto label = names[i];
            if (compact && (label.containsIgnoreCase("system default") || label.equalsIgnoreCase("default")))
                label = juce::String::fromUTF8("Saída padrão do aparelho");
            output_.addItem(label, i + 1 + placeholder);
        }
        const int found = names.indexOf(selected);
        output_.setSelectedId(active && found >= 0 ? found + 1 : 1, juce::dontSendNotification);
    }
    const double rate = controller_.audioSampleRate();
    static constexpr double rates[]{44100.0, 48000.0, 88200.0, 96000.0};
    if (active) {
        for (int i = 0; i < 4; ++i)
            if (std::abs(rate - rates[i]) < 1.0)
                rate_.setSelectedId(i + 1, juce::dontSendNotification);
    } else {
        rate_.setSelectedId(5, juce::dontSendNotification);
    }
    static constexpr int sizes[]{64, 128, 256, 512};
    for (int i = 0; i < 4; ++i)
        if (controller_.audioBufferSize() == sizes[i])
            buffers_.setSelected(i);
    latency_.setText(active ? juce::String::fromUTF8("Latência real · ") +
                                  juce::String(controller_.audioLatencyMs(), 1) + " ms"
                            : juce::String::fromUTF8("Áudio não iniciado"),
                     juce::dontSendNotification);
    startAudio_.setVisible(!active);
    for (auto *control : {static_cast<juce::Component *>(&output_), static_cast<juce::Component *>(&rate_),
                          static_cast<juce::Component *>(&buffers_)})
        control->setEnabled(active);
    warning_.setText(
        controller_.audioIsBluetooth()
            ? juce::String::fromUTF8(
                  "\u26a0 Bluetooth adiciona atraso alto. Use uma sa\u00edda cabeada para tocar ao vivo.")
            : juce::String{},
        juce::dontSendNotification);
}
void AudioSettingsScreen::paint(juce::Graphics &g) {
    design::PaintMeasurement measurement("AudioSettingsScreen");
    if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop) {
        g.fillAll(design::Tokens::background);
        return;
    }
    auto plate = getLocalBounds().toFloat().reduced(1);
    design::Tokens::drawPanel(g, plate, design::Tokens::aluminiumDark, 12);
    design::Tokens::drawBevel(g, plate, 12);
    // Os três rebaixos usam as mesmas medidas do resized(): rótulo 24 + controle + respiro de 12 em cima e
    // embaixo.
    g.setColour(design::Tokens::graphite.withAlpha(.94f));
    g.fillRoundedRectangle(14.0f, 14.0f, plate.getWidth() - 26.0f, 90.0f, 12);
    g.fillRoundedRectangle(14.0f, 118.0f, plate.getWidth() - 26.0f, 90.0f, 12);
    g.fillRoundedRectangle(14.0f, 222.0f, plate.getWidth() - 26.0f, plate.getHeight() - 236.0f, 12);
    design::Tokens::drawLedGlow(g, {40.0f, 38.0f}, 12.0f, outputIndicator_, .48f);
    g.setColour(outputIndicator_);
    g.fillEllipse(36.0f, 34.0f, 8.0f, 8.0f);
}
void AudioSettingsScreen::resized() {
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
        Layout::fitScrollable(scrollViewport_, scrollContent_, getWidth(), getHeight(), 460);

    if (Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop) {
        const int margin = 16, width = scrollContent_.getWidth() - 2 * margin;
        int y = 12;
        outputLabel_.setBounds(margin, y, width, 22);
        y += 24;
        output_.setBounds(margin, y, width, 56);
        y += 64;
        rateLabel_.setBounds(margin, y, width, 22);
        y += 24;
        rate_.setBounds(margin, y, width, 56);
        y += 64;
        bufferLabel_.setBounds(margin, y, width, 22);
        y += 24;
        buffers_.setBounds(margin, y, width, 48);
        y += 56;
        latency_.setBounds(margin, y, width, 28);
        y += 30;
        if (startAudio_.isVisible())
            startAudio_.setBounds(margin, y, width, 48), y += 52;
        warning_.setBounds(margin, y, width, 52);
        y += 52;
        status_.setBounds(margin, y, width, 28);
        return;
    }
    const int x = 30, w = getWidth() - 60;
    outputLabel_.setBounds(x + 20, 26, w - 20, 24);
    output_.setBounds(x, 50, w, 42);
    rateLabel_.setBounds(x, 130, w, 24);
    rate_.setBounds(x, 154, w, 42);
    bufferLabel_.setBounds(x, 234, w, 24);
    buffers_.setBounds(x, 258, w, 52);
    auto area = juce::Rectangle<int>(x, 324, w, getHeight() - 324 - 24);
    latency_.setBounds(area.removeFromTop(28));
    if (startAudio_.isVisible())
        startAudio_.setBounds(area.removeFromTop(46).withSizeKeepingCentre(200, 42));
    warning_.setBounds(area.removeFromTop(50));
    status_.setBounds(area.removeFromTop(26));
}

} // namespace cartucho::ui
