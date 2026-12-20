#pragma once
#include "../FirmwareModule.h"
#include <array>
#include <atomic>

namespace cartucho {
class SkiffModule final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    bool storeState(FlashStore &) noexcept override;
    int testPersistentFlash(uint8_t value);

  private:
    struct UiSnapshot {
        Framebuffer display{};
        LedState leds{};
    };
    void publishUi() noexcept;
    FlashStore *flash_ = nullptr;
    VirtualBoard *board_ = nullptr;
    bool initialized_ = false;
    std::array<UiSnapshot, 2> uiSnapshots_{};
    std::atomic<int> publishedUi_{0};
    std::atomic<int> readingUi_{-1};
    uint32_t uiClockRemainder_ = 0;
};
} // namespace cartucho
