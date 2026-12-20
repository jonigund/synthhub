#pragma once

#include "../FirmwareModule.h"
#include "../UiSnapshot.h"
#include <array>

namespace cartucho {

class Erik37CopyA final : public FirmwareModule {
  public:
    ~Erik37CopyA() override;
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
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
    std::array<float, 32> fifoLeft_{};
    std::array<float, 32> fifoRight_{};
    int fifoRead_ = 32;
    int fifoWrite_ = 32;
};

class Erik37CopyB final : public FirmwareModule {
  public:
    ~Erik37CopyB() override;
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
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
    std::array<float, 32> fifoLeft_{};
    std::array<float, 32> fifoRight_{};
    int fifoRead_ = 32;
    int fifoWrite_ = 32;
};

} // namespace cartucho
