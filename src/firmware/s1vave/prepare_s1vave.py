#!/usr/bin/env python3
"""Cópia de trabalho do S1Vave (build SMK-37) com o host de computador do próprio projeto, adaptado ao Synth Hub.

O TRADEMARK.md do projeto manda quem redistribui tirar o logotipo, a abertura e a marca pessoal do autor: os dois
arquivos de imagem nem são copiados, e o nome do firmware na tela vira texto comum. O crédito fica na tela Sobre.
"""
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from fm1_host import direct_pitch_wheel, obv_bridge, quiet_host, replace, split_loop  # noqa: E402

WHO = "s1vave"
source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source / "firmware", tree / "firmware",
                ignore=shutil.ignore_patterns("splash_s1vave.h", "logo_s1vave.h", "obv_splash.h"))
(tree / "tests").mkdir(parents=True)
host = quiet_host(source / "tests/host.c", WHO, (
    "settings_save(const void *p, uint32_t n)", "blob_save(uint32_t i, const void *p, uint32_t n)",
    "psect_save(uint32_t i, const void *p, uint32_t n)"))
host = replace(host, '!v2_done && getenv("OBV_V2")', "!v2_done && 0", WHO)
(tree / "tests/host.c").write_text(host)

wheel = tree / "firmware/src/smk_wheel.h"
wheel.write_text(direct_pitch_wheel(wheel.read_text(), WHO))

ui = tree / "firmware/src/obv_ui.h"
text = ui.read_text()
text = replace(text, '#include "logo_s1vave.h"\n',
               '#define LOGO_W 48\nstatic void draw_logo_small(int32_t x, int32_t y) { cv_text(x, y, &FONT_S, "S1VAVE", C_AMBER); }\n', WHO)
text = replace(text, "#define C_CYAN_LOGO RGB(14, 186, 251)           /* Exact Andrew GG electric cyan (#0ebafb) */\n", "", WHO)
splash = text.index("/* S1VAVE Boot Splash:")
end = text.index("static void ui_splash(void)", splash)
end = text.index("\n}\n", end) + 3
text = text[:splash] + "static void ui_splash(void) { lcd_fill(0, 0, 240, 240, C_PANEL); }\n" + text[end:]
ui.write_text(text)

app = tree / "firmware/src/s1vave.c"
text = split_loop(app.read_text(), (
    "    uint32_t k, i, t_led = 0, t_scope = 0, t_page = 0, t_hdr = 0, leds_q = 1;\n"
    "    uint32_t swap_seen = 0, leds_prev = 0xFFFFFFFFu, glow = 0, glow_prev = 0xFFFFFFFFu, t_steps = 0, ticks_seen = 0;\n"),
    WHO, (("if (smk_check(&redraw)) continue;", "if (smk_check(&redraw)) return;"),))
# A cena do Modo Live guarda o som de agora à parte, sem ocupar um programa nem um padrão do usuário.
text += r'''
static struct {
    uint8_t valid, edited, edited_b, pat_edited, tempo, arp_on, arp_type, arp_rate, note_pri, hold, rsv[6];
    patch_t live, live_b;
    pattern_t pat;
} host_scene;
''' + obv_bridge(WHO, ("host_store", "host_blob", "host_psect", "host_scene")) + r'''
void s1vave_cartucho_boot(void)
{
    s1vave_boot();
    if (host_scene.valid != 1) return;
    live = host_scene.live; edited = host_scene.edited;
    pat = host_scene.pat; pat_edited = host_scene.pat_edited;
    if (pat.trk[1].B_PROG > NPROG) pat.trk[1].B_PROG = 0;
    b_loaded = pat.trk[1].B_PROG;
    live_b = host_scene.live_b; edited_b = host_scene.edited_b;
    set.tempo = host_scene.tempo; ctl_tempo = set.tempo;
    ctl_arp_on = host_scene.arp_on; ctl_arp_type = host_scene.arp_type % NARP_TYPE;
    ctl_arp_rate = host_scene.arp_rate % NARP_RATE; ctl_note_pri = host_scene.note_pri;
    hold = host_scene.hold; ctl_hold = hold;
    memset(&host_scene, 0, sizeof host_scene);   /* daqui em diante vale o que esta tocando */
}
/* O que o usuario mandou salvar e ainda espera o silencio tambem vai para a imagem. */
int s1vave_cartucho_store_now(void *dst)
{
    static uint8_t keep_store[sizeof host_store], keep_blob[sizeof host_blob], keep_psect[sizeof host_psect];
    uint32_t i, generation = host_generation;
    int bad = 0;
    memcpy(keep_store, host_store, sizeof host_store);
    memcpy(keep_blob, host_blob, sizeof host_blob);
    memcpy(keep_psect, host_psect, sizeof host_psect);
    for (i = 0; i < NPSECT; i++) if (ps_dirty >> i & 1u) bad |= psect_save(i, &psect[i], sizeof psect[i]);
    if (pend_slot) bad |= blob_save(pend_slot - 1u, &pat_old, sizeof pat_old);
    bad |= settings_save(&set, sizeof set);
    memset(&host_scene, 0, sizeof host_scene);
    host_scene.valid = 1;
    host_scene.live = live;
    if (patch_pending_valid) prog_get(patch_pending, &host_scene.live);   /* a troca de programa a caminho */
    host_scene.live_b = live_b; host_scene.pat = pat; host_scene.pat.magic = PAT_MAGIC;
    host_scene.edited = (uint8_t)edited; host_scene.edited_b = (uint8_t)edited_b;
    host_scene.pat_edited = (uint8_t)(pat_edited || pat_dirty);
    host_scene.tempo = (uint8_t)ctl_tempo; host_scene.arp_on = (uint8_t)ctl_arp_on;
    host_scene.arp_type = (uint8_t)ctl_arp_type; host_scene.arp_rate = (uint8_t)ctl_arp_rate;
    host_scene.note_pri = (uint8_t)ctl_note_pri; host_scene.hold = (uint8_t)hold;
    if (!bad) s1vave_cartucho_store_export(dst);
    memset(&host_scene, 0, sizeof host_scene);
    memcpy(host_store, keep_store, sizeof host_store);
    memcpy(host_blob, keep_blob, sizeof host_blob);
    memcpy(host_psect, keep_psect, sizeof host_psect);
    host_generation = generation;
    return bad;
}
'''
app.write_text(text)
