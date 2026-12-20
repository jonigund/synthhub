#pragma once

#include "../app/AppController.h"
#include "FirmwareDisplay.h"
#include "FirmwareMetadata.h"
#include "design/Controls.h"
#include "design/FirmwarePadGrid.h"
#include "design/StageComponents.h"
#include <array>
#include <memory>

namespace cartucho::ui {

class FirmwareSettingsDrawer;

class FirmwareScreen final : public juce::Component, private juce::Timer {
  public:
    explicit FirmwareScreen(AppController &controller);
    ~FirmwareScreen() override;
    static juce::String smkButtonName(int index);
    static int compactPadRow(int index) noexcept;
    static design::LedButton::Led ledForButton(const cartucho::LedState &state, int index);
    static juce::Colour ledForPad(const cartucho::LedState &state, int index);
    void paint(juce::Graphics &g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress &key) override;
    void setOpenLiveCallback(std::function<void()> callback);

  private:
    void timerCallback() override;
    void refresh();
    void drawBackground(juce::Graphics &);
    void rebuildFaceplateCache();
    void rebuildFirmwareList();
    void closeSettings();
    // Grade do desktop: calculada uma vez por tamanho e usada tanto para posicionar os controles quanto para
    // desenhar os rebaixos da carcaça, de modo que os dois nunca se desencontram.
    struct DesktopGeometry {
        juce::Rectangle<int> wheelsPadsWell, buttonsWell, bezel, display, knobsWell, fadersWell, keyboardWell;
        int pad = 64, knobCell = 84, knobHeight = 96, buttonRow = 36;
    };
    static DesktopGeometry computeDesktopGeometry(int width, int height);
    DesktopGeometry geo_;
    AppController &controller_;
    juce::Label shelfTitle_, title_, description_, error_;
    std::vector<std::unique_ptr<juce::TextButton>> firmwareButtons_;
    design::FirmwarePadGrid firmwareGrid_;
    std::unique_ptr<FirmwareDisplay> display_;
    std::unique_ptr<design::SectionCard> controllerCard_, audioCard_, mappingCard_;
    juce::Label controllerValue_, audioValue_, mappingValue_;
    juce::Label mobileMappingValue_;
    juce::TextButton settingsButton_{juce::String::fromUTF8("⚙")};
    std::unique_ptr<FirmwareSettingsDrawer> settingsDrawer_;
    std::unique_ptr<class SoundBrowser> soundBrowser_;
    std::unique_ptr<juce::Component> soundSheetHandle_;
    juce::TextButton soundsButton_{juce::String::fromUTF8("Sons")};
    juce::Viewport mobilePanelViewport_;
    juce::Component panelContent_;
    juce::TextButton resetMapping_{juce::String::fromUTF8("Restaurar mapeamento de fábrica")};
    std::array<std::unique_ptr<design::Pad>, 16> pads_;
    std::array<std::unique_ptr<design::Fader>, 4> faders_;
    std::array<std::unique_ptr<design::Knob>, 8> knobs_;
    std::array<std::unique_ptr<design::LedButton>, 18> buttons_;
    std::array<std::unique_ptr<design::Fader>, 2> wheels_;
    std::unique_ptr<design::PianoKeyboard> keyboard_;
    juce::ComboBox mobileFirmwareSelector_;
    juce::Viewport compactFirmwareViewport_;
    juce::Component compactFirmwareContent_;
    std::vector<std::unique_ptr<juce::TextButton>> compactFirmwareChips_;
    juce::TextButton octaveDown_{juce::String::fromUTF8("Oitava −")};
    juce::TextButton octaveUp_{juce::String::fromUTF8("Oitava +")};
    juce::Slider keyboardRange_;
    juce::Label keyboardRangeLabel_;
    juce::Label outputIndicator_;
    juce::Label controlsKnobsTitle_, controlsFadersTitle_, controlsModesTitle_, controlsTransportTitle_;
    int keyboardWhiteCount_ = 9;
    design::SegmentedTabs mobileTabs_{juce::StringArray{
        juce::String::fromUTF8("Mesa"), juce::String::fromUTF8("Pads"), juce::String::fromUTF8("Teclas")}};
    design::PrimaryButton editMapping_{juce::String::fromUTF8("Editar mapeamento")};
    juce::Label panelTitle_;
    juce::Image faceplateImage_;
    juce::Point<int> faceplateSize_;
    void configureLearnable(design::Learnable &control, const juce::String &mappingId);
    void configurePanel();
    void openSettings(bool mapping);
    void toggleSounds();
    void openLiveStore();
    void closeLiveStore();
    void layoutLiveStore();
    std::function<void()> openLive_;
    juce::TextButton liveButton_{"Modo Live"}, sendToLive_{"Enviar para o Live"};
    juce::Viewport liveStoreViewport_;
    std::unique_ptr<class LiveStoreDialog> liveStore_;
};

} // namespace cartucho::ui
