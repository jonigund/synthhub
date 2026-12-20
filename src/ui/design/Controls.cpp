#include "Controls.h"
#include <cmath>

namespace cartucho::ui::design {
namespace {
void focusRing(juce::Graphics &g, juce::Rectangle<float> b) {
    g.setColour(Tokens::accent.withAlpha(0.8f));
    g.drawRoundedRectangle(b, 6.0f, 1.5f);
}
void disabledVeil(juce::Graphics &g, juce::Rectangle<float> b) {
    g.setColour(Tokens::background.withAlpha(.58f));
    g.fillRoundedRectangle(b.reduced(1), 9.0f);
    g.setColour(Tokens::textMuted.withAlpha(.48f));
    g.drawRoundedRectangle(b.reduced(1), 9.0f, 1.0f);
}
} // namespace

Fader::Fader(juce::String label, juce::Colour colour, float value, float def)
    : label_(std::move(label)), colour_(colour), value_(juce::jlimit(0.0f, 1.0f, value)), defaultValue_(def) {
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
    setSize(72, 240);
}
void Fader::setValue(float v, juce::NotificationType n) {
    v = juce::jlimit(0.0f, 1.0f, v);
    if (v == value_)
        return;
    value_ = v;
    repaint();
    if (n == juce::sendNotification && callback_)
        callback_(value_);
}
void Fader::paint(juce::Graphics &g) {
    PaintMeasurement measurement("Fader");
    auto b = getLocalBounds().toFloat();
    const bool compact = compactStyle_ || b.getHeight() < 100;
    const float top = compact ? 6.0f : 14.0f;
    const float bottom = b.getHeight() - (compact ? 28.0f : 40.0f);
    const float center = b.getCentreX();
    const float y = bottom - (bottom - top) * value_;
    if (wheel_) {
        // Roda: rebaixo escuro com um cilindro estriado que "gira" com o valor; marca creme na posição.
        const float wheelW = juce::jmin(30.0f, b.getWidth() * .62f);
        auto slot = juce::Rectangle<float>(center - wheelW / 2 - 3, top - 4, wheelW + 6, bottom - top + 8);
        g.setColour(juce::Colours::black.withAlpha(.85f));
        g.fillRoundedRectangle(slot, 6.0f);
        g.setColour(juce::Colours::white.withAlpha(.06f));
        g.drawRoundedRectangle(slot.reduced(.5f), 6.0f, 1.0f);
        auto wheel = slot.reduced(3.0f, 4.0f);
        juce::ColourGradient body(juce::Colour(0xff0a0b0d), wheel.getX(), 0, juce::Colour(0xff0a0b0d),
                                  wheel.getRight(), 0, false);
        body.addColour(.5, juce::Colour(0xff3b3e45));
        g.setGradientFill(body);
        g.fillRoundedRectangle(wheel, 4.0f);
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(wheel.toNearestInt());
        const float pitch = 6.0f, offset = std::fmod(value_ * 160.0f, pitch);
        for (float ry = wheel.getY() - pitch + offset; ry < wheel.getBottom(); ry += pitch) {
            // Estrias: mais juntas perto das bordas de cima e de baixo, como num cilindro visto de frente.
            const float rel = (ry - wheel.getCentreY()) / (wheel.getHeight() * .5f);
            const float alpha = .45f * (1.0f - juce::jmin(1.0f, std::abs(rel)) * .7f);
            g.setColour(juce::Colours::black.withAlpha(alpha));
            g.fillRect(wheel.getX(), ry, wheel.getWidth(), 1.5f);
            g.setColour(juce::Colours::white.withAlpha(alpha * .25f));
            g.fillRect(wheel.getX(), ry + 1.5f, wheel.getWidth(), 1.0f);
        }
        g.setColour(Tokens::silk);
        g.fillRoundedRectangle(wheel.getX() + 2, y - 2.0f, wheel.getWidth() - 4, 4.0f, 2.0f);
        Tokens::drawLedGlow(g, {center, y}, wheelW * .8f, colour_, .22f);
    } else {
        // Fader: canaleta fina, marcas serigrafadas, escada de LEDs e capa preta com filete creme.
        auto slot = juce::Rectangle<float>(center - 3.0f, top, 6.0f, bottom - top);
        g.setColour(juce::Colours::black);
        g.fillRoundedRectangle(slot.expanded(1.0f), 4.0f);
        g.setColour(juce::Colours::white.withAlpha(.12f)); // luz na borda de baixo: canaleta rebaixada
        g.drawLine(slot.getX(), slot.getBottom() + 1.5f, slot.getRight(), slot.getBottom() + 1.5f, 1.0f);
        g.drawLine(slot.getRight() + 1.0f, slot.getY() + 3.0f, slot.getRight() + 1.0f, slot.getBottom(), .8f);
        g.setColour(colour_.withAlpha(.85f));
        g.fillRoundedRectangle(slot.withTop(y).reduced(1.5f, 0.0f), 1.5f);
        const int ticks = compact ? 6 : 11;
        for (int i = 0; i < ticks; ++i) {
            const float ty = bottom - (bottom - top) * (float)i / (float)(ticks - 1);
            const float len = (i == 0 || i == ticks - 1 || i == ticks / 2) ? 7.0f : 4.0f;
            g.setColour(Tokens::silk.withAlpha(.30f));
            g.drawLine(slot.getX() - 5.0f - len, ty, slot.getX() - 5.0f, ty, 1.0f);
            const bool lit = (float)i / (float)(ticks - 1) <= value_ + 1e-4f;
            const juce::Point<float> led(slot.getRight() + 8.0f, ty);
            if (lit)
                Tokens::drawLedGlow(g, led, compact ? 5.0f : 7.0f, colour_, .55f);
            g.setColour(lit ? colour_.brighter(.2f) : Tokens::graphiteLight.withAlpha(.6f));
            g.fillEllipse(led.x - 2.0f, led.y - 2.0f, 4.0f, 4.0f);
        }
        const float capHeight = compact ? 14.0f : 26.0f;
        const float capW = juce::jmin(46.0f, b.getWidth() * .62f);
        auto cap = juce::Rectangle<float>(center - capW / 2, y - capHeight / 2, capW, capHeight);
        Tokens::drawKey(g, cap, 3.0f, dragging_, juce::Colour(0xff26282d));
        for (int r = -2; r <= 2; ++r) {
            if (r == 0)
                continue;
            g.setColour(juce::Colours::black.withAlpha(.45f));
            g.drawLine(cap.getX() + 4, cap.getCentreY() + r * 4.0f, cap.getRight() - 4,
                       cap.getCentreY() + r * 4.0f, 1.0f);
        }
        g.setColour(Tokens::silk);
        g.fillRect(cap.getX() + 3, cap.getCentreY() - 1.0f, cap.getWidth() - 6, 2.0f);
    }
    const float valueY = compact && value_ < .18f ? 0.0f : (float)(getHeight() - (compact ? 26 : 40));
    g.setFont(compact ? Tokens::bodyFont(14.0f, 600) : Tokens::valueFont(13.0f, 600));
    g.setColour(colour_.brighter(.25f));
    g.drawText(juce::String(juce::roundToInt(value_ * 100)) + "%",
               juce::Rectangle<float>(0.0f, valueY, (float)getWidth(), compact ? 13.0f : 18.0f),
               juce::Justification::centred, false);
    g.setFont(compact ? Tokens::bodyFont(12.0f, 700) : Tokens::valueFont(12.0f, 700));
    g.setColour(Tokens::silk);
    g.drawText(label_,
               juce::Rectangle<float>(0.0f, (float)(getHeight() - (compact ? 14 : 20)), (float)getWidth(),
                                      compact ? 14.0f : 18.0f),
               juce::Justification::centred, false);
    if (focused_)
        focusRing(g, b.reduced(1));
    if (isLearning()) {
        g.setColour(Tokens::accent.withAlpha(.14f));
        g.fillRoundedRectangle(b.reduced(1), 10);
        g.setColour(Tokens::accent);
        g.drawRoundedRectangle(b.reduced(1), 10, 2);
    }
    learn_.paintOverlay(g, b);
    if (!isEnabled())
        disabledVeil(g, b);
}
void Fader::setFromY(float y, bool fine) {
    const bool compact = compactStyle_ || getHeight() < 100;
    const float top = compact ? 6.0f : 14.0f;
    const float usable = juce::jmax(1.0f, getHeight() - (compact ? 28.0f : 40.0f) - top);
    setValue(1 - juce::jlimit(0.0f, 1.0f, (y - top) / usable) * (fine ? .15f : 1.0f), juce::sendNotification);
}
void Fader::mouseDown(const juce::MouseEvent &e) {
    if (pointerDownForLearn(juce::Time::getMillisecondCounter()))
        return;
    dragging_ = true;
    setFromY(e.position.y, e.mods.isShiftDown());
    repaint();
}
void Fader::mouseDrag(const juce::MouseEvent &e) {
    pointerMovedForLearn(static_cast<float>(e.getDistanceFromDragStart()));
    if (dragging_ && !consumeClick())
        setFromY(e.position.y, e.mods.isShiftDown());
}
void Fader::mouseDoubleClick(const juce::MouseEvent &) { setValue(defaultValue_, juce::sendNotification); }
void Fader::mouseUp(const juce::MouseEvent &) {
    pointerUpForLearn();
    dragging_ = false;
    if (resetOnRelease_)
        setValue(defaultValue_, juce::sendNotification);
    repaint();
}
void Fader::mouseEnter(const juce::MouseEvent &) {
    hover_ = true;
    repaint();
}
void Fader::mouseExit(const juce::MouseEvent &) {
    hover_ = false;
    repaint();
}
void Fader::focusGained(juce::Component::FocusChangeType) {
    focused_ = true;
    repaint();
}
void Fader::focusLost(juce::Component::FocusChangeType) {
    focused_ = false;
    repaint();
}
bool Fader::keyPressed(const juce::KeyPress &k) {
    if (k == juce::KeyPress::upKey) {
        setValue(value_ + .01f, juce::sendNotification);
        return true;
    }
    if (k == juce::KeyPress::downKey) {
        setValue(value_ - .01f, juce::sendNotification);
        return true;
    }
    if (k == juce::KeyPress::homeKey) {
        setValue(0, juce::sendNotification);
        return true;
    }
    if (k == juce::KeyPress::endKey) {
        setValue(1, juce::sendNotification);
        return true;
    }
    return false;
}

Knob::Knob(juce::String label, juce::Colour c, float value, bool relative)
    : label_(std::move(label)), colour_(c), value_(juce::jlimit(0.0f, 1.0f, value)),
      defaultValue_(juce::jlimit(0.0f, 1.0f, value)), relative_(relative) {
    setWantsKeyboardFocus(true);
    setSize(88, 108);
}
void Knob::setValue(float v, juce::NotificationType notify) {
    v = juce::jlimit(0.0f, 1.0f, v);
    if (value_ == v)
        return;
    value_ = v;
    repaint();
    if (callback_ && notify != juce::dontSendNotification)
        callback_(value_);
}
void Knob::change(float d) {
    if (relative_) {
        setValue(value_ + d);
        return;
    }
    setValue(value_ + d);
}
void Knob::paint(juce::Graphics &g) {
    PaintMeasurement measurement("Knob");
    const bool compact = compactStyle_ || getHeight() < 76;
    const float d = juce::jmin(getWidth() - (compact ? 10.0f : 14.0f), getHeight() - 32.0f, 72.0f);
    const auto r = juce::Rectangle<float>((getWidth() - d) * .5f, 2.0f, d, d);
    const auto c = r.getCentre();
    const float start = juce::MathConstants<float>::pi * 1.25f, end = juce::MathConstants<float>::pi * 2.75f;
    // Anel de LEDs (15 pontos em 270°): acendem até o valor, com o último proporcional.
    constexpr int dots = 21;
    const float ringR = d * .47f, dotR = juce::jmax(1.6f, d * .032f);
    for (int i = 0; i < dots; ++i) {
        const float pos = (float)i / (float)(dots - 1);
        const float a = start + (end - start) * pos;
        const juce::Point<float> p(c.x + std::cos(a) * ringR, c.y + std::sin(a) * ringR);
        const float level = juce::jlimit(0.0f, 1.0f, (value_ - pos) * (float)(dots - 1) + 1.0f);
        if (level > 0.05f)
            Tokens::drawLedGlow(g, p, dotR * 3.2f, colour_, .42f * level);
        g.setColour(level > 0.05f ? colour_.brighter(.15f).withAlpha(.35f + .65f * level)
                                  : Tokens::graphiteLight.withAlpha(.7f));
        g.fillEllipse(p.x - dotR, p.y - dotR, dotR * 2, dotR * 2);
    }
    // Saia serrilhada preta e tampa com brilho de plástico; filete creme indica a posição.
    const float skirt = d * .37f, capR = d * .29f;
    g.setColour(juce::Colours::black.withAlpha(.30f));
    g.fillEllipse(c.x - skirt - 1.5f, c.y - skirt + 4.0f, skirt * 2 + 3.0f, skirt * 2 + 1.5f);
    g.setColour(juce::Colours::black.withAlpha(.75f));
    g.fillEllipse(c.x - skirt, c.y - skirt + 2.0f, skirt * 2, skirt * 2);
    juce::ColourGradient skirtBody(juce::Colour(0xff26282d), c.x, c.y - skirt, juce::Colour(0xff08090a), c.x,
                                   c.y + skirt, false);
    g.setGradientFill(skirtBody);
    g.fillEllipse(c.x - skirt, c.y - skirt, skirt * 2, skirt * 2);
    for (int i = 0; i < 32; ++i) {
        const float a = juce::MathConstants<float>::twoPi * (float)i / 32.0f;
        g.setColour(juce::Colours::white.withAlpha(.08f));
        g.drawLine(c.x + std::cos(a) * capR, c.y + std::sin(a) * capR, c.x + std::cos(a) * skirt * .98f,
                   c.y + std::sin(a) * skirt * .98f, 1.0f);
    }
    g.setColour(juce::Colours::black.withAlpha(.55f)); // sombra da tampa sobre a saia
    g.fillEllipse(c.x - capR, c.y - capR + 1.5f, capR * 2, capR * 2);
    juce::ColourGradient cap(juce::Colour(0xff4c5058), c.x - capR * .5f, c.y - capR * .7f,
                             juce::Colour(0xff0c0d0f), c.x + capR * .6f, c.y + capR * .8f, false);
    g.setGradientFill(cap);
    g.fillEllipse(c.x - capR, c.y - capR, capR * 2, capR * 2);
    g.setColour(juce::Colours::white.withAlpha(.16f));
    g.fillEllipse(c.x - capR * .62f, c.y - capR * .78f, capR * 1.05f, capR * .55f);
    g.setColour(juce::Colours::black.withAlpha(.7f));
    g.drawEllipse(c.x - capR, c.y - capR, capR * 2, capR * 2, 1.0f);
    const float a = start + (end - start) * value_;
    g.setColour(Tokens::silk);
    g.drawLine(c.x + std::cos(a) * capR * .25f, c.y + std::sin(a) * capR * .25f,
               c.x + std::cos(a) * skirt * .92f, c.y + std::sin(a) * skirt * .92f,
               juce::jmax(2.0f, d * .035f));
    g.setFont(compact ? Tokens::bodyFont(14.0f, 600) : Tokens::valueFont(12.0f, 600));
    g.setColour(colour_.brighter(.25f));
    g.drawText(juce::String(juce::roundToInt(value_ * 100)), 0, getHeight() - (compact ? 27 : 30), getWidth(),
               compact ? 15 : 15, juce::Justification::centred);
    g.setFont(compact ? Tokens::bodyFont(12.0f, 700) : Tokens::valueFont(12.0f, 700));
    g.setColour(Tokens::silk);
    g.drawText(label_, 0, getHeight() - (compact ? 13 : 16), getWidth(), compact ? 12 : 15,
               juce::Justification::centred);
    if (hover_) {
        g.setColour(juce::Colours::white.withAlpha(.04f));
        g.fillEllipse(c.x - skirt, c.y - skirt, skirt * 2, skirt * 2);
    }
    if (isLearning()) {
        g.setColour(Tokens::accent);
        g.drawEllipse(r, 2);
    }
    if (hasKeyboardFocus(true))
        focusRing(g, getLocalBounds().toFloat().reduced(1));
    if (!isEnabled())
        disabledVeil(g, getLocalBounds().toFloat());
    learn_.paintOverlay(g, getLocalBounds().toFloat());
}
void Knob::mouseDown(const juce::MouseEvent &e) {
    if (pointerDownForLearn(juce::Time::getMillisecondCounter()))
        return;
    dragging_ = true;
    lastY_ = e.position.y;
}
void Knob::mouseDrag(const juce::MouseEvent &e) {
    pointerMovedForLearn(static_cast<float>(e.getDistanceFromDragStart()));
    if (!dragging_ || consumeClick())
        return;
    auto delta = (lastY_ - e.position.y) * (e.mods.isShiftDown() ? .001f : .005f);
    lastY_ = e.position.y;
    change(delta);
}
void Knob::mouseDoubleClick(const juce::MouseEvent &) {
    if (compactStyle_)
        setValue(defaultValue_);
}
void Knob::mouseUp(const juce::MouseEvent &) {
    pointerUpForLearn();
    dragging_ = false;
}
void Knob::mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) {
    change(w.deltaY * .1f);
}
void Knob::mouseEnter(const juce::MouseEvent &) {
    hover_ = true;
    repaint();
}
void Knob::mouseExit(const juce::MouseEvent &) {
    hover_ = false;
    repaint();
}
bool Knob::keyPressed(const juce::KeyPress &k) {
    if (k == juce::KeyPress::upKey) {
        change(.01f);
        return true;
    }
    if (k == juce::KeyPress::downKey) {
        change(-.01f);
        return true;
    }
    return false;
}

Pad::Pad(juce::String l, juce::Colour c) : label_(std::move(l)), colour_(c), idle_(c) {
#if JUCE_ANDROID
    setBufferedToImage(true);
#endif
    setWantsKeyboardFocus(true);
    setSize(72, 72);
}
void Pad::setActive(bool a) {
    if (active_ == a)
        return;
    active_ = a;
    repaint();
}
void Pad::setLedColour(juce::Colour colour) {
    // Preto = o firmware não acende este pad: a carcaça continua com a luz de espera, sem ficar morta.
    // Os firmwares mandam intensidades baixas para "meio aceso" (ex.: 0x10): abaixo de ~4% conta como
    // apagado; acima, a luz é realçada mantendo a ordem de brilho (fraco < forte) para ficar visível na
    // carcaça.
    const float level = juce::jmax(colour.getRed(), colour.getGreen(), colour.getBlue()) / 255.0f;
    const bool on = level >= 0.04f;
    const auto shown = on ? colour.withBrightness(0.38f + 0.62f * level) : idle_;
    if (on == ledOn_ && colour_ == shown)
        return;
    ledOn_ = on;
    colour_ = shown;
    repaint();
}
juce::Colour Pad::labelColour() const {
    if (!active_ && !pressed_ && !ledOn_)
        return juce::Colours::white;
    const bool lit = active_ || pressed_;
    auto face = juce::Colour(0xff24262b).overlaidWith(colour_.brighter(lit ? .35f : .05f).withAlpha(.95f));
    face = face.overlaidWith(colour_.withAlpha(.25f * (lit ? 1.0f : .62f)));
    const auto linear = [](float channel) {
        return channel <= .04045f ? channel / 12.92f : std::pow((channel + .055f) / 1.055f, 2.4f);
    };
    const float luminance = .2126f * linear(face.getFloatRed()) + .7152f * linear(face.getFloatGreen()) +
                            .0722f * linear(face.getFloatBlue());
    return (luminance + .05f) / .05f >= 1.05f / (luminance + .05f) ? juce::Colours::black
                                                                   : juce::Colours::white;
}

void Pad::paint(juce::Graphics &g) {
    PaintMeasurement measurement("Pad");
    auto b = getLocalBounds().toFloat().reduced(1);
    const float radius = juce::jmin(8.0f, b.getWidth() * .12f);
    // Pad de silicone translúcido com LED por baixo: apagado é borracha escura com borda na cor de espera;
    // aceso, a luz atravessa a borracha (centro mais claro).
    if (!pressed_) {
        g.setColour(juce::Colours::black.withAlpha(.32f));
        g.fillRoundedRectangle(b.translated(0, 3.5f).expanded(.5f, 0.0f), radius + 1.5f);
    }
    g.setColour(juce::Colours::black.withAlpha(.85f));
    g.fillRoundedRectangle(b.translated(0, 1.5f), radius + 1);
    auto pad = pressed_ ? b.translated(0, 1.5f).reduced(1.5f) : b.reduced(1.0f);
    const bool lit = active_ || pressed_;
    const float glow = lit ? 1.0f : (ledOn_ ? .62f : 0.0f);
    juce::ColourGradient body(juce::Colour(0xff363940), 0, pad.getY(), juce::Colour(0xff121316), 0,
                              pad.getBottom(), false);
    g.setGradientFill(body);
    g.fillRoundedRectangle(pad, radius);
    if (glow > 0.0f) {
        // Luz saturada: centro na cor do LED, bordas mais escuras (a borracha absorve).
        juce::ColourGradient light(colour_.brighter(lit ? .35f : .05f).withAlpha(.95f), pad.getCentreX(),
                                   pad.getCentreY(), colour_.darker(lit ? .15f : .55f).withAlpha(.9f),
                                   pad.getX(), pad.getY(), true);
        g.setGradientFill(light);
        g.fillRoundedRectangle(pad.reduced(1.0f), radius);
        Tokens::drawLedGlow(g, pad.getCentre(), pad.getWidth() * .85f, colour_, .25f * glow);
    }
    {
        // Volume da borracha: sombra na parte de baixo e brilho difuso no alto (abaulado).
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addRoundedRectangle(pad, radius);
        g.reduceClipRegion(clip);
        juce::ColourGradient shade(juce::Colours::transparentBlack, 0, pad.getY() + pad.getHeight() * .55f,
                                   juce::Colours::black.withAlpha(pressed_ ? .18f : .34f), 0, pad.getBottom(),
                                   false);
        g.setGradientFill(shade);
        g.fillRect(pad);
        if (!pressed_) {
            juce::ColourGradient sheen(juce::Colours::white.withAlpha(.16f), 0, pad.getY(),
                                       juce::Colours::transparentWhite, 0,
                                       pad.getY() + pad.getHeight() * .42f, false);
            g.setGradientFill(sheen);
            g.fillRoundedRectangle(pad.reduced(3.0f, 2.0f).withHeight(pad.getHeight() * .42f), radius);
        }
    }
    g.setColour(colour_.withAlpha(lit ? .95f : (ledOn_ ? .8f : .42f)));
    g.drawRoundedRectangle(pad.reduced(.5f), radius, lit ? 1.6f : 1.2f);
    g.setColour(juce::Colours::white.withAlpha(pressed_ ? .06f : .20f));
    g.drawLine(pad.getX() + radius, pad.getY() + 1.2f, pad.getRight() - radius, pad.getY() + 1.2f, 1.0f);
    g.setFont(compactStyle_ ? Tokens::bodyFont(12.0f, 700) : Tokens::valueFont(11.0f, 700));
    g.setColour(glow > .5f ? juce::Colours::black.withAlpha(.72f) : Tokens::silk.withAlpha(.78f));
    g.drawText(label_, pad.reduced(6.0f, 4.0f), juce::Justification::bottomLeft, false);
    if (hover_) {
        g.setColour(juce::Colours::white.withAlpha(.05f));
        g.fillRoundedRectangle(pad, radius);
    }
    if (isLearning()) {
        g.setColour(Tokens::accent);
        g.drawRoundedRectangle(b, radius, 3);
    }
    if (hasKeyboardFocus(true))
        focusRing(g, b);
    learn_.paintOverlay(g, b);
    if (!isEnabled())
        disabledVeil(g, b);
}
void Pad::mouseDown(const juce::MouseEvent &e) {
    if (pointerDownForLearn(juce::Time::getMillisecondCounter()))
        return;
    pressed_ = true;
    repaint();
    if (callback_)
        callback_(juce::jlimit(.05f, 1.0f, 1 - e.position.y / juce::jmax(1.0f, (float)getHeight())));
}
void Pad::mouseUp(const juce::MouseEvent &) {
    pointerUpForLearn();
    const bool wasPressed = pressed_;
    pressed_ = false;
    repaint();
    // Soltar o pad avisa o firmware (valor 0): sem a soltura ele fica "segurado" e o passo do sequenciador
    // não desliga ao clicar de novo.
    if (wasPressed && callback_)
        callback_(0.0f);
}
void Pad::mouseEnter(const juce::MouseEvent &) {
    hover_ = true;
    repaint();
}
void Pad::mouseExit(const juce::MouseEvent &) {
    hover_ = false;
    repaint();
}

LedButton::LedButton(juce::String l, juce::Colour c) : label_(std::move(l)), colour_(c) {
    setWantsKeyboardFocus(true);
    setSize(84, 44);
}
void LedButton::setLed(Led l) {
    if (led_ == l)
        return;
    led_ = l;
    repaint();
}
void LedButton::toggle() {
    setLed(led_ == Led::Off ? Led::On : Led::Off);
    if (callback_)
        callback_(led_ == Led::On);
}
void LedButton::paint(juce::Graphics &g) {
    PaintMeasurement measurement("LedButton");
    auto b = getLocalBounds().toFloat().reduced(1.5f);
    const bool on = led_ == Led::On || pressed_;
    const float radius = 5.0f;
    Tokens::drawKey(g, b, radius, pressed_);
    // LED retangular embutido na tecla (à esquerda; em cima nas teclas estreitas).
    const bool narrow = getWidth() < 64;
    auto led = narrow ? juce::Rectangle<float>(b.getCentreX() - 8.0f, b.getY() + 5.0f, 16.0f, 3.5f)
                      : juce::Rectangle<float>(b.getX() + 9.0f, b.getCentreY() - 6.0f, 4.0f, 12.0f);
    if (pressed_)
        led = led.translated(0.0f, 1.0f);
    if (on)
        Tokens::drawLedGlow(g, led.getCentre(), 14.0f, colour_, .6f);
    g.setColour(on                 ? colour_.brighter(.3f)
                : led_ == Led::Dim ? colour_.withAlpha(.5f)
                                   : juce::Colour(0xff0b0c0e));
    g.fillRoundedRectangle(led, 1.5f);
    if (!on && led_ != Led::Dim) {
        g.setColour(colour_.withAlpha(.18f));
        g.drawRoundedRectangle(led, 1.5f, .8f);
    }
    g.setFont(Tokens::valueFont(narrow && !compactStyle_ ? 11.0f : 12.0f, 700));
    g.setColour(on ? Tokens::text : Tokens::silk.withAlpha(.86f));
    auto text = narrow ? b.withTrimmedTop(10.0f) : b.withTrimmedLeft(20.0f).withTrimmedRight(4.0f);
    if (pressed_)
        text = text.translated(0.0f, 1.0f);
    g.drawFittedText(label_, text.toNearestInt(),
                     narrow ? juce::Justification::centred : juce::Justification::centredLeft, 2);
    if (hasKeyboardFocus(true))
        focusRing(g, b);
    if (!isEnabled())
        disabledVeil(g, b);
    learn_.paintOverlay(g, b);
}
void LedButton::mouseDown(const juce::MouseEvent &) {
    if (pointerDownForLearn(juce::Time::getMillisecondCounter())) {
        pressed_ = false;
        return;
    }
    pressed_ = true;
    repaint();
}
void LedButton::mouseUp(const juce::MouseEvent &) {
    const bool learned = pointerUpForLearn();
    if (pressed_ && !learned)
        toggle();
    pressed_ = false;
    repaint();
}
void LedButton::mouseEnter(const juce::MouseEvent &) {
    hover_ = true;
    repaint();
}
void LedButton::mouseExit(const juce::MouseEvent &) {
    hover_ = false;
    pressed_ = false;
    repaint();
}
bool LedButton::keyPressed(const juce::KeyPress &k) {
    if (k == juce::KeyPress::spaceKey || k == juce::KeyPress::returnKey) {
        toggle();
        return true;
    }
    return false;
}
} // namespace cartucho::ui::design
