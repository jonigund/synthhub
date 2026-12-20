#pragma once
#include "../FirmwareModule.h"
#include "../UiSnapshot.h"
#include <array>
#include <atomic>
#include <vector>

namespace cartucho {
class X0XModule final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    bool storeState(FlashStore &) noexcept override;

  private:
    struct UiSnapshot {
        Framebuffer display{};
        LedState leds{};
        std::vector<uint8_t> storeImage;
        uint32_t storeSize = 0;
        uint32_t generation = 0;
    };
    void publishUi() noexcept;
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    uint64_t sustainedKeys_ = 0;
    std::vector<uint8_t> storeImage_, stateImage_;
    UiSnapshotChannel<UiSnapshot> uiSnapshots_;
    uint32_t persistedGeneration_ = 0;
    uint32_t uiClockRemainder_ = 0;
    uint64_t displayWrites_ = 0;
    bool initialized_ = false;
};
} // namespace cartucho
