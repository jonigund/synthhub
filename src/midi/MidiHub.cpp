#include "MidiHub.h"
#include <algorithm>

namespace cartucho {

MidiHub::MidiHub(DeviceProvider provider) : provider_(std::move(provider)) {
    for (std::size_t i = 0; i < queueCapacity; ++i)
        queue_[i].sequence.store(i, std::memory_order_relaxed);
    for (std::size_t i = 0; i < monitorCapacity; ++i)
        monitorQueue_[i].sequence.store(i, std::memory_order_relaxed);
    if (!provider_)
        provider_ = [] {
            const auto devices = juce::MidiInput::getAvailableDevices();
            return DeviceList(devices.begin(), devices.end());
        };
    refreshDevices();
    startTimer(1000);
}

MidiHub::~MidiHub() {
    stopTimer();
    closeInputs();
}

std::vector<MidiHub::Device> MidiHub::devices() const { return devices_; }

void MidiHub::closeInputs() {
    for (auto &input : inputs_) {
        if (input.handle)
            input.handle->stop();
    }
    inputs_.clear();
}

void MidiHub::refreshDevices() {
    const auto available = provider_();
    bool changed = false;
    for (auto &device : devices_) {
        const bool nowConnected = std::any_of(available.begin(), available.end(), [&](const auto &candidate) {
            return candidate.identifier == device.stableId;
        });
        if (device.connected != nowConnected) {
            device.connected = nowConnected;
            changed = true;
        }
    }
    for (const auto &candidate : available) {
        auto found = std::find_if(devices_.begin(), devices_.end(),
                                  [&](const auto &item) { return item.stableId == candidate.identifier; });
        if (found == devices_.end()) {
            devices_.push_back(
                {static_cast<uint16_t>(devices_.size()), candidate.name, candidate.identifier, true});
            changed = true;
        } else {
            found->name = candidate.name;
        }
    }

    const auto disabled = policy_ ? policy_(devices_) : std::set<juce::String>{};
    for (auto &device : devices_) {
        const bool enabled = disabled.count(device.stableId) == 0;
        if (device.enabled != enabled) {
            device.enabled = enabled;
            changed = true;
        }
    }
    for (auto it = inputs_.begin(); it != inputs_.end();) {
        const auto found = std::find_if(available.begin(), available.end(), [&](const auto &candidate) {
            return candidate.identifier == it->stableId;
        });
        if (found == available.end() || disabled.count(it->stableId) > 0) {
            it->handle->stop();
            it = inputs_.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto &candidate : available) {
        const bool opened = std::any_of(inputs_.begin(), inputs_.end(), [&](const auto &input) {
            return input.stableId == candidate.identifier;
        });
        if (opened || disabled.count(candidate.identifier) > 0)
            continue;
        const auto known = std::find_if(devices_.begin(), devices_.end(), [&](const auto &device) {
            return device.stableId == candidate.identifier;
        });
        if (known == devices_.end())
            continue;
        auto callback = std::make_unique<InputCallback>(*this, known->index);
        auto handle = juce::MidiInput::openDevice(candidate.identifier, callback.get());
        if (!handle)
            continue;
        handle->start();
        inputs_.push_back({candidate.identifier, std::move(callback), std::move(handle)});
    }
    if (changed && onDevicesChanged)
        onDevicesChanged();
}

void MidiHub::timerCallback() { refreshDevices(); }

bool MidiHub::enqueue(const RawMidi &event) noexcept {
    auto pos = enqueuePos_.load(std::memory_order_relaxed);
    for (;;) {
        auto &cell = queue_[pos & (queueCapacity - 1)];
        const auto seq = cell.sequence.load(std::memory_order_acquire);
        const auto difference = static_cast<std::intptr_t>(seq) - static_cast<std::intptr_t>(pos);
        if (difference == 0) {
            if (enqueuePos_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                cell.event = event;
                cell.sequence.store(pos + 1, std::memory_order_release);
                return true;
            }
        } else if (difference < 0) {
            return false;
        } else {
            pos = enqueuePos_.load(std::memory_order_relaxed);
        }
    }
}

bool MidiHub::dequeue(RawMidi &event) noexcept {
    auto pos = dequeuePos_.load(std::memory_order_relaxed);
    for (;;) {
        auto &cell = queue_[pos & (queueCapacity - 1)];
        const auto seq = cell.sequence.load(std::memory_order_acquire);
        const auto difference = static_cast<std::intptr_t>(seq) - static_cast<std::intptr_t>(pos + 1);
        if (difference == 0) {
            if (dequeuePos_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                event = cell.event;
                cell.sequence.store(pos + queueCapacity, std::memory_order_release);
                return true;
            }
        } else if (difference < 0) {
            return false;
        } else {
            pos = dequeuePos_.load(std::memory_order_relaxed);
        }
    }
}

bool MidiHub::enqueueMonitor(const RawMidi &event) noexcept {
    auto pos = monitorEnqueuePos_.load(std::memory_order_relaxed);
    for (;;) {
        auto &cell = monitorQueue_[pos & (monitorCapacity - 1)];
        const auto seq = cell.sequence.load(std::memory_order_acquire);
        const auto difference = static_cast<std::intptr_t>(seq) - static_cast<std::intptr_t>(pos);
        if (difference == 0) {
            if (monitorEnqueuePos_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                cell.event = event;
                cell.sequence.store(pos + 1, std::memory_order_release);
                return true;
            }
        } else if (difference < 0) {
            return false;
        } else {
            pos = monitorEnqueuePos_.load(std::memory_order_relaxed);
        }
    }
}

bool MidiHub::dequeueMonitor(RawMidi &event) noexcept {
    auto pos = monitorDequeuePos_.load(std::memory_order_relaxed);
    for (;;) {
        auto &cell = monitorQueue_[pos & (monitorCapacity - 1)];
        const auto seq = cell.sequence.load(std::memory_order_acquire);
        const auto difference = static_cast<std::intptr_t>(seq) - static_cast<std::intptr_t>(pos + 1);
        if (difference == 0) {
            if (monitorDequeuePos_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                event = cell.event;
                cell.sequence.store(pos + monitorCapacity, std::memory_order_release);
                return true;
            }
        } else if (difference < 0) {
            return false;
        } else {
            pos = monitorDequeuePos_.load(std::memory_order_relaxed);
        }
    }
}

// [audio-thread]
int MidiHub::drain(RawMidi *out, int maxEvents) noexcept {
    if (out == nullptr || maxEvents <= 0)
        return 0;
    int count = 0;
    while (count < maxEvents && dequeue(out[count]))
        ++count;
    return count;
}

// [audio-thread]
int MidiHub::drainMonitor(RawMidi *out, int maxEvents) noexcept {
    if (out == nullptr || maxEvents <= 0)
        return 0;
    int count = 0;
    while (count < maxEvents && dequeueMonitor(out[count]))
        ++count;
    return count;
}

// [audio-thread]
void MidiHub::InputCallback::handleIncomingMidiMessage(juce::MidiInput *, const juce::MidiMessage &message) {
    owner_.handleIncoming(index_, message);
}

void MidiHub::handleIncoming(uint16_t device, const juce::MidiMessage &message) {
    if (message.getRawDataSize() < 1 || message.getRawDataSize() > 3)
        return;
    RawMidi raw;
    raw.device = device;
    const auto bytes = message.getRawData();
    raw.size = static_cast<uint8_t>(juce::jmin(3, message.getRawDataSize()));
    for (int i = 0; i < raw.size; ++i)
        raw.bytes[static_cast<std::size_t>(i)] = bytes[i];
    raw.timestamp = message.getTimeStamp();
    enqueue(raw);
    enqueueMonitor(raw);
}

} // namespace cartucho
