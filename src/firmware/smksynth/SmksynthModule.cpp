#include "SmksynthModule.h"
#include "../FirmwareRegistry.h"
#include "../FirmwareStatics.h"
#include "../WheelReading.h"
#include <algorithm>
#include <cmath>

extern "C" {
void smksynth_cartucho_boot(void);
void smksynth_cartucho_step(void);
void smksynth_cartucho_reset(void);
void smksynth_cartucho_audio(int32_t *, uint32_t);
void smksynth_cartucho_controls(uint32_t, uint32_t, uint64_t, const int32_t *, const uint8_t *,
                                const uint8_t *, uint16_t, uint16_t, uint16_t, uint16_t);
void smksynth_cartucho_pad(int, int);
void smksynth_cartucho_outer(int, int);
void smksynth_cartucho_events(uint32_t, uint32_t);
uint64_t smksynth_cartucho_leds(void);
uint64_t smksynth_cartucho_glow(void);
uint32_t smksynth_cartucho_pad_rgb(int);
void smksynth_cartucho_display_copy(uint16_t *);
uint32_t smksynth_cartucho_generation(void);
uint32_t smksynth_cartucho_ms(void);
uint32_t smksynth_cartucho_store_size(void);
void smksynth_cartucho_store_import(const void *, uint32_t);
void smksynth_cartucho_store_export(void *, uint32_t);
int smksynth_cartucho_store_now(void *, uint32_t);
int smksynth_cartucho_test_store(uint8_t);
}

namespace cartucho {
namespace {
constexpr ButtonId kButtonMap[] = {ButtonId::KnobBank, ButtonId::FaderBank, ButtonId::Left, ButtonId::Right,
                                   ButtonId::OctDown,  ButtonId::OctUp,     ButtonId::Arp,  ButtonId::Lfo,
                                   ButtonId::Select,   ButtonId::Env,       ButtonId::Glo,  ButtonId::Save,
                                   ButtonId::Home,     ButtonId::Edit,      ButtonId::Fx,   ButtonId::Seq,
                                   ButtonId::Play,     ButtonId::Rec};
constexpr uint32_t kStoreFirstSize = 0x6000u;
constexpr uint32_t kStoreSecondEnd = kStoreFirstSize + 0x1D000u;
uint32_t storeOffset(uint32_t logical) {
    if (logical < kStoreFirstSize)
        return 0x97000u + logical;
    if (logical < kStoreSecondEnd)
        return 0xA3000u + logical - kStoreFirstSize;
    return 0xC2000u + logical - kStoreSecondEnd;
}
bool loadStore(FlashStore &flash, uint8_t *dst, uint32_t size) {
    for (uint32_t at = 0; at < size; ++at) {
        const auto *p = flash.data(storeOffset(at));
        if (!p)
            return false;
        dst[at] = *p;
    }
    return true;
}
bool saveStore(FlashStore &flash, const uint8_t *src, uint32_t size) {
    constexpr uint32_t sector = 4096u;
    for (uint32_t at = 0; at < size; at += sector)
        if (flash.erase(storeOffset(at)) != 0)
            return false;
    for (uint32_t at = 0; at < size; at += sector) {
        const uint32_t n = std::min(sector, size - at);
        if (flash.write(storeOffset(at), src + at, n) != 0)
            return false;
    }
    return true;
}
void sync(VirtualBoard &b, uint64_t &previousKeys, uint32_t &previousPads, uint32_t &previousButtons) {
    uint32_t buttons = 0;
    const uint32_t held = b.buttonsHeld();
    uint32_t pressed = 0, released = 0;
    for (unsigned i = 0; i < std::size(kButtonMap); ++i) {
        if (held & (1u << static_cast<unsigned>(kButtonMap[i])))
            buttons |= 1u << i;
        if ((held & (1u << static_cast<unsigned>(kButtonMap[i]))) && !(previousButtons & (1u << i)))
            pressed |= 1u << i;
        if (!(held & (1u << static_cast<unsigned>(kButtonMap[i]))) && (previousButtons & (1u << i)))
            released |= 1u << i;
    }
    previousButtons = buttons;
    smksynth_cartucho_events(pressed, released);
    std::array<int32_t, 8> enc{};
    for (int i = 0; i < 7; ++i)
        enc[static_cast<size_t>(i)] = b.takeEncoderDelta(i);
    std::array<uint8_t, 37> velocity{};
    for (int i = 0; i < 37; ++i)
        velocity[static_cast<size_t>(i)] =
            static_cast<uint8_t>(std::clamp(b.keyVelocity(i), 0.0f, 1.0f) * 127 + .5f);
    std::array<uint8_t, 4> faders{};
    for (int i = 0; i < 4; ++i)
        faders[static_cast<size_t>(i)] = static_cast<uint8_t>(std::clamp(b.fader(i), 0.0f, 1.0f) * 127 + .5f);
    auto pitch = rawPitchWheel(b.wheel(Wheel::Pitch));
    auto mod = rawModWheel(b.wheel(Wheel::Mod));
    auto pedal = static_cast<uint16_t>(std::clamp(b.pedal() * 1023.0f, 0.0f, 1023.0f));
    auto master = static_cast<uint16_t>(std::clamp(b.masterRaw() * 1023.0f / 4096.0f, 0.0f, 1023.0f));
    smksynth_cartucho_controls(buttons, static_cast<uint32_t>((b.keysHeld() >> 5) & 0x07ffffffu),
                               b.keysHeld(), enc.data(), velocity.data(), faders.data(), pitch, mod, pedal,
                               master);
    const uint64_t keyHits = b.takeKeyHits();
    (void)keyHits;
    const uint64_t keys = b.keysHeld();
    const uint64_t changed = previousKeys ^ keys;
    for (int i = 0; i < 37; ++i)
        if (changed & (uint64_t{1} << i))
            smksynth_cartucho_outer(i, (keys & (uint64_t{1} << i)) ? velocity[i] : 0);
    previousKeys = keys;
    const uint32_t pads = b.padsHeld();
    const uint32_t padHits = b.takePadHits();
    for (int i = 0; i < 16; ++i)
        if ((padHits & (1u << i)) && !(pads & (1u << i)))
            smksynth_cartucho_pad(i, static_cast<int>(b.padPressure(i) * 127.0f + .5f));
    const uint32_t padChanged = previousPads ^ pads;
    for (int i = 0; i < 16; ++i)
        if (padChanged & (1u << i))
            smksynth_cartucho_pad(
                i, (pads & (1u << i)) ? static_cast<int>(std::clamp(b.padPressure(i), 0.0f, 1.0f) * 127 + .5f)
                                      : 0);
        else if (padHits & (1u << i))
            smksynth_cartucho_pad(i, static_cast<int>(std::clamp(b.padPressure(i), 0.0f, 1.0f) * 127 + .5f));
    previousPads = pads;
}
} // namespace

FirmwareInfo SmksynthModule::info() const {
    return {"smksynth", "SMKSYNTH", "1.3.1", "GPL-3.0-only", 44100.0};
}
int SmksynthModule::testPersistentFlash(uint8_t value) {
    const int previous = smksynth_cartucho_test_store(value);
    if (previous < 0)
        return previous;
    publishUi();
    tickUi();
    return previous;
}
uint32_t SmksynthModule::testFirmwareClockMs() const { return smksynth_cartucho_ms(); }
void SmksynthModule::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    board_ = &board;
    flash_ = &flash;
    previousKeys_ = 0;
    previousPads_ = previousButtons_ = 0;
    snapshotClockRemainder_ = 0;
    smksynth_cartucho_reset();
    const uint32_t imageSize = smksynth_cartucho_store_size();
    if (imageSize <= storeImage_.size() && loadStore(flash, storeImage_.data(), imageSize))
        smksynth_cartucho_store_import(storeImage_.data(), imageSize);
    else
        smksynth_cartucho_store_import(nullptr, 0);
    initialized_ = true;
    gain_ = -1.0f;
    smksynth_cartucho_boot();
    savedGeneration_ = smksynth_cartucho_generation();
    publishUi();
    tickUi();
}
void SmksynthModule::processBlock(float *left, float *right, int count) {
    if (!initialized_ || !left || !right || count <= 0)
        return;
    sync(*board_, previousKeys_, previousPads_, previousButtons_);
    // No teclado, quem aplica o volume geral (K5) é o conversor de saída, que aqui não existe.
    const float knob = std::clamp(static_cast<float>(board_->masterRaw()) / 4096.0f, 0.0f, 1.0f);
    const float target = knob * knob;
    if (gain_ < 0.0f)
        gain_ = target;
    int offset = 0;
    while (offset < count) {
        const int n = std::min(count - offset, 256);
        smksynth_cartucho_audio(pcm_.data(), static_cast<uint32_t>(n));
        for (int i = 0; i < n; ++i) {
            // Anda amostra a amostra até o valor pedido; no máximo é exatamente 1.
            const float missing = target - gain_;
            gain_ = std::abs(missing) < 1e-5f ? target : gain_ + missing * 0.004f;
            left[offset + i] = static_cast<float>(pcm_[2 * i]) / 32768.0f * gain_;
            right[offset + i] = static_cast<float>(pcm_[2 * i + 1]) / 32768.0f * gain_;
        }
        offset += n;
    }
    snapshotClockRemainder_ += static_cast<uint32_t>(count * 30);
    while (snapshotClockRemainder_ >= 44100u) {
        snapshotClockRemainder_ -= 44100u;
        smksynth_cartucho_step();
        publishUi();
    }
}
void SmksynthModule::publishUi() noexcept {
    if (!initialized_)
        return;
    uiSnapshots_.publish([this](UiSnapshot &snapshot) {
        snapshot.display.writes = ++displayWrites_;
        smksynth_cartucho_display_copy(snapshot.display.pixels.data());
        auto &leds = snapshot.leds;
        leds = {};
        const uint64_t lit = smksynth_cartucho_leds(), dim = smksynth_cartucho_glow();
        for (unsigned i = 0; i < std::size(kButtonMap); ++i) {
            const auto vboardBit = 1u << static_cast<unsigned>(kButtonMap[i]);
            if (lit & (uint64_t{1} << i))
                leds.buttons |= vboardBit;
            if (dim & (uint64_t{1} << i))
                leds.dimButtons |= vboardBit;
        }
        leds.keys = static_cast<uint32_t>(lit >> 32) << 5;
        leds.dimKeys = static_cast<uint32_t>(dim >> 32) << 5;
        for (int i = 0; i < VirtualBoard::kPadCount; ++i) {
            const uint32_t packed = smksynth_cartucho_pad_rgb(i); // upstream order: G, R, B
            leds.padRgb[static_cast<size_t>(i)] =
                (static_cast<uint32_t>(static_cast<uint8_t>(packed >> 16)) << 16) |
                (static_cast<uint32_t>(static_cast<uint8_t>(packed >> 8)) << 8) |
                static_cast<uint8_t>(packed);
        }
        snapshot.generation = smksynth_cartucho_generation();
        snapshot.storeSize = smksynth_cartucho_store_size();
        if (snapshot.storeSize <= snapshot.storeImage.size())
            smksynth_cartucho_store_export(snapshot.storeImage.data(), snapshot.storeSize);
        else
            snapshot.storeSize = 0;
    });
}
bool SmksynthModule::storeState(FlashStore &flash) noexcept {
    const uint32_t size = smksynth_cartucho_store_size();
    return initialized_ && size <= stateImage_.size() &&
           smksynth_cartucho_store_now(stateImage_.data(), size) == 0 &&
           saveStore(flash, stateImage_.data(), size);
}
void SmksynthModule::tickUi() {
    if (!initialized_)
        return;
    uiSnapshots_.consume([this](const UiSnapshot &snapshot) {
        board_->mutableDisplay() = snapshot.display;
        board_->mutableLeds() = snapshot.leds;
        if (snapshot.generation != savedGeneration_ && snapshot.storeSize <= storeImage_.size()) {
            std::copy_n(snapshot.storeImage.data(), snapshot.storeSize, storeImage_.data());
            if (saveStore(*flash_, storeImage_.data(), snapshot.storeSize))
                savedGeneration_ = snapshot.generation;
        }
    });
}
} // namespace cartucho

CARTUCHO_REGISTER_FIRMWARE("smksynth", cartucho::SmksynthModule)
