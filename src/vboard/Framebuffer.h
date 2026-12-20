#pragma once

#include <array>
#include <cstdint>

namespace cartucho {

struct Framebuffer {
    static constexpr int kWidth = 240;
    static constexpr int kHeight = 240;
    std::array<uint16_t, kWidth * kHeight> pixels{};
    uint64_t writes = 0;
};

} // namespace cartucho
