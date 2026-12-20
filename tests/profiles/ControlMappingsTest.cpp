#include "profiles/ControlMappings.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>

namespace {
cartucho::RawMidi msg(uint8_t status, uint8_t a, uint8_t b = 0, uint8_t size = 3, uint16_t device = 2) {
    cartucho::RawMidi raw;
    raw.device = device;
    raw.bytes = {status, a, b};
    raw.size = size;
    return raw;
}
} // namespace

TEST_CASE("Aprendizado de painel aceita todas as famílias MIDI de canal", "[profiles][learn]") {
    using namespace cartucho;
    const std::array<RawMidi, 6> messages{msg(0x92, 60, 100), msg(0x82, 60, 0),    msg(0xb2, 7, 50),
                                          msg(0xc2, 3, 0, 2), msg(0xd2, 70, 0, 2), msg(0xe2, 0, 64)};
    for (const auto &raw : messages) {
        ControlMappings mappings;
        REQUIRE(mappings.learn("target", ControlKind::Button, 3, raw));
        std::array<uint8_t, ControlMappings::kMaxMappings> prev{};
        std::array<bool, ControlMappings::kMaxMappings> hasPrev{};
        ControlEvent out{};
        CHECK(mappings.map(raw, out, prev, hasPrev));
        CHECK(out.kind == ControlKind::Button);
        CHECK(out.index == 3);
        CHECK(out.device == raw.device);
        CHECK(out.channel == 3);
    }
}

TEST_CASE("Knobs aprendidos convertem CC absoluto e relativo", "[profiles][learn]") {
    using namespace cartucho;
    SECTION("absoluto produz deltas") {
        ControlMappings mappings;
        REQUIRE(mappings.learn("knob:0", ControlKind::Knob, 0, msg(0xb0, 10, 40)));
        std::array<uint8_t, ControlMappings::kMaxMappings> prev{};
        std::array<bool, ControlMappings::kMaxMappings> hasPrev{};
        ControlEvent out{};
        REQUIRE(mappings.map(msg(0xb0, 10, 40), out, prev, hasPrev));
        CHECK(out.relative);
        CHECK(out.value == 0.0f);
        REQUIRE(mappings.map(msg(0xb0, 10, 60), out, prev, hasPrev));
        CHECK(std::abs(out.value - 20.0f / 127.0f) < 0.00001f);
    }
    SECTION("relativo duas complementos") {
        ControlMappings mappings;
        REQUIRE(mappings.learn("knob:1", ControlKind::Knob, 1, msg(0xb0, 11, 1)));
        std::array<uint8_t, ControlMappings::kMaxMappings> prev{};
        std::array<bool, ControlMappings::kMaxMappings> hasPrev{};
        ControlEvent out{};
        REQUIRE(mappings.map(msg(0xb0, 11, 127), out, prev, hasPrev));
        CHECK(out.value == -1.0f);
        CHECK(out.relative);
    }
    SECTION("relativo offset binário") {
        ControlMappings mappings;
        REQUIRE(mappings.learn("knob:2", ControlKind::Knob, 2, msg(0xb0, 12, 63)));
        std::array<uint8_t, ControlMappings::kMaxMappings> prev{};
        std::array<bool, ControlMappings::kMaxMappings> hasPrev{};
        ControlEvent out{};
        REQUIRE(mappings.map(msg(0xb0, 12, 65), out, prev, hasPrev));
        CHECK(out.value == 1.0f);
    }
}

TEST_CASE("Mapeamentos são específicos do dispositivo, esquecidos e persistidos", "[profiles][learn]") {
    using namespace cartucho;
    auto folder = juce::File::createTempFile("cartucho-midi-map");
    REQUIRE(folder.createDirectory());
    auto file = folder.getChildFile("device.json");
    ControlMappings mappings;
    REQUIRE(mappings.learn("button:2", ControlKind::Button, 2, msg(0x90, 42, 100, 3, 4)));
    REQUIRE(mappings.save(file, "controller-four").wasOk());
    ControlMappings loaded;
    REQUIRE(ControlMappings::load(file, "controller-four", loaded).wasOk());
    CHECK(loaded.contains("button:2"));
    CHECK(ControlMappings::load(file, "other-controller", loaded).failed());
    std::array<uint8_t, ControlMappings::kMaxMappings> prev{};
    std::array<bool, ControlMappings::kMaxMappings> hasPrev{};
    ControlEvent out{};
    REQUIRE(loaded.map(msg(0x90, 42, 100, 3, 4), out, prev, hasPrev));
    CHECK(out.value == 1.0f);
    CHECK(loaded.forget("button:2"));
    CHECK_FALSE(loaded.contains("button:2"));
    folder.deleteRecursively();
}
