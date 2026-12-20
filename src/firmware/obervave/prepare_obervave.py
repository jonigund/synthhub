#!/usr/bin/env python3
"""Cópia de trabalho do OberVave (build SMK-37) com o host de computador do próprio projeto, adaptado ao Synth Hub."""
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from fm1_host import direct_pitch_wheel, obv_bridge, quiet_host, split_loop  # noqa: E402

WHO = "obervave"
source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source / "firmware", tree / "firmware")
(tree / "tests").mkdir(parents=True)
(tree / "tests/host.c").write_text(quiet_host(source / "tests/host.c", WHO, (
    "settings_save(const void *p, uint32_t n)", "blob_save(uint32_t i, const void *p, uint32_t n)",
    "slot_save(uint32_t i, const void *a, uint32_t na, const void *b, uint32_t nb)",
    "psect_save(uint32_t i, const void *p, uint32_t n)")))

wheel = tree / "firmware/src/smk_wheel.h"
wheel.write_text(direct_pitch_wheel(wheel.read_text(), WHO))

app = tree / "firmware/src/obervave.c"
text = split_loop(app.read_text(), (
    "    uint32_t k, i, t_led = 0, t_scope = 0, t_page = 0, t_hdr = 0, leds_q = 1;\n"
    "    uint32_t swap_seen = 0, leds_prev = 0xFFFFFFFFu, glow = 0, glow_prev = 0xFFFFFFFFu, t_steps = 0, ticks_seen = 0;\n"),
    WHO, (
        ("if (backup_poll()) { platform_poll(); continue; }", "if (backup_poll()) { platform_poll(); return; }"),
        ("link_control(); continue; }", "link_control(); return; }"),
        ("if (smk_check(&redraw)) continue;", "if (smk_check(&redraw)) return;")))
text += obv_bridge(WHO, ("host_store", "host_blob", "host_slot")) + r'''
void obervave_cartucho_boot(void) { obervave_boot(); }
/* O som de agora (os quatro timbres editados, o mixer, o padrao) numa imagem a parte: o que o usuario salvou fica
 * igual, e o que ele mandou salvar e ainda espera o silencio tambem vai. O boot volta ao padrao set.pat. */
int obervave_cartucho_store_now(void *dst) {
    static uint8_t keep_store[sizeof host_store], keep_slot[sizeof host_slot];
    static pattern_t now;
    static psnd_t keep_snd;
    uint32_t i, at=set.pat%NPAT, generation=host_generation; int bad=0;
    memcpy(keep_store,host_store,sizeof host_store); memcpy(keep_slot,host_slot,sizeof host_slot);
    for (i=0;i<NPSECT;i++) if (ps_dirty>>i&1u) bad|=psect_save(i,&psect[i],sizeof psect[i]);
    if (pend_slot) bad|=slot_save(pend_slot-1u,&pat_old,sizeof pat_old,&psnd[pend_slot-1u],sizeof psnd[0]);
    keep_snd=psnd[at];
    snd_capture(at);
    now=pat; now.magic=PAT_MAGIC;
    bad|=settings_save(&set,sizeof set)|slot_save(at,&now,sizeof now,&psnd[at],sizeof psnd[at]);
    if (!bad) obervave_cartucho_store_export(dst);
    memcpy(host_store,keep_store,sizeof host_store); memcpy(host_slot,keep_slot,sizeof host_slot);
    psnd[at]=keep_snd; host_generation=generation;
    return bad;
}
'''
app.write_text(text)
