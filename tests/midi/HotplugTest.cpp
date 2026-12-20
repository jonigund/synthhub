#include <MidiHub.h>
#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <thread>

namespace {
bool waitFor(const std::function<bool()> &predicate) {
    for (int attempt = 0; attempt < 180; ++attempt) {
        if (predicate())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return predicate();
}
} // namespace

TEST_CASE("MidiHub detects virtual MIDI device creation and removal", "[F1.4]") {
    cartucho::MidiHub hub;
    std::atomic<int> changes{0};
    hub.onDevicesChanged = [&] { changes.fetch_add(1, std::memory_order_relaxed); };

    auto output = juce::MidiOutput::createNewDevice("Cartucho hotplug test");
    if (!output)
        SKIP("ALSA sequencer virtual MIDI devices are unavailable");
    REQUIRE(waitFor([&] {
        hub.refreshDevices();
        return changes.load(std::memory_order_relaxed) >= 1;
    }));
    const auto found = hub.devices();
    const auto device = std::find_if(found.begin(), found.end(),
                                     [](const auto &item) { return item.name == "Cartucho hotplug test"; });
    REQUIRE(device != found.end());
    const auto stableId = device->stableId;
    const auto index = device->index;

    output.reset();
    REQUIRE(waitFor([&] {
        hub.refreshDevices();
        return changes.load(std::memory_order_relaxed) >= 2;
    }));
    const auto disconnected = hub.devices();
    const auto gone = std::find_if(disconnected.begin(), disconnected.end(),
                                   [&](const auto &item) { return item.stableId == stableId; });
    REQUIRE(gone != disconnected.end());
    REQUIRE_FALSE(gone->connected);
    REQUIRE(gone->index == index);
}
