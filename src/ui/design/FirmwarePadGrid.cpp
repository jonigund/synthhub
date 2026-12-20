#include "FirmwarePadGrid.h"

namespace cartucho::ui::design {
class FirmwarePadGrid::Pad final : public juce::Component, private juce::Timer {
  public:
    Pad(FirmwarePadInfo info, std::function<void()> click, std::function<void()> hold)
        : info_(std::move(info)), click_(std::move(click)), hold_(std::move(hold)) {
#if JUCE_ANDROID
        setBufferedToImage(true);
#endif
    }
    void setState(bool active, bool selected) {
        if (active_ == active && selected_ == selected)
            return;
        active_ = active;
        selected_ = selected;
        repaint();
    }
    void paint(juce::Graphics &g) override {
        PaintMeasurement measurement("FirmwarePadGrid.Pad");
        // Tecla de programa: LED na cor do firmware no alto, aceso no firmware ativo.
        auto b = getLocalBounds().toFloat().reduced(2);
        const float radius = 5.0f;
        Tokens::drawKey(g, b, radius, held_, active_ ? juce::Colour(0xff2a2c32) : Tokens::graphiteMid);
        auto face = held_ ? b.translated(0, 1.0f) : b;
        const auto led = juce::Rectangle<float>(face.getCentreX() - face.getWidth() * .3f, face.getY() + 6.0f,
                                                face.getWidth() * .6f, 3.0f);
        if (active_ || held_)
            Tokens::drawLedGlow(g, led.getCentre(), face.getWidth() * .45f, info_.colour, .55f);
        g.setColour(active_ || held_ ? info_.colour.brighter(.25f)
                                     : info_.colour.withAlpha(selected_ || hover_ ? .55f : .28f));
        g.fillRoundedRectangle(led, 1.5f);
        g.setFont(Tokens::valueFont(juce::jlimit(11.0f, 13.0f, face.getWidth() * .16f), 700));
        g.setColour(active_ ? Tokens::text : Tokens::silk.withAlpha(hover_ ? .95f : .74f));
        g.drawText(info_.shortName, face.withTrimmedTop(8.0f).toNearestInt(), juce::Justification::centred,
                   true);
    }
    void mouseDown(const juce::MouseEvent &) override {
        held_ = true;
        long_ = false;
        startTimer(550);
        repaint();
    }
    void mouseUp(const juce::MouseEvent &e) override {
        stopTimer();
        const bool wasHeld = held_;
        held_ = false;
        repaint();
        if (!wasHeld || !getLocalBounds().contains(e.getPosition()))
            return;
        if (long_)
            hold_();
        else
            click_();
    }
    void mouseEnter(const juce::MouseEvent &) override {
        hover_ = true;
        repaint();
    }
    void mouseExit(const juce::MouseEvent &) override {
        hover_ = false;
        repaint();
    }

  private:
    void timerCallback() override {
        stopTimer();
        long_ = true;
        hold_();
    }
    FirmwarePadInfo info_;
    std::function<void()> click_, hold_;
    bool active_ = false, selected_ = false, held_ = false, long_ = false, hover_ = false;
};

FirmwarePadGrid::FirmwarePadGrid() {
    detail_.setJustificationType(juce::Justification::topLeft);
    detail_.setFont(Tokens::bodyFont(12));
    detail_.setColour(juce::Label::textColourId, Tokens::textSecondary);
    addAndMakeVisible(detail_);
}
FirmwarePadGrid::~FirmwarePadGrid() = default;
void FirmwarePadGrid::setItems(std::vector<FirmwarePadInfo> items) {
    items_ = std::move(items);
    pads_.clear();
    for (size_t i = 0; i < items_.size(); ++i) {
        auto pad = std::make_unique<Pad>(
            items_[i],
            [this, i] {
                if (callback_)
                    callback_(items_[i].id);
            },
            [this, i] { showDetail(i); });
        pad->setState(items_[i].id == active_, false);
        addAndMakeVisible(*pad);
        pads_.push_back(std::move(pad));
    }
    resized();
}
void FirmwarePadGrid::setActive(const juce::String &id) {
    if (active_ == id)
        return;
    active_ = id;
    for (size_t i = 0; i < pads_.size(); ++i)
        pads_[i]->setState(items_[i].id == active_, false);
    repaint();
}
void FirmwarePadGrid::showDetail(size_t i) {
    if (i >= items_.size())
        return;
    const auto &item = items_[i];
    detail_.setText(item.name + "\n" + item.description + "\n" + item.version +
                        juce::String::fromUTF8(" · ") + item.license,
                    juce::dontSendNotification);
    detail_.setColour(juce::Label::textColourId, item.colour);
    detail_.setVisible(true);
}
void FirmwarePadGrid::paint(juce::Graphics &g) {
    // A faixa de programas fica direto sobre o painel; só um leve rebaixo para agrupar as teclas.
    g.setColour(juce::Colours::black.withAlpha(.28f));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 8.0f);
}
void FirmwarePadGrid::resized() {
    const bool strip = getHeight() < 80;
    auto b = getLocalBounds().reduced(strip ? 2 : 7);
    if (strip) {
        const int count = static_cast<int>(pads_.size());
        const int gap = 2;
        const int cell = count > 0 ? (b.getWidth() - gap * (count - 1)) / count : 44;
        for (int i = 0; i < count; ++i)
            pads_[static_cast<size_t>(i)]->setBounds(b.getX() + i * (cell + gap), b.getY(), cell,
                                                     juce::jmin(48, b.getHeight()));
        detail_.setVisible(false);
        return;
    }
    const bool mobile = getWidth() < 460;
    detail_.setFont(Tokens::bodyFont(mobile ? 11.0f : 12.0f));
    int cols = mobile ? juce::jmax(1, b.getWidth() / 60) : juce::jmax(1, b.getWidth() / 72);
    cols = juce::jmin(cols, juce::jmax(1, static_cast<int>(pads_.size())));
    const int gap = 5;
    int cell = (b.getWidth() - gap * (cols - 1)) / cols;
    cell = juce::jlimit(mobile ? 56 : 64, 84, cell);
    const int rows = (static_cast<int>(pads_.size()) + cols - 1) / cols;
    const int padH = cell;
    const int gridHeight = rows * padH + juce::jmax(0, rows - 1) * gap;
    detail_.setVisible(detailVisible_);
    if (mobile && detailVisible_) {
        for (size_t i = 0; i < pads_.size(); ++i)
            pads_[i]->setBounds(b.getX() + (i % cols) * (cell + gap), b.getY() + (i / cols) * (padH + gap),
                                cell, padH);
        detail_.setBounds(b.getX(), b.getY() + gridHeight + 7, b.getWidth(),
                          juce::jmax(52, b.getHeight() - gridHeight - 7));
    } else {
        const int available = detailVisible_ ? juce::jmax(0, b.getWidth() - 110) : b.getWidth();
        cols = juce::jmax(1, available / (cell + gap));
        for (size_t i = 0; i < pads_.size(); ++i)
            pads_[i]->setBounds(b.getX() + (i % cols) * (cell + gap), b.getY() + (i / cols) * (padH + gap),
                                cell, padH);
        detail_.setBounds(b.getX() + available + 8, b.getY(), b.getWidth() - available - 8, b.getHeight());
    }
}
void FirmwarePadGrid::timerCallback() {}
} // namespace cartucho::ui::design
