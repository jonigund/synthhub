/* Lado do pacote: implementa as vb_* que o plat_shim.c usa, encaminhando para a tabela do host.
 * Assim o plat_shim.c e o código do firmware entram no pacote sem nenhuma alteração. */
#include "pack_host.h"

const ShfwHost *shfw_pack_host;
#define H shfw_pack_host
#define C shfw_pack_host->ctx

uint32_t vb_ms(void) { return H->ms(C); }
uint64_t vb_keys(void) { return H->keys_held(C); }
uint64_t vb_hits(void) { return H->key_hits(C); }
int vb_velocity(int key) { return H->key_velocity(C, key); }
uint32_t vb_pads(void) { return H->pads_held(C); }
uint32_t vb_pad_hits(void) { return H->pad_hits(C); }
int vb_fader(int index) { return H->fader(C, index); }
int vb_wheels(int32_t *pitch, int32_t *mod) { return H->wheels(C, pitch, mod); }
int vb_pedal(void) { return H->pedal(C); }
int vb_enc(int role) { return H->encoder(C, role); }
uint32_t vb_master(void) { return H->master(C); }
uint32_t vb_buttons(void) { return H->buttons(C); }
uint32_t vb_smk_buttons(void) { return H->buttons(C) >> 14; }
void vb_leds(uint32_t b, uint32_t k, uint32_t db, uint32_t dk, int glow) { H->leds(C, b, k, db, dk, glow); }
void vb_smk_leds(uint32_t leds) { H->smk_leds(C, leds); }
void vb_pad_rgb(int pad, uint8_t r, uint8_t g, uint8_t b) { H->pad_rgb(C, pad, r, g, b); }
void vb_pad_lights(int enabled) { H->pad_lights(C, enabled); }
static uint16_t *pixels;
void shfw_pack_bind_display(void) { pixels = H->display_pixels(C); }
void vb_display_pixel(int x, int y, uint16_t rgb) {
    if (x >= 0 && x < SHFW_DISPLAY_WIDTH && y >= 0 && y < SHFW_DISPLAY_HEIGHT)
        pixels[y * SHFW_DISPLAY_WIDTH + x] = rgb;
}
void vb_display_fill(uint16_t rgb) {
    int i;
    for (i = 0; i < SHFW_DISPLAY_WIDTH * SHFW_DISPLAY_HEIGHT; ++i)
        pixels[i] = rgb;
}
const uint8_t *vb_data(uint32_t offset) { return H->flash_data(C, offset); }
int vb_erase(uint32_t offset) { return H->flash_erase(C, offset); }
int vb_write(uint32_t offset, const void *src, uint32_t size) { return H->flash_write(C, offset, src, size); }
int vb_load(uint32_t object, void *dst, uint32_t max) { return H->flash_load(C, object, dst, max); }
int vb_save(uint32_t object, const void *src, uint32_t size) { return H->flash_save(C, object, src, size); }
