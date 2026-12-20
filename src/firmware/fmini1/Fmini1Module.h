#pragma once
#include "../FirmwareModule.h"
#include <array>
#include <atomic>

namespace cartucho {
class Fmini1Module final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    bool storeState(FlashStore &) noexcept override;
    int testPersistentFlash(uint8_t value);
    uint32_t testFirmwareClockMs() const;

  private:
    struct UiSnapshot {
        Framebuffer display{};
        LedState leds{};
    };
    void publishUi() noexcept;
    FlashStore *flash_ = nullptr;
    VirtualBoard *board_ = nullptr;
    bool initialized_ = false;
    uint32_t snapshotClockRemainder_ = 0;
    std::array<UiSnapshot, 2> uiSnapshots_{};
    std::atomic<int> publishedUi_{0};
    std::atomic<int> readingUi_{-1};
};
} // namespace cartucho
