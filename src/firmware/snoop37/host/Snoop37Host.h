#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct Snoop37HostInput {
    uint64_t keys;
    uint16_t pads;
    uint32_t buttons;
    uint8_t keyVelocity[37];
    uint8_t padVelocity[16];
    int16_t encoderRoleDelta[7];
    uint8_t faders[4];
    uint16_t wheels[2];
    uint16_t pedal;
    uint16_t master;
} Snoop37HostInput;
typedef struct Snoop37HostFlash {
    void *context;
    const uint8_t *(*data)(void *, uint32_t);
    int (*erase)(void *, uint32_t);
    int (*write)(void *, uint32_t, const void *, uint32_t);
} Snoop37HostFlash;

#ifdef __cplusplus
extern "C" {
#endif
void snoop37_host_init(void);
void snoop37_host_bind_flash(const Snoop37HostFlash *flash);
void snoop37_host_set_input(const Snoop37HostInput *input);
void snoop37_host_copy_inputs(Snoop37HostInput *input);
void snoop37_host_tick_ui(void);
void snoop37_host_render(float *stereo);
void snoop37_host_copy_display(uint16_t *pixels);
void snoop37_host_copy_leds(uint8_t *buttons, uint32_t *pads);
void snoop37_host_play(int on);
int snoop37_host_store_now(void);
size_t snoop37_host_pattern_size(void);
void snoop37_host_pattern_read(void *destination, size_t size);
void snoop37_host_pattern_write(const void *source, size_t size);
void snoop37_host_seed_sequence(void);
#ifdef __cplusplus
}
#endif
