/* SPDX-License-Identifier: GPL-3.0-only
 * Jr-106 (Fabio Lopes Music) no Synth Hub: as fontes do firmware, na ordem de firmware/src/felucca.c, com o hardware
 * trocado por memória. O arranjo segue o emulador de navegador do Felucca (web/emu/felucca_web.c, Leo Kuroshita /
 * Hügelton Instruments, GPL-3.0-only), aqui com o painel do SMK-37. Tudo roda na thread de áudio, sem esperar por
 * nada: os controles e a tela andam junto com as amostras pedidas. */
#include <stdint.h>
#include <string.h>

#define FELUCCA_CDC 0
#define FELUCCA_FLASH 1
#define FELUCCA_OTA 0
#define FELUCCA_UAC 0
#define FELUCCA_UART 0
#define FELUCCA_CPU2 0
#define FELUCCA_VERSION "v1.6.1"
#define FELUCCA_ID "SMK-37 Pro_900"

/* ---- o relógio: 24 MHz, anda com o áudio */
#define FM1_TICKS_PER_US 24u
static uint32_t host_ticks;
static volatile uint32_t fm1_ms;
static uint32_t fm1_ticks(void) { return host_ticks; }
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
static uint32_t fm1__lock(void) { return 0; }
static void fm1__unlock(uint32_t k) { (void)k; }
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
static void fm1_wdt_feed(void) {}
static void fm1_input_tick(void) {}
static void fm1_input_init(void) {}

/* ---- a memória gravada: a imagem inteira, apagada em 0xFF; só a área do Felucca (FL_DATA) é guardada */
static uint8_t nor[0x100000];
#define SMP_USER_XIP(k) ((const uint8_t *)nor + SMP_USER_BASE + (k) * SMP_USER_SIZE)
static uint32_t host_generation;
static uint8_t flash_ok;
#include "fm1_flash_map.h"
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    if (off >= sizeof nor || n > sizeof nor - off) return -1;
    memcpy(dst, nor + off, n);
    return 0;
}
static int st_erase(uint32_t off)
{
    if (!FL_STORE_OK(off, 0x1000u) && !FL_STOCKTAG_OK(off, 0x1000u)) return -8;
    memset(nor + (off & ~4095u), 0xFF, 4096);
    host_generation++;
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)      /* NOR: gravar só abaixa bits */
{
    const uint8_t *s = (const uint8_t *)src;
    uint32_t i;
    if (!FL_STORE_OK(off, n)) return -8;
    for (i = 0; i < n; i++) nor[off + i] &= s[i];
    host_generation++;
    return 0;
}
static uint32_t irq_save(void) { return 0; }
static void irq_restore(uint32_t f) { (void)f; }
static uint32_t fl_jedec_ram(void) { return 0xEB6014u; }
static void fl_plain_window_init(void) {}
#define FL_FAR(fn) (fn)

#include "smk_input.h"
#include "smk_compat.h"
#include "felucca_tables.h"
#define memset jr_memset
#define memcpy jr_memcpy
#define memcmp jr_memcmp
#include "libc.c"
#undef memset
#undef memcpy
#undef memcmp

/* ---- a tela, RGB565 na ordem de bytes do painel, e as cores dos pads */
static uint16_t host_fb[240 * 240];
static uint32_t padled_rgb[16], padled_hold_until;                 /* verde << 16 | vermelho << 8 | azul (lcd.c) */
static void padled_set(uint32_t pad, uint8_t r, uint8_t g, uint8_t b)
{
    if (pad < 16u) padled_rgb[pad] = (uint32_t)g << 16 | (uint32_t)r << 8 | b;
}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
    uint16_t sw = (uint16_t)((c >> 8) | (c << 8));
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++) host_fb[(y + j) * 240u + x + i] = sw;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    uint32_t i, j;
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++) host_fb[(y + j) * 240u + x + i] = p[j * w + i];
}
static void lcd_sync(void) {}
static void lcd_power(uint32_t s) { if (!s) memset(host_fb, 0, sizeof host_fb); }
static void lcd_wake_now(void) {}

#include "gfx.c"
#include "core.h"
#include "engines.c"
#include "params.c"
#include "mod.c"
#include "voice.c"
#include "slicer.c"
#include "fx.c"
#include "usb.c"
#include "song_chain.c"
#include "seq.c"

/* ---- audio.c lê o DMA; aqui só os nomes que o resto usa */
static uint32_t fm1_audio_pending(void) { return 0; }
static void fm1_audio_ack_aux(uint32_t p) { (void)p; }
static uint32_t fm1_audio_free_half(void) { return 0; }
static void fm1_audio_ack_half(void) {}
#define FM1_AUDIO_HALF 1u
static void fm1_audio_init(int32_t *buf, uint32_t words, void (*isr)(void), uint32_t prio)
{ (void)buf; (void)words; (void)isr; (void)prio; }
void isr_alnk0(void) {}
#include "audio.c"

#include "panel.c"
#include "ui.c"
#include "menu_items.c"
#include "icons.c"
#include "ui_graph.c"
#include "ui_draw.c"
#include "ui_menu.c"
#include "ui_input.c"
#include "ui_layer.c"
#include "storage.c"
#include "upreset.c"
#include "project.c"
#include "main.c"

/* @COMUM@ */
/* ------------------------------------------------------------------ o aparelho --- */
#define HOST_STORE_LO FL_DATA_LO                                   /* projetos, sons U, sessão, ajustes */
#define HOST_STORE_SIZE (ST_SMK_VBANK + ST_SECTOR - FL_DATA_LO)
static uint8_t host_image, host_live;                              /* há algo guardado; a imagem é de uma cena */
static uint8_t host_booted;
static uint32_t host_us_rest, host_tick_rest, host_frame_ms, host_pad_up;
static int32_t host_out[2u * CTL];
static uint32_t host_out_at = CTL;                                 /* quadros já entregues do bloco atual */

static void host_flash_default(void)
{
    if (!host_image) memset(nor, 0xFF, sizeof nor);
}
static void host_frame(void)                                       /* main.c: uma volta do laço principal */
{
    ui_input();
    settings_poll();
    autosave_poll();
    smk_grid();
    ui_leds();
    smk_faders();
    ui_draw();
}
void jr106_cartucho_boot(void)
{
    host_flash_default();
    fm1_ms = 1000;
    host_ticks = fm1_ms * 1000u * FM1_TICKS_PER_US;
    fm1_in.frames = 1000;                                          /* as leituras já nascem assentadas */
    fm1_in.batt = 1023;
    persist_boot();
    settings_init();
    panel_init();
    felucca_init();
    song.master_q12 = MASTER_FULL;                                 /* o volume (K5) vem depois do motor */
    if (host_live) {                                               /* uma cena do Modo Live: o som como estava, */
        uint8_t prefs = ui_prefs;                                  /* não o patch de fábrica */
        int16_t p[P_COUNT];
        ui_prefs &= (uint8_t)~PREF_RESTORE_OFF;
        (void)autosave_boot(1);
        ui_prefs = prefs;
        memcpy(p, trk[0].p, sizeof p);
        jr_boot();
        memcpy(trk[0].p, p, sizeof p);
        jr_dirty = 1;
        jr_dirty_of = (uint16_t)jr_cur(TSEL);
    } else {
        (void)autosave_boot(1);
        jr_boot();
    }
    ui.msg_t = 0;
    scrn.idle = fm1_ms;
    lcd_fill(0, 0, 240, 240, T_BG);
    host_frame_ms = fm1_ms;
    host_frame();
    host_booted = 1;
}
void jr106_cartucho_controls(const host_controls_t *c)
{
    /* SELECT, ALGORITHM, PRESETS, KNOB 1..4 = K6 K7 K8 K1..K4. Na tela do Jr-106 cada knob é o seu; nas páginas do
     * Felucca valem os papéis, como nos outros firmwares da família */
    static const uint8_t JUNO[7] = {5, 6, 7, 0, 1, 2, 3}, ROLE[7] = {1, 2, 3, 4, 5, 6, 7};
    uint32_t i;
    fm1_in.buttons = c->buttons;
    fm1_in.pressed |= c->pressed;
    fm1_in.released |= c->released;
    for (i = 0; i < 7u; i++) {
        uint32_t e = (smk_k1_jr ? JUNO : ROLE)[i];
        fm1_in.enc_steps[e] = (int16_t)clamp(fm1_in.enc_steps[e] + c->encoders[i], -32768, 32767);
    }
    smk_bend14 = (int16_t)clamp(((int32_t)c->pitch - 511) * 16, -8192, 8191);
    smk_modw = (uint8_t)(c->mod * 127u / 1023u);
}
void jr106_cartucho_key(int key, int velocity) { smk__key_event((uint32_t)key, (uint32_t)velocity); }
void jr106_cartucho_pad(int pad, int velocity)
{
    uint32_t bit = 1u << pad;
    if (velocity) {
        if (host_pad_up & bit) smk__padq((uint32_t)pad, 0);
        host_pad_up &= ~bit;
        smk__padq((uint32_t)pad, (uint32_t)velocity);
    } else
        host_pad_up |= bit;                                        /* solta depois de um bloco: um toque curto soa */
}
void jr106_cartucho_fader(int fader, int value) { fm1_in.fader[fader] = (uint8_t)value; }
void jr106_cartucho_master(uint32_t value)
{
    int first = host_gain < 0.0f;
    smk_master = (int32_t)value;
    if (first || !host_booted || !smk_k1_jr) return;
    jr_view = 1;                                                   /* a tela mostra o volume, como os outros knobs */
    jr_hot = 4;
    jr_view_t = JR_VIEW_T;
    jr_say10("VOLUME", smk_master, 0, 1023);
}
static void host_block(void)                                       /* CTL amostras: relógio, controles e som */
{
    uint32_t i;
    host_us_rest += CTL * 1000u;
    fm1_ms += host_us_rest / FS;
    host_us_rest %= FS;
    host_tick_rest += CTL * 240000u;
    host_ticks += host_tick_rest / (FS / 100u);
    host_tick_rest %= FS / 100u;
    if (fm1_ms - host_frame_ms >= 16u) {
        host_frame_ms = fm1_ms;
        host_frame();
    } else {
        ui_input();
        smk_grid();
    }
    mix_block(host_out, CTL);
    if (!scope_mix)
        for (i = 1; i < CTL; i += 2u)
            scope_buf[scope_w++ & (SCOPE_N - 1u)] = (int16_t)clamp(host_out[2u * i], -32767, 32767);
    click_render(host_out, CTL);
    for (i = 0; host_pad_up && i < 16u; i++)
        if (host_pad_up >> i & 1u) smk__padq(i, 0);
    host_pad_up = 0;
    host_out_at = 0;
}
void jr106_cartucho_render(float *left, float *right, uint32_t n)
{
    float target = host_gain_to((uint32_t)smk_master);
    uint32_t i;
    for (i = 0; i < n; i++) {
        float g;
        if (host_out_at >= CTL) host_block();
        g = host_gain_step(target) / 32768.0f;
        left[i] = (float)host_out[2u * host_out_at] * g;
        right[i] = (float)host_out[2u * host_out_at + 1u] * g;
        host_out_at++;
    }
}
void jr106_cartucho_screen(uint16_t *dst)
{
    uint32_t i;
    for (i = 0; i < 240u * 240u; i++) dst[i] = (uint16_t)(host_fb[i] >> 8 | host_fb[i] << 8);
}
void jr106_cartucho_lights(uint32_t *buttons, uint32_t *dim, uint32_t *keys, uint32_t *pads)
{
    uint32_t i;
    *buttons = *dim = *keys = 0;
    for (i = 0; i < 18u; i++) *buttons |= (uint32_t)(fm1_led[i] != 0) << i;
    for (i = 0; i < 16u; i++) {
        uint32_t c = padled_rgb[i];
        pads[i] = (c & 0x00FF00u) << 8 | (c & 0xFF0000u) >> 8 | (c & 0xFFu);
    }
}
uint32_t jr106_cartucho_generation(void) { return host_generation; }
/* [0] = 1 quando há algo guardado, [1] = 1 quando é uma cena do Modo Live; depois, a área gravada */
uint32_t jr106_cartucho_store_size(void) { return 4u + HOST_STORE_SIZE; }
void jr106_cartucho_store_export(void *dst)
{
    uint8_t *p = (uint8_t *)dst;
    p[0] = 1; p[1] = host_live; p[2] = p[3] = 0;
    memcpy(p + 4, nor + HOST_STORE_LO, HOST_STORE_SIZE);
}
void jr106_cartucho_store_import(const void *src)
{
    const uint8_t *p = (const uint8_t *)src;
    if (p[0] != 1) return;
    memset(nor, 0xFF, sizeof nor);
    memcpy(nor + HOST_STORE_LO, p + 4, HOST_STORE_SIZE);
    host_live = p[1] == 1;
    host_image = 1;
}
int jr106_cartucho_store_now(void *dst)
{
    static uint8_t keep[HOST_STORE_SIZE];
    uint32_t generation = host_generation, k;
    int16_t p[P_COUNT];
    uint8_t live = host_live;
    track_t *t = TSEL;
    int bad;
    memcpy(keep, nor + HOST_STORE_LO, sizeof keep);
    memcpy(p, t->p, sizeof p);
    for (k = 0; k < 4u; k++)                                       /* os valores que ainda deslizam, no destino */
        if (jr_gl[k].on && jr_gl_of == jr_cur(t)) t->p[jr_gl[k].id] = jr_gl[k].to;
    project_capture(&proj_scratch);
    memcpy(t->p, p, sizeof p);
    proj_wire_gen++;
    bad = !proj_pack(&proj_wire, &proj_scratch) || st_save(OBJ_AUTOSAVE, &proj_wire, sizeof proj_wire) != 0;
    if (!bad) {
        host_live = 1;
        jr106_cartucho_store_export(dst);
    }
    host_live = live;
    memcpy(nor + HOST_STORE_LO, keep, sizeof keep);
    host_generation = generation;
    return bad;
}
