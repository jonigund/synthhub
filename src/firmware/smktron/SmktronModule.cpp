#include "SmktronModule.h"
#include "../FirmwareRegistry.h"
#include "../FirmwareStatics.h"
#include "../WheelReading.h"
#include <algorithm>
#include <cstring>

extern "C" {
void smktron_cartucho_boot(void);
void smktron_cartucho_render(float *, float *, uint32_t);
void smktron_cartucho_key(uint32_t, uint32_t);
void smktron_cartucho_button(uint32_t, uint32_t);
void smktron_cartucho_encoder(uint32_t, int32_t);
void smktron_cartucho_pad(uint32_t, uint32_t);
void smktron_cartucho_fader(uint32_t, uint32_t);
void smktron_cartucho_wheel(uint32_t, uint32_t);
void smktron_cartucho_master(uint32_t);
void smktron_cartucho_pedal(uint32_t);
void smktron_cartucho_snapshot(uint16_t *, uint32_t *, uint32_t *, uint32_t *);
uint32_t smktron_cartucho_ms(void);
uint32_t smktron_cartucho_store_size(void);
void smktron_cartucho_store_import(const void *, uint32_t);
void smktron_cartucho_store_export(void *, uint32_t);
uint32_t smktron_cartucho_store_now(void *, uint32_t);
}

namespace cartucho {
namespace {
constexpr std::array<ButtonId, 18> kButtonMap{{ButtonId::KnobBank, ButtonId::FaderBank, ButtonId::Left,
                                               ButtonId::Right, ButtonId::OctDown, ButtonId::OctUp,
                                               ButtonId::Arp, ButtonId::Lfo, ButtonId::Select, ButtonId::Env,
                                               ButtonId::Glo, ButtonId::Save, ButtonId::Home, ButtonId::Edit,
                                               ButtonId::Fx, ButtonId::Seq, ButtonId::Play, ButtonId::Rec}};
uint32_t to7(float value) { return static_cast<uint32_t>(std::clamp(value, 0.0f, 1.0f) * 127.0f + .5f); }
uint32_t to10(float value) { return static_cast<uint32_t>(std::clamp(value, 0.0f, 1.0f) * 1023.0f + .5f); }
} // namespace

FirmwareInfo SmktronModule::info() const {
    return {"smktron", "SMKTRON", "0.3.0-ml1",
            juce::String::fromUTF8("GPL-3.0-only \xc2\xb7 TESTE: uso n\xc3\xa3o comercial"), 44100.0};
}
uint32_t SmktronModule::testFirmwareClockMs() const { return smktron_cartucho_ms(); }
void SmktronModule::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    board_ = &board;
    flash_ = &flash;
    previousKeys_ = previousButtons_ = previousPads_ = 0;
    uiClockRemainder_ = 0;
    std::memset(store_.data(), 0, store_.size());
    const int size = flash.load(2, store_.data(), 256);
    if (size > 0) {
        smktron_cartucho_store_import(store_.data(), static_cast<uint32_t>(size));
        persistedStore_ = store_;
    } else {
        smktron_cartucho_store_import(nullptr, 0);
        persistedStore_.fill(0);
    }
    smktron_cartucho_boot();
    initialized_ = true;
    publishUi();
    tickUi();
}
void SmktronModule::processBlock(float *left, float *right, int count) {
    if (!initialized_ || !left || !right || count <= 0)
        return;
    const uint64_t keys = board_->keysHeld();
    const uint32_t changedKeys = static_cast<uint32_t>((keys ^ previousKeys_) & 0xffffffffu);
    for (int key = 0; key < 37; ++key) {
        const uint64_t mask = uint64_t{1} << key;
        if ((keys ^ previousKeys_) & mask)
            smktron_cartucho_key(static_cast<uint32_t>(key),
                                 (keys & mask) ? to7(board_->keyVelocity(key)) : 0u);
    }
    juce::ignoreUnused(changedKeys);
    const uint32_t buttons = board_->buttonsHeld();
    for (unsigned id = 0; id < kButtonMap.size(); ++id) {
        const uint32_t mask = 1u << static_cast<unsigned>(kButtonMap[id]);
        if ((buttons ^ previousButtons_) & mask)
            smktron_cartucho_button(id, (buttons & mask) != 0u);
    }
    for (uint32_t id = 0; id < 8u; ++id) {
        const int32_t delta = board_->takeEncoderDelta(static_cast<int>(id));
        if (delta)
            smktron_cartucho_encoder(id, delta);
    }
    for (uint32_t fader = 0; fader < 4u; ++fader)
        smktron_cartucho_fader(fader, to7(board_->fader(static_cast<int>(fader))));
    smktron_cartucho_wheel(0, rawPitchWheel(board_->wheel(Wheel::Pitch)));
    smktron_cartucho_wheel(1, rawModWheel(board_->wheel(Wheel::Mod)));
    smktron_cartucho_master(to10(board_->masterRaw() / 4096.0f));
    smktron_cartucho_pedal(to10(board_->pedal()));
    const uint32_t pads = board_->padsHeld();
    const uint32_t hits = board_->takePadHits();
    for (uint32_t pad = 0; pad < 16u; ++pad) {
        const uint32_t mask = 1u << pad;
        if ((pads ^ previousPads_) & mask)
            smktron_cartucho_pad(pad, (pads & mask) ? to7(board_->padPressure(static_cast<int>(pad))) : 0u);
        else if (hits & mask)
            smktron_cartucho_pad(pad, to7(board_->padPressure(static_cast<int>(pad))));
    }
    previousKeys_ = keys;
    previousButtons_ = buttons;
    previousPads_ = pads;
    int offset = 0;
    while (offset < count) {
        const uint32_t n = static_cast<uint32_t>(std::min(count - offset, 1024));
        smktron_cartucho_render(left + offset, right + offset, n);
        offset += static_cast<int>(n);
    }
    uiClockRemainder_ += static_cast<uint32_t>(count * 30);
    if (uiClockRemainder_ >= 44100u) {
        uiClockRemainder_ %= 44100u;
        publishUi();
    }
}
void SmktronModule::publishUi() noexcept {
    if (!initialized_)
        return;
    const int current = publishedUi_.load(std::memory_order_relaxed);
    const int next = 1 - current;
    if (readingUi_.load(std::memory_order_acquire) == next)
        return;
    auto &snapshot = uiSnapshots_[static_cast<size_t>(next)];
    uint32_t buttonLeds = 0, keyLeds = 0;
    std::array<uint32_t, 16> pads{};
    smktron_cartucho_snapshot(snapshot.display.pixels.data(), &buttonLeds, &keyLeds, pads.data());
    ++snapshot.display.writes;
    auto &leds = snapshot.leds;
    leds.buttons = 0;
    for (unsigned id = 0; id < kButtonMap.size(); ++id)
        if (buttonLeds & (1u << id))
            leds.buttons |= 1u << static_cast<unsigned>(kButtonMap[id]);
    leds.keys = keyLeds;
    for (int pad = 0; pad < 16; ++pad) {
        const uint32_t rgb = pads[static_cast<size_t>(pad)]; // upstream G,R,B order.
        leds.padRgb[static_cast<size_t>(pad)] =
            (rgb >> 8 & 0xffu) << 16 | (rgb >> 16 & 0xffu) << 8 | (rgb & 0xffu);
    }
    snapshot.storeSize = smktron_cartucho_store_size();
    if (snapshot.storeSize > 0u && snapshot.storeSize <= snapshot.store.size())
        smktron_cartucho_store_export(snapshot.store.data(), snapshot.storeSize);
    else
        snapshot.storeSize = 0;
    publishedUi_.store(next, std::memory_order_release);
}
bool SmktronModule::storeState(FlashStore &flash) noexcept {
    std::array<uint8_t, 256> state{};
    const uint32_t size = initialized_ ? smktron_cartucho_store_now(state.data(), 256) : 0;
    return size > 0 && flash.save(2, state.data(), size) == 0;
}
void SmktronModule::tickUi() {
    if (!initialized_)
        return;
    const int index = publishedUi_.load(std::memory_order_acquire);
    readingUi_.store(index, std::memory_order_release);
    const auto &snapshot = uiSnapshots_[static_cast<size_t>(index)];
    auto &display = board_->mutableDisplay();
    display = snapshot.display;
    auto &leds = board_->mutableLeds();
    leds = snapshot.leds;
    if (snapshot.storeSize > 0u &&
        !std::equal(snapshot.store.begin(), snapshot.store.begin() + snapshot.storeSize,
                    persistedStore_.begin()) &&
        flash_->save(2, snapshot.store.data(), snapshot.storeSize) == 0) {
        std::copy(snapshot.store.begin(), snapshot.store.begin() + snapshot.storeSize,
                  persistedStore_.begin());
    }
    readingUi_.store(-1, std::memory_order_release);
}
} // namespace cartucho

CARTUCHO_REGISTER_FIRMWARE("smktron", cartucho::SmktronModule)
