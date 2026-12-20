#!/usr/bin/env python3
"""Make an isolated host build tree from upstream X0X (never edits the submodule)."""
import shutil
import subprocess
import sys
from pathlib import Path

source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source, tree, ignore=shutil.ignore_patterns(".git", "build"))
gen = tree / "build/gen"
gen.mkdir(parents=True, exist_ok=True)
for script, target in (("gen_font.py", "felucca_font.h"),
                       ("gen_drum_samples.py", "x0x_drum_samples.h")):
    subprocess.run([sys.executable, str(tree / "tools" / script), str(gen / target)], cwd=tree, check=True)
subprocess.run(["sh", str(tree / "tools/gen_builtin_break.sh"), str(gen)], cwd=tree, check=True)
host = tree / "host/x0x_host.c"
host.write_text(host.read_text() + r'''

/* Cartucho adapter: all state and code above are the upstream simulator's real app. */
void x0x_cartucho_boot(void) { boot(); }
void x0x_cartucho_controls(uint32_t buttons, uint32_t keys, const int32_t *enc, uint32_t gain)
{
    int i;
    held_btn = buttons & ((1u << NB) - 1u);
    held_keys = keys & ((1u << NKEYS) - 1u);
    master = gain > 4096u ? 4096u : gain;
    for (i = 0; i < NE; ++i) enc_acc[i] += enc ? enc[i] : 0;
}
void x0x_cartucho_aux(uint32_t pads, uint32_t fader_button, const uint8_t faders[4],
                      int pitch, int mod, uint8_t pedal)
{
    static uint8_t bank, bank_held, fader_ready, last[4];
    static uint32_t extra_prev;
    static int wheel_part = -1, last_tune = -1, last_cutoff = -1;
    static int32_t wheel_center;
    static const uint8_t white[16] = {0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
    int i, selected = ui.part == PART_303A ? 0 : ui.part == PART_303B ? 1 : -1;
    uint32_t pad_keys = 0;
    for (i = 0; i < 16; ++i) if (pads & (1u << i)) pad_keys |= 1u << white[i];
    held_keys = (held_keys & ~((1u << 27) - 1u)) | (held_keys & ((1u << 27) - 1u)) | pad_keys;
    if ((fader_button & 1u) && !bank_held) { bank ^= 1u; fader_ready = 0; }
    bank_held = (fader_button & 1u) != 0;
    if ((fader_button & 2u) && !(extra_prev & 2u)) enc_acc[EN_SELECT]--;
    if ((fader_button & 4u) && !(extra_prev & 4u)) enc_acc[EN_SELECT]++;
    extra_prev = fader_button;
    if (faders) for (i = 0; i < 4; ++i) {
        int target, voice, param;
        const x0x_param_t *desc;
        if (!fader_ready) { last[i] = faders[i]; continue; }
        if (last[i] == faders[i]) continue;
        last[i] = faders[i];
        if (!bank) { target = T_MIX; voice = i; param = MX_LEVEL; }
        else if (i == 0) { target = T_MIX; voice = PART_BRK; param = MX_LEVEL; }
        else if (i == 1) { target = T_FX; voice = 0; param = FX_RV_LEVEL; }
        else if (i == 2) { target = T_FX; voice = 0; param = FX_DL_LEVEL; }
        else { target = T_MST; voice = 0; param = MST_DJF; }
        desc = engine_param(target, voice, param);
        if (desc) {
            int value = (faders[i] * desc->max + 63) / 127;
            proj.sound.v[target][voice][param] = (uint8_t)value;
            engine_set(target, voice, param, value);
        }
    }
    fader_ready = 1;
    if (selected != wheel_part) {
        if (wheel_part >= 0 && last_tune >= 0)
            engine_set(T_303, wheel_part, BASS303_TUNE, proj.sound.v[T_303][wheel_part][BASS303_TUNE]);
        if (wheel_part >= 0 && last_cutoff >= 0)
            engine_set(T_303, wheel_part, BASS303_CUTOFF, proj.sound.v[T_303][wheel_part][BASS303_CUTOFF]);
        wheel_part = selected; last_tune = last_cutoff = -1;
    }
    if (wheel_part >= 0) {
        int tune = proj.sound.v[T_303][wheel_part][BASS303_TUNE] + (pitch - 512) * 63 / 512;
        int cutoff = proj.sound.v[T_303][wheel_part][BASS303_CUTOFF] +
                     (127 - proj.sound.v[T_303][wheel_part][BASS303_CUTOFF]) * mod / 127;
        tune = tune < 0 ? 0 : tune > 127 ? 127 : tune;
        if (tune != last_tune) { engine_set(T_303, wheel_part, BASS303_TUNE, tune); last_tune = tune; }
        if (cutoff != last_cutoff) { engine_set(T_303, wheel_part, BASS303_CUTOFF, cutoff); last_cutoff = cutoff; }
    }
    (void)pedal; (void)wheel_center;
}
void x0x_cartucho_ui(void)
{
    now_ms += 33; /* o app chama a tela a 30 Hz: o relogio acompanha o tempo real */
    ui_due = now_ms + 16;
    ui_frame();
}
void x0x_cartucho_input(void) { ui_input_only(); }
void x0x_cartucho_audio(float *left, float *right, int count)
{
    static int32_t block[512];
    int offset = 0;
    while (offset < count) {
        int n = count - offset < 256 ? count - offset : 256;
        int i;
        engine_render(block, n);
        engine_volume(block, n);
        for (i = 0; i < n; ++i) {
            left[offset+i] = (float)block[2*i] / 8388608.0f;
            right[offset+i] = (float)block[2*i+1] / 8388608.0f;
        }
        offset += n;
    }
}
uint16_t x0x_cartucho_pixel(int index) { return fb[index]; }
void x0x_cartucho_display_copy(uint16_t *dst) { if (dst) memcpy(dst, fb, sizeof fb); }
uint32_t x0x_cartucho_led_buttons(void) { return lit_btn; }
uint32_t x0x_cartucho_led_keys(void) { return lit_keys; }
uint32_t x0x_cartucho_store_size(void)
{
    return (uint32_t)(sizeof(uint32_t) + sizeof(store_len) + sizeof(store));
}
uint32_t x0x_cartucho_store_generation(void) { return store_writes; }
void x0x_cartucho_store_reset(void)
{
    int i;
    for (i = 0; i < OBJ_NOBJ; ++i) store_len[i] = -1;
    memset(stored_known, 0, sizeof stored_known); /* outra flash: nada do que se sabia da anterior vale */
    store_writes = 0;
}
int x0x_cartucho_store_import(const void *source, uint32_t size)
{
    const uint8_t *p = (const uint8_t *)source;
    const uint32_t magic = 0x58305853u;
    if (!source || size != x0x_cartucho_store_size() || memcmp(p, &magic, sizeof(magic))) return -1;
    memcpy(store_len, p + sizeof(magic), sizeof(store_len));
    memcpy(store, p + sizeof(magic) + sizeof(store_len), sizeof(store));
    return 0;
}
void x0x_cartucho_store_export(void *destination, uint32_t size)
{
    uint8_t *p = (uint8_t *)destination;
    const uint32_t magic = 0x58305853u;
    if (!destination || size != x0x_cartucho_store_size()) return;
    memcpy(p, &magic, sizeof(magic));
    memcpy(p + sizeof(magic), store_len, sizeof(store_len));
    memcpy(p + sizeof(magic) + sizeof(store_len), store, sizeof(store));
}
/* o projeto como esta agora, numa imagem a parte: o que estava guardado nao muda */
int x0x_cartucho_store_now(void *destination, uint32_t size)
{
    static uint8_t keep[sizeof store];
    static int keep_len[OBJ_NOBJ];
    static uint32_t keep_hash[OBJ_NOBJ];
    static uint8_t keep_known[OBJ_NOBJ];
    uint32_t writes = store_writes;
    int bad;
    memcpy(keep, store, sizeof store);
    memcpy(keep_len, store_len, sizeof store_len);
    memcpy(keep_hash, stored_hash, sizeof stored_hash);
    memcpy(keep_known, stored_known, sizeof stored_known);
    memset(stored_known, 0, sizeof stored_known);
    bad = project_save();
    if (!bad)
        x0x_cartucho_store_export(destination, size);
    memcpy(store, keep, sizeof store);
    memcpy(store_len, keep_len, sizeof store_len);
    memcpy(stored_hash, keep_hash, sizeof stored_hash);
    memcpy(stored_known, keep_known, sizeof stored_known);
    store_writes = writes;
    return bad;
}
void x0x_cartucho_pad_rgb(int pad, uint8_t *r, uint8_t *g, uint8_t *b)
{
    static const uint8_t white[16] = {0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
    uint16_t c = PART_COL[ui.part % NPARTS];
    uint32_t sh = (lit_keys >> white[pad & 15]) & 1u ? 1u : (dim_keys >> white[pad & 15]) & 1u ? 3u : 0u;
    *r = sh ? (uint8_t)((((c >> 11) & 31u) * 255u / 31u) >> sh) : 0;
    *g = sh ? (uint8_t)((((c >> 5) & 63u) * 255u / 63u) >> sh) : 0;
    *b = sh ? (uint8_t)(((c & 31u) * 255u / 31u) >> sh) : 0;
}
''')
