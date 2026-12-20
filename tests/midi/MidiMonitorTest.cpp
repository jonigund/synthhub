#include <MonitorModel.h>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("MIDI monitor keeps 200 recent decoded messages", "[F1.3]") {
    cartucho::MonitorModel monitor;
    const std::vector<juce::String> devices{"Teclado de teste"};
    for (int i = 0; i < 205; ++i) {
        cartucho::RawMidi message;
        message.device = 0;
        message.bytes = {0xb0, static_cast<uint8_t>(i % 128), static_cast<uint8_t>((i + 1) % 128)};
        message.size = 3;
        monitor.append(message, devices);
    }
    REQUIRE(monitor.rows().size() == 200);
    const auto &first = monitor.rows().front();
    REQUIRE(first.device == "Teclado de teste");
    REQUIRE(first.type == "CC");
    REQUIRE(first.channel == 1);
    REQUIRE(first.number == 5);
    REQUIRE(first.value == "6");
}
