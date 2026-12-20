#pragma once
#include "../FirmwareModule.h"
#include <array>
#include <atomic>

namespace cartucho {
class SmktronModule final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    bool storeState(FlashStore &) noexcept override;
    uint32_t testFirmwareClockMs() const;

  private:
    struct UiSnapshot {
        Framebuffer display{};
        LedState leds{};
        std::array<uint8_t, 300> store{};
        uint32_t storeSize = 0;
    };
    void publishUi() noexcept;
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    std::array<uint8_t, 300> store_{};
    std::array<uint8_t, 300> persistedStore_{};
    std::array<UiSnapshot, 2> uiSnapshots_{};
    std::atomic<int> publishedUi_{0};
    std::atomic<int> readingUi_{-1};
    uint32_t uiClockRemainder_ = 0;
    uint64_t previousKeys_ = 0;
    uint32_t previousButtons_ = 0, previousPads_ = 0;
    bool initialized_ = false;
};
} // namespace cartucho
