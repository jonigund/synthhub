#include "Jr106Module.h"
#include "../FirmwareStatics.h"

extern "C" {
void jr106_cartucho_boot(void);
void jr106_cartucho_controls(const cartucho::Fm1Controls *);
void jr106_cartucho_key(int, int);
void jr106_cartucho_pad(int, int);
void jr106_cartucho_fader(int, int);
void jr106_cartucho_master(uint32_t);
void jr106_cartucho_render(float *, float *, uint32_t);
void jr106_cartucho_screen(uint16_t *);
void jr106_cartucho_lights(uint32_t *, uint32_t *, uint32_t *, uint32_t *);
uint32_t jr106_cartucho_generation(void);
uint32_t jr106_cartucho_store_size(void);
void jr106_cartucho_store_import(const void *);
void jr106_cartucho_store_export(void *);
int jr106_cartucho_store_now(void *);
}

namespace cartucho {
namespace {
constexpr Fm1HostApi kApi{jr106_cartucho_boot,         nullptr,
                          jr106_cartucho_controls,     jr106_cartucho_key,
                          jr106_cartucho_pad,          jr106_cartucho_fader,
                          jr106_cartucho_master,       jr106_cartucho_render,
                          jr106_cartucho_screen,       jr106_cartucho_lights,
                          jr106_cartucho_generation,   jr106_cartucho_store_size,
                          jr106_cartucho_store_import, jr106_cartucho_store_export,
                          jr106_cartucho_store_now};
} // namespace

Jr106Module::Jr106Module() : Fm1HostModule(kApi) {}
FirmwareInfo Jr106Module::info() const { return {"jr106", "Jr-106", "0.7", "GPL-3.0-only", 44100.0}; }
void Jr106Module::init(VirtualBoard &board, FlashStore &flash) {
    resetFirmwareStatics();
    start(board, flash);
}
} // namespace cartucho
