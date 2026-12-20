#include "VelocityCurvePanel.h"
#include "design/Tokens.h"

namespace cartucho::ui {
namespace {
juce::String utf8(const char *s) { return juce::String::fromUTF8(s); }
constexpr VelocityCurve::Preset kOrder[] = {VelocityCurve::Preset::Smk37, VelocityCurve::Preset::Linear,
                                            VelocityCurve::Preset::Leve, VelocityCurve::Preset::Firme,
                                            VelocityCurve::Preset::Fixa};
} // namespace

VelocityCurvePanel::VelocityCurvePanel(juce::File appFolder) : appFolder_(std::move(appFolder)) {
    for (size_t i = 0; i < presets_.size(); ++i) {
        auto &button = presets_[i];
        button.setButtonText(VelocityCurve::presetName(kOrder[i]));
        button.setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
        button.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2b2d33));
        button.setColour(juce::TextButton::textColourOffId, design::Tokens::textSecondary);
        button.setColour(juce::TextButton::textColourOnId, design::Tokens::text);
        button.onClick = [this, i] { choose(kOrder[i]); };
        addAndMakeVisible(button);
    }
    calibrate_.setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
    calibrate_.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2b2d33));
    calibrate_.setColour(juce::TextButton::textColourOffId, design::Tokens::text);
    calibrate_.setColour(juce::TextButton::textColourOnId, design::Tokens::text);
    calibrate_.onClick = [this] { toggleCalibration(); };
    addAndMakeVisible(calibrate_);
    hint_.setFont(design::Tokens::bodyFont(13.0f));
    hint_.setColour(juce::Label::textColourId, design::Tokens::textSecondary);
    hint_.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(hint_);
    refreshButtons();
}

VelocityCurvePanel::~VelocityCurvePanel() {
    if (VelocityCurve::isRecording())
        VelocityCurve::stopRecording(1 << 30); // sair no meio da calibração não muda a curva
}

int VelocityCurvePanel::preferredHeight(int width) noexcept { return width < 520 ? 372 : 300; }
int VelocityCurvePanel::preferredHeight(int width, FormFactor formFactor) noexcept {
    if (formFactor == FormFactor::Desktop)
        return preferredHeight(width);
    return width < 520 ? 360 : 340;
}

void VelocityCurvePanel::choose(VelocityCurve::Preset preset) {
    if (VelocityCurve::isRecording())
        VelocityCurve::stopRecording(1 << 30);
    stopTimer();
    VelocityCurve::set(VelocityCurve::presetSettings(preset));
    VelocityCurve::save(appFolder_);
    refreshButtons();
}

void VelocityCurvePanel::toggleCalibration() {
    if (!VelocityCurve::isRecording()) {
        VelocityCurve::startRecording();
        startTimerHz(10);
    } else {
        stopTimer();
        if (VelocityCurve::stopRecording())
            VelocityCurve::save(appFolder_);
        else
            hint_.setText(utf8("Poucas notas ou toques parecidos demais: a curva anterior foi mantida."),
                          juce::dontSendNotification);
    }
    refreshButtons();
}

void VelocityCurvePanel::timerCallback() {
    const auto r = VelocityCurve::recording();
    hint_.setText(utf8("Toque algumas notas: das mais leves às mais fortes que você costuma tocar. ") +
                      juce::String(r.notes) + utf8(r.notes == 1 ? " nota" : " notas") +
                      (r.notes > 0
                           ? utf8(" · mais leve ") + juce::String(juce::roundToInt(r.softest * 127)) +
                                 utf8(" · mais forte ") + juce::String(juce::roundToInt(r.hardest * 127))
                           : juce::String{}),
                  juce::dontSendNotification);
    repaint();
}

void VelocityCurvePanel::refreshButtons() {
    const auto current = VelocityCurve::current();
    const bool recording = VelocityCurve::isRecording();
    for (size_t i = 0; i < presets_.size(); ++i)
        presets_[i].setToggleState(!recording && current.preset == kOrder[i], juce::dontSendNotification);
    calibrate_.setButtonText(recording ? utf8("Concluir calibração") : utf8("Calibrar pelo toque"));
    calibrate_.setToggleState(recording || current.preset == VelocityCurve::Preset::Calibrada,
                              juce::dontSendNotification);
    if (!recording) {
        juce::String text;
        switch (current.preset) {
        case VelocityCurve::Preset::Smk37:
            text = utf8(
                "Ajustada para o teclado do SMK-37: toques médios soam cheios e o forte chega sem esforço.");
            break;
        case VelocityCurve::Preset::Linear:
            text = utf8("Sem correção: o que o teclado envia é o que o som recebe.");
            break;
        case VelocityCurve::Preset::Leve:
            text = utf8("Para quem toca leve: fica fácil chegar ao forte.");
            break;
        case VelocityCurve::Preset::Firme:
            text = utf8("Para quem toca pesado: o forte pede mais força e a dinâmica fica mais larga.");
            break;
        case VelocityCurve::Preset::Fixa:
            text = utf8("Toda nota com a mesma intensidade (órgão, synth, ensaio).");
            break;
        case VelocityCurve::Preset::Calibrada:
            text = utf8("Calibrada pelo seu toque. Vale para todos os timbres e firmwares.");
            break;
        }
        hint_.setText(text, juce::dontSendNotification);
    }
    repaint();
}

juce::Rectangle<float> VelocityCurvePanel::graphArea() const {
    const bool narrow = getWidth() < 520;
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    const bool shortCompact = compact && narrow && getHeight() < 400;
    const int top = narrow ? (shortCompact ? 145 : (compact ? 148 : 128)) : 84;
    const int bottomAllowance = shortCompact ? 106 : 24;
    const float size =
        static_cast<float>(juce::jmin(getHeight() - top - bottomAllowance, narrow ? getWidth() - 40 : 180));
    return {narrow ? (getWidth() - size) * .5f : 20.0f, static_cast<float>(top), size, size};
}

void VelocityCurvePanel::paint(juce::Graphics &g) {
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    const bool narrow = getWidth() < 520;
    auto b = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(design::Tokens::displayGlass);
    g.fillRoundedRectangle(b, 10.0f);
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(b.reduced(.5f), 10.0f, 1.0f);
    g.setFont(design::Tokens::valueFont(compact ? 12.0f : 11.0f, 700));
    g.setColour(design::Tokens::silk.withAlpha(.85f));
    g.drawText(utf8("RESPOSTA DAS TECLAS"), 20, 12, getWidth() - 40, 16, juce::Justification::centredLeft);

    // Gráfico: força no teclado (x) -> intensidade no som (y), com a diagonal linear de referência.
    const auto area = graphArea();
    g.setColour(juce::Colours::white.withAlpha(.05f));
    for (int i = 1; i < 4; ++i) {
        g.drawHorizontalLine(juce::roundToInt(area.getY() + area.getHeight() * i / 4), area.getX(),
                             area.getRight());
        g.drawVerticalLine(juce::roundToInt(area.getX() + area.getWidth() * i / 4), area.getY(),
                           area.getBottom());
    }
    g.setColour(design::Tokens::silk.withAlpha(.22f));
    g.drawRect(area, 1.0f);
    g.drawLine(area.getX(), area.getBottom(), area.getRight(), area.getY(), 1.0f);
    const auto settings = VelocityCurve::current();
    juce::Path curve;
    for (int i = 0; i <= 64; ++i) {
        const float x = i / 64.0f;
        const float y = i == 0 ? 0.0f : VelocityCurve::evaluate(settings, x);
        const juce::Point<float> p(area.getX() + x * area.getWidth(),
                                   area.getBottom() - y * area.getHeight());
        if (i == 0)
            curve.startNewSubPath(p);
        else
            curve.lineTo(p);
    }
    design::Tokens::drawLedGlow(g, area.getCentre(), area.getWidth() * .5f, design::Tokens::led, .10f);
    g.setColour(design::Tokens::led);
    g.strokePath(curve,
                 juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (VelocityCurve::isRecording()) {
        const auto r = VelocityCurve::recording();
        if (r.notes > 0) {
            g.setColour(design::Tokens::led.withAlpha(.25f));
            g.fillRect(juce::Rectangle<float>(area.getX() + r.softest * area.getWidth(), area.getY(),
                                              juce::jmax(2.0f, (r.hardest - r.softest) * area.getWidth()),
                                              area.getHeight()));
        }
    }
    if (!(compact && narrow && getHeight() < 400)) {
        g.setFont(design::Tokens::valueFont(compact ? 12.0f : 11.0f, 600));
        g.setColour(design::Tokens::textMuted);
        g.drawText(utf8("FORÇA NO TECLADO →"),
                   area.withTrimmedTop(area.getHeight()).withHeight(16).translated(0, 4),
                   juce::Justification::centredRight, false);
    }
}

void VelocityCurvePanel::resized() {
    const bool narrow = getWidth() < 520;
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    const int gap = 6;
    if (narrow) {
        const int target = compact ? 48 : 40;
        const int w = (getWidth() - 40 - 2 * gap) / 3;
        for (size_t i = 0; i < presets_.size(); ++i)
            presets_[i].setBounds(20 + static_cast<int>(i % 3) * (w + gap),
                                  36 + static_cast<int>(i / 3) * (target + gap), w, target);
        const auto area = graphArea().toNearestInt();
        const bool shortCompact = compact && getHeight() < 400;
        calibrate_.setBounds(20, area.getBottom() + (shortCompact ? 16 : 26), getWidth() - 40,
                             compact ? 48 : 44);
        hint_.setBounds(20, calibrate_.getBottom() + 4, getWidth() - 40,
                        getHeight() - calibrate_.getBottom() - 8);
        return;
    }
    const int target = compact ? 48 : 40;
    const int w = (getWidth() - 40 - 4 * gap) / 5;
    for (size_t i = 0; i < presets_.size(); ++i)
        presets_[i].setBounds(20 + static_cast<int>(i) * (w + gap), 36, w, target);
    const auto area = graphArea().toNearestInt();
    const int x = area.getRight() + 20;
    calibrate_.setBounds(x, area.getY(), getWidth() - x - 20, compact ? 48 : 44);
    hint_.setBounds(x, area.getY() + 54, getWidth() - x - 20, area.getHeight() - 54);
}

} // namespace cartucho::ui
