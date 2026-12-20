#pragma once

#include <array>
#include <cstdint>

namespace cartucho {

struct LedState {
    std::array<uint32_t, 16> padRgb{};
    uint32_t buttons = 0;
    uint32_t keys = 0;
    uint32_t dimButtons = 0;
    uint32_t dimKeys = 0;
    uint32_t smkButtons = 0;
    bool padApp = false;
    bool glow = true;
    bool playRed = false;
};

} // namespace cartucho
