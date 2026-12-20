#include <MidiHub.h>
#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <thread>
#include <vector>
#if JUCE_WINDOWS
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

namespace {
juce::String nextTestMidiName() {
    static std::atomic<uint32_t> counter{0};
    return "Cartucho test output " + juce::String(static_cast<int64_t>(getpid())) + "-" +
           juce::String(static_cast<int>(counter.fetch_add(1, std::memory_order_relaxed)));
}
} // namespace

TEST_CASE("MidiHub retains stable indices and notifies device changes", "[F1.4]") {
    cartucho::MidiHub::DeviceList available;
    int notifications = 0;
    cartucho::MidiHub hub([&] { return available; });
    hub.onDevicesChanged = [&] { ++notifications; };

    available.push_back({"Virtual MIDI", "virtual-id"});
    hub.refreshDevices();
    REQUIRE(notifications == 1);
    const auto original = hub.devices().front().index;
    REQUIRE(hub.devices().front().connected);

    available.clear();
    hub.refreshDevices();
    REQUIRE(notifications == 2);
    REQUIRE_FALSE(hub.devices().front().connected);

    available.push_back({"Virtual MIDI", "virtual-id"});
    hub.refreshDevices();
    REQUIRE(notifications == 3);
    REQUIRE(hub.devices().front().index == original);
}

TEST_CASE("MidiHub receives ordered MIDI messages from another thread", "[F1.2]") {
    const auto name = nextTestMidiName();
    auto output = juce::MidiOutput::createNewDevice(name);
    if (!output)
        SKIP("JUCE MIDI virtual devices are unavailable on this system");

    cartucho::MidiHub hub;
    uint16_t deviceIndex = 0;
    bool foundDevice = false;
    for (int attempt = 0; attempt < 30 && !foundDevice; ++attempt) {
        const auto devices = hub.devices();
        const auto found = std::find_if(devices.begin(), devices.end(), [&](const auto &device) {
            return device.name == name && device.connected;
        });
        if (found != devices.end()) {
            deviceIndex = found->index;
            foundDevice = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    REQUIRE(foundDevice);
    std::thread sender([&] {
        for (int i = 0; i < 1000; ++i) {
            juce::MidiMessage message = juce::MidiMessage::controllerEvent(1, i % 128, i % 128);
            output->sendMessageNow(message);
        }
    });
    sender.join();

    std::array<cartucho::RawMidi, 1000> received{};
    std::array<cartucho::RawMidi, 128> batch{};
    int total = 0;
    for (int attempt = 0; attempt < 400 && total < 1000; ++attempt) {
        const int count = hub.drain(batch.data(), static_cast<int>(batch.size()));
        for (int i = 0; i < count && total < 1000; ++i)
            if (batch[static_cast<size_t>(i)].device == deviceIndex)
                received[static_cast<size_t>(total++)] = batch[static_cast<size_t>(i)];
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    REQUIRE(total == 1000);
    for (int i = 0; i < 1000; ++i) {
        REQUIRE(received[static_cast<std::size_t>(i)].bytes[0] == 0xB0);
        REQUIRE(received[static_cast<std::size_t>(i)].bytes[1] == i % 128);
        REQUIRE(received[static_cast<std::size_t>(i)].bytes[2] == i % 128);
    }
}

TEST_CASE("MidiHub assigns separate indices to virtual MIDI devices", "[F1.2]") {
    auto first = juce::MidiOutput::createNewDevice("Cartucho virtual one");
    auto second = juce::MidiOutput::createNewDevice("Cartucho virtual two");
    if (!first || !second)
        SKIP("ALSA sequencer virtual MIDI devices are unavailable");
    cartucho::MidiHub hub;
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const auto devices = hub.devices();
    REQUIRE(std::any_of(devices.begin(), devices.end(),
                        [&](const auto &device) { return device.name == "Cartucho virtual one"; }));
    REQUIRE(std::any_of(devices.begin(), devices.end(),
                        [&](const auto &device) { return device.name == "Cartucho virtual two"; }));
    const auto one = std::find_if(devices.begin(), devices.end(),
                                  [&](const auto &device) { return device.name == "Cartucho virtual one"; });
    const auto two = std::find_if(devices.begin(), devices.end(),
                                  [&](const auto &device) { return device.name == "Cartucho virtual two"; });
    REQUIRE(one->index != two->index);
}
