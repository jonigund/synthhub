#pragma once
// O código C dos firmwares guarda tudo em variáveis globais e foi escrito para ligar uma vez só. Aqui cada
// firmware liga muitas vezes no mesmo processo; chamar resetFirmwareStatics() no começo de init() devolve a
// memória dele ao estado de fábrica, como tirar da tomada. Só para incluir no *Module.cpp de um firmware em
// C; a separação da memória por firmware é feita em cmake/FirmwareStatics.cmake.
#include <cstring>
#include <vector>

#if defined(CARTUCHO_STATICS_ID)
#define CARTUCHO_STATICS_CAT2(a, b) a##b
#define CARTUCHO_STATICS_CAT(a, b) CARTUCHO_STATICS_CAT2(a, b)
#define CARTUCHO_STATICS_STR2(a) #a
#define CARTUCHO_STATICS_STR(a) CARTUCHO_STATICS_STR2(a)
#if defined(__APPLE__)
#define CARTUCHO_STATICS_APPLE_start "section$start"
#define CARTUCHO_STATICS_APPLE_stop "section$end"
#define CARTUCHO_STATICS_EDGE(edge, kind)                                                                    \
    extern "C" char CARTUCHO_STATICS_CAT(cartucho_##edge##_##kind, CARTUCHO_STATICS_ID)[] __asm(             \
        CARTUCHO_STATICS_APPLE_##edge "$__DATA$" #kind CARTUCHO_STATICS_STR(CARTUCHO_STATICS_ID));
#define CARTUCHO_STATICS_SYMBOL(edge, kind)                                                                  \
    CARTUCHO_STATICS_CAT(cartucho_##edge##_##kind, CARTUCHO_STATICS_ID)
#else
#define CARTUCHO_STATICS_EDGE(edge, kind)                                                                    \
    extern "C" __attribute__((weak, visibility("hidden"))) char CARTUCHO_STATICS_CAT(__##edge##_##kind,      \
                                                                                     CARTUCHO_STATICS_ID)[];
#define CARTUCHO_STATICS_SYMBOL(edge, kind) CARTUCHO_STATICS_CAT(__##edge##_##kind, CARTUCHO_STATICS_ID)
#endif
CARTUCHO_STATICS_EDGE(start, fwd_)
CARTUCHO_STATICS_EDGE(stop, fwd_)
CARTUCHO_STATICS_EDGE(start, fwb_)
CARTUCHO_STATICS_EDGE(stop, fwb_)
namespace {
// Fora da thread de áudio e só com o firmware desligado.
inline void resetFirmwareStatics() {
    char *const data = CARTUCHO_STATICS_SYMBOL(start, fwd_), *const dataEnd =
                                                                 CARTUCHO_STATICS_SYMBOL(stop, fwd_);
    char *const zero = CARTUCHO_STATICS_SYMBOL(start, fwb_), *const zeroEnd =
                                                                 CARTUCHO_STATICS_SYMBOL(stop, fwb_);
    static const std::vector<char> factory(data, dataEnd); // a primeira chamada vem antes de qualquer uso
    if (!factory.empty())
        std::memcpy(data, factory.data(), factory.size());
    if (zero != zeroEnd)
        std::memset(zero, 0, static_cast<size_t>(zeroEnd - zero));
}
} // namespace
#else
namespace {
inline void resetFirmwareStatics() {}
} // namespace
#endif
