#include "../../src/firmware/FlashStore.h"

#include <array>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("FlashStore persiste objetos e metadados em arquivo após reinicializar", "[F3.4]") {
    const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("cartucho-flash-test")
                          .getChildFile(juce::Uuid().toString());
    const auto image = root.getChildFile("snoop37.bin");
    std::array<uint8_t, 8> expected{2, 4, 6, 8, 10, 12, 14, 16};
    {
        cartucho::FlashStore fresh(image);
        const uint8_t byte = 1;
        REQUIRE(fresh.erase(0xFFFFF000u) == -1);
        REQUIRE(fresh.write(0xFFFFFFFFu, &byte, 1) == -1);
        REQUIRE(fresh.erase(0xC2000) == 0);
        const std::array<uint8_t, 4> raw{99, 98, 97, 96};
        REQUIRE(fresh.write(0xC2000, raw.data(), raw.size()) == 0);
        REQUIRE(fresh.save(2, expected.data(), expected.size()) == 0);
    }
    REQUIRE(image.existsAsFile());
    REQUIRE(image.getSize() == static_cast<juce::int64>(cartucho::FlashStore::kCapacity));
    {
        cartucho::FlashStore restarted(image);
        std::array<uint8_t, 8> actual{};
        REQUIRE(restarted.load(2, actual.data(), actual.size()) == static_cast<int>(actual.size()));
        REQUIRE(actual == expected);
        REQUIRE(restarted.data(0xC2000) != nullptr);
        REQUIRE(restarted.data(0x9D000) == nullptr);
        REQUIRE(restarted.data(0xC2000)[0] == 99);
    }
    image.deleteFile();
    root.deleteRecursively();
}
