#define BOARD_SMK37 1
extern "C" {
#include "../../third_party/firmwares/erik37/base/include/plat.h"
}
#include "vboard/VirtualBoard.h"
#include "vboard/plat_shim.h"
extern "C" void lcd_fill(uint32_t, uint32_t, uint32_t, uint32_t, uint16_t);
extern "C" void lcd_blit(uint32_t, uint32_t, uint32_t, uint32_t, const uint16_t *);
#include <catch2/catch_test_macros.hpp>

TEST_CASE("plat shim transfers SMK controls and firmware output", "[F2.3]") {
    cartucho::VirtualBoard board;
    vboard_bind(&board);
    board.setKey(9, 0.8f);
    board.setFader(1, 0.5f);
    board.setWheel(cartucho::Wheel::Pitch, -0.25f);
    REQUIRE(plat_keybed() == (uint64_t{1} << 9));
    REQUIRE(plat_keybed_hits() == (uint64_t{1} << 9));
    REQUIRE(plat_keybed_vel(9) == 102);
    REQUIRE(plat_fader(1) == 64);
    int32_t pitch = 0, mod = 0;
    REQUIRE(plat_wheels(&pitch, &mod) == 1);
    REQUIRE(pitch == -32);
    plat_pad_rgb(2, 10, 20, 30);
    plat_pad_lights(1);
    lcd_fill(0, 0, 2, 2, 0xf800);
    REQUIRE(board.leds().padRgb[2] == 0x0a141e);
    REQUIRE(board.leds().padApp);
    REQUIRE(board.display().pixels[0] == 0xf800);
    REQUIRE(board.display().pixels[241] == 0xf800);
    REQUIRE(board.display().writes == 4);
    const uint16_t hostPixels[] = {0xf800, 0x07e0, 0x001f};
    lcd_blit(10, 10, 3, 1, hostPixels);
    REQUIRE(board.display().pixels[10 * 240 + 10] == 0x00f8);
    REQUIRE(board.display().pixels[10 * 240 + 11] == 0xe007);
    REQUIRE(board.display().pixels[10 * 240 + 12] == 0x1f00);
    vboard_bind(nullptr);
}
