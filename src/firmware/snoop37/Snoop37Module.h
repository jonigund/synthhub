#pragma once
#include "../FirmwareModule.h"
#include "../UiSnapshot.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace cartucho {
class Snoop37Module final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    bool storeState(FlashStore &) noexcept override;
    bool savePattern();

  private:
    struct UiSnapshot {
        Framebuffer display{};
        LedState leds{};
        std::vector<uint8_t> pattern;
        bool patternDirty = false;
    };
    void publishUi(bool capturePattern = false) noexcept;
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    std::array<float, 64> fifo_{};
    int fifoRead_ = 32;
    int fifoWrite_ = 32;
    uint32_t uiClockRemainder_ = 0;
    uint64_t displayWrites_ = 0;
    std::atomic<bool> patternSaveRequested_{false};
    UiSnapshotChannel<UiSnapshot> uiSnapshots_;
    bool initialized_ = false;
};
} // namespace cartucho
