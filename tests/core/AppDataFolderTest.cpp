#include "AppDataFolder.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Pasta de dados antiga é renomeada sem perder arquivos", "[MARCA]") {
    const auto base = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("synthhub-" + juce::Uuid().toString());
    REQUIRE(base.getChildFile("Cartucho/flash").createDirectory());
    REQUIRE(base.getChildFile("Cartucho/flash/snoop37.bin").replaceWithText("dados"));

    const auto folder = cartucho::appDataFolder(base);

    CHECK(folder.getFileName() == "SynthHub");
    CHECK(folder.getChildFile("flash/snoop37.bin").loadFileAsString() == "dados");
    CHECK_FALSE(base.getChildFile("Cartucho").exists());
    base.deleteRecursively();
}

TEST_CASE("Sem pasta antiga, usa a pasta SynthHub", "[MARCA]") {
    const auto base = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("synthhub-" + juce::Uuid().toString());
    CHECK(cartucho::appDataFolder(base) == base.getChildFile("SynthHub"));
}
