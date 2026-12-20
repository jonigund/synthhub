#pragma once
#include "../FirmwareModule.h"
#include <array>
namespace cartucho {
class Zen1Module final : public FirmwareModule {
  public:
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
    void processBlock(float *, float *, int) override;
    void tickUi() override;
    bool storeState(FlashStore &) noexcept override;

  private:
    VirtualBoard *board_ = nullptr;
    FlashStore *flash_ = nullptr;
    std::array<uint8_t, 40u * 1024u> storeImage_{}, stateImage_{};
    uint32_t savedGeneration_ = 0;
    uint64_t displayWrites_ = 0;
    bool initialized_ = false;
    uint64_t sustainedKeys_ = 0;
    bool haveInputState_ = false;
    uint64_t lastKeys_ = 0;
    uint32_t lastPads_ = 0, lastButtons_ = 0;
    int lastMaster_ = 0;
    float lastPedal_ = 0.0f;
    std::array<float, VirtualBoard::kKnobCount> lastKnobs_{};
    std::array<float, VirtualBoard::kFaderCount> lastFaders_{};
};
} // namespace cartucho
