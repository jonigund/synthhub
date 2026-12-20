#pragma once
#include "../../dsp/Chorus.h"
#include "../../dsp/Limiter.h"
#include "../../dsp/Reverb.h"
#include "../../dsp/voices/ClavinetVoice.h"
#include "../../dsp/voices/ElectricPianoVoice.h"
#include "../../dsp/voices/ModalVoice.h"
#include "../../dsp/voices/OrganVoice.h"
#include "../../dsp/voices/PadVoice.h"
#include "../../dsp/voices/PianoVoice.h"
#include "../../dsp/voices/PluckVoice.h"
#include "../../dsp/voices/StringsVoice.h"
#include "../FirmwareModule.h"
#include <array>
#include <atomic>

namespace cartucho {
class AtelierModule final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    int presetCount() const override { return 32; }
    PresetInfo presetInfo(int index) const override;
    int currentPreset() const noexcept override { return uiProgram_.load(std::memory_order_acquire); }
    void requestPreset(int index) noexcept override {
        if (index >= 0 && index < 32)
            requestedProgram_.store(index, std::memory_order_release);
    }

  private:
    struct UiSnapshot {
        Framebuffer display{};
        LedState leds{};
    };
    void selectProgram(int index) noexcept;
    void updatePedal() noexcept;
    void releaseOthers(int note) noexcept;
    void publishUi() noexcept;
    void applyVoiceParams() noexcept;
    void applyEngineParams(int program, const std::array<std::atomic<float>, 8> &controls) noexcept;
    void noteOnProgram(int program, int note, int velocity) noexcept;
    bool engineActive(int engine) const noexcept;
    void resetEngine(int engine) noexcept;
    void setSplit(int program) noexcept;
    void renderProgram(int program, float *left, float *right, int samples) noexcept;
    std::array<std::atomic<float>, 8> controls_{};
    std::array<std::array<std::atomic<float>, 8>, 32> programControls_{};
    std::array<UiSnapshot, 2> snapshots_{};
    std::array<float, 37> lastKeys_{};
    std::array<int, 37> sustainedNotes_{};
    std::array<int, 37> pianoSustained_{}; // notas do piano seguradas só pelo pedal (meio-pedal)
    std::array<int, 37> keyNotes_{};
    std::array<float, 128> transitionLeft_{}, transitionRight_{};
    std::atomic<int> published_{0}, reading_{-1};
    std::atomic<int> uiProgram_{0}, uiBank_{0};
    std::atomic<int> requestedProgram_{-1}; // pedido do navegador de sons; aplicado no processBlock
    std::atomic<float> uiLevel_{0.0f}, uiEnvelope_{0.0f};
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    dsp::voices::PianoVoice piano_;
    dsp::voices::ElectricPianoVoice electric_;
    dsp::voices::ClavinetVoice clavinet_;
    dsp::voices::ModalVoice modal_;
    dsp::voices::PluckVoice pluck_;
    dsp::voices::PadVoice pad_;
    dsp::voices::StringsVoice strings_;
    dsp::voices::OrganVoice organ_;
    dsp::StereoModulator chorus_;
    dsp::StereoReverb reverb_;
    dsp::StereoLimiter limiter_;
    int program_ = 0, bank_ = 0, octave_ = 0;
    int previousProgram_ = -1, transitionRemaining_ = 0;
    uint32_t previousButtons_ = 0;
    bool sustain_ = false;   // demais vozes: pedal liga/desliga em 50%
    bool pianoHold_ = false; // piano: pedal a partir de ~12%, com abafamento parcial (meio-pedal)
    bool latch_ = false;     // SELECT trava o sustain
    float pedalLevel_ = 0.0f, pedalDamp_ = 0.0f;
    int splitProgram_ = -1, splitTailProgram_ = -1; // divisão: timbre da mão esquerda e o que está saindo
    int splitKey_ = 12;                             // primeira tecla da mão direita (12 = C4 na oitava 0)
    std::atomic<int> uiSplit_{-1}, uiSplitKey_{12};
    float pitch_ = 0.0f, mod_ = 0.0f;
    float modPhase_ = 0.0f;
    float lastPedal_ = 0.0f;
    float lastParamValue_ = 0.0f;
    int lastParam_ = -1;
    int uiSampleCounter_ = 0;
};
} // namespace cartucho
