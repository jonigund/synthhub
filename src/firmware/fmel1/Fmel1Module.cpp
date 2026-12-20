#include "Fmel1Module.h"
#include "../FirmwareStatics.h"

extern "C" {
void fmel1_cartucho_boot(void);
void fmel1_cartucho_controls(const cartucho::Fm1Controls *);
void fmel1_cartucho_key(int, int);
void fmel1_cartucho_pad(int, int);
void fmel1_cartucho_fader(int, int);
void fmel1_cartucho_master(uint32_t);
void fmel1_cartucho_render(float *, float *, uint32_t);
void fmel1_cartucho_screen(uint16_t *);
void fmel1_cartucho_lights(uint32_t *, uint32_t *, uint32_t *, uint32_t *);
uint32_t fmel1_cartucho_generation(void);
uint32_t fmel1_cartucho_store_size(void);
void fmel1_cartucho_store_import(const void *);
void fmel1_cartucho_store_export(void *);
int fmel1_cartucho_store_now(void *);
}

namespace cartucho {
namespace {
constexpr Fm1HostApi kApi{fmel1_cartucho_boot,         nullptr,
                          fmel1_cartucho_controls,     fmel1_cartucho_key,
                          fmel1_cartucho_pad,          fmel1_cartucho_fader,
                          fmel1_cartucho_master,       fmel1_cartucho_render,
                          fmel1_cartucho_screen,       fmel1_cartucho_lights,
                          fmel1_cartucho_generation,   fmel1_cartucho_store_size,
                          fmel1_cartucho_store_import, fmel1_cartucho_store_export,
                          fmel1_cartucho_store_now};
} // namespace

Fmel1Module::Fmel1Module() : Fm1HostModule(kApi) {}
FirmwareInfo Fmel1Module::info() const {
    return {"fmel1", "FMEL-1", "1.3",
            juce::String::fromUTF8("GPL-3.0-only \xc2\xb7 TESTE: uso n\xc3\xa3o comercial"), 44100.0};
}
void Fmel1Module::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    start(board, flash);
}
} // namespace cartucho
