#include "Tokens.h"
#include "../Theme.h"
#include <atomic>

namespace cartucho::ui::design {
namespace {
std::atomic<double> accumulatedPaintMs{0.0};
}
const juce::Colour Tokens::background = juce::Colour::fromString("FF0C0D10");
const juce::Colour Tokens::backgroundGlow = juce::Colour::fromString("FF1A1712");
const juce::Colour Tokens::surface = juce::Colour::fromString("FF16171B");
const juce::Colour Tokens::surfaceRaised = juce::Colour::fromString("FF1C1E22");
const juce::Colour Tokens::surfaceHigh = juce::Colour::fromString("FF27292E");
const juce::Colour Tokens::border = juce::Colour::fromString("FF34363C");
const juce::Colour Tokens::text = juce::Colour::fromString("FFF2EDE1");
const juce::Colour Tokens::textSecondary = juce::Colour::fromString("FFB0AA9C");
const juce::Colour Tokens::textMuted = juce::Colour::fromString("FF948F83");
const juce::Colour Tokens::accent = juce::Colour::fromString("FFFF9A2E");
const juce::Colour Tokens::sine = juce::Colour::fromString("FF4FE3FF");
const juce::Colour Tokens::flow = juce::Colour::fromString("FF7FA8FF");
const juce::Colour Tokens::triangle = juce::Colour::fromString("FFA98BFF");
const juce::Colour Tokens::saw = juce::Colour::fromString("FFFF5FA2");
const juce::Colour Tokens::pulse = juce::Colour::fromString("FFFFB454");
const juce::Colour Tokens::success = juce::Colour::fromString("FF5BE38C");
const juce::Colour Tokens::warning = juce::Colour::fromString("FFFFB454");
const juce::Colour Tokens::graphite = juce::Colour::fromString("FF0D0E11");
const juce::Colour Tokens::graphiteMid = juce::Colour::fromString("FF1F2126");
const juce::Colour Tokens::graphiteLight = juce::Colour::fromString("FF3A3D44");
const juce::Colour Tokens::aluminium = juce::Colour::fromString("FF2E3137");
const juce::Colour Tokens::aluminiumDark = juce::Colour::fromString("FF18191D");
const juce::Colour Tokens::chrome = juce::Colour::fromString("FFEBE4D2");
const juce::Colour Tokens::led = juce::Colour::fromString("FFFF9A2E");
const juce::Colour Tokens::ledDim = juce::Colour::fromString("FF4A3320");
const juce::Colour Tokens::woodDark = juce::Colour::fromString("FF3B2417");
const juce::Colour Tokens::woodLight = juce::Colour::fromString("FF7A4A2C");
const juce::Colour Tokens::silk = juce::Colour::fromString("FFEBE4D2");
const juce::Colour Tokens::displayGlass = juce::Colour::fromString("FF060807");

Tokens::Density Tokens::densityForScale(float scale) noexcept {
    return scale < 0.9f ? Density::Compact : (scale > 1.25f ? Density::Large : Density::Comfortable);
}
float Tokens::scaleFor(float scale) noexcept { return juce::jlimit(0.75f, 1.75f, scale); }
int Tokens::space(int step, float scale) noexcept {
    constexpr int values[]{0, 4, 8, 12, 16, 20, 24, 32, 40, 48};
    return juce::roundToInt(values[juce::jlimit(0, 9, step)] * scaleFor(scale));
}
float Tokens::radius(int level, float scale) noexcept {
    constexpr float values[]{4, 8, 12, 16, 22, 28};
    return values[juce::jlimit(0, 5, level)] * scaleFor(scale);
}
float Tokens::font(float base, float scale) noexcept { return base * scaleFor(scale); }
int Tokens::minimumTouch(float scale, bool mobile) noexcept {
    return juce::roundToInt((mobile ? 44.0f : 32.0f) * scaleFor(scale));
}
juce::Font Tokens::titleFont(float height, int weight) { return Theme::displayFont(height, weight); }
juce::Font Tokens::bodyFont(float height, int weight) { return Theme::bodyFont(height, weight); }
juce::Font Tokens::valueFont(float height, int weight) { return Theme::monoFont(height, weight); }
juce::Colour Tokens::firmware(const juce::String &id) { return firmwareMetadata(id).colour; }
juce::Colour Tokens::track(int index) {
    const juce::Colour colors[]{sine, flow, triangle, saw, pulse};
    return colors[juce::jlimit(0, 4, index % 5)];
}

namespace {
const juce::Image &grainTexture() {
    // Pintura eletrostática: pontos claros e escuros de 1 px, bem fracos e sem direção (nada de "escovado").
    static const juce::Image image = [] {
        juce::Image result(juce::Image::ARGB, 256, 256, true);
        juce::Random random(0x534d4b37);
        juce::Image::BitmapData data(result, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < result.getHeight(); ++y)
            for (int x = 0; x < result.getWidth(); ++x) {
                const int r = random.nextInt(100);
                if (r < 18)
                    data.setPixelColour(x, y,
                                        juce::Colours::white.withAlpha((4 + random.nextInt(9)) / 255.0f));
                else if (r < 40)
                    data.setPixelColour(x, y,
                                        juce::Colours::black.withAlpha((8 + random.nextInt(16)) / 255.0f));
            }
        return result;
    }();
    return image;
}
const juce::Image &woodTexture() {
    // Veios de nogueira na vertical: faixas onduladas claras/escuras de largura irregular.
    static const juce::Image image = [] {
        juce::Image result(juce::Image::ARGB, 64, 512, true);
        juce::Random random(0x77300d);
        juce::Graphics g(result);
        for (int line = 0; line < 46; ++line) {
            const float x0 = random.nextFloat() * 64.0f;
            const float amplitude = 1.0f + random.nextFloat() * 3.5f;
            const float period = 90.0f + random.nextFloat() * 220.0f;
            const float phase = random.nextFloat() * 6.28f;
            const bool dark = random.nextInt(100) < 62;
            g.setColour((dark ? juce::Colours::black : juce::Colour(0xffffd9a8))
                            .withAlpha((dark ? 26 + random.nextInt(40) : 10 + random.nextInt(18)) / 255.0f));
            juce::Path path;
            for (int y = 0; y <= 512; y += 8) {
                const float x = x0 + amplitude * std::sin(phase + (float)y / period * 6.28f);
                if (y == 0)
                    path.startNewSubPath(x, (float)y);
                else
                    path.lineTo(x, (float)y);
            }
            g.strokePath(path, juce::PathStrokeType(0.6f + random.nextFloat() * 1.8f));
        }
        return result;
    }();
    return image;
}
} // namespace
void Tokens::drawPanel(juce::Graphics &g, juce::Rectangle<float> bounds, juce::Colour tint,
                       float cornerRadius) {
    juce::Graphics::ScopedSaveState state(g);
    if (cornerRadius > 0.0f) {
        juce::Path shape;
        shape.addRoundedRectangle(bounds, cornerRadius);
        g.reduceClipRegion(shape);
    }
    // Luz de cima: a chapa clareia levemente no alto e escurece embaixo, sem brilho metálico.
    juce::ColourGradient gradient(tint.brighter(.10f), 0.0f, bounds.getY(), tint.darker(.28f), 0.0f,
                                  bounds.getBottom(), false);
    g.setGradientFill(gradient);
    g.fillRect(bounds);
    g.setTiledImageFill(grainTexture(), 0, 0, bounds.getHeight() < 90.0f ? .55f : 1.0f);
    g.fillRect(bounds);
}
void Tokens::drawWood(juce::Graphics &g, juce::Rectangle<float> bounds, float cornerRadius) {
    juce::Graphics::ScopedSaveState state(g);
    juce::Path shape;
    shape.addRoundedRectangle(bounds, cornerRadius);
    g.reduceClipRegion(shape);
    juce::ColourGradient base(woodLight, bounds.getX(), 0.0f, woodDark, bounds.getRight(), 0.0f, false);
    base.addColour(.45, woodLight.darker(.12f));
    g.setGradientFill(base);
    g.fillRect(bounds);
    g.setTiledImageFill(woodTexture(), bounds.getX(), 0, 1.0f);
    g.fillRect(bounds);
    // Verniz: reflexo vertical estreito e borda escura arredondada.
    juce::ColourGradient varnish(juce::Colours::white.withAlpha(0.0f), bounds.getX(), 0.0f,
                                 juce::Colours::white.withAlpha(0.0f), bounds.getRight(), 0.0f, false);
    varnish.addColour(.30, juce::Colours::white.withAlpha(.10f));
    g.setGradientFill(varnish);
    g.fillRect(bounds);
    g.setColour(juce::Colours::black.withAlpha(.55f));
    g.drawRoundedRectangle(bounds.reduced(.5f), cornerRadius, 1.0f);
}
void Tokens::drawSection(juce::Graphics &g, juce::Rectangle<float> bounds, const juce::String &title,
                         float cornerRadius) {
    // Rebaixo para agrupar (sombra interna no alto, luz na borda de baixo) e a serigrafia: linha creme fina
    // com o título na linha de cima.
    g.setColour(juce::Colours::black.withAlpha(.24f));
    g.fillRoundedRectangle(bounds, cornerRadius);
    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addRoundedRectangle(bounds, cornerRadius);
        g.reduceClipRegion(clip);
        juce::ColourGradient inner(juce::Colours::black.withAlpha(.38f), 0.0f, bounds.getY(),
                                   juce::Colours::transparentBlack, 0.0f, bounds.getY() + 14.0f, false);
        g.setGradientFill(inner);
        g.fillRect(bounds.withHeight(14.0f));
    }
    g.setColour(juce::Colours::white.withAlpha(.07f));
    g.drawLine(bounds.getX() + cornerRadius, bounds.getBottom() + .5f, bounds.getRight() - cornerRadius,
               bounds.getBottom() + .5f, 1.0f);
    const auto font = valueFont(11.0f, 700);
    const float titleWidth =
        title.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth(font, title) + 14.0f;
    const float x0 = bounds.getX() + 18.0f;
    juce::Path frame;
    frame.addRoundedRectangle(bounds.reduced(.5f), cornerRadius);
    {
        juce::Graphics::ScopedSaveState state(g);
        if (titleWidth > 0.0f)
            g.excludeClipRegion(
                juce::Rectangle<float>(x0 - 2.0f, bounds.getY() - 4.0f, titleWidth + 4.0f, 9.0f)
                    .getSmallestIntegerContainer());
        g.setColour(silk.withAlpha(.34f));
        g.strokePath(frame, juce::PathStrokeType(1.0f));
    }
    if (titleWidth > 0.0f) {
        g.setFont(font);
        g.setColour(silk.withAlpha(.92f));
        g.drawText(title, juce::Rectangle<float>(x0 + 5.0f, bounds.getY() - 7.0f, titleWidth, 14.0f),
                   juce::Justification::centredLeft, false);
    }
}
void Tokens::drawKey(juce::Graphics &g, juce::Rectangle<float> b, float radius, bool pressed,
                     juce::Colour face) {
    // Sombra projetada em duas camadas (difusa + de contato), que some ao apertar; face com luz de cima,
    // filete claro no topo, lábio escuro embaixo. Apertada: afunda e ganha sombra interna no alto.
    if (!pressed) {
        g.setColour(juce::Colours::black.withAlpha(.28f));
        g.fillRoundedRectangle(b.translated(0.0f, 3.5f).expanded(1.0f, 0.5f), radius + 1.0f);
        g.setColour(juce::Colours::black.withAlpha(.70f));
        g.fillRoundedRectangle(b.translated(0.0f, 1.5f), radius);
    }
    auto top = pressed ? b.translated(0.0f, 1.5f) : b;
    juce::ColourGradient body(face.brighter(pressed ? .0f : .26f), 0.0f, top.getY(), face.darker(.48f), 0.0f,
                              top.getBottom(), false);
    body.addColour(.45, face.brighter(pressed ? .0f : .06f));
    g.setGradientFill(body);
    g.fillRoundedRectangle(top, radius);
    if (pressed) {
        juce::ColourGradient inner(juce::Colours::black.withAlpha(.45f), 0.0f, top.getY(),
                                   juce::Colours::transparentBlack, 0.0f, top.getY() + top.getHeight() * .35f,
                                   false);
        g.setGradientFill(inner);
        g.fillRoundedRectangle(top, radius);
    } else {
        g.setColour(juce::Colours::white.withAlpha(.17f));
        g.drawLine(top.getX() + radius, top.getY() + 1.0f, top.getRight() - radius, top.getY() + 1.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(.05f));
        g.drawLine(top.getX() + 1.0f, top.getY() + radius, top.getX() + 1.0f, top.getBottom() - radius, 1.0f);
        g.setColour(face.darker(.75f).withAlpha(.9f));
        g.drawLine(top.getX() + radius, top.getBottom() - 1.0f, top.getRight() - radius,
                   top.getBottom() - 1.0f, 1.2f);
    }
    g.setColour(juce::Colours::black.withAlpha(.75f));
    g.drawRoundedRectangle(top.reduced(.5f), radius, 1.0f);
}
void Tokens::drawBevel(juce::Graphics &g, juce::Rectangle<float> bounds, float radius) {
    g.setColour(juce::Colours::white.withAlpha(.11f));
    g.drawRoundedRectangle(bounds.reduced(.5f), radius, 1.0f);
    g.setColour(juce::Colours::black.withAlpha(.85f));
    g.drawLine(bounds.getX() + radius, bounds.getBottom() - 1.0f, bounds.getRight() - radius,
               bounds.getBottom() - 1.0f, 1.0f);
}
void Tokens::drawScrew(juce::Graphics &g, juce::Point<float> centre, float radius) {
    g.setColour(juce::Colours::black.withAlpha(.55f));
    g.fillEllipse(centre.x - radius, centre.y - radius + 1.0f, radius * 2, radius * 2);
    g.setColour(graphiteLight);
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2, radius * 2);
    g.setColour(juce::Colours::white.withAlpha(.18f));
    g.drawEllipse(centre.x - radius + .5f, centre.y - radius + .5f, radius * 2 - 1, radius * 2 - 1, .8f);
    g.setColour(graphite.darker(.25f));
    g.drawLine(centre.x - radius * .48f, centre.y - radius * .48f, centre.x + radius * .48f,
               centre.y + radius * .48f, 1.2f);
    g.drawLine(centre.x + radius * .48f, centre.y - radius * .48f, centre.x - radius * .48f,
               centre.y + radius * .48f, 1.2f);
}
void Tokens::drawLedGlow(juce::Graphics &g, juce::Point<float> centre, float radius, juce::Colour colour,
                         float alpha) {
    juce::ColourGradient glow(colour.withAlpha(alpha), centre.x, centre.y, colour.withAlpha(0.0f),
                              centre.x + radius, centre.y, true);
    g.setGradientFill(glow);
    g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2, radius * 2);
}
void Tokens::drawBacklitText(juce::Graphics &g, const juce::String &text, juce::Rectangle<float> bounds,
                             juce::Font font, juce::Colour colour, juce::Justification justification) {
    g.setFont(font);
    g.setColour(colour.withAlpha(.22f));
    g.drawText(text, bounds.expanded(2.0f), justification, true);
    g.setColour(colour);
    g.drawText(text, bounds, justification, true);
}

void Tokens::recordPaintDuration(double milliseconds) noexcept {
    accumulatedPaintMs.fetch_add(milliseconds, std::memory_order_relaxed);
}
double Tokens::takePaintDuration() noexcept {
    return accumulatedPaintMs.exchange(0.0, std::memory_order_relaxed);
}

PaintMeasurement::PaintMeasurement(const char *component) noexcept
    : startedAt_(juce::Time::getMillisecondCounterHiRes()), component_(component) {}
PaintMeasurement::~PaintMeasurement() noexcept {
    const auto elapsed = juce::Time::getMillisecondCounterHiRes() - startedAt_;
    Tokens::recordPaintDuration(elapsed);
    if (elapsed >= 4.0)
        juce::Logger::writeToLog(juce::String::fromUTF8("SMK-37 slow paint ") + component_ + ": " +
                                 juce::String(elapsed, 3) + " ms");
}
} // namespace cartucho::ui::design
