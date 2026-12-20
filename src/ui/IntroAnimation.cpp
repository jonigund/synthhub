#include "IntroAnimation.h"
#include "Brand.h"
#include "Theme.h"
#include <array>
#include <cmath>

namespace cartucho::ui {
namespace {
// Medidas de assets/brand/icon.svg (quadro de 1024).
constexpr float kRadius = 356.0f, kPeriod = 356.0f, kAmplitude = 34.0f, kBand = 142.4f, kGap = 26.0f;
const std::array<juce::Colour, 5> kBands{juce::Colour(0xff4fe3ff), juce::Colour(0xff7fa8ff),
                                         juce::Colour(0xffa98bff), juce::Colour(0xffff5fa2),
                                         juce::Colour(0xffffb454)};
const juce::Colour kNight(0xff0b0a10), kDusk(0xff1b1730), kName(0xfff2eff8);

float ramp(double t, double from, double length) {
    return juce::jlimit(0.0f, 1.0f, static_cast<float>((t - from) / length));
}
float easeOut(float x) { return 1.0f - std::pow(1.0f - x, 3.0f); }
float easeInOut(float x) { return x * x * (3.0f - 2.0f * x); }
float easeBack(float x) { // passa um pouco do ponto e volta
    const float y = x - 1.0f;
    return 1.0f + 2.4f * y * y * y + 1.4f * y * y;
}
float mix(float a, float b, float x) { return a + (b - a) * x; }
} // namespace

float IntroAnimation::wave(int index, float x) noexcept {
    x -= std::floor(x);
    switch (index) {
    case 0:
        return -std::cos(juce::MathConstants<float>::twoPi * x);
    case 1:
        return x < 0.5f ? -1.0f + 4.0f * x : 3.0f - 4.0f * x;
    case 2: // desce depressa, sobe devagar
        return x < 0.1404f ? -1.0f + 2.0f * x / 0.1404f : 1.0f - 2.0f * (x - 0.1404f) / 0.8596f;
    default: { // quadrada de lados inclinados
        constexpr float flat = 0.4096f, side = 0.0904f;
        if (x < flat)
            return -1.0f;
        if (x < 0.5f)
            return -1.0f + 2.0f * (x - flat) / side;
        return x < 0.5f + flat ? 1.0f : 1.0f - 2.0f * (x - 0.5f - flat) / side;
    }
    }
}

IntroAnimation::IntroAnimation(juce::Component &content, std::function<void()> finished)
    : content_(content), finished_(std::move(finished)), vblank_(this, [this](double now) {
          // Um engasgo do sistema atrasa a animação, não a corta.
          const double step = lastFrame_ > 0.0 ? juce::jlimit(0.0, 1.0 / 25.0, now - lastFrame_) : 0.0;
          lastFrame_ = now;
          advance(step);
      }) {
    setOpaque(true);
    setComponentID("intro");
    setTitle(brand::kName);
}

void IntroAnimation::skip() {
    if (time_ < kOpening)
        time_ = kOpening;
}

void IntroAnimation::advance(double seconds) {
    if (time_ >= kDuration)
        return;
    time_ += seconds;
    if (time_ >= kOpening && revealed_.isNull()) {
        const auto *display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
        capturing_ = true;
        setOpaque(false);
        revealed_ = content_.createComponentSnapshot(
            content_.getLocalBounds(), true, display != nullptr ? static_cast<float>(display->scale) : 1.0f);
        setOpaque(true);
        capturing_ = false;
    }
    repaint();
    if (time_ >= kDuration && finished_)
        juce::MessageManager::callAsync(std::exchange(finished_, nullptr));
}

void IntroAnimation::paint(juce::Graphics &g) {
    if (capturing_)
        return;
    const auto area = getLocalBounds().toFloat();
    const float w = area.getWidth(), h = area.getHeight(), small = juce::jmin(w, h);
    const juce::Point<float> centre(w * 0.5f, h * 0.44f);
    const float radius = small * 0.19f, unit = radius / kRadius;
    const double t = time_;
    const float opening = ramp(t, kOpening, kDuration - kOpening);

    // Na saída, tudo é desenhado por cima da tela do app, fora do furo da íris.
    const float far = std::sqrt(w * w + h * h) * 0.75f;
    const float hole = opening > 0.0f ? far * std::pow(opening, 2.2f) : 0.0f;
    if (revealed_.isValid())
        g.drawImage(revealed_, area);
    if (opening > 0.0f) {
        juce::Path outside;
        outside.setUsingNonZeroWinding(false);
        outside.addRectangle(area);
        outside.addEllipse(juce::Rectangle<float>(hole * 2.0f, hole * 2.0f).withCentre(centre));
        g.reduceClipRegion(outside);
    }
    juce::ColourGradient sky(kDusk, centre, kNight, centre.translated(0.0f, small * 0.8f), true);
    g.setGradientFill(sky);
    g.fillRect(area);

    // As ondas: largas e soltas no começo, do tamanho do ícone no fim, paradas na posição exata dele.
    const float gather = easeInOut(ramp(t, 0.6, 0.7));
    const float slide = 5.0f * (1.0f - easeOut(ramp(t, 0.0, 2.1)));
    const float scaleX = unit * mix(2.1f, 1.0f, gather), scaleY = unit * mix(2.3f, 1.0f, gather);
    constexpr std::array<float, 4> phase{245.5f, 245.0f, 309.0f, 172.0f};
    const auto curve = [&](int i, float from, float to, float step) {
        juce::Path path;
        const float rest = (kBand * (static_cast<float>(i) - 1.5f)) * scaleY + centre.y;
        const auto y = [&](float x) {
            const float icon = (x - centre.x) / scaleX + 512.0f;
            return rest +
                   kAmplitude * scaleY * wave(i, (icon - phase[static_cast<size_t>(i)]) / kPeriod + slide);
        };
        path.startNewSubPath(from, y(from));
        for (float x = from + step; x < to; x += step)
            path.lineTo(x, y(x));
        path.lineTo(to, y(to));
        return path;
    };
    const float loose = 1.0f - easeInOut(ramp(t, 0.85, 0.45));
    if (loose > 0.0f)
        for (int i = 0; i < 4; ++i) {
            const float head = w * easeInOut(ramp(t, 0.06 * i, 0.7));
            if (head <= 1.0f)
                continue;
            const auto line = curve(i, 0.0f, head, 2.0f);
            const auto colour = kBands[static_cast<size_t>(i)];
            const auto stroke = [&](float width, float alpha) {
                g.setColour(colour.withAlpha(alpha * loose));
                g.strokePath(line, juce::PathStrokeType(width, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
            };
            stroke(small * 0.034f, 0.07f);
            stroke(small * 0.018f, 0.13f);
            stroke(small * 0.0065f, 1.0f);
            if (head < w) { // a ponta acesa do osciloscópio
                const auto tip = line.getCurrentPosition();
                for (const auto &[size, alpha] : {std::pair{0.05f, 0.18f}, std::pair{0.018f, 0.95f}}) {
                    g.setColour(juce::Colours::white.withAlpha(alpha));
                    g.fillEllipse(juce::Rectangle<float>(small * size, small * size).withCentre(tip));
                }
            }
        }

    // O anel que escapa quando a esfera se fecha.
    if (const float pulse = ramp(t, 1.2, 0.8); pulse > 0.0f && pulse < 1.0f) {
        const float size = radius * mix(1.0f, 2.9f, easeOut(pulse)) * 2.0f;
        g.setColour(kBands[2].withAlpha(0.45f * (1.0f - pulse)));
        g.drawEllipse(juce::Rectangle<float>(size, size).withCentre(centre), radius * 0.05f * (1.0f - pulse));
    }

    // A esfera, recortada da noite: faixas coloridas separadas pelas próprias ondas.
    if (const float grow = ramp(t, 0.8, 0.55); grow > 0.0f) {
        const float size = juce::jmax(0.0f, radius * easeBack(grow)) * (1.0f + 0.12f * opening);
        juce::Graphics::ScopedSaveState state(g);
        juce::Path disc;
        disc.addEllipse(juce::Rectangle<float>(size * 2.0f, size * 2.0f).withCentre(centre));
        g.reduceClipRegion(disc);
        const float left = centre.x - size - 4.0f, right = centre.x + size + 4.0f;
        g.setColour(kBands[0]);
        g.fillRect(area);
        std::array<juce::Path, 4> cuts;
        for (int i = 0; i < 4; ++i) {
            cuts[static_cast<size_t>(i)] = curve(i, left, right, 1.0f);
            auto below = cuts[static_cast<size_t>(i)];
            below.lineTo(right, centre.y + size + 4.0f);
            below.lineTo(left, centre.y + size + 4.0f);
            below.closeSubPath();
            g.setColour(kBands[static_cast<size_t>(i + 1)]);
            g.fillPath(below);
        }
        g.setColour(juce::Colour(0xff151222));
        for (const auto &cut : cuts)
            g.strokePath(cut, juce::PathStrokeType(kGap * scaleY, juce::PathStrokeType::curved));
    }

    // O nome, letra por letra.
    const juce::String name(brand::kWordmark);
    const auto font = Theme::displayFont(radius * 0.46f, 700);
    const float spacing = radius * 0.07f;
    const auto widthOf = [&font](const juce::String &s) {
        return juce::GlyphArrangement::getStringWidth(font, s);
    };
    float total = -spacing;
    for (int i = 0; i < name.length(); ++i)
        total += (name[i] == ' ' ? radius * 0.16f : widthOf(name.substring(i, i + 1))) + spacing;
    float x = centre.x - total * 0.5f;
    const float nameOut = 1.0f - ramp(t, kOpening, 0.25);
    g.setFont(font);
    for (int i = 0; i < name.length(); ++i) {
        const auto letter = name.substring(i, i + 1);
        const float advanceBy = letter == " " ? radius * 0.16f : widthOf(letter);
        const float in = easeOut(ramp(t, 1.2 + 0.045 * i, 0.4));
        if (in > 0.0f && letter != " ") {
            const float y = centre.y + radius * 1.42f + (1.0f - in) * radius * 0.35f;
            // Cada letra nasce na cor de uma faixa e assenta no branco.
            g.setColour(
                kBands[static_cast<size_t>(i) % 5].interpolatedWith(kName, in * in).withAlpha(in * nameOut));
            g.drawText(letter,
                       juce::Rectangle<float>(x - spacing, y, advanceBy + 2.0f * spacing, radius * 0.6f),
                       juce::Justification::centred, false);
        }
        x += advanceBy + spacing;
    }

    // As cinco cores da esfera viram os aros da íris: nascem do tamanho dela e correm para fora.
    if (opening > 0.0f) {
        const float ring = radius * (0.224f + 0.25f * opening);
        for (int i = 4; i >= 0; --i) {
            const float outer = hole + ring * static_cast<float>(i + 1);
            g.setColour(kBands[static_cast<size_t>(i)].withAlpha(juce::jmin(1.0f, opening * 8.0f)));
            g.fillEllipse(juce::Rectangle<float>(outer * 2.0f, outer * 2.0f).withCentre(centre));
        }
    }
}
} // namespace cartucho::ui
