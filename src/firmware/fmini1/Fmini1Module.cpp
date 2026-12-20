#include "Fmini1Module.h"
#include "../FirmwareRegistry.h"
#include "../FirmwareStatics.h"
#include "../WheelReading.h"
#include <algorithm>
#include <array>

extern "C" {
void fmini1_cartucho_bind_flash(void *, const uint8_t *(*)(void *, uint32_t), int (*)(void *, uint32_t),
                                int (*)(void *, uint32_t, const void *, uint32_t));
void fmini1_cartucho_init(void);
void fmini1_cartucho_controls(uint32_t, uint64_t, uint32_t, const uint8_t *, const uint8_t *, const int32_t *,
                              const uint8_t *, uint16_t, uint16_t, uint16_t, uint16_t);
void fmini1_cartucho_render(float *, float *, int);
void fmini1_cartucho_flush_audio(void);
void fmini1_cartucho_tick(void);
int fmini1_cartucho_store_now(void);
void fmini1_cartucho_display_copy(uint16_t *);
uint32_t fmini1_cartucho_buttons(void);
uint32_t fmini1_cartucho_keys(void);
uint32_t fmini1_cartucho_pad_rgb(int);
uint32_t fmini1_cartucho_ms(void);
int fmini1_cartucho_test_persist(uint8_t);
}

namespace cartucho {
namespace {
constexpr std::array<uint8_t, 18> kButtonFwBits{
    {14, 8, 9, 7, 13, 10, 12, 11, 6, 15, 16, 17, 4, 5, 0, 1, 2, 3}};
const uint8_t *flashData(void *ctx, uint32_t off) { return static_cast<FlashStore *>(ctx)->data(off); }
int flashErase(void *ctx, uint32_t off) { return static_cast<FlashStore *>(ctx)->erase(off); }
int flashWrite(void *ctx, uint32_t off, const void *src, uint32_t n) {
    return static_cast<FlashStore *>(ctx)->write(off, src, n);
}
void controls(VirtualBoard &b) {
    uint32_t buttons = 0;
    for (uint32_t i = 0; i < kButtonFwBits.size(); ++i)
        if (b.buttonsHeld() & (1u << i))
            buttons |= 1u << kButtonFwBits[i];
    std::array<int32_t, 7> enc{};
    for (int i = 0; i < 7; ++i)
        enc[static_cast<size_t>(i)] = b.takeEncoderDelta(i);
    std::array<uint8_t, 4> faders{};
    for (int i = 0; i < 4; ++i)
        faders[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(b.fader(i), 0.0f, 1.0f) * 127.0f + 0.5f);
    const uint16_t pitch = rawPitchWheel(b.wheel(Wheel::Pitch));
    const uint16_t mod = rawModWheel(b.wheel(Wheel::Mod));
    const uint16_t pedal = static_cast<uint16_t>(std::clamp(b.pedal() * 1023.0f, 0.0f, 1023.0f));
    const uint16_t master =
        static_cast<uint16_t>(std::clamp(b.masterRaw() * 1023.0f / 4096.0f, 0.0f, 1023.0f));
    std::array<uint8_t, 37> keyVelocity{};
    for (int i = 0; i < 37; ++i)
        keyVelocity[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(b.keyVelocity(i), 0.0f, 1.0f) * 127.0f + 0.5f);
    std::array<uint8_t, 16> padVelocity{};
    for (int i = 0; i < 16; ++i)
        padVelocity[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(b.padPressure(i), 0.0f, 1.0f) * 127.0f + 0.5f);
    const uint64_t keys = b.keysHeld();
    const uint32_t pads = b.padsHeld();
    fmini1_cartucho_controls(buttons, keys, pads, keyVelocity.data(), padVelocity.data(), enc.data(),
                             faders.data(), pitch, mod, pedal, master);
}
} // namespace
FirmwareInfo Fmini1Module::info() const { return {"fmini1", "FMini-1", "2.6.0", "GPL-3.0-only", 44100.0}; }
int Fmini1Module::testPersistentFlash(uint8_t value) { return fmini1_cartucho_test_persist(value); }
uint32_t Fmini1Module::testFirmwareClockMs() const { return fmini1_cartucho_ms(); }
void Fmini1Module::init(VirtualBoard &b, FlashStore &flash) {
    resetFirmwareStatics();
    board_ = &b;
    snapshotClockRemainder_ = 0;
    flash_ = &flash;
    fmini1_cartucho_bind_flash(&flash, flashData, flashErase, flashWrite);
    fmini1_cartucho_init();
    controls(*board_);
    initialized_ = true;
    uiSnapshots_[0].display.writes = board_->display().writes;
    // Complete the firmware's 30 ms boot settle before audio ownership begins.
    for (int tick = 0; tick < 33; ++tick)
        fmini1_cartucho_tick();
    publishUi();
    tickUi();
    // Discard the splash/UI-clock samples generated before the first live note.
    fmini1_cartucho_flush_audio();
}
void Fmini1Module::processBlock(float *l, float *r, int n) {
    if (!initialized_ || !l || !r || n <= 0)
        return;
    controls(*board_);
    fmini1_cartucho_render(l, r, n);
    snapshotClockRemainder_ += static_cast<uint32_t>(n * 30);
    if (snapshotClockRemainder_ >= 44100u) {
        snapshotClockRemainder_ %= 44100u;
        publishUi();
    }
}
void Fmini1Module::publishUi() noexcept {
    if (!initialized_)
        return;
    const int current = publishedUi_.load(std::memory_order_relaxed);
    const int next = 1 - current;
    if (readingUi_.load(std::memory_order_acquire) == next)
        return;
    auto &snapshot = uiSnapshots_[static_cast<size_t>(next)];
    auto &d = snapshot.display;
    fmini1_cartucho_display_copy(d.pixels.data());
    for (auto &pixel : d.pixels)
        pixel = static_cast<uint16_t>((pixel >> 8) | (pixel << 8));
    d.writes = uiSnapshots_[static_cast<size_t>(current)].display.writes + 1;
    auto &leds = snapshot.leds;
    leds = {};
    const uint32_t fwButtons = fmini1_cartucho_buttons();
    leds.buttons = 0;
    for (uint32_t i = 0; i < kButtonFwBits.size(); ++i)
        if (fwButtons & (1u << kButtonFwBits[i]))
            leds.buttons |= 1u << i;
    leds.keys = fmini1_cartucho_keys() << 5;
    for (int i = 0; i < VirtualBoard::kPadCount; ++i) {
        const uint32_t rgb = fmini1_cartucho_pad_rgb(i);
        leds.padRgb[static_cast<size_t>(i)] = rgb & 0x00ffffffu;
    }
    publishedUi_.store(next, std::memory_order_release);
}
bool Fmini1Module::storeState(FlashStore &flash) noexcept {
    // É o autosave do próprio firmware, adiantado: ele mesmo o faria segundos depois de parar de tocar.
    if (flash_ == nullptr || fmini1_cartucho_store_now() != 0)
        return false;
    flash.copyFrom(*flash_);
    return true;
}
void Fmini1Module::tickUi() {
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
CARTUCHO_REGISTER_FIRMWARE("fmini1", cartucho::Fmini1Module)
