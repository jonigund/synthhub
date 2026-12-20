#pragma once

#include "RawMidi.h"
#include <array>
#include <atomic>
#include <functional>
#include <juce_audio_devices/juce_audio_devices.h>
#include <memory>
#include <set>
#include <vector>

namespace cartucho {

class MidiHub final : private juce::Timer {
  public:
    struct Device {
        uint16_t index;
        juce::String name;
        juce::String stableId;
        bool connected;
        bool enabled = true; // false: a porta fica fechada, livre para outros programas
    };
    using DeviceList = std::vector<juce::MidiDeviceInfo>;
    using DeviceProvider = std::function<DeviceList()>;

    explicit MidiHub(DeviceProvider provider = {});
    ~MidiHub() override;
    MidiHub(const MidiHub &) = delete;
    MidiHub &operator=(const MidiHub &) = delete;
    std::vector<Device> devices() const;
    std::function<void()> onDevicesChanged;
    // Decide, a cada atualização, quais portas o app NÃO abre (identificadores estáveis). Roda na thread de
    // mensagens, antes de abrir as entradas.
    using DisabledPolicy = std::function<std::set<juce::String>(const std::vector<Device> &)>;
    void setDisabledPolicy(DisabledPolicy policy) { policy_ = std::move(policy); }
    int drain(RawMidi *out, int maxEvents) noexcept;
    int drainMonitor(RawMidi *out, int maxEvents) noexcept;
    void refreshDevices();

  private:
    class InputCallback final : public juce::MidiInputCallback {
      public:
        InputCallback(MidiHub &owner, uint16_t index) : owner_(owner), index_(index) {}
        void handleIncomingMidiMessage(juce::MidiInput *, const juce::MidiMessage &) override;

      private:
        MidiHub &owner_;
        uint16_t index_;
    };
    void handleIncoming(uint16_t device, const juce::MidiMessage &message);
    struct QueueCell {
        std::atomic<std::size_t> sequence{0};
        RawMidi event{};
    };
    static constexpr std::size_t queueCapacity = 4096;
    void timerCallback() override;
    bool enqueue(const RawMidi &) noexcept;
    bool dequeue(RawMidi &) noexcept;
    bool enqueueMonitor(const RawMidi &) noexcept;
    bool dequeueMonitor(RawMidi &) noexcept;
    void closeInputs();
    DeviceProvider provider_;
    DisabledPolicy policy_;
    std::vector<Device> devices_;
    struct Input {
        juce::String stableId;
        std::unique_ptr<InputCallback> callback;
        std::unique_ptr<juce::MidiInput> handle;
    };
    std::vector<Input> inputs_;
    std::array<QueueCell, queueCapacity> queue_{};
    static constexpr std::size_t monitorCapacity = 4096;
    std::array<QueueCell, monitorCapacity> monitorQueue_{};
    std::atomic<std::size_t> enqueuePos_{0};
    std::atomic<std::size_t> dequeuePos_{0};
    std::atomic<std::size_t> monitorEnqueuePos_{0};
    std::atomic<std::size_t> monitorDequeuePos_{0};
};

} // namespace cartucho
