#pragma once
#include "../FirmwareModule.h"
#include "../UiSnapshot.h"
#include <array>

namespace cartucho {

#ifndef CARTUCHO_ERIK37_CLASS_NAME
#define CARTUCHO_ERIK37_CLASS_NAME Erik37Module
#endif

class CARTUCHO_ERIK37_CLASS_NAME final : public FirmwareModule {
  public:
    ~CARTUCHO_ERIK37_CLASS_NAME() override;
    FirmwareInfo info() const override;
    void init(VirtualBoard &board, FlashStore &flash) override;
    void processBlock(float *left, float *right, int numSamples) override; // [audio-thread]
    void tickUi() override;
    bool storeState(FlashStore &) noexcept override;

  private:
    struct UiSnapshot {
        Framebuffer display{};
        LedState leds{};
    };
    void bindContext(VirtualBoard &output) const;
    void publishUi() noexcept;
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    VirtualBoard renderOutputBoard_;
    UiSnapshotChannel<UiSnapshot> uiSnapshots_;
    uint32_t uiClockRemainder_ = 0;
    uint64_t displayWrites_ = 0;
    bool initialized_ = false;
    std::array<float, 32> fifoLeft_{}, fifoRight_{};
    int fifoRead_ = 32, fifoWrite_ = 32;
};

} // namespace cartucho
