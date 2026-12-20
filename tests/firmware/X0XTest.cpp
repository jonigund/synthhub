#include "firmware/FirmwareRegistry.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cstring>

namespace {
void render(cartucho::FirmwareModule &module) {
    float left[1470]{}, right[1470]{};
    module.processBlock(left, right, 1470);
}
} // namespace

TEST_CASE("X0X app project is stored in its FlashStore and reloads", "[x0x][persistence]") {
    cartucho::FlashStore flash;
    cartucho::VirtualBoard firstBoard;
    auto first = cartucho::FirmwareRegistry::instance().create("x0x");
    REQUIRE(first != nullptr);
    first->init(firstBoard, flash);
    first->tickUi();
    firstBoard.setButton(cartucho::ButtonId::Save, true);
    render(*first);
    first->tickUi();
    firstBoard.setButton(cartucho::ButtonId::Save, false);
    render(*first);
    first->tickUi();

    const auto *stored = flash.data(0xC2000u);
    REQUIRE(stored != nullptr);
    uint32_t magic = 0;
    std::memcpy(&magic, stored, sizeof(magic));
    REQUIRE(magic == 0x58305853u);

    cartucho::VirtualBoard secondBoard;
    auto second = cartucho::FirmwareRegistry::instance().create("x0x");
    REQUIRE(second != nullptr);
    second->init(secondBoard, flash);
    second->tickUi();
    REQUIRE(secondBoard.display().writes > 0);
}

TEST_CASE("X0X registers short pad taps between screen updates", "[x0x][controls]") {
    cartucho::FlashStore flash;
    cartucho::VirtualBoard board;
    auto module = cartucho::FirmwareRegistry::instance().create("x0x");
    REQUIRE(module != nullptr);
    module->init(board, flash);
    float left[128]{}, right[128]{};
    const auto run = [&](int blocks) {
        for (int i = 0; i < blocks; ++i) {
            module->processBlock(left, right, 128);
            if (i % 11 == 0)
                module->tickUi();
        }
        module->tickUi();
    };
    run(344);
    const auto before = board.leds().padRgb;
    for (const int pad : {0, 4, 8, 12}) {
        board.setPad(pad, 1.0f);
        run(14); // about 40 ms, a normal quick tap
        board.setPad(pad, 0.0f);
        run(14);
    }
    run(100);
    for (const int pad : {0, 4, 8, 12}) {
        INFO("pad " << pad + 1);
        CHECK(board.leds().padRgb[static_cast<size_t>(pad)] != before[static_cast<size_t>(pad)]);
    }
}
