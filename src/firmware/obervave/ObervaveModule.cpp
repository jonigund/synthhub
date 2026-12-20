#include "ObervaveModule.h"
#include "../FirmwareStatics.h"

extern "C" {
void obervave_cartucho_boot(void);
void obervave_cartucho_step(void);
void obervave_cartucho_controls(const cartucho::Fm1Controls *);
void obervave_cartucho_key(int, int);
void obervave_cartucho_pad(int, int);
void obervave_cartucho_fader(int, int);
void obervave_cartucho_master(uint32_t);
void obervave_cartucho_render(float *, float *, uint32_t);
void obervave_cartucho_screen(uint16_t *);
void obervave_cartucho_lights(uint32_t *, uint32_t *, uint32_t *, uint32_t *);
uint32_t obervave_cartucho_generation(void);
uint32_t obervave_cartucho_store_size(void);
void obervave_cartucho_store_import(const void *);
void obervave_cartucho_store_export(void *);
int obervave_cartucho_store_now(void *);
}

namespace cartucho {
namespace {
constexpr Fm1HostApi kApi{
    obervave_cartucho_boot,         obervave_cartucho_step,         obervave_cartucho_controls,
    obervave_cartucho_key,          obervave_cartucho_pad,          obervave_cartucho_fader,
    obervave_cartucho_master,       obervave_cartucho_render,       obervave_cartucho_screen,
    obervave_cartucho_lights,       obervave_cartucho_generation,   obervave_cartucho_store_size,
    obervave_cartucho_store_import, obervave_cartucho_store_export, obervave_cartucho_store_now};
} // namespace

ObervaveModule::ObervaveModule() : Fm1HostModule(kApi) {}
FirmwareInfo ObervaveModule::info() const { return {"obervave", "OberVave", "3.8", "GPL-3.0-only", 44100.0}; }
void ObervaveModule::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    start(board, flash);
}
} // namespace cartucho
