#pragma once

#include "Track.h"

#include "Resampler.h"
#include "firmware/FirmwareModule.h"
#include "profiles/AutoFit.h"
#include "profiles/PanelRouter.h"
#include "vboard/VirtualBoard.h"

#include <array>
#include <atomic>
#include <juce_events/juce_events.h>
#include <memory>

namespace cartucho {

class FirmwareTrack final : public Track {
  public:
    static float firmwareLevelGain(const juce::String &firmwareId) noexcept;
    // `flashFolder`: onde fica a flash do firmware (<pasta>/<id>.bin). Vazio = pasta de dados padrão do
    // usuário.
    FirmwareTrack(std::unique_ptr<FirmwareModule> firmware, Profile profile, AutoFitResult mapping,
                  VirtualPanel panel = {}, const juce::File &flashFolder = {});
    ~FirmwareTrack() override;

    TrackType type() const override { return TrackType::Firmware; }
    void prepare(double sampleRate, int maxBlock) override;
    void handle(const ControlEvent &event) override;         // [audio-thread]
    void process(juce::AudioBuffer<float> &buffer) override; // [audio-thread]
    void allNotesOff() override;
    juce::var saveState() const override;
    void loadState(const juce::var &state) override;
    void tickUi();
    VirtualBoard &board() noexcept { return board_; }
    const VirtualBoard &board() const noexcept { return board_; }
    FirmwareInfo info() const { return firmware_ ? firmware_->info() : FirmwareInfo{}; }
    // Catálogo de timbres do firmware (navegador de sons). [message-thread]
    FirmwareModule *module() noexcept { return firmware_.get(); }
    const FirmwareModule *module() const noexcept { return firmware_.get(); }

    // Índices do próprio painel, sem passar pelo mapa do teclado. [audio-thread]
    void applyToBoard(const ControlEvent &event) noexcept;

    // Modo Live. [message-thread]
    // Painel físico no momento de guardar a cena. Os controles chegam ao firmware já nessas posições.
    struct PanelPosition {
        std::array<float, VirtualBoard::kKnobCount> knobs{};
        std::array<float, VirtualBoard::kFaderCount> faders{};
        float master = 1.0f;
    };
    // Antes de prepare(): a pista liga com esta cópia da flash, sem arquivo por trás.
    bool useScene(const void *flashImage, size_t size, const PanelPosition &panel);
    // Som de agora em `out`, mesmo sem o usuário ter salvo. Com o áudio rodando, quem grava é ele, entre dois
    // blocos.
    bool captureState(FlashStore &out, bool audioRunning);
    bool canCaptureState() const noexcept { return firmware_ != nullptr && firmware_->storesState(); }
    PanelPosition panelPosition() const;
    bool holding() const noexcept override;
    // Segundos de áudio desde a última tecla presa (para saber se pode haver nota ainda soando).
    double secondsSinceKey() const noexcept {
        return static_cast<double>(samplesSinceKey_.load(std::memory_order_relaxed)) / outputRate_;
    }

  private:
    std::unique_ptr<FirmwareModule> firmware_;
    VirtualBoard board_;
    FlashStore flash_;
    PanelRouter router_;
    double nativeRate_ = 44100.0;
    Resampler resampler_;
    std::array<float, 256> nativeLeft_{}, nativeRight_{}, outputLeft_{}, outputRight_{};
    double outputRate_ = 48000.0;
    float firmwareGain_ = 1.0f;
    float dcAlpha_ = 0.0f;
    std::array<float, 2> dcInput_{};
    std::array<float, 2> dcOutput_{};
    bool prepared_ = false;
    std::atomic<FlashStore *> stateRequest_{nullptr};
    std::atomic<int> stateResult_{0}; // 1 = gravou, -1 = falhou
    std::atomic<int64_t> samplesSinceKey_{int64_t{1} << 40};
    juce::String firmwareId_;
};

} // namespace cartucho
