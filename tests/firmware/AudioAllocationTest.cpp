#include "firmware/FirmwareRegistry.h"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <new>

namespace {
thread_local bool countAllocations = false;
thread_local std::size_t allocationCount = 0;
} // namespace

void *operator new(std::size_t size) {
    if (countAllocations)
        ++allocationCount;
    if (void *memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc();
}
void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete[](void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void *memory, std::size_t) noexcept { std::free(memory); }

TEST_CASE("Audio module render path performs no C++ allocations", "[audio-quality][allocations]") {
#if defined(SYNTHHUB_INCLUDE_NONCOMMERCIAL) && SYNTHHUB_INCLUDE_NONCOMMERCIAL
    constexpr std::array<const char *, 14> ids{{"atelier", "erik37", "fmel1", "fmini1", "fomni", "jr106",
                                                "obervave", "s1vave", "skiff", "smksynth", "smktron",
                                                "snoop37", "x0x", "zen1"}};
#else
    constexpr std::array<const char *, 12> ids{{"atelier", "erik37", "fmini1", "fomni", "jr106", "obervave",
                                                "s1vave", "skiff", "smksynth", "snoop37", "x0x", "zen1"}};
#endif
    for (const char *id : ids) {
        DYNAMIC_SECTION(id) {
            auto module = cartucho::FirmwareRegistry::instance().create(id);
            REQUIRE(module != nullptr);
            cartucho::VirtualBoard board;
            cartucho::FlashStore flash;
            module->init(board, flash);
            if (std::string_view(id) == "x0x") {
                for (int part = 0; part < 2; ++part) {
                    board.setKnob(6, 1.0f, true);
                    module->tickUi();
                }
                board.setButton(cartucho::ButtonId::Rec, true);
                module->tickUi();
            }
            std::array<float, 128> left{}, right{};
            for (int warmup = 0; warmup < 4; ++warmup)
                module->processBlock(left.data(), right.data(), static_cast<int>(left.size()));
            allocationCount = 0;
            countAllocations = true;
            for (int block = 0; block < 64; ++block)
                module->processBlock(left.data(), right.data(), static_cast<int>(left.size()));
            countAllocations = false;
            INFO("firmware=" << id << " allocations=" << allocationCount);
            REQUIRE(allocationCount == 0);
        }
    }
}
