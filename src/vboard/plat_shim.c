#define BOARD_SMK37 1
#include "plat_shim.h"
#include "../../third_party/firmwares/erik37/base/include/plat.h"

/* The shim intentionally implements the calls used by the Erik37 SMK-37 app. */
extern void *vboard_active(void);
extern uint64_t vb_keys(void);
extern uint64_t vb_hits(void);
extern int vb_velocity(int key);
extern uint32_t vb_pads(void);
extern uint32_t vb_pad_hits(void);
extern int vb_fader(int index);
extern int vb_wheels(int32_t *pitch, int32_t *mod);
extern int vb_pedal(void);
extern int vb_enc(int role);
extern uint32_t vb_buttons(void);
extern uint32_t vb_smk_buttons(void);
extern void vb_leds(uint32_t buttons, uint32_t keys, uint32_t dim_buttons, uint32_t dim_keys, int glow);
extern void vb_smk_leds(uint32_t leds);
extern void vb_pad_rgb(int pad, uint8_t r, uint8_t g, uint8_t b);
extern void vb_pad_lights(int enabled);
extern void vb_display_pixel(int x, int y, uint16_t rgb);
extern void vb_display_fill(uint16_t rgb);
extern uint32_t vb_ms(void);
extern uint32_t vb_master(void);
extern const uint8_t *vb_data(uint32_t offset);
extern int vb_erase(uint32_t offset);
extern int vb_write(uint32_t offset, const void *source, uint32_t size);
extern int vb_load(uint32_t object, void *destination, uint32_t maximum);
extern int vb_save(uint32_t object, const void *source, uint32_t size);

uint32_t plat_ms(void) { return vb_ms(); }
uint32_t plat_buttons(void) { return vb_buttons(); }
uint32_t plat_keys(void) { return (uint32_t)vb_keys(); }
int32_t plat_enc(int role) { return vb_enc(role); }
uint32_t plat_master(void) { return vb_master(); }
void plat_lights(uint32_t b, uint32_t k, uint32_t db, uint32_t dk, int glow) { vb_leds(b, k, db, dk, glow); }
void plat_leds(uint32_t b, uint32_t k) { vb_leds(b, k, ~b, 0, 1); }
void plat_glow(int on) { (void)on; }
void plat_play_red(int red) { (void)red; }
uint32_t plat_lock(void) { return 0; }
void plat_unlock(uint32_t flags) { (void)flags; }
void plat_yield(void) {}
void plat_sense(int on) { (void)on; }
uint32_t plat_analog_mask(void) { return 0; }
uint32_t plat_smk_buttons(void) { return vb_smk_buttons(); }
void plat_smk_leds(uint32_t leds) { vb_smk_leds(leds); }
uint64_t plat_keybed(void) { return vb_keys(); }
uint64_t plat_keybed_hits(void) { return vb_hits(); }
int plat_keybed_vel(int key) { return vb_velocity(key); }
int plat_pedal_raw(void) { return vb_pedal(); }
uint32_t plat_pad_hits(void) { return vb_pad_hits(); }
uint32_t plat_pads_held(void) { return vb_pads(); }
int plat_fader(int index) { return vb_fader(index); }
int plat_wheels(int32_t *pitch, int32_t *modw) { return vb_wheels(pitch, modw); }
void plat_pad_rgb(int pad, uint8_t r, uint8_t g, uint8_t b) { vb_pad_rgb(pad, r, g, b); }
void plat_pad_lights(int enabled) { vb_pad_lights(enabled); }
void plat_smk_pads(int layout) { (void)layout; }
void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t color) {
    uint32_t xx, yy;
    for (yy = y; yy < y + h && yy < 240; ++yy)
        for (xx = x; xx < x + w && xx < 240; ++xx)
            vb_display_pixel((int)xx, (int)yy, color);
}
void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *pixels) {
    uint32_t xx, yy;
    for (yy = 0; yy < h && y + yy < 240; ++yy)
        for (xx = 0; xx < w && x + xx < 240; ++xx) {
            const uint16_t color = pixels[yy * w + xx];
            const uint16_t panelColor = (uint16_t)((color >> 8) | (color << 8));
            vb_display_pixel((int)(x + xx), (int)(y + yy), panelColor);
        }
}
void lcd_sync(void) {}

/* Unused platform services return documented neutral values. */
int plat_midi_in(uint32_t *pkt, int *port) {
    (void)pkt;
    (void)port;
    return 0;
}
void plat_midi_send(uint32_t pkt, uint32_t to) {
    (void)pkt;
    (void)to;
}
void plat_midi_out(uint32_t pkt) { (void)pkt; }
uint32_t plat_midi_count(int port, int out) {
    (void)port;
    (void)out;
    return 0;
}
uint32_t plat_midi_ago(int port, int out) {
    (void)port;
    (void)out;
    return 0xffffffffu;
}
int plat_ble_state(void) { return BLE_OFF; }
int plat_ble_connected(void) { return 0; }
int plat_ble_linked(void) { return 0; }
void plat_ble_start(void) {}
uint32_t plat_ble_log_total(void) { return 0; }
const char *plat_ble_log_line(int back) {
    (void)back;
    return "";
}
void plat_ble_scan(int on) { (void)on; }
int plat_ble_found(int i, char *name, int *rssi) {
    (void)i;
    (void)name;
    (void)rssi;
    return 0;
}
int plat_ble_connect(int i) {
    (void)i;
    return -1;
}
void plat_ble_disconnect(void) {}
int plat_ble_device(void) { return BLE_DEV_OFF; }
void plat_ble_enable(int on) { (void)on; }
void plat_wifi_on(int on) { (void)on; }
int plat_wifi_state(void) { return WIFI_OFF; }
const char *plat_wifi_why(void) { return "unavailable"; }
const char *plat_wifi_ssid(void) { return ""; }
uint32_t plat_wifi_ip(void) { return 0; }
int plat_wifi_rssi(void) { return 0; }
int plat_wifi_scan(void) { return -1; }
int plat_wifi_found(int i, char *ssid, int *rssi, int *secured) {
    (void)i;
    (void)ssid;
    (void)rssi;
    (void)secured;
    return 0;
}
int plat_wifi_join(const char *ssid, const char *pass) {
    (void)ssid;
    (void)pass;
    return -1;
}
int plat_wifi_saved(int i, char *ssid) {
    (void)i;
    (void)ssid;
    return 0;
}
void plat_wifi_forget(int i) { (void)i; }
int plat_wifi_kept(const char *ssid) {
    (void)ssid;
    return 0;
}
void plat_wifi_rx(uint32_t *frames, int *rssi) {
    if (frames)
        *frames = 0;
    if (rssi)
        *rssi = 0;
}
uint32_t plat_wifi_scans(void) { return 0; }
int plat_net_task(void (*fn)(void *), void *arg, const char *name) {
    (void)fn;
    (void)arg;
    (void)name;
    return -1;
}
void plat_log(const char *line) { (void)line; }
const uint8_t *plat_data(uint32_t off) { return vb_data(off); }
int plat_data_erase(uint32_t off) { return vb_erase(off); }
int plat_data_write(uint32_t off, const void *src, uint32_t n) { return vb_write(off, src, n); }
void plat_sysex_send(const uint8_t *frame, uint32_t n) {
    (void)frame;
    (void)n;
}
int plat_store_load(uint32_t obj, void *dst, uint32_t max) { return vb_load(obj, dst, max); }
int plat_store_save(uint32_t obj, const void *src, uint32_t len) { return vb_save(obj, src, len); }
uint32_t plat_cpu_pct(void) { return 0; }
uint32_t plat_xruns(void) { return 0; }
