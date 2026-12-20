#include "Erik37Module.h"
#include "../../vboard/plat_shim.h"
#include "../FirmwareStatics.h"
#include <algorithm>
#include <atomic>
extern "C" {
#include "app.h"
void lcd_fill(uint32_t, uint32_t, uint32_t, uint32_t, uint16_t);
void vb_advance_ui_tick(void);
int erik37_store_now(void);
}

namespace cartucho {
#ifndef CARTUCHO_ERIK37_CLASS_NAME
#define CARTUCHO_ERIK37_CLASS_NAME Erik37Module
#endif
namespace {
const uint8_t *storeData(void *store, uint32_t offset) {
    return static_cast<FlashStore *>(store)->data(offset);
}
int storeErase(void *store, uint32_t offset) { return static_cast<FlashStore *>(store)->erase(offset); }
int storeWrite(void *store, uint32_t offset, const void *source, uint32_t size) {
    return static_cast<FlashStore *>(store)->write(offset, source, size);
}
int storeLoad(void *store, uint32_t object, void *destination, uint32_t maximum) {
    return static_cast<FlashStore *>(store)->load(object, destination, maximum);
}
int storeSave(void *store, uint32_t object, const void *source, uint32_t size) {
    return static_cast<FlashStore *>(store)->save(object, source, size);
}
// Instâncias ligadas com esta mesma memória.
std::atomic<int> running{0};
} // namespace

CARTUCHO_ERIK37_CLASS_NAME::~CARTUCHO_ERIK37_CLASS_NAME() {
    if (initialized_)
        running.fetch_sub(1);
}

FirmwareInfo CARTUCHO_ERIK37_CLASS_NAME::info() const {
    return {"erik37", "Erik37", "1.3", "MPL-2.0", 44100.0};
}
void CARTUCHO_ERIK37_CLASS_NAME::bindContext(VirtualBoard &output) const {
    vboard_bind(board_);
    vboard_bind_output(&output);
    vboard_bind_flash(flash_, storeData, storeErase, storeWrite, storeLoad, storeSave);
}
void CARTUCHO_ERIK37_CLASS_NAME::init(VirtualBoard &board, FlashStore &flash) {
    if (!initialized_ && running.fetch_add(1) == 0)
        resetFirmwareStatics();
    board_ = &board;
    flash_ = &flash;
    bindContext(*board_);
    app_init();
    lcd_fill(0, 0, 240, 240, 0);
    app_ui_init();
    initialized_ = true;
    renderOutputBoard_.mutableDisplay() = board_->display();
    renderOutputBoard_.mutableLeds() = board_->leds();
    publishUi();
    tickUi();
    fifoRead_ = fifoWrite_ = 32;
}
void CARTUCHO_ERIK37_CLASS_NAME::processBlock(float *left, float *right, int numSamples) {
    // [audio-thread] Fixed stack storage; no allocations, locks, or file access.
    if (!initialized_ || !left || !right || numSamples <= 0)
        return;
    bindContext(renderOutputBoard_);
    int outputIndex = 0;
    while (outputIndex < numSamples) {
        if (fifoRead_ == fifoWrite_) {
            int32_t interleaved[64];
            app_render(interleaved, 32, APP_GAIN(plat_master()));
            for (int i = 0; i < 32; ++i) {
                fifoLeft_[static_cast<size_t>(i)] = static_cast<float>(interleaved[2 * i]) / 8388608.0f;
                fifoRight_[static_cast<size_t>(i)] = static_cast<float>(interleaved[2 * i + 1]) / 8388608.0f;
            }
            fifoRead_ = 0;
            fifoWrite_ = 32;
        }
        const int count = std::min(numSamples - outputIndex, fifoWrite_ - fifoRead_);
        for (int i = 0; i < count; ++i) {
            left[outputIndex + i] = fifoLeft_[static_cast<size_t>(fifoRead_ + i)];
            right[outputIndex + i] = fifoRight_[static_cast<size_t>(fifoRead_ + i)];
        }
        outputIndex += count;
        fifoRead_ += count;
    }
    uiClockRemainder_ += static_cast<uint32_t>(numSamples * 30);
    while (uiClockRemainder_ >= 44100u) {
        uiClockRemainder_ -= 44100u;
        vb_advance_ui_tick();
        app_frame();
        publishUi();
    }
}
void CARTUCHO_ERIK37_CLASS_NAME::publishUi() noexcept {
    if (!initialized_)
        return;
    uiSnapshots_.publish([this](UiSnapshot &snapshot) {
        snapshot.display = renderOutputBoard_.display();
        snapshot.display.writes = ++displayWrites_;
        snapshot.leds = renderOutputBoard_.leds();
    });
}
bool CARTUCHO_ERIK37_CLASS_NAME::storeState(FlashStore &flash) noexcept {
    if (!initialized_)
        return false;
    bindContext(renderOutputBoard_);
    vboard_bind_flash(&flash, storeData, storeErase, storeWrite, storeLoad, storeSave);
    const int result = erik37_store_now();
    bindContext(renderOutputBoard_);
    return result == 0;
}
void CARTUCHO_ERIK37_CLASS_NAME::tickUi() {
    if (!initialized_)
        return;
    uiSnapshots_.consume([this](const UiSnapshot &snapshot) {
        board_->mutableDisplay() = snapshot.display;
        board_->mutableLeds() = snapshot.leds;
    });
}

} // namespace cartucho
