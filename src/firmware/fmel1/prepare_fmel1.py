#!/usr/bin/env python3
"""Cópia de trabalho do FMEL-1 (build SMK-37) com o simulador de navegador do próprio projeto, adaptado ao Synth Hub."""
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from fm1_host import CONTROLS, MASTER, direct_pitch_wheel, replace  # noqa: E402

WHO = "fmel1"
source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source / "firmware", tree / "firmware")
shutil.copytree(source / "web/emu", tree / "web/emu", ignore=shutil.ignore_patterns("*.html", "*.js", "*.sh", "img"))

wheel = tree / "firmware/src/smk_wheel.h"
wheel.write_text(direct_pitch_wheel(wheel.read_text(), WHO))

host = tree / "web/emu/fm1_web.c"
text = host.read_text()
text = replace(text, "#include <stdint.h>\n", "#include <stdint.h>\n#include <string.h>\n", WHO)
text = replace(text, '#include "libc.c" ', '/* a libc do sistema */ ', WHO)
text = replace(text, ".wheel = {535, 620}", ".wheel = {32768, 620}", WHO)   # rodas paradas (host_pitch_raw)
text = replace(text, ".pedal = 1000, .fader = {127, 127, 127, 100}", ".pedal = 1000, .fader = {127, 127, 127, 127}", WHO)
# O relógio do simulador empurra o som para um anel com corte em 16 bits; aqui o bloco sai inteiro, em float.
start = text.index("#define RING 8192u")
end = text.index("EXPORT void web_boot(void)", start)
text = text[:start] + "static uint32_t booted;\n" + text[end:]
start = text.index("EXPORT float *web_out_l(void)")
end = text.index("EXPORT void web_keys(uint32_t mask)", start)
text = text[:start] + text[end:]
start = text.index("EXPORT void web_master(uint32_t v)")
end = text.index("EXPORT void web_midi(", start)
text = text[:start] + text[end:]
host.write_text(text)

app = tree / "firmware/src/mel.c"
app.write_text(app.read_text() + MASTER + CONTROLS + r'''
/* Ponte do Synth Hub: tudo abaixo chama o aplicativo e o motor originais, sempre na thread de audio. */
static uint32_t host_master = 1023, host_frames;   /* host_frames: amostras do bloco de 256 ja entregues */
static int32_t host_block[2u * HALF_FRAMES];
void fmel1_cartucho_controls(const host_controls_t *c)
{
    unsigned i;
    fm1_in.buttons = c->buttons; fm1_in.keys = c->keys; fm1_in.notes = (uint32_t)(c->keys >> 5) & 0x07FFFFFFu;
    web_pressed |= c->pressed; web_released |= c->released;
    fm1_in.wheel[0] = host_pitch_raw(c->pitch); fm1_in.wheel[1] = host_mod_raw(c->mod);
    fm1_in.pedal = (uint16_t)(1000u - (uint32_t)c->pedal * 900u / 1023u);   /* tomada vazia le alto */
    for (i = 0; i < 7u; i++) web_enc_acc[i + 1u] += c->encoders[i];
}
void fmel1_cartucho_key(int key, int velocity)
{
    if (velocity) fm1_in.key_vel[key] = (uint8_t)velocity;
    if (key < (int)SMK_KEY_F3 || key >= (int)SMK_KEY_F3 + 27) web_qput(1, (key << 8) | velocity);
}
void fmel1_cartucho_pad(int pad, int velocity) { web_pad((uint32_t)pad, (uint32_t)velocity); }
/* MIX, LOFI, FX e VOLUME: cada fader passa a valer quando se mexe nele; ate la, o som como e no FM-1 */
void fmel1_cartucho_fader(int fader, int value) { web_fader((uint32_t)fader, (uint32_t)value); }
void fmel1_cartucho_master(uint32_t value) { host_master = value; }
static void host_run_block(void)                       /* 256 amostras e os milissegundos delas, como no aparelho */
{
    static uint32_t rest;
    for (rest += HALF_FRAMES * 1000u; rest >= FS; rest -= FS) {
        fm1_ms++; fm1_in.frames++;
        app_loop();
    }
    memset(host_block, 0, sizeof host_block);
    app_audio(host_block, HALF_FRAMES);
    host_frames = 0;
}
/* A polarizacao do DRIVE assenta nos primeiros instantes, com um baque: passa antes de o som ir para fora */
void fmel1_cartucho_boot(void) { uint32_t i; web_boot(); for (i = 0; i < 90u; i++) host_run_block(); }
void fmel1_cartucho_render(float *left, float *right, uint32_t n)
{
    uint32_t i;
    float target = host_gain_to(host_master) * host_gain_to((uint32_t)fm1_in.fader[3] * 1023u / 127u);
    for (i = 0; i < n; i++, host_frames++) {
        float g;
        if (host_frames >= HALF_FRAMES) host_run_block();
        g = host_gain_step(target) / 32768.0f;
        left[i] = (float)host_block[2u * host_frames] * g;
        right[i] = (float)host_block[2u * host_frames + 1u] * g;
    }
}
void fmel1_cartucho_screen(uint16_t *dst) { memcpy(dst, web_fb, sizeof web_fb); }
void fmel1_cartucho_lights(uint32_t *buttons, uint32_t *dim, uint32_t *keys, uint32_t *pads)
{
    *buttons = web_led[0] & 0x3FFFFu; *dim = 0; *keys = web_led[1] & 0x07FFFFFFu;
    memcpy(pads, padled_rgb, sizeof padled_rgb);
}
uint32_t fmel1_cartucho_generation(void) { return web_set_writes; }
/* [0] = 1 quando ha algo guardado, [4..7] o tamanho, depois os ajustes */
uint32_t fmel1_cartucho_store_size(void) { return (uint32_t)(8u + sizeof web_set); }
void fmel1_cartucho_store_export(void *dst)
{
    uint8_t *p = (uint8_t *)dst;
    memset(p, 0, 8); p[0] = 1;
    memcpy(p + 4, &web_set_len, 4); memcpy(p + 8, web_set, sizeof web_set);
}
void fmel1_cartucho_store_import(const void *src)
{
    const uint8_t *p = (const uint8_t *)src;
    int32_t n;
    if (p[0] != 1) return;
    memcpy(&n, p + 4, 4);
    if (n < 0 || n > (int32_t)sizeof web_set) return;
    memcpy(web_set, p + 8, sizeof web_set); web_set_len = n;
}
int fmel1_cartucho_store_now(void *dst)
{
    mel_set_t keep = set;
    uint8_t *p = (uint8_t *)dst;
    int32_t n = (int32_t)sizeof set;
    _Static_assert(sizeof(mel_set_t) <= sizeof web_set, "os ajustes nao cabem no host");
    play_keep();
    memset(p, 0, 8u + sizeof web_set); p[0] = 1;
    memcpy(p + 4, &n, 4); memcpy(p + 8, &set, sizeof set);
    set = keep;
    return 0;
}
''')
