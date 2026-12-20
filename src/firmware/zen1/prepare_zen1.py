#!/usr/bin/env python3
"""Copy the unmodified upstream ZEN-1 host app into the build tree and expose a Cartucho bridge."""
import shutil, sys
from pathlib import Path
src, out = map(lambda p: Path(p).resolve(), sys.argv[1:])
tree = out / 'source'
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(src, tree, ignore=shutil.ignore_patterns('.git', 'build'))
gen = tree / 'build/gen'
gen.mkdir(parents=True, exist_ok=True)
import subprocess
subprocess.run([sys.executable, str(tree/'tools/gen_font.py'), str(gen/'felucca_font.h')], cwd=tree, check=True)
host = tree/'host/zen_host.c'
source = host.read_text()
replacements = {
    '#include <stdint.h>': '#include <stdint.h>\n#include <stdatomic.h>',
    'static uint32_t now_ms, held_btn, held_keys, master = 2048;':
        'static uint32_t now_ms;\nstatic _Atomic uint32_t held_btn, held_keys, master = 2048;',
    'static int32_t enc_acc[NE];': 'static _Atomic int32_t enc_acc[NE];',
    'uint32_t plat_buttons(void) { return held_btn; }':
        'uint32_t plat_buttons(void) { return atomic_load_explicit(&held_btn, memory_order_acquire); }',
    'uint32_t n = held_keys | pad_keys | (uint32_t)(kb_held >> 5 & 0x7FFFFFFu);':
        'uint32_t n = atomic_load_explicit(&held_keys, memory_order_acquire) | pad_keys | (uint32_t)(kb_held >> 5 & 0x7FFFFFFu);',
    'uint32_t plat_keys(void) { return held_keys; }':
        'uint32_t plat_keys(void) { return atomic_load_explicit(&held_keys, memory_order_acquire); }',
    'int32_t v = enc_acc[role];\n    enc_acc[role] = 0;':
        'int32_t v = atomic_exchange_explicit(&enc_acc[role], 0, memory_order_acq_rel);',
    'uint32_t plat_master(void) { return master; }':
        'uint32_t plat_master(void) { return atomic_load_explicit(&master, memory_order_acquire); }',
    'static uint32_t smk_btn_held;': 'static _Atomic uint32_t smk_btn_held;',
    'static int fader_v[4] = {64, 64, 64, 64};': 'static _Atomic int fader_v[4] = {64, 64, 64, 64};',
    'static int32_t wheel_p, wheel_m;': 'static _Atomic int32_t wheel_p, wheel_m;',
    'static int wheel_new;': 'static _Atomic int wheel_new;',
    'uint32_t plat_smk_buttons(void) { return smk_btn_held; }':
        'uint32_t plat_smk_buttons(void) { return atomic_load_explicit(&smk_btn_held, memory_order_acquire); }',
    'int plat_fader(int i) { return (uint32_t)i < 4u ? fader_v[i] : -1; }':
        'int plat_fader(int i) { return (uint32_t)i < 4u ? atomic_load_explicit(&fader_v[i], memory_order_acquire) : -1; }',
    'if (!wheel_new)\n        return 0;\n    wheel_new = 0;\n    *pitch = wheel_p;\n    *modw = wheel_m;':
        'if (!atomic_exchange_explicit(&wheel_new, 0, memory_order_acq_rel))\n        return 0;\n    *pitch = atomic_load_explicit(&wheel_p, memory_order_acquire);\n    *modw = atomic_load_explicit(&wheel_m, memory_order_acquire);',
}
for old, new in replacements.items():
    if old not in source:
        raise RuntimeError(f'expected ZEN-1 host fragment was not found: {old!r}')
    source = source.replace(old, new, 1)
host.write_text(source + r'''

/* Cartucho bridge: the simulator's real ZEN-1 app, UI, sequencer and renderer. */
#define CARTUCHO_STORE_MAGIC 0x5A314353u
#define CARTUCHO_STORE_BLOB_SIZE (8u + sizeof store + sizeof store_len + sizeof jr_flash)
uint32_t zen1_cartucho_store_size(void) { return (uint32_t)CARTUCHO_STORE_BLOB_SIZE; }
uint32_t zen1_cartucho_generation(void) { return store_writes + jr_progs + jr_erases; }
void zen1_cartucho_store_import(const void *src, uint32_t n) {
    size_t need = CARTUCHO_STORE_BLOB_SIZE; const uint8_t *p = (const uint8_t *)src;
    uint32_t magic = 0, size = 0;
    if (src && n >= 8u) { memcpy(&magic,p,4); memcpy(&size,p+4,4); }
    if (!src || n != need || magic != CARTUCHO_STORE_MAGIC || size != need) { memset(store, 0, sizeof store); store_len[0] = store_len[1] = -1; jr_flash_init(); return; }
    p += 8; memcpy(store, p, sizeof store); p += sizeof store;
    memcpy(store_len, p, sizeof store_len); p += sizeof store_len;
    memcpy(jr_flash, p, sizeof jr_flash);
}
void zen1_cartucho_store_export(void *dst, uint32_t n) {
    uint8_t *p = (uint8_t *)dst;
    if (!dst || n != CARTUCHO_STORE_BLOB_SIZE) return;
    uint32_t magic=CARTUCHO_STORE_MAGIC, size=n; memcpy(p,&magic,4); memcpy(p+4,&size,4); p+=8;
    memcpy(p, store, sizeof store); p += sizeof store;
    memcpy(p, store_len, sizeof store_len); p += sizeof store_len;
    memcpy(p, jr_flash, sizeof jr_flash);
}
/* o projeto como esta agora, numa imagem a parte: o que estava guardado nao muda */
int zen1_cartucho_store_now(void *dst, uint32_t n) {
    static uint8_t keep[sizeof store];
    static int keep_len[sizeof store_len / sizeof store_len[0]];
    uint32_t writes = store_writes; int bad;
    memcpy(keep, store, sizeof store); memcpy(keep_len, store_len, sizeof store_len);
    proj.save_seq++; /* mais novo que o diario: e este que o boot escolhe */
    bad = plat_store_save(OBJ_PROJ, &proj, sizeof proj);
    if (!bad) zen1_cartucho_store_export(dst, n);
    proj.save_seq--;
    memcpy(store, keep, sizeof store); memcpy(store_len, keep_len, sizeof store_len);
    store_writes = writes;
    return bad;
}
void zen1_cartucho_prime(void) { static int primed; if(!primed){boot();primed=1;} }
void zen1_cartucho_boot(void) { boot(); }
void zen1_cartucho_controls(uint32_t buttons, uint32_t keys, const int32_t *enc, uint32_t gain) {
    int i;
    atomic_store_explicit(&held_btn, buttons & ((1u << NB)-1u), memory_order_release);
    atomic_store_explicit(&held_keys, keys & ((1u << NKEYS)-1u), memory_order_release);
    atomic_store_explicit(&master, gain > 4096u ? 4096u : gain, memory_order_release);
    for (i=0;i<NE;i++) if(enc) atomic_fetch_add_explicit(&enc_acc[i], enc[i], memory_order_release);
}
void zen1_cartucho_aux(uint32_t buttons, const int *faders, int32_t pitch, int32_t mod, int wheel_changed) {
    int i; atomic_store_explicit(&smk_btn_held, buttons, memory_order_release);
    if (faders) for(i=0;i<4;i++) atomic_store_explicit(&fader_v[i], faders[i], memory_order_release);
    if (wheel_changed) {
        atomic_store_explicit(&wheel_p, pitch, memory_order_relaxed);
        atomic_store_explicit(&wheel_m, mod, memory_order_relaxed);
        atomic_store_explicit(&wheel_new, 1, memory_order_release);
    }
}
void zen1_cartucho_pad_rgb(int p, uint8_t *r, uint8_t *g, uint8_t *b) {
    if ((uint32_t)p >= SMK_NPADS) { *r=*g=*b=0; return; }
    *r=pad_rgb[p][0]; *g=pad_rgb[p][1]; *b=pad_rgb[p][2];
}
void zen1_cartucho_input(void) { ui_input_only(); }
void zen1_cartucho_tick(void) {
    now_ms += 33; ui_due = now_ms + 16; ui_frame(); lcd_flush_host(); /* 30 Hz: tempo real */
}
void zen1_cartucho_audio(float *l, float *r, int count) {
    static int32_t lr[512]; int i; fm_render(lr, (uint32_t)count, atomic_load_explicit(&master, memory_order_acquire));
    for(i=0;i<count;i++){ l[i]=(float)lr[2*i]/8388608.0f*4.0f; r[i]=(float)lr[2*i+1]/8388608.0f*4.0f; }
}
uint16_t zen1_cartucho_pixel(int i) { return lcd_view_host((uint32_t)i); }
void zen1_cartucho_display_copy(uint16_t *dst) { if (dst) memcpy(dst, fb, sizeof fb); }
uint32_t zen1_cartucho_led_buttons(void) { return lit_btn; }
uint32_t zen1_cartucho_led_keys(void) { return lit_keys; }
''')

# The audio callback owns ui.keys and consumes sound-affecting board changes.
# UI frames only draw a separately published key snapshot and never scan input.
ui = tree/'firmware/src/app/ui.c'
source = ui.read_text()
ui_replacements = {
    'static struct {\n    uint8_t view;': 'static _Atomic uint32_t ui_keys_draw;\nstatic struct {\n    uint8_t view;',
    '    if (!ui.dirty || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_QUIET || fm_nvoices)':
        '    if (!ui.dirty || ui.btn || atomic_load_explicit(&ui_keys_draw, memory_order_acquire) || now - ui.act_t < AUTOSAVE_QUIET || fm_nvoices)',
    '        if (ui.keys >> WHITE_K[w] & 1u)':
        '        if (atomic_load_explicit(&ui_keys_draw, memory_order_acquire) >> WHITE_K[w] & 1u)',
    '    amb_input();\n    if (!proj.mode)\n        return;':
        '    if (!proj.mode)\n        return;',
    '    input();\n    if (proj.mode)\n        return;':
        '    if (proj.mode)\n        return;',
}
for old, new in ui_replacements.items():
    if old not in source:
        raise RuntimeError(f'expected ZEN-1 UI fragment was not found: {old!r}')
    source = source.replace(old, new, 1)
ui.write_text(source)

# Publish held keys for UI-only drawing without sharing ui.keys across threads.
host = tree/'host/zen_host.c'
source = host.read_text()
source = source.replace('void zen1_cartucho_input(void) { ui_input_only(); }',
                        'void zen1_cartucho_input(void) { ui_input_only(); }\n'
                        'void zen1_cartucho_ui_keys(uint32_t keys) { atomic_store_explicit(&ui_keys_draw, keys, memory_order_release); }',
                        1)
host.write_text(source)

# The app state and scene clock are owned by the audio callback. Publish only
# immutable render snapshots to the UI thread; pin counts prevent reuse while
# a reader copies a buffer, without taking a lock in the callback.
host = tree/'host/zen_host.c'
with host.open('a') as f:
    f.write(r'''

typedef struct {
    uint16_t pixels[240u * 240u];
    uint32_t led_buttons, led_keys, pad_rgb[SMK_NPADS];
    uint32_t generation, store_size;
    uint8_t store[CARTUCHO_STORE_BLOB_SIZE];
} cartucho_ui_snapshot_t;
static cartucho_ui_snapshot_t ui_snapshots[2];
static _Atomic int ui_snapshot_published = -1;
static _Atomic uint32_t ui_snapshot_readers[2];
static uint64_t ui_audio_frames, ui_next_frame = 1470u;

static void publish_ui_snapshot(void)
{
    int current = atomic_load_explicit(&ui_snapshot_published, memory_order_relaxed);
    int next = current < 0 ? 0 : 1 - current;
    cartucho_ui_snapshot_t *s;
    int p;
    if (atomic_load_explicit(&ui_snapshot_readers[next], memory_order_acquire) != 0)
        return;
    s = &ui_snapshots[next];
    memcpy(s->pixels, fb, sizeof s->pixels);
    s->led_buttons = lit_btn;
    s->led_keys = lit_keys;
    for (p = 0; p < SMK_NPADS; p++)
        s->pad_rgb[p] = (uint32_t)pad_rgb[p][0] << 16 | (uint32_t)pad_rgb[p][1] << 8 | pad_rgb[p][2];
    s->generation = zen1_cartucho_generation();
    s->store_size = (uint32_t)CARTUCHO_STORE_BLOB_SIZE;
    zen1_cartucho_store_export(s->store, s->store_size);
    atomic_store_explicit(&ui_snapshot_published, next, memory_order_release);
}

void zen1_cartucho_audio_tick(uint32_t frames)
{
    ui_audio_frames += frames;
    while (ui_audio_frames >= ui_next_frame) {
        now_ms = (uint32_t)(ui_next_frame * 1000u / 44100u);
        ui_due = now_ms + 16u;
        ui_frame();
        lcd_flush_host();
        publish_ui_snapshot();
        ui_next_frame += 1470u;
    }
}
void zen1_cartucho_ui_start(void) { ui_frame(); lcd_flush_host(); publish_ui_snapshot(); }
int zen1_cartucho_snapshot_acquire(void)
{
    for (;;) {
        int i = atomic_load_explicit(&ui_snapshot_published, memory_order_acquire);
        if (i < 0)
            return -1;
        atomic_fetch_add_explicit(&ui_snapshot_readers[i], 1u, memory_order_acq_rel);
        if (i == atomic_load_explicit(&ui_snapshot_published, memory_order_acquire))
            return i;
        atomic_fetch_sub_explicit(&ui_snapshot_readers[i], 1u, memory_order_release);
    }
}
void zen1_cartucho_snapshot_release(int i)
{
    if ((unsigned)i < 2u)
        atomic_fetch_sub_explicit(&ui_snapshot_readers[i], 1u, memory_order_release);
}
void zen1_cartucho_snapshot_display(int i, uint16_t *dst)
{
    if ((unsigned)i < 2u && dst)
        memcpy(dst, ui_snapshots[i].pixels, sizeof ui_snapshots[i].pixels);
}
uint32_t zen1_cartucho_snapshot_led_buttons(int i)
{
    return (unsigned)i < 2u ? ui_snapshots[i].led_buttons : 0u;
}
uint32_t zen1_cartucho_snapshot_led_keys(int i)
{
    return (unsigned)i < 2u ? ui_snapshots[i].led_keys : 0u;
}
uint32_t zen1_cartucho_snapshot_pad_rgb(int i, int p)
{
    return (unsigned)i < 2u && (unsigned)p < SMK_NPADS ? ui_snapshots[i].pad_rgb[p] : 0u;
}
uint32_t zen1_cartucho_snapshot_generation(int i)
{
    return (unsigned)i < 2u ? ui_snapshots[i].generation : 0u;
}
uint32_t zen1_cartucho_snapshot_store_size(int i)
{
    return (unsigned)i < 2u ? ui_snapshots[i].store_size : 0u;
}
void zen1_cartucho_snapshot_store(int i, void *dst, uint32_t n)
{
    if ((unsigned)i < 2u && dst && n == ui_snapshots[i].store_size)
        memcpy(dst, ui_snapshots[i].store, n);
}
''')

# The upstream UI posts commands to the audio renderer through a single-producer/single-consumer queue.
# Volatile queue indices are not synchronization; make publication atomic and expose an atomic tuning
# snapshot for the UI's read-only fm_key_cents() query.
fumi = tree/'firmware/src/dsp/fumi.c'
source = fumi.read_text()
replacements = {
    '#include "fastmath.h"': '#include "fastmath.h"\n#include <stdatomic.h>',
    'static volatile uint32_t q_w, q_r;': 'static _Atomic uint32_t q_w, q_r;',
    'static tuning_t tun;': '''static tuning_t tun;
static _Atomic uint8_t ui_tun_scale, ui_tun_tuning;
static _Atomic int8_t ui_tun_hon, ui_tun_octave;
static _Atomic float ui_tun_depth, ui_tun_fine, ui_tun_a4;
static _Atomic float ui_tun_user[TN_NPC];
static void publish_ui_tuning(void)
{
    int i;
    atomic_store_explicit(&ui_tun_scale, tun.scale, memory_order_relaxed);
    atomic_store_explicit(&ui_tun_tuning, tun.tuning, memory_order_relaxed);
    atomic_store_explicit(&ui_tun_hon, tun.hon, memory_order_relaxed);
    atomic_store_explicit(&ui_tun_octave, tun.octave, memory_order_relaxed);
    atomic_store_explicit(&ui_tun_depth, tun.depth, memory_order_relaxed);
    atomic_store_explicit(&ui_tun_fine, tun.fine, memory_order_relaxed);
    atomic_store_explicit(&ui_tun_a4, tun.a4, memory_order_relaxed);
    for (i = 0; i < TN_NPC; i++)
        atomic_store_explicit(&ui_tun_user[i], tun.user[i], memory_order_relaxed);
}''',
    'a4_cents = 1200.0f * fm_log2f(tun.a4 * (1.0f / 440.0f));':
        'a4_cents = 1200.0f * fm_log2f(tun.a4 * (1.0f / 440.0f));\n    publish_ui_tuning();',
    '''float fm_key_cents(int key)                        /* (reads the render's tuning: a glance, not a contract) */
{
    float nu;
    return key_cents(key, &nu);
}''': '''float fm_key_cents(int key)                        /* read-only UI query; never touches render-owned tuning */
{
    tuning_t snapshot;
    int i;
    float cents, a4;
    snapshot.scale = atomic_load_explicit(&ui_tun_scale, memory_order_relaxed);
    snapshot.tuning = atomic_load_explicit(&ui_tun_tuning, memory_order_relaxed);
    snapshot.hon = atomic_load_explicit(&ui_tun_hon, memory_order_relaxed);
    snapshot.octave = atomic_load_explicit(&ui_tun_octave, memory_order_relaxed);
    snapshot.depth = atomic_load_explicit(&ui_tun_depth, memory_order_relaxed);
    snapshot.fine = atomic_load_explicit(&ui_tun_fine, memory_order_relaxed);
    snapshot.a4 = atomic_load_explicit(&ui_tun_a4, memory_order_relaxed);
    for (i = 0; i < TN_NPC; i++)
        snapshot.user[i] = atomic_load_explicit(&ui_tun_user[i], memory_order_relaxed);
    if (key < 0 || key >= FM_NKEY)
        return 0.0f;
    cents = key < FM_NWHITE ? tuning_white_cents(&snapshot, key)
                            : tuning_black_cents(&snapshot, key - FM_NWHITE);
    a4 = 1200.0f * fm_log2f(snapshot.a4 * (1.0f / 440.0f));
    return cents + a4;
}''',
    '    tuning_defaults(&tun);': '    tuning_defaults(&tun);\n    publish_ui_tuning();',
}
for old, new in replacements.items():
    if old not in source:
        raise RuntimeError(f'expected ZEN-1 DSP fragment was not found: {old!r}')
    source = source.replace(old, new, 1)
fumi.write_text(source)

header = tree/'firmware/src/dsp/fumi.h'
source = header.read_text()
replacements = {
    '#include <stdint.h>': '#include <stdint.h>\n#include <stdatomic.h>',
    'extern volatile uint8_t fm_nvoices;':
        'extern volatile uint8_t fm_nvoices;\nextern _Atomic uint8_t fm_ui_nvoices;',
}
for old, new in replacements.items():
    if old not in source:
        raise RuntimeError(f'expected ZEN-1 DSP header fragment was not found: {old!r}')
    source = source.replace(old, new, 1)
header.write_text(source)

source_files = {
    'firmware/src/dsp/fumi.c': {
        'volatile uint8_t fm_nvoices;': 'volatile uint8_t fm_nvoices;\n_Atomic uint8_t fm_ui_nvoices;',
        '    fm_nvoices = 0;': '    fm_nvoices = 0;\n    atomic_store_explicit(&fm_ui_nvoices, 0, memory_order_relaxed);',
        '    fm_nvoices = (uint8_t)nv;':
            '    fm_nvoices = (uint8_t)nv;\n    atomic_store_explicit(&fm_ui_nvoices, fm_nvoices, memory_order_relaxed);',
    },
    'firmware/src/app/conductor.c': {
        'fm_nvoices < FM_NVOICE - 1':
            'atomic_load_explicit(&fm_ui_nvoices, memory_order_relaxed) < FM_NVOICE - 1',
    },
    'firmware/src/app/ui.c': {
        'fm_nvoices': 'atomic_load_explicit(&fm_ui_nvoices, memory_order_relaxed)',
    },
    'host/zen_host.c': {
        'got = fm_nvoices;': 'got = atomic_load_explicit(&fm_ui_nvoices, memory_order_relaxed);',
    },
}
for relative, replacements in source_files.items():
    path = tree/relative
    source = path.read_text()
    for old, new in replacements.items():
        if old not in source:
            raise RuntimeError(f'expected ZEN-1 fragment was not found in {relative}: {old!r}')
        if relative == 'firmware/src/app/ui.c' and old == 'fm_nvoices':
            if source.count(old) != 3:
                raise RuntimeError(f'expected three ZEN-1 UI voice-count reads, found {source.count(old)}')
            source = source.replace(old, new)
        else:
            source = source.replace(old, new, 1)
    path.write_text(source)
