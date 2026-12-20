#pragma once
#include "../FirmwareModule.h"
#include "../UiSnapshot.h"
#include <array>

namespace cartucho {
class SmksynthModule final : public FirmwareModule {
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
        std::array<uint8_t, 300000> storeImage{};
        uint32_t storeSize = 0;
        uint32_t generation = 0;
    };
    void publishUi() noexcept;
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    std::array<int32_t, 512> pcm_{};
    float gain_ = -1.0f; // volume geral (K5) já alcançado
    std::array<uint8_t, 300000> storeImage_{}, stateImage_{};
    UiSnapshotChannel<UiSnapshot> uiSnapshots_;
    uint32_t savedGeneration_ = 0;
    uint32_t snapshotClockRemainder_ = 0;
    uint64_t displayWrites_ = 0;
    uint64_t previousKeys_ = 0;
    uint32_t previousPads_ = 0, previousButtons_ = 0;
    bool initialized_ = false;
};
} // namespace cartucho
