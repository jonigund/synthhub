#include "Snoop37Module.h"
#include "../../vboard/VirtualBoard.h"
#include "../FirmwareStatics.h"
#include "../WheelReading.h"
#include "host/Snoop37Host.h"
#include <algorithm>
#include <array>
#include <vector>

extern "C" {
void snoop37_init(void);
void snoop37_bind_flash(const Snoop37HostFlash *);
int snoop37_store_now(void);
uint32_t snoop37_frames(void);
void snoop37_render(float *);
void snoop37_display_tick(void);
void snoop37_host_inputs(const Snoop37HostInput *);
void snoop37_host_inputs_copy(Snoop37HostInput *);
void snoop37_display_copy(uint16_t *);
void snoop37_leds_copy(uint8_t *, uint32_t *);
size_t snoop37_pattern_size(void);
void snoop37_pattern_read(void *, size_t);
void snoop37_pattern_write(const void *, size_t);
}

namespace cartucho {
namespace {
bool mapFirmwareFlashOffset(uint32_t &offset, uint32_t size = 1) {
    if (offset >= 0x9D000u && offset <= 0xBB000u && size <= 0xBB000u - offset) {
        if (offset < 0xB7000u)
            offset = 0xA3000u + (offset - 0x9D000u);
        else
            offset = 0x97000u + (offset - 0xB7000u);
        return true;
    }
    return offset >= 0xC2000u && offset <= 0xEB000u && size <= 0xEB000u - offset;
}
const uint8_t *flashData(void *context, uint32_t offset) {
    if (!mapFirmwareFlashOffset(offset))
        return nullptr;
    return static_cast<FlashStore *>(context)->data(offset);
}
int flashErase(void *context, uint32_t offset) {
    if (!mapFirmwareFlashOffset(offset, 4096))
        return -1;
    return static_cast<FlashStore *>(context)->erase(offset);
}
int flashWrite(void *context, uint32_t offset, const void *data, uint32_t size) {
    if (!mapFirmwareFlashOffset(offset, size))
        return -1;
    return static_cast<FlashStore *>(context)->write(offset, data, size);
}
Snoop37HostInput readControls(VirtualBoard &board) {
    Snoop37HostInput input{};
    input.keys = board.keysHeld();
    for (int key = 0; key < VirtualBoard::kKeyCount; ++key)
        input.keyVelocity[key] =
            static_cast<uint8_t>(std::clamp(board.keyVelocity(key), 0.0f, 1.0f) * 127.0f);
    input.pads = static_cast<uint16_t>(board.padsHeld());
    for (int pad = 0; pad < VirtualBoard::kPadCount; ++pad)
        input.padVelocity[pad] =
            static_cast<uint8_t>(std::clamp(board.padPressure(pad), 0.0f, 1.0f) * 127.0f);
    for (int role = 0; role < 7; ++role)
        input.encoderRoleDelta[role] =
            static_cast<int16_t>(std::clamp(board.takeEncoderDelta(role), -32768, 32767));
    input.faders[0] = static_cast<uint8_t>(board.fader(0) * 127.0f);
    input.faders[1] = static_cast<uint8_t>(board.fader(1) * 127.0f);
    input.faders[2] = static_cast<uint8_t>(board.fader(2) * 127.0f);
    input.faders[3] = static_cast<uint8_t>(board.fader(3) * 127.0f);
    input.wheels[0] = rawPitchWheel(board.wheel(Wheel::Pitch));
    input.wheels[1] = rawModWheel(board.wheel(Wheel::Mod));
    input.pedal = static_cast<uint16_t>(board.pedal() * 1023.0f);
    input.master = static_cast<uint16_t>(board.masterRaw() * (1023.0f / 4096.0f));

    const auto held = board.buttonsHeld();
    constexpr std::array<uint8_t, 18> boardToSmk{
        {14, 8, 9, 7, 13, 10, 12, 11, 6, 15, 16, 17, 4, 5, 0, 1, 2, 3}};
    for (size_t i = 0; i < boardToSmk.size(); ++i)
        if ((held >> i) & 1u)
            input.buttons |= uint32_t{1} << boardToSmk[i];
    return input;
}
} // namespace

FirmwareInfo Snoop37Module::info() const { return {"snoop37", "Snoop37", "2.7", "GPL-3.0-only", 44100.0}; }
void Snoop37Module::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    board_ = &board;
    flash_ = &flash;
    fifoRead_ = fifoWrite_ = 32;
    uiClockRemainder_ = 0;
    const size_t patternSize = snoop37_pattern_size();
    uiSnapshots_.initialize([patternSize](UiSnapshot &snapshot) { snapshot.pattern.resize(patternSize); });
    const Snoop37HostFlash flashApi{&flash, flashData, flashErase, flashWrite};
    snoop37_bind_flash(&flashApi);
    snoop37_init();
    std::vector<uint8_t> pattern(snoop37_pattern_size());
    const int bytes = flash.load(0, pattern.data(), static_cast<uint32_t>(pattern.size()));
    if (bytes == static_cast<int>(pattern.size()))
        snoop37_pattern_write(pattern.data(), pattern.size());
    initialized_ = true;
    // The physical app has a boot and panel-settle interval before its first
    // useful LCD frame. Advance that UI clock on module creation so callers
    // see a real home screen immediately, including after a firmware swap.
    for (int tick = 0; tick < 8; ++tick)
        snoop37_display_tick();
    publishUi();
    tickUi();
}
void Snoop37Module::processBlock(float *left, float *right, int count) {
    if (!initialized_ || !left || !right || count <= 0)
        return;
    auto input = readControls(*board_);
    snoop37_host_inputs(&input);
    for (int output = 0; output < count;) {
        if (fifoRead_ == fifoWrite_) {
            std::array<float, 64> rendered{};
            snoop37_render(rendered.data());
            std::copy(rendered.begin(), rendered.end(), fifo_.begin());
            fifoRead_ = 0;
            fifoWrite_ = 32;
        }
        const int n = std::min(count - output, fifoWrite_ - fifoRead_);
        for (int i = 0; i < n; ++i) {
            left[output + i] = fifo_[static_cast<size_t>(2 * (fifoRead_ + i))];
            right[output + i] = fifo_[static_cast<size_t>(2 * (fifoRead_ + i) + 1)];
        }
        fifoRead_ += n;
        output += n;
    }
    uiClockRemainder_ += static_cast<uint32_t>(count * 30);
    while (uiClockRemainder_ >= 44100u) {
        uiClockRemainder_ -= 44100u;
        snoop37_display_tick();
        publishUi(patternSaveRequested_.exchange(false, std::memory_order_acq_rel));
    }
}
bool Snoop37Module::savePattern() {
    if (!initialized_)
        return false;
    patternSaveRequested_.store(true, std::memory_order_release);
    return true;
}
void Snoop37Module::publishUi(bool capturePattern) noexcept {
    if (!initialized_)
        return;
    const bool published = uiSnapshots_.publish([this, capturePattern](UiSnapshot &snapshot) {
        snoop37_display_copy(snapshot.display.pixels.data());
        snapshot.display.writes = ++displayWrites_;
        std::array<uint8_t, 19> buttons{};
        std::array<uint32_t, VirtualBoard::kPadCount> pads{};
        snoop37_leds_copy(buttons.data(), pads.data());
        snapshot.leds = {};
        for (size_t i = 0; i < 18; ++i)
            if (buttons[i])
                snapshot.leds.buttons |= uint32_t{1} << i;
        for (size_t i = 0; i < pads.size(); ++i)
            snapshot.leds.padRgb[i] = pads[i] & 0x00ffffffu;
        snapshot.patternDirty = capturePattern;
        if (capturePattern)
            snoop37_pattern_read(snapshot.pattern.data(), snapshot.pattern.size());
    });
    if (capturePattern && !published)
        patternSaveRequested_.store(true, std::memory_order_release);
}
bool Snoop37Module::storeState(FlashStore &flash) noexcept {
    if (!initialized_)
        return false;
    const Snoop37HostFlash copy{&flash, flashData, flashErase, flashWrite},
        own{flash_, flashData, flashErase, flashWrite};
    snoop37_bind_flash(&copy);
    const int result = snoop37_store_now();
    snoop37_bind_flash(&own);
    return result == 0;
}
void Snoop37Module::tickUi() {
    if (!initialized_)
        return;
    uiSnapshots_.consume([this](const UiSnapshot &snapshot) {
        board_->mutableDisplay() = snapshot.display;
        board_->mutableLeds() = snapshot.leds;
        if (snapshot.patternDirty)
            flash_->save(0, snapshot.pattern.data(), static_cast<uint32_t>(snapshot.pattern.size()));
    });
}
} // namespace cartucho
