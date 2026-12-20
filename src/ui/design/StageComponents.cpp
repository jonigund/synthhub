#include "StageComponents.h"

namespace cartucho::ui::design {
StatusChip::StatusChip(juce::String t, juce::Colour d) : text_(std::move(t)), dot_(d) { setSize(120, 44); }
void StatusChip::paint(juce::Graphics &g) {
    PaintMeasurement measurement("StatusChip");
    auto b = getLocalBounds().toFloat().reduced(.5f);
    if (pill_) {
        // Janela de status embutida: vidro escuro rebaixado.
        g.setColour(Tokens::displayGlass);
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(juce::Colours::black);
        g.drawRoundedRectangle(b.reduced(.5f), 6.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(.06f));
        g.drawLine(b.getX() + 6, b.getBottom() - .5f, b.getRight() - 6, b.getBottom() - .5f, 1.0f);
    }
    if (!dot_.isTransparent()) {
        Tokens::drawLedGlow(g, {pill_ ? 16.0f : 6.0f, b.getCentreY()}, 12.0f, dot_, .55f);
        g.setColour(dot_);
        g.fillEllipse(pill_ ? 13 : 3, b.getCentreY() - 3, 6, 6);
    }
    g.setFont(Tokens::valueFont(12, 600));
    g.setColour(Tokens::text);
    const int textX = dot_.isTransparent() ? 12 : (pill_ ? 26 : 16);
    g.drawText(text_, textX, 0, getWidth() - textX - 8, getHeight(), juce::Justification::centredLeft);
}

SegmentedTabs::SegmentedTabs(juce::StringArray l) : labels_(std::move(l)) {
#if JUCE_ANDROID
    setBufferedToImage(true);
#endif
    setSize(300, 52);
    setWantsKeyboardFocus(true);
}
void SegmentedTabs::setSelected(int i) {
    i = juce::jlimit(0, juce::jmax(0, labels_.size() - 1), i);
    if (selected_ == i)
        return;
    selected_ = i;
    repaint();
}
void SegmentedTabs::paint(juce::Graphics &g) {
    PaintMeasurement measurement("SegmentedTabs");
    auto b = getLocalBounds().toFloat().reduced(.5f);
    g.setColour(juce::Colours::black.withAlpha(.55f));
    g.fillRoundedRectangle(b, 8.0f);
    auto w = getWidth() / juce::jmax(1, labels_.size());
    for (int i = 0; i < labels_.size(); ++i) {
        auto r = juce::Rectangle<float>(i * w + 3.0f, 3.0f, w - 6.0f, getHeight() - 6.0f);
        const bool selected = i == selected_;
        Tokens::drawKey(g, r, 5.0f, selected, selected ? juce::Colour(0xff2b2d33) : Tokens::graphiteMid);
        const auto led = juce::Rectangle<float>(r.getCentreX() - 10.0f, r.getBottom() - 7.0f, 20.0f, 3.0f);
        if (selected)
            Tokens::drawLedGlow(g, led.getCentre(), 14.0f, Tokens::led, .6f);
        g.setColour(selected ? Tokens::led : juce::Colour(0xff0b0c0e));
        g.fillRoundedRectangle(led, 1.5f);
        g.setFont(Tokens::bodyFont(14, 600));
        g.setColour(selected ? Tokens::text : Tokens::textSecondary);
        g.drawText(labels_[i], r.withTrimmedBottom(6.0f).toNearestInt(), juce::Justification::centred);
    }
    learn_.paintOverlay(g, b);
}
void SegmentedTabs::mouseDown(const juce::MouseEvent &e) {
    const int index =
        juce::jlimit(0, juce::jmax(0, labels_.size() - 1), e.x * labels_.size() / juce::jmax(1, getWidth()));
    pointerDownForLearn(juce::Time::getMillisecondCounter(),
                        mappingTarget_ + (index == 0 ? ".major" : ".minor"));
}
void SegmentedTabs::mouseUp(const juce::MouseEvent &e) {
    if (pointerUpForLearn())
        return;
    if (labels_.isEmpty())
        return;
    int i = juce::jlimit(0, labels_.size() - 1, e.x * labels_.size() / juce::jmax(1, getWidth()));
    setSelected(i);
    if (callback_)
        callback_(i);
}

PrimaryButton::PrimaryButton(juce::String l) : label_(std::move(l)) {
#if JUCE_ANDROID
    setBufferedToImage(true);
#endif
    setWantsKeyboardFocus(true);
    setSize(160, 52);
}
void PrimaryButton::paint(juce::Graphics &g) {
    PaintMeasurement measurement("PrimaryButton");
    auto b = getLocalBounds().toFloat().reduced(1.5f);
    Tokens::drawKey(g, b, 6.0f, down_, juce::Colour(0xff2a2c32));
    auto text = down_ ? b.translated(0.0f, 1.0f) : b;
    g.setFont(Tokens::bodyFont(14, 700));
    g.setColour(Tokens::text);
    g.drawText(label_, text.toNearestInt(), juce::Justification::centred);
    if (hover_ || hasKeyboardFocus(true)) {
        g.setColour(Tokens::led.withAlpha(.8f));
        g.drawRoundedRectangle(b.reduced(.5f), 6.0f, 1.2f);
    }
    learn_.paintOverlay(g, b);
}
void PrimaryButton::mouseDown(const juce::MouseEvent &) {
    if (pointerDownForLearn(juce::Time::getMillisecondCounter())) {
        down_ = false;
        return;
    }
    down_ = true;
    repaint();
}
void PrimaryButton::mouseUp(const juce::MouseEvent &e) {
    bool fire = down_ && getLocalBounds().contains(e.getPosition());
    const bool learned = pointerUpForLearn();
    down_ = false;
    repaint();
    if (fire && callback_ && !learned)
        callback_();
}
void PrimaryButton::mouseEnter(const juce::MouseEvent &) {
    hover_ = true;
    repaint();
}
void PrimaryButton::mouseExit(const juce::MouseEvent &) {
    hover_ = false;
    down_ = false;
    repaint();
}
bool PrimaryButton::keyPressed(const juce::KeyPress &k) {
    if (k == juce::KeyPress::spaceKey || k == juce::KeyPress::returnKey) {
        if (callback_)
            callback_();
        return true;
    }
    return false;
}

SectionCard::SectionCard(juce::String t) : title_(std::move(t)) { addAndMakeVisible(content_); }
void SectionCard::setIndicatorColour(juce::Colour colour) {
    if (indicator_ == colour)
        return;
    indicator_ = colour;
    repaint();
}
void SectionCard::resized() {
    if (getHeight() < 72)
        content_.setBounds(getLocalBounds().reduced(10).withTrimmedTop(16));
    else
        content_.setBounds(getLocalBounds().reduced(16).withTrimmedTop(32));
}
void SectionCard::paint(juce::Graphics &g) {
    PaintMeasurement measurement("SectionCard");
    auto b = getLocalBounds().toFloat().reduced(.5f);
    // Janela de status: vidro escuro rebaixado com legenda serigrafada.
    g.setColour(Tokens::displayGlass);
    g.fillRoundedRectangle(b, 7.0f);
    {
        juce::Graphics::ScopedSaveState state(g);
        juce::Path clip;
        clip.addRoundedRectangle(b, 7.0f);
        g.reduceClipRegion(clip);
        juce::ColourGradient inner(juce::Colours::black.withAlpha(.5f), 0, b.getY(),
                                   juce::Colours::transparentBlack, 0, b.getY() + 10.0f, false);
        g.setGradientFill(inner);
        g.fillRect(b.withHeight(10.0f));
    }
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(b.reduced(.5f), 7.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(.11f));
    g.drawLine(b.getX() + 7, b.getBottom() - .5f, b.getRight() - 7, b.getBottom() - .5f, 1.0f);
    g.setFont(Tokens::valueFont(11, 700));
    g.setColour(Tokens::silk.withAlpha(.8f));
    g.drawText(title_.toUpperCase(), 14, 7, getWidth() - 40, 14, juce::Justification::centredLeft);
    if (!indicator_.isTransparent()) {
        const juce::Point<float> led{(float)getWidth() - 16, 14};
        Tokens::drawLedGlow(g, led, 10, indicator_, .55f);
        g.setColour(indicator_);
        g.fillEllipse(led.x - 3, led.y - 3, 6, 6);
    }
}

PianoKeyboard::PianoKeyboard(int n, int first)
    : keyCount_(juce::jlimit(12, 88, n)), firstNote_(juce::jlimit(0, 127, first)) {
    visibleWhiteCount_ = whiteKeyCount();
#if JUCE_ANDROID
    setBufferedToImage(true);
#endif
    setWantsKeyboardFocus(true);
    setSize(600, 132);
}
bool PianoKeyboard::isBlack(int note) const {
    switch ((firstNote_ + note) % 12) {
    case 1:
    case 3:
    case 6:
    case 8:
    case 10:
        return true;
    default:
        return false;
    }
}
int PianoKeyboard::whiteKeyCount() const noexcept {
    int result = 0;
    for (int i = 0; i < keyCount_; ++i)
        if (!isBlack(i))
            ++result;
    return result;
}
void PianoKeyboard::setVisibleWhiteRange(int firstWhite, int whiteCount) {
    visibleWhiteCount_ = juce::jlimit(1, whiteKeyCount(), whiteCount);
    firstVisibleWhite_ = juce::jlimit(0, juce::jmax(0, whiteKeyCount() - visibleWhiteCount_), firstWhite);
    repaint();
}
int PianoKeyboard::noteAt(juce::Point<float> p) const {
    const float kw = (float)getWidth() / juce::jmax(1, visibleWhiteCount_);
    if (p.y < getHeight() * .62f) {
        for (int i = 0, wi = 0; i < keyCount_; ++i) {
            if (isBlack(i))
                continue;
            const int localWhite = wi - firstVisibleWhite_;
            if (localWhite >= 0 && localWhite < visibleWhiteCount_ && i + 1 < keyCount_ && isBlack(i + 1)) {
                const float left = (localWhite + 1) * kw - kw * .31f;
                if (p.x >= left - 4.0f && p.x < left + kw * .62f + 4.0f)
                    return i + 1;
            }
            ++wi;
        }
    }
    const int white = firstVisibleWhite_ + juce::jlimit(0, visibleWhiteCount_ - 1, (int)(p.x / kw));
    for (int i = 0, wi = 0; i < keyCount_; ++i) {
        if (isBlack(i))
            continue;
        if (wi++ == white)
            return i;
    }
    return keyCount_ - 1;
}
void PianoKeyboard::changeNote(int n, bool on, float v) {
    if (n < 0 || n >= keyCount_)
        return;
    int midi = firstNote_ + n;
    if (callback_)
        callback_(midi, on, v);
}
void PianoKeyboard::repaintNote(int note) {
    if (!juce::isPositiveAndBelow(note, keyCount_))
        return;
    int whiteIndex = 0;
    for (int i = 0; i < note; ++i)
        if (!isBlack(i))
            ++whiteIndex;
    const int localWhite = isBlack(note) ? whiteIndex - firstVisibleWhite_ : whiteIndex - firstVisibleWhite_;
    if (localWhite < 0 || localWhite >= visibleWhiteCount_)
        return;
    const float keyWidth = (float)getWidth() / juce::jmax(1, visibleWhiteCount_);
    const float x = isBlack(note) ? (localWhite + 1) * keyWidth - keyWidth * .31f : localWhite * keyWidth;
    const float width = isBlack(note) ? keyWidth * .62f : keyWidth;
    repaint(juce::Rectangle<int>(juce::roundToInt(x) - 5, 0, juce::roundToInt(width) + 10, getHeight()));
}
void PianoKeyboard::setLed(int note, bool on) {
    if (note < 0 || note >= 128)
        return;
    if (leds_[(size_t)note] == on)
        return;
    leds_[(size_t)note] = on;
    if (firstNote_ <= note && note < firstNote_ + keyCount_)
        repaintNote(note - firstNote_);
}
void PianoKeyboard::paint(juce::Graphics &g) {
    PaintMeasurement measurement("PianoKeyboard");
    const float kw = (float)getWidth() / juce::jmax(1, visibleWhiteCount_);
    const float h = (float)getHeight();
    g.setColour(juce::Colours::black);
    g.fillRect(getLocalBounds());
    int wi = 0;
    for (int i = 0; i < keyCount_; ++i) {
        if (isBlack(i))
            continue;
        const int localWhite = wi - firstVisibleWhite_;
        if (localWhite < 0 || localWhite >= visibleWhiteCount_) {
            ++wi;
            continue;
        }
        auto r = juce::Rectangle<float>(localWhite * kw + .5f, 0, kw - 1.0f, h);
        const bool on =
            leds_[(size_t)(firstNote_ + i)] || std::find(held_.begin(), held_.end(), i) != held_.end();
        // Marfim com sombra do feltro no alto; tecla apertada afunda e acende o LED âmbar embaixo.
        juce::ColourGradient ivory(juce::Colour(on ? 0xffd8d0bf : 0xfff3eee2), 0, 0,
                                   juce::Colour(on ? 0xffc4bba8 : 0xffdcd4c3), 0, h, false);
        g.setGradientFill(ivory);
        g.fillRoundedRectangle(r.withTrimmedTop(-4.0f), 3.0f);
        // Volume do marfim: sombra do feltro no alto, laterais levemente sombreadas e lábio frontal.
        juce::ColourGradient felt(juce::Colours::black.withAlpha(.45f), 0, 0, juce::Colours::transparentBlack,
                                  0, 10.0f, false);
        g.setGradientFill(felt);
        g.fillRect(r.withHeight(10.0f));
        g.setColour(juce::Colours::black.withAlpha(.10f));
        g.fillRect(r.withX(r.getRight() - 2.0f).withWidth(2.0f));
        g.setColour(juce::Colours::white.withAlpha(.55f));
        g.fillRect(r.withWidth(1.0f));
        g.setColour(juce::Colours::black.withAlpha(on ? .12f : .22f));
        g.fillRoundedRectangle(r.withTop(r.getBottom() - (on ? 3.0f : 5.0f)), 2.0f);
        if (on) {
            Tokens::drawLedGlow(g, {r.getCentreX(), r.getBottom() - 6}, kw * .9f, Tokens::led, .55f);
            g.setColour(Tokens::led);
            g.fillRoundedRectangle(r.getCentreX() - kw * .25f, r.getBottom() - 7, kw * .5f, 3.0f, 1.5f);
        }
        ++wi;
    }
    wi = 0;
    for (int i = 0; i < keyCount_; ++i) {
        if (isBlack(i))
            continue;
        const int localWhite = wi - firstVisibleWhite_;
        if (localWhite < 0 || localWhite >= visibleWhiteCount_) {
            ++wi;
            continue;
        }
        // a última tecla branca não tem preta depois dela: sem o limite, sobrava uma tecla fantasma
        if (i + 1 < keyCount_ && isBlack(i + 1)) {
            auto r = juce::Rectangle<float>((localWhite + 1) * kw - kw * .31f, 0, kw * .62f, h * .62f);
            const bool on = leds_[(size_t)(firstNote_ + i + 1)] ||
                            std::find(held_.begin(), held_.end(), i + 1) != held_.end();
            g.setColour(juce::Colours::black.withAlpha(.30f));
            g.fillRoundedRectangle(r.translated(3.0f, 4.0f).expanded(1.0f), 4.0f);
            g.setColour(juce::Colours::black.withAlpha(.6f));
            g.fillRoundedRectangle(r.translated(1.5f, 2.0f), 3.0f);
            juce::ColourGradient ebony(juce::Colour(on ? 0xff1b1c20 : 0xff2c2e33), 0, r.getY(),
                                       juce::Colour(0xff08090a), 0, r.getBottom(), false);
            g.setGradientFill(ebony);
            g.fillRoundedRectangle(r, 3.0f);
            // Face de cima da tecla preta, mais clara, encurtando quando apertada.
            auto face = r.reduced(r.getWidth() * .14f, 0).withTrimmedBottom(on ? 4.0f : 9.0f);
            juce::ColourGradient faceLight(juce::Colours::white.withAlpha(on ? .06f : .16f), 0, face.getY(),
                                           juce::Colours::white.withAlpha(on ? .02f : .05f), 0,
                                           face.getBottom(), false);
            g.setGradientFill(faceLight);
            g.fillRoundedRectangle(face, 2.0f);
            if (on) {
                Tokens::drawLedGlow(g, {r.getCentreX(), r.getBottom() - 5}, kw * .7f, Tokens::led, .6f);
                g.setColour(Tokens::led);
                g.fillRoundedRectangle(r.getCentreX() - kw * .16f, r.getBottom() - 6, kw * .32f, 2.5f, 1.2f);
            }
        }
        ++wi;
    }
    if (isLearning()) {
        g.setColour(Tokens::accent);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 4, 2);
    }
    learn_.paintOverlay(g, getLocalBounds().toFloat());
}
void PianoKeyboard::pressPointer(int id, int note, float velocity) {
    if (id < 0 || id >= (int)held_.size() || note < 0 || note >= keyCount_)
        return;
    if (held_[(size_t)id] >= 0)
        releasePointer(id);
    held_[(size_t)id] = note;
    auto &holds = noteHolds_[static_cast<size_t>(note)];
    if (holds++ == 0)
        changeNote(note, true, juce::jlimit(.05f, 1.0f, velocity));
    repaintNote(note);
}
void PianoKeyboard::releasePointer(int id) {
    if (id < 0 || id >= (int)held_.size() || held_[(size_t)id] < 0)
        return;
    const int note = held_[(size_t)id];
    auto &holds = noteHolds_[static_cast<size_t>(note)];
    if (holds > 0 && --holds == 0)
        changeNote(note, false, 0);
    repaintNote(note);
    held_[(size_t)id] = -1;
}
void PianoKeyboard::movePointer(int id, juce::Point<float> position, float velocity) {
    if (id < 0 || id >= static_cast<int>(held_.size()))
        return;
    if (!getLocalBounds().toFloat().contains(position)) {
        releasePointer(id);
        return;
    }
    const int note = noteAt(position);
    if (held_[static_cast<size_t>(id)] != note)
        pressPointer(id, note, velocity);
}
void PianoKeyboard::mouseDown(const juce::MouseEvent &e) {
    const int note = noteAt(e.position);
    // Teclas não entram em aprendizado por toque longo: segurar uma nota é tocar. As notas já chegam ao
    // firmware pela posição; um toque enquanto outro controle aprende só fecha o aviso.
    if (isLearning() || learn_.state() == LearnableControl::State::Learned ||
        learn_.state() == LearnableControl::State::Error) {
        pointerDownForLearn(juce::Time::getMillisecondCounter());
        return;
    }
    pressPointer(e.source.getIndex() % 10, note,
                 juce::jmap(juce::jlimit(0.0f, 1.0f, 1 - e.position.y / juce::jmax(1.0f, (float)getHeight())),
                            30.0f / 127.0f, 1.0f));
}
void PianoKeyboard::mouseDrag(const juce::MouseEvent &e) {
    const float velocity =
        juce::jmap(juce::jlimit(0.0f, 1.0f, 1 - e.position.y / juce::jmax(1.0f, (float)getHeight())),
                   30.0f / 127.0f, 1.0f);
    movePointer(e.source.getIndex() % 10, e.position, velocity);
}
void PianoKeyboard::mouseUp(const juce::MouseEvent &e) { releasePointer(e.source.getIndex() % 10); }

} // namespace cartucho::ui::design
