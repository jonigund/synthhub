#pragma once

#include "../core/ControlEvent.h"
#include "Framebuffer.h"
#include "LedState.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace cartucho {

enum class Wheel { Pitch, Mod };
enum class ButtonId : uint8_t {
    Fx,
    Select,
    Env,
    Lfo,
    Edit,
    Glo,
    Home,
    Save,
    Arp,
    Seq,
    Play,
    Rec,
    OctDown,
    OctUp,
    KnobBank,
    FaderBank,
    Left,
    Right
};

class VirtualBoard {
  public:
    static constexpr int kKeyCount = 37;
    static constexpr int kPadCount = 16;
    static constexpr int kFaderCount = 4;
    static constexpr int kKnobCount = 8;

    VirtualBoard();
    void setKey(int key, float velocity);
    void setPad(int pad, float pressure);
    void setFader(int fader, float value);
    void setKnob(int knob, float valueOrDelta, bool relative);
    void setWheel(Wheel wheel, float value);
    void setButton(ButtonId button, bool down);
    void setPedal(float value);
    bool popEvent(ControlEvent &event);
    float fader(int index) const;
    float knob(int index) const;
    int32_t takeEncoderDelta(int role);
    int masterRaw() const;
    float wheel(Wheel wheel) const;
    bool takeWheelValues(int32_t &pitch, int32_t &mod);
    float pedal() const;
    void advanceUiTick();
    uint32_t timeMs() const;
    uint64_t keysHeld() const;
    uint64_t takeKeyHits();
    float keyVelocity(int key) const;
    uint32_t padsHeld() const;
    uint32_t takePadHits();
    float padPressure(int pad) const;
    uint32_t buttonsHeld() const;
    void setPadRgb(int pad, uint8_t r, uint8_t g, uint8_t b);
    void setDisplayPixel(int x, int y, uint16_t rgb565);
    void fillDisplay(uint16_t rgb565);
    Framebuffer &mutableDisplay();
    LedState &mutableLeds();
    const Framebuffer &display() const;
    const LedState &leds() const;

  private:
    static constexpr uint32_t kQueueSize = 256;
    struct EventQueue {
        std::array<ControlEvent, kQueueSize> entries{};
        std::atomic<uint32_t> write{0}, read{0};
        bool push(const ControlEvent &event);
        bool pop(ControlEvent &event);
    };
    void emit(ControlKind kind, uint16_t index, uint8_t note, float value);
    EventQueue events_;
    std::array<std::atomic<float>, kFaderCount> faders_{};
    std::array<std::atomic<float>, kKnobCount> knobs_{};
    std::array<std::atomic<int32_t>, 7> encoderDeltas_{};
    std::array<std::atomic<float>, 2> wheels_{};
    std::atomic<uint8_t> wheelChanged_{0};
    std::atomic<float> pedal_{0.0f};
    std::atomic<float> master_{1.0f};
    std::atomic<uint32_t> milliseconds_{0};
    uint8_t clockRemainder_ = 0;
    std::array<std::atomic<float>, kKeyCount> keyVelocity_{};
    std::array<std::atomic<float>, kPadCount> padPressure_{};
    std::atomic<uint64_t> keysHeld_{0}, keyHits_{0};
    std::atomic<uint32_t> padsHeld_{0}, padHits_{0}, buttonsHeld_{0};
    Framebuffer framebuffer_;
    LedState leds_;
};

} // namespace cartucho
