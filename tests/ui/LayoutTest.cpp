#include "../../src/ui/Layout.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Layout escolhe breakpoint celular e desktop", "[F10.4]") {
    REQUIRE(cartucho::ui::Layout::isMobile(390));
    REQUIRE(cartucho::ui::Layout::modeForWidth(699) == cartucho::ui::LayoutMode::Mobile);
    REQUIRE(cartucho::ui::Layout::modeForWidth(700) == cartucho::ui::LayoutMode::Desktop);
    REQUIRE_FALSE(cartucho::ui::Layout::isMobile(1440));
}

TEST_CASE("Layout trata tamanho ainda não medido como desktop em contexto não touch", "[F10.4]") {
    const auto expected = cartucho::ui::Layout::isTouchDevice() ? cartucho::ui::FormFactor::CompactPortrait
                                                                : cartucho::ui::FormFactor::Desktop;
    CHECK(cartucho::ui::Layout::formFactorFor(0, 0) == expected);
}
