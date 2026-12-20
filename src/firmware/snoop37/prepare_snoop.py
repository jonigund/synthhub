#!/usr/bin/env python3
import shutil
import subprocess
import sys
import re
import json
from pathlib import Path

source, out, host = map(Path, sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source, tree, ignore=shutil.ignore_patterns(".git", "build"))
# Upstream's checked-in browser adapter predates the SMK input declarations now
# consumed by seq.c. Patch only this disposable build copy, never the submodule.
preview = tree / "firmware/host/preview.c"
contents = preview.read_text()
contents = contents.replace(
    "static struct { volatile uint32_t notes, buttons; } fm1_in;",
    '#include "smk_input.h"',
)
contents = contents.replace(
    '#include "../src/core.h"',
    '#include "../src/core.h"\n'
    '#define MQ 32u\nstatic uint32_t midi_in_q[MQ], mi_r, mi_w;\n'
    'static void midi_out_event(uint32_t pkt) { (void)pkt; }',
)
contents = contents.replace('static void fm1_delay_ms(uint32_t ms) { (void)ms; }\n', '')
contents = contents.replace('#include "../src/usb.c"\n', '')
contents = contents.replace('#include "../src/midi_uart.c"\n', '')
contents = contents.replace('#include "../src/seq.c"', '#include "../src/smk_vel.h"\n#include "../src/smk_daw.h"\n#include "../src/seq.c"')
preview.write_text(contents)
# Cartucho runs the full SMK-37 app translation unit (UI, graphics, panel input,
# sequencer and DSP) against host HAL replacements. The application main loop is
# replaced only in this generated copy by cartucho_host_main.c.
felucca = tree / "firmware/src/felucca.c"
contents = felucca.read_text()
needle = '#include "main.c"'
if needle not in contents:
    raise SystemExit("felucca.c no longer has the expected main.c include")
contents = contents.replace(needle, '#include "cartucho_host_main.c"')
contents = contents.replace('#include "splash.c"', '/* Unlicensed upstream boot art omitted from the host app. */')
contents = contents.replace('#include "snoop_splash.c"', '/* Unlicensed upstream boot art omitted from the host app. */')
felucca.write_text(contents)
contents = felucca.read_text()
contents = contents.replace(
    '#include "libc.c"',
    '#define memset felucca_memset\n#define memcpy felucca_memcpy\n#define memcmp felucca_memcmp\n'
    '#include "libc.c"\n#undef memset\n#undef memcpy\n#undef memcmp')
felucca.write_text(contents)
shutil.copy2(host / "cartucho_host_main.c", tree / "firmware/host/cartucho_host_main.c")
usb = tree / "firmware/src/usb.c"
contents = usb.read_text().replace('#include "../hal/fm1_usb.h"', '#include "fm1_usb.h"')
usb.write_text(contents)
# The SMK HAL pulls time inline from the FM-1 timer header by a sibling include.
# Redirect that one dependency to Cartucho's host stub in this disposable copy.
input_header = tree / "firmware/hal/smk_input.h"
input_header.write_text(input_header.read_text().replace(
    '#include "fm1_time.h"', f'#include "{(host / "fm1_time.h").resolve()}"'))
xip_header = tree / "firmware/hal/fm1_xip.h"
xip = xip_header.read_text()
xip = xip.replace(
    'FM1_INLINE const uint8_t *fm1_xip_ptr(uint32_t off) { return (const uint8_t *)FM1_XIP(off); }',
    'extern const uint8_t *snoop37_host_flash_data(uint32_t);\n'
    'FM1_INLINE const uint8_t *fm1_xip_ptr(uint32_t off) { return snoop37_host_flash_data(off); }')
xip_header.write_text(xip)
# CPU barriers are meaningful only on the FM-1 core. The host build keeps the
# memory ordering while replacing the unsupported instruction with a compiler fence.
for name in ("fm1_usb.h", "fm1_uart.h", "smk_input.h", "fm1_time.h"):
    header = tree / "firmware/hal" / name
    if header.exists():
        text = re.sub(r'__asm__ volatile\("(?:csync|ssync|cli|sti)[^"\n]*" ::: "memory"\);',
                      '__asm__ volatile("" ::: "memory");', header.read_text())
        if name == "fm1_time.h":
            text = text.replace("static inline uint32_t fm1_ticks(void) { return FM1_T4_CNT; }",
                                "static inline uint32_t fm1_ticks(void) { return 0; }")
            text = text.replace("static inline uint32_t fm1_micros(void) { return FM1_T4_CNT / FM1_TICKS_PER_US; }",
                                "static inline uint32_t fm1_micros(void) { return 0; }")
        header.write_text(text)
# O app manda a roda de afinação com curso de +-511 (WheelReading.h), não o curto da roda física.
wheel = tree / "firmware/src/smk_wheel.h"
wheel_text = wheel.read_text()
assert "#define SMK_PW_SPAN0 80 " in wheel_text
wheel.write_text(wheel_text.replace("#define SMK_PW_SPAN0 80 ", "#define SMK_PW_SPAN0 511 ", 1))
gen = out / "generated"
gen.mkdir(parents=True, exist_ok=True)
for script, header in (("gen_tables.py", "felucca_tables.h"), ("gen_samples.py", "felucca_samples.h"),
                       ("gen_drumkits.py", "felucca_drumkits.h"), ("gen_fm6_patches.py", "felucca_fm6.h")):
    subprocess.run([sys.executable, str(tree / "tools" / script), str(gen / header)], cwd=tree, check=True)
subprocess.run([sys.executable, str(tree / "tools" / "gen_font.py"), str(gen / "felucca_font.h")],
               cwd=tree, check=True)
icon_meta = json.loads((tree / "assets/icons.json").read_text())
icon_ids = ["ICON_" + re.sub(r"[^A-Z0-9]", "_", str(name).upper())
            for name in icon_meta.get("names", [])]
icon_header = ["/* Names only; the upstream icon atlas is all rights reserved. */", "#pragma once",
               "#include <stdint.h>", f"#define ICON_CELL {int(icon_meta.get('cell', 12))}", "enum {"]
icon_header.extend(f"    {ident}," for ident in icon_ids)
icon_header.extend(["    ICON_COUNT", "};", "#define FELUCCA_ICONS_N 0"])
(gen / "felucca_icons.h").write_text("\n".join(icon_header) + "\n")
