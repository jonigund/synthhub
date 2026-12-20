#include "VirtualBoard.h"
#include "plat_shim.h"

#include <algorithm>
#include <cmath>

namespace {
thread_local cartucho::VirtualBoard *activeBoard = nullptr;
thread_local cartucho::VirtualBoard *activeOutputBoard = nullptr;
thread_local void *activeFlashContext = nullptr;
thread_local const uint8_t *(*flashData)(void *, uint32_t) = nullptr;
thread_local int (*flashErase)(void *, uint32_t) = nullptr;
thread_local int (*flashWrite)(void *, uint32_t, const void *, uint32_t) = nullptr;
thread_local int (*flashLoad)(void *, uint32_t, void *, uint32_t) = nullptr;
thread_local int (*flashSave)(void *, uint32_t, const void *, uint32_t) = nullptr;
} // namespace

extern "C" void vboard_bind(void *board) {
    activeBoard = static_cast<cartucho::VirtualBoard *>(board);
    activeOutputBoard = activeBoard;
}
extern "C" void vboard_bind_output(void *board) {
    activeOutputBoard = board != nullptr ? static_cast<cartucho::VirtualBoard *>(board) : activeBoard;
}
extern "C" cartucho::VirtualBoard *vboard_active() { return activeBoard; }
extern "C" void vboard_bind_flash(void *context, const uint8_t *(*data)(void *, uint32_t),
                                  int (*erase)(void *, uint32_t),
                                  int (*write)(void *, uint32_t, const void *, uint32_t),
                                  int (*load)(void *, uint32_t, void *, uint32_t),
                                  int (*save)(void *, uint32_t, const void *, uint32_t)) {
    activeFlashContext = context;
    flashData = data;
    flashErase = erase;
    flashWrite = write;
    flashLoad = load;
    flashSave = save;
}
extern "C" void vb_advance_ui_tick() {
    if (activeBoard)
        activeBoard->advanceUiTick();
}

extern "C" uint64_t vb_keys() { return activeBoard ? activeBoard->keysHeld() : 0; }
extern "C" uint64_t vb_hits() { return activeBoard ? activeBoard->takeKeyHits() : 0; }
extern "C" int vb_velocity(int key) {
    return activeBoard ? int(activeBoard->keyVelocity(key) * 127.0f + 0.5f) : 0;
}
extern "C" uint32_t vb_pads() { return activeBoard ? activeBoard->padsHeld() : 0; }
extern "C" uint32_t vb_pad_hits() { return activeBoard ? activeBoard->takePadHits() : 0; }
extern "C" int vb_fader(int index) {
    return activeBoard ? int(activeBoard->fader(index) * 127.0f + 0.5f) : -1;
}
extern "C" int vb_wheels(int32_t *pitch, int32_t *mod) {
    if (!activeBoard)
        return 0;
    int32_t pitchValue = 0, modValue = 0;
    if (!activeBoard->takeWheelValues(pitchValue, modValue))
        return 0;
    if (pitch)
        *pitch = pitchValue;
    if (mod)
        *mod = modValue;
    return 1;
}
extern "C" int vb_pedal() { return activeBoard ? int((1.0f - activeBoard->pedal()) * 1023.0f + 0.5f) : 1023; }
extern "C" int vb_enc(int role) { return activeBoard ? activeBoard->takeEncoderDelta(role) : 0; }
extern "C" uint32_t vb_master() {
    return activeBoard ? static_cast<uint32_t>(activeBoard->masterRaw()) : 2048;
}
extern "C" uint32_t vb_buttons() { return activeBoard ? activeBoard->buttonsHeld() : 0; }
extern "C" uint32_t vb_smk_buttons() { return vb_buttons() >> 14; }
extern "C" void vb_leds(uint32_t b, uint32_t k, uint32_t db, uint32_t dk, int glow) {
    auto *output = activeOutputBoard != nullptr ? activeOutputBoard : activeBoard;
    if (!output)
        return;
    auto &leds = output->mutableLeds();
    leds.buttons = b;
    leds.keys = k;
    leds.dimButtons = glow ? db & ~b : 0;
    leds.dimKeys = glow ? dk & ~k : 0;
}
extern "C" void vb_smk_leds(uint32_t value) {
    auto *output = activeOutputBoard != nullptr ? activeOutputBoard : activeBoard;
    if (output)
        output->mutableLeds().smkButtons = value;
}
extern "C" void vb_pad_rgb(int pad, uint8_t r, uint8_t g, uint8_t b) {
    auto *output = activeOutputBoard != nullptr ? activeOutputBoard : activeBoard;
    if (output)
        output->setPadRgb(pad, r, g, b);
}
extern "C" void vb_pad_lights(int enabled) {
    auto *output = activeOutputBoard != nullptr ? activeOutputBoard : activeBoard;
    if (output)
        output->mutableLeds().padApp = enabled != 0;
}
extern "C" void vb_display_pixel(int x, int y, uint16_t rgb) {
    auto *output = activeOutputBoard != nullptr ? activeOutputBoard : activeBoard;
    if (output)
        output->setDisplayPixel(x, y, rgb);
}
extern "C" void vb_display_fill(uint16_t rgb) {
    auto *output = activeOutputBoard != nullptr ? activeOutputBoard : activeBoard;
    if (output)
        output->fillDisplay(rgb);
}
extern "C" uint32_t vb_ms() { return activeBoard ? activeBoard->timeMs() : 0; }
extern "C" const uint8_t *vb_data(uint32_t offset) {
    return flashData ? flashData(activeFlashContext, offset) : nullptr;
}
extern "C" int vb_erase(uint32_t offset) { return flashErase ? flashErase(activeFlashContext, offset) : -1; }
extern "C" int vb_write(uint32_t offset, const void *source, uint32_t size) {
    return flashWrite ? flashWrite(activeFlashContext, offset, source, size) : -1;
}
extern "C" int vb_load(uint32_t object, void *destination, uint32_t maximum) {
    return flashLoad ? flashLoad(activeFlashContext, object, destination, maximum) : -1;
}
extern "C" int vb_save(uint32_t object, const void *source, uint32_t size) {
    return flashSave ? flashSave(activeFlashContext, object, source, size) : -1;
}

namespace cartucho {
namespace {
float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }
} // namespace

bool VirtualBoard::EventQueue::push(const ControlEvent &event) {
    const auto writeIndex = write.load(std::memory_order_relaxed);
    const auto next = (writeIndex + 1) % kQueueSize;
    if (next == read.load(std::memory_order_acquire))
        return false;
    entries[writeIndex] = event;
    write.store(next, std::memory_order_release);
    return true;
}

bool VirtualBoard::EventQueue::pop(ControlEvent &event) {
    const auto readIndex = read.load(std::memory_order_relaxed);
    if (readIndex == write.load(std::memory_order_acquire))
        return false;
    event = entries[readIndex];
    read.store((readIndex + 1) % kQueueSize, std::memory_order_release);
    return true;
}

VirtualBoard::VirtualBoard() {
    for (auto &value : faders_)
        value.store(0.0f);
    for (auto &value : knobs_)
        value.store(0.0f);
    for (auto &value : wheels_)
        value.store(0.0f);
    for (auto &value : keyVelocity_)
        value.store(0.0f);
    for (auto &value : padPressure_)
        value.store(0.0f);
}

void VirtualBoard::emit(ControlKind kind, uint16_t index, uint8_t note, float value) {
    events_.push(ControlEvent{0, kind, index, note, 1, value, false, 0});
}

void VirtualBoard::setKey(int key, float velocity) {
    if (key < 0 || key >= kKeyCount)
        return;
    velocity = clamp01(velocity);
    const auto bit = uint64_t{1} << key;
    const bool wasDown = (keysHeld_.load(std::memory_order_relaxed) & bit) != 0;
    keyVelocity_[key].store(velocity, std::memory_order_relaxed);
    if (velocity > 0.0f) {
        keysHeld_.fetch_or(bit, std::memory_order_release);
        if (!wasDown)
            keyHits_.fetch_or(bit, std::memory_order_release);
        emit(ControlKind::Key, static_cast<uint16_t>(key), static_cast<uint8_t>(48 + key), velocity);
    } else {
        keysHeld_.fetch_and(~bit, std::memory_order_release);
        emit(ControlKind::Key, static_cast<uint16_t>(key), static_cast<uint8_t>(48 + key), 0.0f);
    }
}

void VirtualBoard::setPad(int pad, float pressure) {
    if (pad < 0 || pad >= kPadCount)
        return;
    pressure = clamp01(pressure);
    const auto bit = uint32_t{1} << pad;
    const bool wasDown = (padsHeld_.load(std::memory_order_relaxed) & bit) != 0;
    padPressure_[pad].store(pressure, std::memory_order_relaxed);
    if (pressure > 0.0f) {
        padsHeld_.fetch_or(bit, std::memory_order_release);
        if (!wasDown)
            padHits_.fetch_or(bit, std::memory_order_release);
    } else {
        padsHeld_.fetch_and(~bit, std::memory_order_release);
    }
    emit(ControlKind::Pad, static_cast<uint16_t>(pad), static_cast<uint8_t>(pad), pressure);
}

void VirtualBoard::setFader(int index, float value) {
    if (index >= 0 && index < kFaderCount)
        faders_[index].store(clamp01(value), std::memory_order_release);
}
void VirtualBoard::setKnob(int index, float value, bool relative) {
    if (index < 0 || index >= kKnobCount)
        return;
    const float nextValue = relative ? value : clamp01(value);
    const float previous = knobs_[index].exchange(nextValue, std::memory_order_acq_rel);
    if (index == 4) {
        const float updated =
            relative ? clamp01(master_.load(std::memory_order_relaxed) + value) : clamp01(nextValue);
        master_.store(updated, std::memory_order_release);
    } else {
        const int role = index <= 3 ? index + 3 : index - 5;
        if (role >= 0 && role < static_cast<int>(encoderDeltas_.size())) {
            const int32_t delta =
                static_cast<int32_t>(std::lround(relative ? value : (nextValue - previous) * 127.0f));
            encoderDeltas_[static_cast<size_t>(role)].fetch_add(delta, std::memory_order_release);
        }
    }
    events_.push(ControlEvent{0, ControlKind::Knob, static_cast<uint16_t>(index), 0, 1, value, relative, 0});
}
void VirtualBoard::setWheel(Wheel wheelKind, float value) {
    const auto index = wheelKind == Wheel::Pitch ? 0 : 1;
    value = wheelKind == Wheel::Pitch ? std::clamp(value, -1.0f, 1.0f) : clamp01(value);
    wheels_[index].store(value, std::memory_order_release);
    wheelChanged_.fetch_or(static_cast<uint8_t>(1u << index), std::memory_order_release);
}
void VirtualBoard::setButton(ButtonId button, bool down) {
    const auto index = static_cast<uint8_t>(button);
    if (index >= 32)
        return;
    const auto bit = uint32_t{1} << index;
    if (down)
        buttonsHeld_.fetch_or(bit, std::memory_order_release);
    else
        buttonsHeld_.fetch_and(~bit, std::memory_order_release);
}
void VirtualBoard::setPedal(float value) { pedal_.store(clamp01(value), std::memory_order_release); }
bool VirtualBoard::popEvent(ControlEvent &event) { return events_.pop(event); }
float VirtualBoard::fader(int i) const { return i >= 0 && i < kFaderCount ? faders_[i].load() : 0.0f; }
float VirtualBoard::knob(int i) const { return i >= 0 && i < kKnobCount ? knobs_[i].load() : 0.0f; }
int32_t VirtualBoard::takeEncoderDelta(int role) {
    return role >= 0 && role < static_cast<int>(encoderDeltas_.size())
               ? encoderDeltas_[static_cast<size_t>(role)].exchange(0, std::memory_order_acq_rel)
               : 0;
}
int VirtualBoard::masterRaw() const { return static_cast<int>(std::lround(master_.load() * 4096.0f)); }
float VirtualBoard::wheel(Wheel w) const { return wheels_[w == Wheel::Pitch ? 0 : 1].load(); }
bool VirtualBoard::takeWheelValues(int32_t &pitch, int32_t &mod) {
    const auto changed = wheelChanged_.exchange(0, std::memory_order_acq_rel);
    if (changed == 0)
        return false;
    pitch = static_cast<int32_t>(std::lround(wheels_[0].load(std::memory_order_acquire) * 127.0f));
    mod = static_cast<int32_t>(std::lround(wheels_[1].load(std::memory_order_acquire) * 127.0f));
    return true;
}
float VirtualBoard::pedal() const { return pedal_.load(); }
void VirtualBoard::advanceUiTick() {
    auto milliseconds = 33u;
    clockRemainder_ = static_cast<uint8_t>(clockRemainder_ + 10u);
    if (clockRemainder_ >= 30u) {
        clockRemainder_ = static_cast<uint8_t>(clockRemainder_ - 30u);
        ++milliseconds;
    }
    milliseconds_.fetch_add(milliseconds, std::memory_order_release);
}
uint32_t VirtualBoard::timeMs() const { return milliseconds_.load(std::memory_order_acquire); }
uint64_t VirtualBoard::keysHeld() const { return keysHeld_.load(); }
uint64_t VirtualBoard::takeKeyHits() { return keyHits_.exchange(0); }
float VirtualBoard::keyVelocity(int i) const { return i >= 0 && i < kKeyCount ? keyVelocity_[i].load() : 0; }
uint32_t VirtualBoard::padsHeld() const { return padsHeld_.load(); }
uint32_t VirtualBoard::takePadHits() { return padHits_.exchange(0); }
float VirtualBoard::padPressure(int i) const { return i >= 0 && i < kPadCount ? padPressure_[i].load() : 0; }
uint32_t VirtualBoard::buttonsHeld() const { return buttonsHeld_.load(); }
void VirtualBoard::setPadRgb(int i, uint8_t r, uint8_t g, uint8_t b) {
    if (i >= 0 && i < kPadCount)
        leds_.padRgb[i] = (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
}
void VirtualBoard::setDisplayPixel(int x, int y, uint16_t value) {
    if (x >= 0 && x < Framebuffer::kWidth && y >= 0 && y < Framebuffer::kHeight) {
        framebuffer_.pixels[static_cast<size_t>(y * Framebuffer::kWidth + x)] = value;
        ++framebuffer_.writes;
    }
}
void VirtualBoard::fillDisplay(uint16_t value) {
    framebuffer_.pixels.fill(value);
    ++framebuffer_.writes;
}
Framebuffer &VirtualBoard::mutableDisplay() { return framebuffer_; }
LedState &VirtualBoard::mutableLeds() { return leds_; }
const Framebuffer &VirtualBoard::display() const { return framebuffer_; }
const LedState &VirtualBoard::leds() const { return leds_; }

} // namespace cartucho
