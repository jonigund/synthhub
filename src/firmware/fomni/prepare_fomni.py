#!/usr/bin/env python3
"""Cópia de trabalho do FoMni (porte SMK-37) com o simulador do próprio projeto, adaptado ao Synth Hub."""
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from fm1_host import CONTROLS, MASTER, replace  # noqa: E402

WHO = "fomni"
source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
for part in ("firmware", "host", "tools", "web/words", "assets/fonts"):
    shutil.copytree(source / part, tree / part)
gen = tree / "build/gen"
gen.mkdir(parents=True)
for command in (["tools/gen_font.py", "build/gen/felucca_font.h"],
                ["tools/gen_words.py", "firmware/words.tsv", "web/words", "build/gen/ann_words.h"]):
    subprocess.run([sys.executable, "-B", *command], cwd=tree, check=True, stdout=subprocess.DEVNULL)

host = tree / "host/omni_host.c"
text = host.read_text()
text = replace(text, "#define __attribute__(x)\n", "", WHO)
# Daqui para baixo é o roteiro de teste, o WAV e o PNG: só a ligação (boot) interessa.
cut = text.index("/* ---------------------------------------------------------- outputs --- */")
text = text[:cut]
text = replace(text, "    if (midi_log)\n", "    if (0)\n", WHO)
text = replace(text, "static int said_print = 1, sim_listen;", "static int said_print;", WHO)
text = replace(text, "static int store_len[OBJ_NOBJ] = {-1, -1};", "static int store_len[OBJ_NOBJ];   /* tamanho + 1; 0 = vazio */", WHO)
text = replace(text, "(n = store_len[obj]) < 0)", "(n = store_len[obj] - 1) < 0)", WHO)
text = replace(text, "store_len[obj] = (int)len;", "store_len[obj] = (int)len + 1;", WHO)
text += MASTER + CONTROLS + r'''
/* ---- os controles a mais do SMK-37 (plat.h), que o simulador nao tem: aqui vem do painel do Synth Hub */
static const uint8_t smk_white_note[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static uint8_t smk_key_vel[NKEYS], smk_faders[4];
static uint32_t smk_btn, smk_lit, smk_note_edges, smk_pad_edges, smk_pads_down, smk_keys_down, smk_rgb[16];
static uint64_t smk_keybed, smk_keybed_edges;
static int32_t smk_bend, smk_mod;
static int smk_wheel_new;
static uint32_t host_master = 1023, host_ms_rest, host_ui_rest;

uint32_t plat_smk_buttons(void) { return smk_btn; }
void plat_smk_leds(uint32_t lit) { smk_lit = lit; }
void plat_trs_out(int on) { (void)on; }
uint32_t plat_note_hits(void) { uint32_t v = smk_note_edges; smk_note_edges = 0; return v; }
uint32_t plat_pad_hits(void) { uint32_t v = smk_pad_edges; smk_pad_edges = 0; return v; }
uint32_t plat_pad_notes(void) { return smk_pads_down; }
uint64_t plat_keybed(void) { return smk_keybed; }
uint64_t plat_keybed_hits(void) { uint64_t v = smk_keybed_edges; smk_keybed_edges = 0; return v; }
int plat_key_vel(int k) { return k >= 0 && k < NKEYS && smk_key_vel[k] ? smk_key_vel[k] : 100; }
int plat_fader(int i) { return i >= 0 && i < 4 ? smk_faders[i] : -1; }
int plat_wheels(int32_t *bend_q12, int32_t *modw)
{
    if (!smk_wheel_new) return 0;
    smk_wheel_new = 0; *bend_q12 = smk_bend; *modw = smk_mod;
    return 1;
}
void plat_pad_rgb(int string, uint8_t r, uint8_t g, uint8_t b)
{
    if (string >= 0 && string < 16) smk_rgb[string] = (uint32_t)r << 16 | (uint32_t)g << 8 | b;
}

void fomni_cartucho_boot(void)
{
    palette_set(1);                                    /* como main_fm1.c */
    om_init(); project_load(); project_apply();
    lcd_fill(0, 0, 240, 240, 0);
    ui_init(); ui_frame();
}
void fomni_cartucho_controls(const host_controls_t *c)
{
    /* botoes do painel (Fm1HostModule.h) -> B_* */
    static const uint8_t OF[NB] = {14, 8, 9, 7, 13, 10, 12, 11, 6, 15, 16, 17, 4, 5};
    static int32_t pitch_was = 511, mod_was;
    uint32_t i;
    for (held_btn = 0, i = 0; i < NB; i++) held_btn |= (c->buttons >> OF[i] & 1u) << i;
    smk_btn = c->buttons & 15u;
    for (i = 0; i < 7u; i++) enc_acc[i] += c->encoders[i];      /* SELECT, ALGORITHM, PRESETS, KNOB 1..4 */
    if (c->pitch != pitch_was || c->mod != mod_was) {
        pitch_was = c->pitch; mod_was = c->mod;
        smk_bend = (pitch_was - 511) * (2 * 4096) / 512; smk_mod = mod_was * 127 / 1023;
        smk_wheel_new = 1;
    }
}
void fomni_cartucho_key(int key, int velocity)
{
    uint64_t bit = (uint64_t)1 << key;
    int note = key - 5;                                /* as 27 do meio sao as notas do FM-1 */
    if (velocity) { smk_keybed |= bit; smk_keybed_edges |= bit; } else smk_keybed &= ~bit;
    if (note >= 0 && note < NKEYS) {
        if (velocity) { smk_key_vel[note] = (uint8_t)velocity; smk_keys_down |= 1u << note; smk_note_edges |= 1u << note; }
        else smk_keys_down &= ~(1u << note);
    }
    held_keys = smk_keys_down | smk_pads_down;
}
void fomni_cartucho_pad(int pad, int velocity)         /* pad 1..16 = corda 1..16 */
{
    uint32_t note = smk_white_note[pad & 15], bit = 1u << note;
    if (velocity) { smk_key_vel[note] = (uint8_t)velocity; smk_pads_down |= bit; smk_note_edges |= bit; smk_pad_edges |= bit; }
    else smk_pads_down &= ~bit;
    held_keys = smk_keys_down | smk_pads_down;
}
void fomni_cartucho_fader(int fader, int value) { smk_faders[fader] = (uint8_t)value; }
void fomni_cartucho_master(uint32_t value) { host_master = value; }
void fomni_cartucho_render(float *left, float *right, uint32_t n)
{
    static int32_t pcm[512];
    uint32_t at, i;
    host_ms_rest += n * 1000u; now_ms += host_ms_rest / 44100u; host_ms_rest %= 44100u;
    host_ui_rest += n * 30u;                           /* a tela, 30 vezes por segundo; os controles, todo bloco */
    if (host_ui_rest >= 44100u) { host_ui_rest %= 44100u; ui_frame(); } else ui_input_only();
    for (at = 0; at < n;) {
        uint32_t k = n - at > 256u ? 256u : n - at;
        float target = host_gain_to(host_master) * 2.0f;
        om_render(pcm, k, 2048u);                      /* o meio do MASTER, ganho 1 no motor; o volume vem depois dele */
        for (i = 0; i < k; i++) {
            float g = host_gain_step(target) / 8388608.0f;
            left[at + i] = (float)pcm[2u * i] * g;
            right[at + i] = (float)pcm[2u * i + 1u] * g;
        }
        at += k;
    }
}
void fomni_cartucho_screen(uint16_t *dst)
{
    uint32_t i;
    for (i = 0; i < 240u * 240u; i++) dst[i] = (uint16_t)(fb[i] >> 8 | fb[i] << 8);
}
void fomni_cartucho_lights(uint32_t *buttons, uint32_t *dim, uint32_t *keys, uint32_t *pads)
{
    static const uint8_t OF[NB] = {14, 8, 9, 7, 13, 10, 12, 11, 6, 15, 16, 17, 4, 5};
    uint32_t i, b = smk_lit & 15u;
    for (i = 0; i < NB; i++) b |= (lit_btn >> i & 1u) << OF[i];
    *buttons = b; *keys = lit_keys;
    *dim = glow_on ? ~b & 0x3FFF0u : 0u;
    memcpy(pads, smk_rgb, sizeof smk_rgb);
}
uint32_t fomni_cartucho_generation(void) { return store_writes; }
/* [0] = 1 quando ha algo guardado, depois os tamanhos e os objetos */
uint32_t fomni_cartucho_store_size(void) { return (uint32_t)(4u + sizeof store_len + sizeof store); }
void fomni_cartucho_store_export(void *dst)
{
    uint8_t *p = (uint8_t *)dst;
    memset(p, 0, 4); p[0] = 1; p += 4;
    memcpy(p, store_len, sizeof store_len); p += sizeof store_len;
    memcpy(p, store, sizeof store);
}
void fomni_cartucho_store_import(const void *src)
{
    const uint8_t *p = (const uint8_t *)src;
    uint32_t i;
    if (p[0] != 1) return;
    p += 4;
    memcpy(store_len, p, sizeof store_len); p += sizeof store_len;
    memcpy(store, p, sizeof store);
    for (i = 0; i < OBJ_NOBJ; i++) if (store_len[i] < 0 || store_len[i] > (int)PLAT_STORE_MAX + 1) store_len[i] = 0;
}
int fomni_cartucho_store_now(void *dst)
{
    static uint8_t keep[sizeof store];
    int keep_len[OBJ_NOBJ], bad;
    uint32_t writes = store_writes;
    memcpy(keep, store, sizeof store); memcpy(keep_len, store_len, sizeof store_len);
    bad = project_save();
    if (!bad) fomni_cartucho_store_export(dst);
    memcpy(store, keep, sizeof store); memcpy(store_len, keep_len, sizeof store_len);
    store_writes = writes;
    return bad;
}
'''
host.write_text(text)
