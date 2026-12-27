#include "ui/AboutScreen.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Sobre inclui somente créditos dos firmwares distribuídos", "[ui][about]") {
    const auto &entries = cartucho::ui::aboutEntries();
    const auto hasFirmware = [&entries](const juce::String &name) {
        return std::any_of(entries.begin(), entries.end(), [&name](const auto &entry) {
            return entry.title == name && entry.version.isNotEmpty() && entry.license.isNotEmpty() &&
                   entry.credits.isNotEmpty();
        });
    };
    for (const auto &name : {"Snoop37", "X0X", "ZEN-1", "SMKSYNTH", "Skiff", "FMini-1", "OberVave", "S1VAVE",
                             "FoMni", "Jr-106", "Atelier", "JUCE", "Monocypher"})
        CHECK(hasFirmware(name));
    CHECK_FALSE(hasFirmware("Erik37")); // saiu do projeto
    CHECK(cartucho::ui::aboutSourceUrl().startsWith("https://"));
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
    CHECK(hasFirmware("SMKTRON"));
    CHECK(hasFirmware("FMEL-1"));
#else
    CHECK_FALSE(hasFirmware("SMKTRON"));
    CHECK_FALSE(hasFirmware("FMEL-1"));
#endif
}
