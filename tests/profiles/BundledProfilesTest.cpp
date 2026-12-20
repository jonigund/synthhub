#include <catch2/catch_test_macros.hpp>

#include "midi/RawMidi.h"
#include "profiles/ProfileLoader.h"
#include "profiles/ProfileMapper.h"

#include <juce_core/juce_core.h>

using namespace cartucho;

// Cada mensagem gravada do SMK-37 real (tests/fixtures/midi/smk37.txt) vira o controle certo no perfil
// embutido.
TEST_CASE("perfil do SMK-37 reconhece as mensagens gravadas do aparelho real", "[F4.2][MIDI]") {
    const auto root = juce::File(CARTUCHO_SOURCE_DIR);
    Profile profile;
    REQUIRE(
        ProfileLoader::loadFile(root.getChildFile("assets/profiles/m-vave-smk37-pro.json"), profile).wasOk());
    ProfileMapper mapper(profile, 3);
    juce::StringArray lines;
    lines.addLines(root.getChildFile("tests/fixtures/midi/smk37.txt").loadFileAsString());
    int checked = 0;
    for (const auto &line : lines) {
        if (line.startsWith("#") || line.trim().isEmpty())
            continue;
        const auto parts = juce::StringArray::fromTokens(line, " ", "");
        REQUIRE(parts.size() == 4);
        const auto type = parts[0];
        const int channel = parts[1].getIntValue();
        const int a = parts[2].getIntValue();
        const int b = parts[3].getIntValue();
        RawMidi raw;
        raw.device = 3;
        raw.size = 3;
        if (type == "on")
            raw.bytes = {static_cast<uint8_t>(0x90 | (channel - 1)), static_cast<uint8_t>(a),
                         static_cast<uint8_t>(b)};
        else if (type == "cc")
            raw.bytes = {static_cast<uint8_t>(0xb0 | (channel - 1)), static_cast<uint8_t>(a),
                         static_cast<uint8_t>(b)};
        else
            raw.bytes = {static_cast<uint8_t>(0xe0 | (channel - 1)), static_cast<uint8_t>(a & 0x7f),
                         static_cast<uint8_t>((a >> 7) & 0x7f)};
        ControlEvent event{};
        const bool mapped = mapper.map(raw, event);
        INFO(line);
        if (type == "on" && channel == 2) { // botões internos sem função MIDI documentada: ignorados
            CHECK_FALSE(mapped);
            continue;
        }
        REQUIRE(mapped);
        CHECK(event.device == 3);
        if (type == "on" && channel == 1) {
            CHECK(event.kind == ControlKind::Key);
            CHECK(event.index == a - 48);
        } else if (type == "on") {
            CHECK(channel == 10);
            CHECK(event.kind == ControlKind::Pad);
            // Blocos de 4 como no aparelho: P1-P4 = 40-43, P5-P8 = 36-39, P9-P12 = 48-51, P13-P16 = 44-47.
            const int block = (a - 36) / 4; // 0: 36-39, 1: 40-43, 2: 44-47, 3: 48-51
            constexpr int firstPad[4]{4, 0, 12, 8};
            CHECK(event.index == firstPad[block] + (a - 36) % 4);
        } else if (type == "cc" && channel == 1) {
            CHECK(event.kind == ControlKind::Fader);
            CHECK(event.index == a - 64);
        } else if (type == "cc" && channel == 6) {
            CHECK(event.kind == ControlKind::Knob);
            CHECK(event.index == a - 48);
        } else if (type == "cc") {
            CHECK(event.kind == ControlKind::ModWheel);
        } else {
            CHECK(event.kind == ControlKind::PitchWheel);
        }
        ++checked;
    }
    CHECK(checked > 60);
}
