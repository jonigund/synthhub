#!/usr/bin/env python3
"""Prepare an isolated copy of SMKTRON's real browser host and firmware."""
import shutil
import sys
from pathlib import Path

source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source / "firmware/firmware", tree / "firmware")
shutil.copytree(source / "firmware/web/emu", tree / "web/emu")

# The browser's tiny libc is implementation-local; exporting these common names
# would force the firmware prefix header to rewrite C++ standard library calls.
libc = tree / "firmware/src/libc.c"
libc.write_text(libc.read_text().replace("\nvoid *memset(", "\nstatic void *memset(")
                  .replace("\nvoid *memcpy(", "\nstatic void *memcpy(")
                  .replace("\nint memcmp(", "\nstatic int memcmp("))

# O app manda a roda de afinação com curso de +-511 (WheelReading.h), não o curto da roda física.
wheel = tree / "firmware/src/smk_wheel.h"
wheel_text = wheel.read_text()
assert "#define SMK_PW_SPAN0 80 " in wheel_text
wheel.write_text(wheel_text.replace("#define SMK_PW_SPAN0 80 ", "#define SMK_PW_SPAN0 511 ", 1))
web = tree / "web/emu/fm1_web.c"
contents = web.read_text().replace(
    "EXPORT void web_boot(void) { if (!booted) { booted = 1; app_init(); } }",
    "EXPORT void web_boot(void) { booted = 1; app_init(); }",
)
web.write_text(contents)

# The upstream browser app can be closed and reopened in the same process. Its
# static delay-line allocator otherwise keeps the previous boot's offset and
# walks beyond the plate buffer on the second module instance.
plate = tree / "firmware/src/smktron_plate.h"
plate.write_text(plate.read_text().replace(
    "static void ovp_plate_init(void) {",
    "static void ovp_plate_init(void) {\n    ovp_fx_used = 0;",
))

mel = tree / "firmware/src/mel.c"
mel.write_text(mel.read_text() + r'''

/* Stable C ABI for the Synth Hub adapter. The upstream browser simulator owns its
 * clock and runs the same UI and audio application as the physical firmware. */
#include <stdatomic.h>
extern void web_boot(void);
extern void web_render(uint32_t);
extern void web_keys(uint32_t);
extern void web_button(uint32_t, uint32_t);
extern void web_enc(uint32_t, int32_t);
extern void web_smk_master(uint32_t);
extern void web_key(uint32_t, uint32_t);
extern void web_pad(uint32_t, uint32_t);
extern void web_fader(uint32_t, uint32_t);
extern void web_wheel(uint32_t, uint32_t);
extern void web_mm_pedal(unsigned);
extern uint16_t *web_screen(void);
extern uint32_t web_leds(uint32_t);
extern uint32_t web_pad_color(uint32_t);
extern uint32_t web_now_ms(void);
extern uint8_t *web_settings(void);
extern int32_t web_settings_len(void);
extern void web_settings_set_len(int32_t);
extern float *web_out_l(void);
extern float *web_out_r(void);

typedef struct { atomic_uint state; uint16_t pixels[240u * 240u]; uint32_t buttons, keys, pads[16]; } cartucho_snapshot_t;
static cartucho_snapshot_t cartucho_snapshots[3];
static atomic_uint cartucho_published;
#define CARTUCHO_WRITER 0x80000000u
static void cartucho_publish(void) {
    uint32_t current = atomic_load_explicit(&cartucho_published, memory_order_acquire), i;
    for (i = 0; i < 3u; ++i) if (i != current) {
        uint32_t empty = 0;
        if (!atomic_compare_exchange_strong_explicit(&cartucho_snapshots[i].state, &empty, CARTUCHO_WRITER,
                                                      memory_order_acq_rel, memory_order_relaxed)) continue;
        memcpy(cartucho_snapshots[i].pixels, web_screen(), sizeof cartucho_snapshots[i].pixels);
        cartucho_snapshots[i].buttons = web_leds(0);
        cartucho_snapshots[i].keys = web_leds(1);
        for (uint32_t p = 0; p < 16u; ++p) cartucho_snapshots[i].pads[p] = web_pad_color(p);
        atomic_store_explicit(&cartucho_published, i, memory_order_release);
        atomic_store_explicit(&cartucho_snapshots[i].state, 0, memory_order_release);
        return;
    }
}
void smktron_cartucho_boot(void) {
    fm1_ms = 0; memset(&fm1_in, 0, sizeof fm1_in); fm1_in.wheel[0] = 511; fm1_in.wheel[1] = 620;
    web_pressed = web_released = 0; memset(web_enc_acc, 0, sizeof web_enc_acc);
    memset(web_led, 0, sizeof web_led); memset(web_fb, 0, sizeof web_fb);
    memset(padled_rgb, 0, sizeof padled_rgb); memset(padled_committed, 0, sizeof padled_committed);
    web_qw[0] = web_qw[1] = web_qr[0] = web_qr[1] = 0;
    web_mq_w = web_mq_r = 0; fm1_ms = 0;
    ring_w = ring_r = owed = 0; memset(ring, 0, sizeof ring);
    web_boot(); cartucho_publish();
}
void smktron_cartucho_render(float *left, float *right, uint32_t n) {
    uint32_t at = 0;
    while (at < n) {
        uint32_t count = n - at > 1024u ? 1024u : n - at;
        web_render(count);
        memcpy(left + at, web_out_l(), count * sizeof(float));
        memcpy(right + at, web_out_r(), count * sizeof(float));
        at += count;
    }
    cartucho_publish();
}
void smktron_cartucho_key(uint32_t k, uint32_t v) { web_key(k, v); }
void smktron_cartucho_button(uint32_t b, uint32_t v) { web_button(b, v); }
void smktron_cartucho_encoder(uint32_t e, int32_t v) { web_enc(e, v); }
void smktron_cartucho_pad(uint32_t p, uint32_t v) { web_pad(p, v); }
void smktron_cartucho_fader(uint32_t f, uint32_t v) { web_fader(f, v); }
void smktron_cartucho_wheel(uint32_t w, uint32_t v) { web_wheel(w, v); }
void smktron_cartucho_master(uint32_t v) { web_smk_master(v); }
void smktron_cartucho_pedal(uint32_t v) { web_mm_pedal(v); }
void smktron_cartucho_snapshot(uint16_t *pixels, uint32_t *buttons, uint32_t *keys, uint32_t *pads) {
    uint32_t index;
    for (;;) {
        index = atomic_load_explicit(&cartucho_published, memory_order_acquire);
        uint32_t state = atomic_load_explicit(&cartucho_snapshots[index].state, memory_order_relaxed);
        if (state & CARTUCHO_WRITER) continue;
        if (!atomic_compare_exchange_weak_explicit(&cartucho_snapshots[index].state, &state, state + 1u,
                                                    memory_order_acquire, memory_order_relaxed)) continue;
        if (atomic_load_explicit(&cartucho_published, memory_order_acquire) != index) {
            atomic_fetch_sub_explicit(&cartucho_snapshots[index].state, 1u, memory_order_release);
            continue;
        }
        memcpy(pixels, cartucho_snapshots[index].pixels, sizeof cartucho_snapshots[index].pixels);
        *buttons = cartucho_snapshots[index].buttons;
        *keys = cartucho_snapshots[index].keys;
        memcpy(pads, cartucho_snapshots[index].pads, sizeof cartucho_snapshots[index].pads);
        atomic_fetch_sub_explicit(&cartucho_snapshots[index].state, 1u, memory_order_release);
        return;
    }
}
uint32_t smktron_cartucho_ms(void) { return web_now_ms(); }
uint32_t smktron_cartucho_store_size(void) { return (uint32_t)web_settings_len(); }
void smktron_cartucho_store_import(const void *src, uint32_t n) {
    if (n > 256u) n = 0u;
    if (n) memcpy(web_settings(), src, n);
    web_settings_set_len((int32_t)n);
}
/* o estado de agora, como settings_save o gravaria (mel.c), sem mexer no que ja estava guardado */
uint32_t smktron_cartucho_store_now(void *dst, uint32_t cap) {
    uint8_t half = set.half;
    if (sizeof set > cap) return 0;
    set.half |= (uint8_t)((100u - smktron_output) << 1);
    memcpy(dst, &set, sizeof set);
    set.half = half;
    return (uint32_t)sizeof set;
}
void smktron_cartucho_store_export(void *dst, uint32_t n) {
    if (n <= 256u && n == (uint32_t)web_settings_len()) memcpy(dst, web_settings(), n);
}
''')
