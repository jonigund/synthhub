#!/usr/bin/env python3
"""Cópia de trabalho do Jr-106 (SMK-37 Pro) com as partes de hardware trocadas pelo painel do Synth Hub (jr106_host.c)."""
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from fm1_host import CONTROLS, MASTER, replace  # noqa: E402

WHO = "jr106"
source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
for part in ("firmware/src", "firmware/hal", "firmware/engines/src", "firmware/engines/tools", "tools", "assets"):
    shutil.copytree(source / part, tree / part)
(tree / "web").mkdir()
shutil.copy(source / "web/fukiai.ttf", tree / "web")
gen = tree / "build/gen"
gen.mkdir(parents=True)
# Os mesmos geradores de tools/build.py generate().
env = {**os.environ, "FELUCCA_JUNO": "1", "FELUCCA_SLICE": "0", "PYTHONDONTWRITEBYTECODE": "1"}
for script, target, *extra in (("gen_aa_font.py", "ui_fonts.h", "--preset", "inter-tight"),
                               ("gen_aa_icons.py", "ui_icons.h"), ("gen_aa_keycaps.py", "ui_keycaps.h"),
                               ("gen_ui_palettes.py", "ui_palettes.h"), ("gen_tables.py", "felucca_tables.h"),
                               ("gen_fm6_patches.py", "felucca_fm6.h"), ("gen_samples.py", "felucca_samples.h"),
                               ("gen_jr_logo.py", "jr_logo.h")):
    subprocess.run([sys.executable, tree / "tools" / script, gen / target, *extra], cwd=tree, env=env, check=True,
                   stdout=subprocess.DEVNULL)


def between(text, start, end):
    at = text.index(start)
    return text[at:text.index(end, at) if end else len(text)]


# Entradas: fica o estado, as teclas e os pads; sai tudo o que lê registradores.
path = tree / "firmware/hal/smk_input.h"
text = path.read_text()
for header in ("fm1_time.h", "fm1_gpio.h"):
    text = replace(text, f'#include "{header}"\n', "", WHO)
lock = between(text, "static inline uint32_t fm1__lock(void)", "static int32_t fm1_enc_take(uint32_t e)\n{")
text = (text[:text.index("/* ------------------------------------------------------------------ pins --- */")] +
        between(text, "static void smk__extq(", "static void smk__keys(") +
        between(text, "static void smk__padq(", "static void smk__pad(") +
        between(text, "static int32_t fm1_enc_take(uint32_t e)\n{", None))
assert "volatile uint32_t *)0x" not in text.split("/* ------", 2)[-1] and "cli" in lock
path.write_text(text)

# Laço principal: ficam a grade, os faders, as rodas e o estado de fábrica.
path = tree / "firmware/src/main.c"
text = path.read_text()
path.write_text(between(text, "#if BOARD_SMK37\n/* pads as a step grid", "static void fm1_fault(") +
                between(text, "static void felucca_init(void)", "/* The power-on LED sweep"))

# A saída vai inteira para o app, que tem folga de sobra: sem o limitador e o corte suave do fim, feitos para o
# alto-falante do teclado. O filtro de corrente contínua continua.
path = tree / "firmware/src/fx.c"
text = path.read_text()
limiter = between(text, "    al = *l < 0 ? -*l : *l;\n    ar = *r < 0", "}\n\n/* length of one division")
text = replace(text, limiter, "", WHO)
path.write_text(replace(text, "    int32_t al, ar, a;\n    *l = dc_block(", "    *l = dc_block(", WHO))

# No Synth Hub o K5 é sempre o volume geral. O que ele fazia foi para onde havia lugar: o tempo do delay no K1 da
# página FX (era o volume) e a profundidade do LFO no filtro no K8 da página DCO (era vazio). O VCA LEVEL continua
# nos faders (banco LEVEL).
path = tree / "firmware/src/jr106.c"
text = path.read_text()
for old, new in (
    ('"PORTA", "TUNE", ""};', '"PORTA", "TUNE", "VCF LFO"};'),
    ("P_LEVEL, P_GLIDE, 0, 0};", "P_LEVEL, P_GLIDE, 0, P_LD_FLT};"),
    ('{"VOLUME", "REV TYPE", "REV LEVEL", "DLY TYPE", "DLY TIME",',
     '{"DLY TIME", "REV TYPE", "REV LEVEL", "DLY TYPE", "VOLUME",'),
    (between(text, "        case 0:                                         /* VOLUME", "        case 1: {"),
     "        case 0: jr_gstep(JR_NF[0], G_JDTIME, s, role); return;\n"),
    ("        case 4: jr_gstep(JR_NF[4], G_JDTIME, s, role); return;\n", ""),
    (between(text, "    if (j == 7u) {                                      /* (K8 of the DCO page", "    if (j == 1u) {"), ""),
    ("JR_ID[j] == P_LD_PIT ? 0 : -32768);", "JR_ID[j] == P_LD_PIT || JR_ID[j] == P_LD_FLT ? 0 : -32768);"),
    ("    if (jr_page == JR_VCF) {\n        id = JR_IV[j];",
     "    if (j == 4u)\n        return clamp(smk_master, 0, 1023) * 100 / 1023;\n"
     "    if (jr_page == JR_VCF) {\n        id = JR_IV[j];"),
    ("{0, 0, 0, G_JDTYPE, G_JDTIME, 0, 0, 0};", "{G_JDTIME, 0, 0, G_JDTYPE, 0, 0, 0, 0};"),
    ("        if (j == 0u)\n            return clamp(smk_master, 0, 1023) * 100 / 1023;\n", ""),
    ("        if (j == 7u)\n            return 0;\n", ""),
    ('"ENV", "KYB", "LFO", "HPF"', '"ENV", "KYB", "VOL", "HPF"'),
    ('"NOI", "LVL", "POR", "TUN", ""}', '"NOI", "VOL", "POR", "TUN", "VCF"}'),
    ('{"VOL", "RTY", "REV", "DTY", "TIM",', '{"TIM", "RTY", "REV", "DTY", "VOL",'),
):
    text = replace(text, old, new, WHO)
path.write_text(text)

host = (Path(__file__).resolve().parent / "jr106_host.c").read_text()
(tree / "host").mkdir()
(tree / "host/jr106_host.c").write_text(replace(host, "/* @COMUM@ */\n", MASTER + CONTROLS, WHO))
