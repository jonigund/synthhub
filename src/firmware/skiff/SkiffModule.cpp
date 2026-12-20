#include "SkiffModule.h"
#include "../../vboard/VirtualBoard.h"
#include "../FirmwareRegistry.h"
#include "../FirmwareStatics.h"
#include "../WheelReading.h"
#include <algorithm>
#include <array>

extern "C" {
void skiff_cartucho_bind_flash(void *, const uint8_t *(*)(void *, uint32_t), int (*)(void *, uint32_t),
                               int (*)(void *, uint32_t, const void *, uint32_t));
int skiff_cartucho_test_persist(uint8_t);
void skiff_cartucho_init(void);
void skiff_cartucho_controls(uint32_t, uint32_t, const int32_t *, uint32_t, const uint8_t *, uint16_t,
                             uint16_t, uint16_t, uint64_t, uint32_t, uint32_t, const uint8_t *,
                             const uint8_t *);
void skiff_cartucho_render(float *, float *, int);
void skiff_cartucho_tick(void);
int skiff_cartucho_store_now(void);
void skiff_cartucho_flush_audio(void);
void skiff_cartucho_display_copy(uint16_t *);
uint32_t skiff_cartucho_buttons(void);
uint32_t skiff_cartucho_keys(void);
void skiff_cartucho_pad_rgb(int, uint8_t *, uint8_t *, uint8_t *);
}

namespace cartucho {
namespace {
const uint8_t *flashData(void *context, uint32_t offset) {
    return static_cast<FlashStore *>(context)->data(offset);
}
int flashErase(void *context, uint32_t offset) { return static_cast<FlashStore *>(context)->erase(offset); }
int flashWrite(void *context, uint32_t offset, const void *data, uint32_t size) {
    return static_cast<FlashStore *>(context)->write(offset, data, size);
}
void controls(VirtualBoard &board) {
    constexpr std::array<unsigned, 14> labels{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13}};
    uint32_t buttons = 0;
    for (size_t i = 0; i < labels.size(); ++i)
        if ((board.buttonsHeld() >> labels[i]) & 1u)
            buttons |= uint32_t{1} << i;
    std::array<int32_t, 7> enc{};
    for (int i = 0; i < 7; ++i)
        enc[static_cast<size_t>(i)] = board.takeEncoderDelta(i);
    std::array<uint8_t, 4> faders{};
    for (int i = 0; i < 4; ++i)
        faders[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(board.fader(i), 0.0f, 1.0f) * 127.0f + 0.5f);
    std::array<uint8_t, 37> velocity{};
    for (int i = 0; i < 37; ++i)
        velocity[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(board.keyVelocity(i), 0.0f, 1.0f) * 127.0f + 0.5f);
    std::array<uint8_t, 16> padVelocity{};
    for (int i = 0; i < 16; ++i)
        padVelocity[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(board.padPressure(i), 0.0f, 1.0f) * 127.0f + 0.5f);
    const uint16_t pitch = rawPitchWheel(board.wheel(Wheel::Pitch));
    const uint16_t mod = static_cast<uint16_t>(board.wheel(Wheel::Mod) * 1023.0f + 0.5f);
    const uint16_t pedal = static_cast<uint16_t>(board.pedal() * 1023.0f + 0.5f);
    skiff_cartucho_controls(buttons, static_cast<uint32_t>((board.keysHeld() >> 5) & 0x07ffffffu), enc.data(),
                            static_cast<uint32_t>(board.masterRaw() * (1023.0f / 4096.0f)), faders.data(),
                            pitch, mod, pedal, board.keysHeld(), static_cast<uint32_t>(board.padsHeld()),
                            (board.buttonsHeld() >> 14) & 15u, velocity.data(), padVelocity.data());
}
} // namespace

FirmwareInfo SkiffModule::info() const { return {"skiff", "Skiff", "2.1.1", "GPL-3.0-only", 44100.0}; }
int SkiffModule::testPersistentFlash(uint8_t value) { return skiff_cartucho_test_persist(value); }
void SkiffModule::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    board_ = &board;
    flash_ = &flash;
    skiff_cartucho_bind_flash(&flash, flashData, flashErase, flashWrite);
    skiff_cartucho_init();
    initialized_ = true;
    for (int i = 0; i < 500; ++i)
        skiff_cartucho_tick();
    uiSnapshots_[0].display.writes = board_->display().writes;
    publishUi();
    tickUi();
    // Discard boot-time audio accumulated while the browser host advanced the device clock.
    skiff_cartucho_flush_audio();
}
void SkiffModule::processBlock(float *left, float *right, int count) {
    if (!initialized_ || !left || !right || count <= 0)
        return;
    controls(*board_);
    skiff_cartucho_render(left, right, count);
    uiClockRemainder_ += static_cast<uint32_t>(count * 30);
    if (uiClockRemainder_ >= 44100) {
        uiClockRemainder_ -= 44100;
        for (int tick = 0; tick < 16; ++tick)
            skiff_cartucho_tick();
        publishUi();
    }
}
void SkiffModule::publishUi() noexcept {
    if (!initialized_)
        return;
    const int current = publishedUi_.load(std::memory_order_relaxed);
    const int next = 1 - current;
    if (readingUi_.load(std::memory_order_acquire) == next)
        return;
    auto &snapshot = uiSnapshots_[static_cast<size_t>(next)];
    auto &display = snapshot.display;
    skiff_cartucho_display_copy(display.pixels.data());
    for (auto &pixel : display.pixels)
        pixel = static_cast<uint16_t>((pixel >> 8) | (pixel << 8));
    display.writes = uiSnapshots_[static_cast<size_t>(current)].display.writes + 1;
    auto &leds = snapshot.leds;
    leds = {};
    leds.buttons = skiff_cartucho_buttons();
    leds.keys = skiff_cartucho_keys() << 5;
    for (int i = 0; i < VirtualBoard::kPadCount; ++i) {
        uint8_t r = 0, g = 0, b = 0;
        skiff_cartucho_pad_rgb(i, &r, &g, &b);
        leds.padRgb[static_cast<size_t>(i)] =
            (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
    }
    publishedUi_.store(next, std::memory_order_release);
}
bool SkiffModule::storeState(FlashStore &flash) noexcept {
    // É o autosave do próprio firmware, adiantado: ele mesmo o faria segundos depois de parar de tocar.
    if (flash_ == nullptr || skiff_cartucho_store_now() != 0)
        return false;
    flash.copyFrom(*flash_);
    return true;
}
void SkiffModule::tickUi() {
    if (!initialized_)
        return;
    const int index = publishedUi_.load(std::memory_order_acquire);
    readingUi_.store(index, std::memory_order_release);
    if (publishedUi_.load(std::memory_order_acquire) == index) {
        board_->mutableDisplay() = uiSnapshots_[static_cast<size_t>(index)].display;
        board_->mutableLeds() = uiSnapshots_[static_cast<size_t>(index)].leds;
    }
    readingUi_.store(-1, std::memory_order_release);
}
} // namespace cartucho

CARTUCHO_REGISTER_FIRMWARE("skiff", cartucho::SkiffModule)
