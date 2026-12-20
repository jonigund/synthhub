#include "FomniModule.h"
#include "../FirmwareStatics.h"

extern "C" {
void fomni_cartucho_boot(void);
void fomni_cartucho_controls(const cartucho::Fm1Controls *);
void fomni_cartucho_key(int, int);
void fomni_cartucho_pad(int, int);
void fomni_cartucho_fader(int, int);
void fomni_cartucho_master(uint32_t);
void fomni_cartucho_render(float *, float *, uint32_t);
void fomni_cartucho_screen(uint16_t *);
void fomni_cartucho_lights(uint32_t *, uint32_t *, uint32_t *, uint32_t *);
uint32_t fomni_cartucho_generation(void);
uint32_t fomni_cartucho_store_size(void);
void fomni_cartucho_store_import(const void *);
void fomni_cartucho_store_export(void *);
int fomni_cartucho_store_now(void *);
}

namespace cartucho {
namespace {
constexpr Fm1HostApi kApi{fomni_cartucho_boot,         nullptr,
                          fomni_cartucho_controls,     fomni_cartucho_key,
                          fomni_cartucho_pad,          fomni_cartucho_fader,
                          fomni_cartucho_master,       fomni_cartucho_render,
                          fomni_cartucho_screen,       fomni_cartucho_lights,
                          fomni_cartucho_generation,   fomni_cartucho_store_size,
                          fomni_cartucho_store_import, fomni_cartucho_store_export,
                          fomni_cartucho_store_now};
} // namespace

FomniModule::FomniModule() : Fm1HostModule(kApi) {}
FirmwareInfo FomniModule::info() const { return {"fomni", "FoMni", "0.4.1", "GPL-3.0-only", 44100.0}; }
void FomniModule::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    start(board, flash);
}
} // namespace cartucho
