#include "X0XModule.h"
#include "../../vboard/VirtualBoard.h"
#include "../FirmwareRegistry.h"
#include "../FirmwareStatics.h"
#include <algorithm>
#include <cstdlib>

extern "C" {
void x0x_cartucho_boot(void);
void x0x_cartucho_controls(uint32_t, uint32_t, const int32_t *, uint32_t);
void x0x_cartucho_aux(uint32_t, uint32_t, const uint8_t *, int, int, uint8_t);
void x0x_cartucho_ui(void);
void x0x_cartucho_input(void);
void x0x_cartucho_audio(float *, float *, int);
void x0x_cartucho_display_copy(uint16_t *);
uint32_t x0x_cartucho_led_buttons(void);
uint32_t x0x_cartucho_led_keys(void);
void x0x_cartucho_pad_rgb(int, uint8_t *, uint8_t *, uint8_t *);
uint32_t x0x_cartucho_store_size(void);
uint32_t x0x_cartucho_store_generation(void);
int x0x_cartucho_store_now(void *, uint32_t);
void x0x_cartucho_store_reset(void);
int x0x_cartucho_store_import(const void *, uint32_t);
void x0x_cartucho_store_export(void *, uint32_t);
}

namespace cartucho {
namespace {
void syncControls(VirtualBoard &board, uint64_t &sustainedKeys) {
    constexpr ButtonId buttons[] = {ButtonId::Fx,      ButtonId::Select, ButtonId::Env,  ButtonId::Lfo,
                                    ButtonId::Edit,    ButtonId::Glo,    ButtonId::Home, ButtonId::Save,
                                    ButtonId::Arp,     ButtonId::Seq,    ButtonId::Play, ButtonId::Rec,
                                    ButtonId::OctDown, ButtonId::OctUp};
    uint32_t mask = 0;
    for (unsigned i = 0; i < std::size(buttons); ++i)
        if ((board.buttonsHeld() >> static_cast<unsigned>(buttons[i])) & 1u)
            mask |= 1u << i;
    const uint64_t held = board.keysHeld();
    if (board.pedal() > 0.5f)
        sustainedKeys |= held;
    else
        sustainedKeys = held;
    uint32_t keys = static_cast<uint32_t>((sustainedKeys >> 5) & 0x07ffffffu);
    // The pads are the 16 white step keys. They must be part of every input scan:
    // adding them only after the scan made it see a release and drop short taps.
    constexpr uint8_t stepKeys[VirtualBoard::kPadCount] = {0,  2,  4,  6,  7,  9,  11, 12,
                                                           14, 16, 18, 19, 21, 23, 24, 26};
    for (int pad = 0; pad < VirtualBoard::kPadCount; ++pad)
        if ((board.padsHeld() >> pad) & 1u)
            keys |= 1u << stepKeys[pad];
    std::array<int32_t, 7> enc{};
    for (int i = 0; i < 7; ++i)
        enc[i] = board.takeEncoderDelta(i);
    // The runtime treats encoder deltas as individual UI events. Preserve distinct
    // clicks (for example two taps on the same part selector) after moving input
    // consumption from the UI thread to this audio-thread snapshot.
    x0x_cartucho_controls(mask, keys, nullptr, static_cast<uint32_t>(board.masterRaw()));
    for (int role = 0; role < 7; ++role) {
        const int32_t steps = std::clamp(enc[static_cast<size_t>(role)], -127, 127);
        for (int32_t step = 0; step < std::abs(steps); ++step) {
            std::array<int32_t, 7> encoderEvent{};
            encoderEvent[static_cast<size_t>(role)] = steps < 0 ? -1 : 1;
            x0x_cartucho_controls(mask, keys, encoderEvent.data(), static_cast<uint32_t>(board.masterRaw()));
            x0x_cartucho_input();
        }
    }
    x0x_cartucho_input();
    std::array<uint8_t, 4> faders{};
    for (int i = 0; i < 4; ++i)
        faders[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(board.fader(i), 0.0f, 1.0f) * 127.0f + 0.5f);
    const int pitch = static_cast<int>((board.wheel(Wheel::Pitch) + 1.0f) * 511.5f + 0.5f);
    const int mod = static_cast<int>(board.wheel(Wheel::Mod) * 127.0f + 0.5f);
    uint32_t extra = 0;
    if (board.buttonsHeld() & (1u << static_cast<unsigned>(ButtonId::FaderBank)))
        extra |= 1u;
    if (board.buttonsHeld() & (1u << static_cast<unsigned>(ButtonId::Left)))
        extra |= 2u;
    if (board.buttonsHeld() & (1u << static_cast<unsigned>(ButtonId::Right)))
        extra |= 4u;
    x0x_cartucho_aux(board.padsHeld(), extra, faders.data(), pitch, mod, 127);
}
} // namespace
FirmwareInfo X0XModule::info() const { return {"x0x", "X0X", "0.2", "GPL-3.0-only", 44100.0}; }
void X0XModule::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    board_ = &board;
    flash_ = &flash;
    storeImage_.resize(x0x_cartucho_store_size());
    stateImage_.resize(storeImage_.size());
    uiSnapshots_.initialize([this](UiSnapshot &snapshot) { snapshot.storeImage.resize(storeImage_.size()); });
    uiClockRemainder_ = 0;
    x0x_cartucho_store_reset();
    if (const uint8_t *saved = flash_->data(0xC2000u))
        (void)x0x_cartucho_store_import(saved, static_cast<uint32_t>(storeImage_.size()));
    x0x_cartucho_boot();
    // Prime the firmware's UI/input state before the audio thread takes ownership.
    x0x_cartucho_ui();
    persistedGeneration_ = x0x_cartucho_store_generation();
    initialized_ = true;
    publishUi();
    tickUi();
}
void X0XModule::processBlock(float *left, float *right, int count) {
    if (!initialized_ || !left || !right || count <= 0)
        return;
    syncControls(*board_, sustainedKeys_);
    x0x_cartucho_audio(left, right, count);
    uiClockRemainder_ += static_cast<uint32_t>(count * 30);
    while (uiClockRemainder_ >= 44100u) {
        uiClockRemainder_ -= 44100u;
        x0x_cartucho_ui();
        publishUi();
    }
}
void X0XModule::publishUi() noexcept {
    if (!initialized_)
        return;
    uiSnapshots_.publish([this](UiSnapshot &snapshot) {
        x0x_cartucho_display_copy(snapshot.display.pixels.data());
        for (auto &pixel : snapshot.display.pixels) {
            pixel = static_cast<uint16_t>((pixel >> 8) | (pixel << 8));
        }
        snapshot.display.writes = ++displayWrites_;
        snapshot.leds = {};
        snapshot.leds.buttons = x0x_cartucho_led_buttons();
        snapshot.leds.keys = x0x_cartucho_led_keys() << 5;
        for (int pad = 0; pad < VirtualBoard::kPadCount; ++pad) {
            uint8_t r = 0, g = 0, b = 0;
            x0x_cartucho_pad_rgb(pad, &r, &g, &b);
            snapshot.leds.padRgb[static_cast<size_t>(pad)] =
                (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
        }
        snapshot.generation = x0x_cartucho_store_generation();
        snapshot.storeSize = x0x_cartucho_store_size();
        if (snapshot.storeSize <= snapshot.storeImage.size())
            x0x_cartucho_store_export(snapshot.storeImage.data(), snapshot.storeSize);
        else
            snapshot.storeSize = 0;
    });
}
bool X0XModule::storeState(FlashStore &flash) noexcept {
    constexpr uint32_t start = 0xC2000u, sector = 4096u;
    const auto size = static_cast<uint32_t>(stateImage_.size());
    if (!initialized_ || x0x_cartucho_store_now(stateImage_.data(), size) != 0)
        return false;
    for (uint32_t at = 0; at < size; at += sector)
        if (flash.erase(start + at) != 0)
            return false;
    return flash.write(start, stateImage_.data(), size) == 0;
}
void X0XModule::tickUi() {
    if (!initialized_)
        return;
    uiSnapshots_.consume([this](const UiSnapshot &snapshot) {
        board_->mutableDisplay() = snapshot.display;
        board_->mutableLeds() = snapshot.leds;
        if (snapshot.generation != persistedGeneration_ && snapshot.storeSize == storeImage_.size()) {
            constexpr uint32_t start = 0xC2000u, sector = 4096u;
            const uint32_t sectors = (snapshot.storeSize + sector - 1u) / sector;
            bool ok = true;
            for (uint32_t i = 0; i < sectors; ++i)
                ok = ok && flash_->erase(start + i * sector) == 0;
            if (ok && flash_->write(start, snapshot.storeImage.data(), snapshot.storeSize) == 0)
                persistedGeneration_ = snapshot.generation;
        }
    });
}
} // namespace cartucho
CARTUCHO_REGISTER_FIRMWARE("x0x", cartucho::X0XModule)
