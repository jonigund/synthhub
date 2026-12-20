#include "S1vaveModule.h"
#include "../FirmwareStatics.h"

extern "C" {
void s1vave_cartucho_boot(void);
void s1vave_cartucho_step(void);
void s1vave_cartucho_controls(const cartucho::Fm1Controls *);
void s1vave_cartucho_key(int, int);
void s1vave_cartucho_pad(int, int);
void s1vave_cartucho_fader(int, int);
void s1vave_cartucho_master(uint32_t);
void s1vave_cartucho_render(float *, float *, uint32_t);
void s1vave_cartucho_screen(uint16_t *);
void s1vave_cartucho_lights(uint32_t *, uint32_t *, uint32_t *, uint32_t *);
uint32_t s1vave_cartucho_generation(void);
uint32_t s1vave_cartucho_store_size(void);
void s1vave_cartucho_store_import(const void *);
void s1vave_cartucho_store_export(void *);
int s1vave_cartucho_store_now(void *);
}

namespace cartucho {
namespace {
constexpr Fm1HostApi kApi{
    s1vave_cartucho_boot,         s1vave_cartucho_step,         s1vave_cartucho_controls,
    s1vave_cartucho_key,          s1vave_cartucho_pad,          s1vave_cartucho_fader,
    s1vave_cartucho_master,       s1vave_cartucho_render,       s1vave_cartucho_screen,
    s1vave_cartucho_lights,       s1vave_cartucho_generation,   s1vave_cartucho_store_size,
    s1vave_cartucho_store_import, s1vave_cartucho_store_export, s1vave_cartucho_store_now};
} // namespace

S1vaveModule::S1vaveModule() : Fm1HostModule(kApi) {}
FirmwareInfo S1vaveModule::info() const { return {"s1vave", "S1VAVE", "2.0.1", "GPL-3.0-only", 44100.0}; }
void S1vaveModule::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    start(board, flash);
}
} // namespace cartucho
