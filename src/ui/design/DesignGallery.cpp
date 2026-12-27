#include "DesignGallery.h"
#include "FirmwarePadGrid.h"
namespace cartucho::ui::design {
class DesignGallery::Content final : public juce::Component {
  public:
    Content() {
        setOpaque(true);
        addAndMakeVisible(title);
        title.setText("SYNTH HUB  /  DESIGN SYSTEM", juce::dontSendNotification);
        title.setFont(Tokens::titleFont(28));
        title.setColour(juce::Label::textColourId, Tokens::text);
        addAndMakeVisible(subtitle);
        subtitle.setText(
            juce::String::fromUTF8("Estados · Normal · Desabilitado · Aprendendo · Pressionado · "
                                   "Ativo · Foco"),
            juce::dontSendNotification);
        subtitle.setFont(Tokens::bodyFont(14));
        subtitle.setColour(juce::Label::textColourId, Tokens::textSecondary);
        addAndMakeVisible(fader1);
        addAndMakeVisible(fader2);
        addAndMakeVisible(fader3);
        fader2.setValue(.82f);
        fader2.setEnabled(false);
        fader3.setMappingTarget("gallery.fader");
        fader3.setLearnHooks({{}, [](const juce::String &) { return true; }, {}, {}});
        fader3.pointerDownForLearn(0);
        fader3.tickLearn(601);
        addAndMakeVisible(knob1);
        addAndMakeVisible(knob2);
        addAndMakeVisible(knob3);
        knob2.setValue(.78f);
        knob3.setEnabled(false);
        for (auto &p : pads)
            addAndMakeVisible(p);
        pads[1].setActive(true);
        pads[1].setMappingTarget("gallery.pad");
        pads[1].setLearnHooks({{}, [](const juce::String &) { return true; }, {}, {}});
        pads[1].pointerDownForLearn(0);
        pads[1].tickLearn(601);
        pads[3].setEnabled(false);
        addAndMakeVisible(btn1);
        addAndMakeVisible(btn2);
        addAndMakeVisible(btn3);
        btn1.setLed(LedButton::Led::On);
        btn2.setLed(LedButton::Led::Dim);
        btn3.setEnabled(false);
        addAndMakeVisible(chip1);
        addAndMakeVisible(chip2);
        addAndMakeVisible(chip3);
        addAndMakeVisible(tabs);
        addAndMakeVisible(next);
        pianoViewport.setViewedComponent(&piano, false);
        pianoViewport.setScrollBarsShown(false, true);
        addAndMakeVisible(pianoViewport);
        piano.setSize(560, 132);
        piano.setLed(60, true);
        piano.setLed(64, true);
        piano.setLed(67, true);
        addAndMakeVisible(firmwarePads);
        firmwarePads.setDetailVisible(false);
        firmwarePads.setItems({
            {"atelier", "ATELIER", "Atelier", "Piano, sinos, pads e cordas", "v1.0", "AGPL", Tokens::flow},
            {"snoop37", "SNOOP", "Snoop37", "Groovebox", "v1.0", "GPL", Tokens::saw},
            {"x0x", "X0X", "X0X", "Groovebox 909/808/303", "v1.0", "GPL", Tokens::pulse},
            {"zen1", "ZEN-1", "ZEN-1", "Cenas ambientais", "v1.0", "GPL", Tokens::sine},
            {"smksynth", "SMKS", "SMKSYNTH", "Synth multitimbral", "v1.0", "GPL", Tokens::triangle},
            {"skiff", "SKIFF", "Skiff", "Groovebox de seis pistas", "v1.0", "GPL", Tokens::flow},
            {"fmini1", "FMINI", "FMini-1", juce::String::fromUTF8("Emulação Model D"), "v1.0", "GPL",
             Tokens::sine},
        });
        firmwarePads.setActive("skiff");
    }
    void paint(juce::Graphics &g) override {
        g.fillAll(Tokens::background);
        auto glow = getLocalBounds().toFloat().withHeight(520);
        juce::ColourGradient grad(Tokens::backgroundGlow.withAlpha(.42f), glow.getCentreX(), 0,
                                  Tokens::background.withAlpha(0.0f), glow.getCentreX(), glow.getBottom(),
                                  false);
        g.setGradientFill(grad);
        g.fillRect(glow);
    }
    void resized() override {
        auto b = getLocalBounds().reduced(getWidth() < 700 ? 14 : 24);
        title.setBounds(b.removeFromTop(38));
        subtitle.setBounds(b.removeFromTop(28));
        b.removeFromTop(12);
        if (getWidth() < 700) {
            auto row = b.removeFromTop(260);
            const int cell = row.getWidth() / 3;
            fader1.setBounds(row.getX() + cell / 2 - 40, row.getY() + 2, 80, 250);
            fader2.setBounds(row.getX() + cell + cell / 2 - 40, row.getY() + 2, 80, 250);
            fader3.setBounds(row.getX() + 2 * cell + cell / 2 - 40, row.getY() + 2, 80, 250);
            row = b.removeFromTop(150);
            const int kw = row.getWidth() / 3;
            knob1.setBounds(row.getX() + kw / 2 - 48, row.getY(), 96, 140);
            knob2.setBounds(row.getX() + kw + kw / 2 - 48, row.getY(), 96, 140);
            knob3.setBounds(row.getX() + 2 * kw + kw / 2 - 48, row.getY(), 96, 140);
            row = b.removeFromTop(100);
            const int pw = row.getWidth() / 4;
            for (int i = 0; i < 4; ++i)
                pads[(size_t)i].setBounds(row.removeFromLeft(pw).reduced(3, 4));
            row = b.removeFromTop(52);
            btn1.setBounds(row.removeFromLeft(90));
            btn2.setBounds(row.removeFromLeft(90));
            btn3.setBounds(row.removeFromLeft(90));
            row = b.removeFromTop(48);
            chip1.setBounds(row.removeFromLeft(100));
            chip2.setBounds(row.removeFromLeft(110));
            chip3.setBounds(row.removeFromLeft(150));
            row = b.removeFromTop(54);
            tabs.setBounds(row.removeFromLeft(row.getWidth()));
            row = b.removeFromTop(56);
            next.setBounds(row.removeFromLeft(150));
            row = b.removeFromTop(150);
            pianoViewport.setBounds(row.reduced(0, 8));
            row = b.removeFromTop(170);
            firmwarePads.setBounds(row);
            return;
        }
        auto row = b.removeFromTop(270);
        int fw = juce::jmax(250, row.getWidth() / 3);
        int cell = fw;
        fader1.setBounds(row.getX() + cell / 2 - 40, row.getY() + 4, 80, 258);
        fader2.setBounds(row.getX() + cell + cell / 2 - 40, row.getY() + 4, 80, 258);
        fader3.setBounds(row.getX() + 2 * cell + cell / 2 - 40, row.getY() + 4, 80, 258);
        row = b.removeFromTop(176);
        int kw = juce::jmax(260, row.getWidth() / 3);
        for (auto *k : {&knob1, &knob2, &knob3})
            k->setBounds(row.removeFromLeft(kw).withSizeKeepingCentre(116, 140));
        row = b.removeFromTop(118);
        for (int i = 0; i < 4; ++i)
            pads[(size_t)i].setBounds(row.removeFromLeft(106).reduced(8));
        row = b.removeFromTop(54);
        btn1.setBounds(row.removeFromLeft(110));
        btn2.setBounds(row.removeFromLeft(110));
        btn3.setBounds(row.removeFromLeft(110));
        chip1.setBounds(row.removeFromLeft(108));
        chip2.setBounds(row.removeFromLeft(120));
        chip3.setBounds(row.removeFromLeft(150));
        tabs.setBounds(row.removeFromLeft(300));
        next.setBounds(row.removeFromLeft(160));
        row = b.removeFromTop(172);
        pianoViewport.setBounds(row.removeFromLeft(juce::jmin(660, row.getWidth())).reduced(6, 12));
        firmwarePads.setBounds(getWidth() - 590, 540, 560, 100);
    }
    juce::Label title, subtitle;
    Fader fader1{"NORMAL", Tokens::sine, .64f}, fader2{"DESABILITADO", Tokens::saw, .82f},
        fader3{"APRENDENDO", Tokens::accent, .53f};
    Knob knob1{"CUTOFF", Tokens::sine, .34f}, knob2{"RESONANCE", Tokens::saw, .78f},
        knob3{"RATE", Tokens::triangle, .52f};
    std::array<Pad, 4> pads{
        {Pad("P1", Tokens::sine), Pad("P2", Tokens::flow), Pad("P3", Tokens::saw), Pad("P4", Tokens::pulse)}};
    LedButton btn1{"PLAY", Tokens::sine}, btn2{"MUTE", Tokens::pulse}, btn3{"SOLO", Tokens::sine};
    StatusChip chip1{"ATELIER", Tokens::accent}, chip2{"CPU 12%"}, chip3{"SMK-37 PRO", Tokens::success};
    SegmentedTabs tabs{juce::StringArray{"Controles", "Estado"}};
    PrimaryButton next{juce::String::fromUTF8("Abrir firmware  ›")};
    PianoKeyboard piano{37, 48};
    juce::Viewport pianoViewport;
    FirmwarePadGrid firmwarePads;
};
DesignGallery::DesignGallery() : content_(std::make_unique<Content>()) {
    viewport_.setViewedComponent(content_.get(), false);
    viewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport_);
}
DesignGallery::~DesignGallery() = default;
void DesignGallery::paint(juce::Graphics &g) { g.fillAll(Tokens::background); }
void DesignGallery::resized() {
    viewport_.setBounds(getLocalBounds());
    content_->setSize(getWidth(), getWidth() < 700 ? 1900 : 1450);
    content_->resized();
}
} // namespace cartucho::ui::design
