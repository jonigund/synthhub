#include "firmware/FirmwareRegistry.h"
#include <catch2/catch_test_macros.hpp>

namespace {
void render(cartucho::FirmwareModule &module) {
    float left[1470]{}, right[1470]{};
    module.processBlock(left, right, 1470);
}
} // namespace

TEST_CASE("ZEN-1 persists its upstream project state in flash", "[zen1][persistence]") {
    cartucho::FlashStore flash;
    cartucho::VirtualBoard board;
    auto module = cartucho::FirmwareRegistry::instance().create("zen1");
    REQUIRE(module != nullptr);
    module->init(board, flash);
    board.setButton(cartucho::ButtonId::Save, true);
    render(*module);
    module->tickUi();
    board.setButton(cartucho::ButtonId::Save, false);
    render(*module);
    module->tickUi();
    const auto *saved = flash.data(0xC2000u);
    REQUIRE(saved != nullptr);
    bool nonzero = false;
    for (int i = 0; i < 64; ++i)
        nonzero |= saved[i] != 0 && saved[i] != 0xff;
    REQUIRE(nonzero);
    module.reset();
    cartucho::VirtualBoard recreatedBoard;
    auto recreated = cartucho::FirmwareRegistry::instance().create("zen1");
    REQUIRE(recreated != nullptr);
    recreated->init(recreatedBoard, flash);
    recreated->tickUi();
    REQUIRE(recreatedBoard.display().writes > 0);
}
