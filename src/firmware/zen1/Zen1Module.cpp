#include "Zen1Module.h"
#include "../../vboard/VirtualBoard.h"
#include "../FirmwareRegistry.h"
#include "../FirmwareStatics.h"
#include <algorithm>
extern "C" {
uint32_t zen1_cartucho_store_size(void);
uint32_t zen1_cartucho_generation(void);
void zen1_cartucho_store_import(const void *, uint32_t);
void zen1_cartucho_store_export(void *, uint32_t);
int zen1_cartucho_store_now(void *, uint32_t);
void zen1_cartucho_prime(void);
void zen1_cartucho_boot(void);
void zen1_cartucho_controls(uint32_t, uint32_t, const int32_t *, uint32_t);
void zen1_cartucho_aux(uint32_t, const int *, int32_t, int32_t, int);
void zen1_cartucho_pad_rgb(int, uint8_t *, uint8_t *, uint8_t *);
void zen1_cartucho_input(void);
void zen1_cartucho_ui_keys(uint32_t);
void zen1_cartucho_tick(void);
void zen1_cartucho_audio_tick(uint32_t);
void zen1_cartucho_ui_start(void);
void zen1_cartucho_audio(float *, float *, int);
void zen1_cartucho_display_copy(uint16_t *);
uint32_t zen1_cartucho_led_buttons(void);
uint32_t zen1_cartucho_led_keys(void);
int zen1_cartucho_snapshot_acquire(void);
void zen1_cartucho_snapshot_release(int);
void zen1_cartucho_snapshot_display(int, uint16_t *);
uint32_t zen1_cartucho_snapshot_led_buttons(int);
uint32_t zen1_cartucho_snapshot_led_keys(int);
uint32_t zen1_cartucho_snapshot_pad_rgb(int, int);
uint32_t zen1_cartucho_snapshot_generation(int);
uint32_t zen1_cartucho_snapshot_store_size(int);
void zen1_cartucho_snapshot_store(int, void *, uint32_t);
}
namespace cartucho {
namespace {
bool sync(VirtualBoard &b, uint64_t &sustain, bool &haveState, uint64_t &lastKeys, uint32_t &lastPads,
          uint32_t &lastButtons, int &lastMaster, float &lastPedal,
          std::array<float, VirtualBoard::kKnobCount> &lastKnobs,
          std::array<float, VirtualBoard::kFaderCount> &lastFaders) {
    constexpr ButtonId ids[] = {ButtonId::Fx,      ButtonId::Select, ButtonId::Env,  ButtonId::Lfo,
                                ButtonId::Edit,    ButtonId::Glo,    ButtonId::Home, ButtonId::Save,
                                ButtonId::Arp,     ButtonId::Seq,    ButtonId::Play, ButtonId::Rec,
                                ButtonId::OctDown, ButtonId::OctUp};
    uint32_t buttons = 0;
    const uint32_t heldButtons = b.buttonsHeld();
    for (unsigned i = 0; i < std::size(ids); i++)
        if (heldButtons & (1u << static_cast<unsigned>(ids[i])))
            buttons |= 1u << i;
    uint32_t keys = 0;
    uint64_t h = b.keysHeld();
    const uint32_t pads = b.padsHeld();
    const int master = b.masterRaw();
    const float pedal = b.pedal();
    bool changed = !haveState || h != lastKeys || pads != lastPads || heldButtons != lastButtons ||
                   master != lastMaster || pedal != lastPedal;
    for (int i = 0; i < VirtualBoard::kKnobCount; ++i) {
        const float value = b.knob(i);
        changed = changed || value != lastKnobs[static_cast<size_t>(i)];
        lastKnobs[static_cast<size_t>(i)] = value;
    }
    for (int i = 0; i < VirtualBoard::kFaderCount; ++i) {
        const float value = b.fader(i);
        changed = changed || value != lastFaders[static_cast<size_t>(i)];
        lastFaders[static_cast<size_t>(i)] = value;
    }
    lastKeys = h;
    lastPads = pads;
    lastButtons = heldButtons;
    lastMaster = master;
    lastPedal = pedal;
    haveState = true;
    // Physical C3-C6: fold the five low and five high keys into the central F3-G5 range.
    for (int i = 0; i < 37; i++)
        if (h & (1ull << i)) {
            int n = i < 5 ? i + 7 : i < 32 ? i - 5 : i - 17;
            if (n >= 0 && n < 27)
                keys |= 1u << n;
        }
    for (int p = 0; p < 16; p++)
        if (pads & (1u << p)) {
            static constexpr int white[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
            keys |= 1u << white[p];
        }
    if (b.pedal() > 0.5f)
        sustain |= keys;
    else
        sustain = keys;
    keys |= static_cast<uint32_t>(sustain);
    int32_t enc[7]{};
    for (int i = 0; i < 7; i++)
        enc[i] = b.takeEncoderDelta(i);
    int smk = 0;
    const ButtonId extra[] = {ButtonId::KnobBank, ButtonId::FaderBank, ButtonId::Left, ButtonId::Right};
    for (int i = 0; i < 4; i++)
        if (heldButtons & (1u << static_cast<unsigned>(extra[i])))
            smk |= 1u << i;
    int faders[4];
    for (int i = 0; i < 4; i++)
        faders[i] = int(std::clamp(lastFaders[static_cast<size_t>(i)], 0.f, 1.f) * 127.f + .5f);
    int32_t p = 0, m = 0;
    int wheel = b.takeWheelValues(p, m) ? 1 : 0;
    if (wheel)
        changed = true;
    for (int i = 0; i < 7; ++i)
        changed = changed || enc[i] != 0;
    zen1_cartucho_controls(buttons, keys, enc, static_cast<uint32_t>(master));
    zen1_cartucho_ui_keys(keys);
    zen1_cartucho_aux(static_cast<uint32_t>(smk), faders, p, m, wheel);
    return changed;
}
} // namespace
FirmwareInfo Zen1Module::info() const { return {"zen1", "ZEN-1", "1.0.2", "GPL-3.0-only", 44100.0}; }
void Zen1Module::init(VirtualBoard &b, FlashStore &f) {
    resetFirmwareStatics();
    board_ = &b;
    flash_ = &f;
    auto n = zen1_cartucho_store_size();
    if (n > storeImage_.size())
        return;
    zen1_cartucho_prime();
    if (const auto *p = f.data(0xC2000u))
        zen1_cartucho_store_import(p, n);
    else
        zen1_cartucho_store_import(nullptr, 0);
    zen1_cartucho_boot();
    zen1_cartucho_ui_start();
    savedGeneration_ = zen1_cartucho_generation();
    initialized_ = true;
}
void Zen1Module::processBlock(float *l, float *r, int n) {
    if (!initialized_ || !l || !r || n <= 0)
        return;
    if (sync(*board_, sustainedKeys_, haveInputState_, lastKeys_, lastPads_, lastButtons_, lastMaster_,
             lastPedal_, lastKnobs_, lastFaders_))
        zen1_cartucho_input();
    for (int offset = 0; offset < n;) {
        const int count = std::min(n - offset, 256);
        zen1_cartucho_audio(l + offset, r + offset, count);
        zen1_cartucho_audio_tick(static_cast<uint32_t>(count));
        offset += count;
    }
}
bool Zen1Module::storeState(FlashStore &flash) noexcept {
    constexpr uint32_t start = 0xC2000, sector = 4096;
    const uint32_t size = zen1_cartucho_store_size();
    if (!initialized_ || size > stateImage_.size() || zen1_cartucho_store_now(stateImage_.data(), size) != 0)
        return false;
    for (uint32_t at = 0; at < size; at += sector)
        if (flash.erase(start + at) != 0)
            return false;
    return flash.write(start, stateImage_.data(), size) == 0;
}
void Zen1Module::tickUi() {
    if (!initialized_)
        return;
    const int snapshot = zen1_cartucho_snapshot_acquire();
    if (snapshot < 0)
        return;
    auto &display = board_->mutableDisplay();
    zen1_cartucho_snapshot_display(snapshot, display.pixels.data());
    for (auto &pixel : display.pixels)
        pixel = static_cast<uint16_t>((pixel >> 8) | (pixel << 8));
    display.writes = ++displayWrites_;
    auto &leds = board_->mutableLeds();
    leds = {};
    leds.buttons = zen1_cartucho_snapshot_led_buttons(snapshot);
    leds.keys = zen1_cartucho_snapshot_led_keys(snapshot) << 5;
    for (int pad = 0; pad < VirtualBoard::kPadCount; pad++) {
        leds.padRgb[static_cast<size_t>(pad)] = zen1_cartucho_snapshot_pad_rgb(snapshot, pad);
    }
    const auto generation = zen1_cartucho_snapshot_generation(snapshot);
    const auto storeSize = zen1_cartucho_snapshot_store_size(snapshot);
    if (generation != savedGeneration_ && storeSize <= storeImage_.size()) {
        zen1_cartucho_snapshot_store(snapshot, storeImage_.data(), storeSize);
        zen1_cartucho_snapshot_release(snapshot);
        constexpr uint32_t off = 0xC2000, sec = 4096;
        bool ok = true;
        for (uint32_t a = 0; a < storeSize; a += sec)
            ok = ok && flash_->erase(off + a) == 0;
        if (ok && flash_->write(off, storeImage_.data(), storeSize) == 0)
            savedGeneration_ = generation;
        return;
    }
    zen1_cartucho_snapshot_release(snapshot);
}
} // namespace cartucho
CARTUCHO_REGISTER_FIRMWARE("zen1", cartucho::Zen1Module)
