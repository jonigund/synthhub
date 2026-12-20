#!/usr/bin/env python3
"""Create the build-only native host copy of FMini-1's real SMK application."""
import re
import shutil
import subprocess
import sys
from pathlib import Path

source, out = (Path(v).resolve() for v in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source, tree, ignore=shutil.ignore_patterns(".git", "build"))
# Do not compile the upstream branded splash image: its provenance permits use on FMini-1,
# not redistribution in Synth Hub. Keep the firmware's splash call as a clean background.
app = tree / "firmware/src/fmini_app.c"
s = app.read_text()
s = re.sub(r'#include "fmini_splash.h"\s*static void fa_splash\(void\).*?\n}\n',
           'static void fa_splash(void) { lcd_fill(0, 0, 240, 240, T_BG); }\n', s, count=1, flags=re.S)
app.write_text(s)
# O app manda a roda de afinação com curso de +-511 (WheelReading.h), não o curto da roda física.
wheel = tree / "firmware/src/main.c"
wheel_text = wheel.read_text()
assert "SPAN0 = 80," in wheel_text
wheel.write_text(wheel_text.replace("SPAN0 = 80,", "SPAN0 = 511,", 1))
for name in ("fm1_usb.h", "fm1_uart.h", "fm1_cpu1.h"):
    p = tree / "firmware/hal" / name
    if p.exists():
        t = p.read_text()
        t = re.sub(r'__asm__ volatile\("(?:csync|ssync|cli|sti)[^"\n]*" ::: "memory"\);',
                   '__asm__ volatile("" ::: "memory");', t)
        p.write_text(t)
# TRS MIDI is outside the host simulator; retain its API with inert nonblocking stubs.
(tree / "firmware/hal/smk_uart_tx.h").write_text(
    "#pragma once\n#include <stdint.h>\nstatic inline void smk_uart1_tx_init(void){}\n"
    "static inline void smk_uart1_tx_byte(uint32_t b){(void)b;}\n"
    "static inline uint32_t smk_uart1_tx_done(void){return 1u;}\n")
gen = tree / "firmware/src"
commands = [
    ("gen_aa_font.py", "ui_fonts.h", "--preset", "inter-tight"),
    ("gen_aa_icons.py", "ui_icons.h"),
    ("gen_aa_keycaps.py", "ui_keycaps.h"),
    ("gen_ui_palettes.py", "ui_palettes.h"),
    ("gen_tables.py", "felucca_tables.h"),
    ("gen_fm6_patches.py", "felucca_fm6.h"),
    ("gen_fmini_presets.py", "eng_fmini_presets.h"),
]
for row in commands:
    script, header, *args = row
    subprocess.run([sys.executable, str(tree / "tools" / script), str(gen / header), *args],
                   cwd=tree, check=True)

# Host flash maps the upstream SMK sectors into this firmware's FlashStore-backed region.
host = tree / "web/emu/felucca_web.c"
s = host.read_text()
s = "\n".join(f"#define {name} fmini1{name}" for name in
              ("_data_start", "_data_end", "_data_load", "_bss_start", "_bss_end",
               "_pool_start", "_pool_end", "_rt_start", "_rt_end", "_rt_load")) + "\n" + s
s = s.replace("static uint8_t nor[0x100000];", "static uint8_t nor[0x100000];\nstatic void *fmini1_flash_ctx;\nstatic const uint8_t *(*fmini1_flash_data)(void *,uint32_t);\nstatic int (*fmini1_flash_erase)(void *,uint32_t);\nstatic int (*fmini1_flash_write)(void *,uint32_t,const void *,uint32_t);\nstatic uint32_t fmini1_map(uint32_t *o,uint32_t n){uint32_t x=*o;if(x>=0x9D000u&&x<=0xBB000u&&n<=0xBB000u-x){*o=x<0xB7000u?0xA3000u+x-0x9D000u:0x97000u+x-0xB7000u;return 1;}return x>=0xC2000u&&x<=0xEB000u&&n<=0xEB000u-x;}")
s = s.replace("memcpy(dst, nor + off, n);\n    return 0;", "uint32_t m=off; if(fmini1_flash_data&&fmini1_map(&m,n)){const uint8_t*p=fmini1_flash_data(fmini1_flash_ctx,m);if(!p)return -1;memcpy(dst,p,n);return 0;}\n    memcpy(dst, nor + off, n);\n    return 0;")
s = s.replace("memset(nor + (off & ~4095u), 0xFF, 4096);\n    web_flash_writes++;", "uint32_t m=off&~4095u;if(fmini1_flash_erase&&fmini1_map(&m,4096u)){int rc=fmini1_flash_erase(fmini1_flash_ctx,m);if(rc)return rc;web_flash_writes++;return 0;}\n    memset(nor + (off & ~4095u), 0xFF, 4096);\n    web_flash_writes++;")
s = s.replace("for (i = 0; i < n; i++)\n        nor[off + i] &= s[i];", "uint32_t m=off;if(fmini1_flash_write&&fmini1_map(&m,n)){int rc=fmini1_flash_write(fmini1_flash_ctx,m,src,n);if(rc)return rc;web_flash_writes++;return 0;}\n    for (i = 0; i < n; i++)\n        nor[off + i] &= s[i];")
s += r'''
/* Cartucho adapter, appended to the isolated unity translation unit. */
static uint64_t fmini1_previous_keys;
static uint32_t fmini1_previous_pads;
void fmini1_cartucho_bind_flash(void *c,const uint8_t*(*d)(void*,uint32_t),int(*e)(void*,uint32_t),int(*w)(void*,uint32_t,const void*,uint32_t)){fmini1_flash_ctx=c;fmini1_flash_data=d;fmini1_flash_erase=e;fmini1_flash_write=w;}
void fmini1_cartucho_init(void){web_booted=0;web_boot_ms=web_last_frame=0;fm1_ms=web_ticks=web_samples_due=ring_w=ring_r=0;web_half=0;web_draws=web_flash_writes=0;fmini1_previous_keys=0;fmini1_previous_pads=0;memset(web_fb,0,sizeof web_fb);memset(ring,0,sizeof ring);memset(nor,0xff,sizeof nor);memset((void*)&fm1_in,0,sizeof fm1_in);memset(fm1_led,0,sizeof fm1_led);memset(padled_rgb,0,sizeof padled_rgb);web_power_on();web_boot_ms=fm1_ms + 30u;}
void fmini1_cartucho_controls(uint32_t b,uint64_t keys,uint32_t pads,const uint8_t*kv,const uint8_t*pv,const int32_t*enc,const uint8_t*f,uint16_t pitch,uint16_t mod,uint16_t pedal,uint16_t master){web_smk_buttons(b);if(enc)for(uint32_t i=0;i<7;i++)web_smk_enc(i,enc[i]);uint64_t changed=keys^fmini1_previous_keys;for(uint32_t i=0;i<37;i++)if((changed>>i)&1u)web_smk_key(i,(keys>>i)&1u?(kv?kv[i]:100u):0u);fmini1_previous_keys=keys;uint32_t pchange=pads^fmini1_previous_pads;for(uint32_t i=0;i<16;i++)if((pchange>>i)&1u)web_smk_pad(i,(pads>>i)&1u?(pv?pv[i]:100u):0u);fmini1_previous_pads=pads;for(uint32_t i=0;i<4;i++)web_smk_fader(i,f?f[i]:0);web_smk_wheel(0,pitch);web_smk_wheel(1,mod);fm1_in.pedal=pedal;smk_master=master;}
void fmini1_cartucho_render(float*l,float*r,int n){while(n>0){uint32_t k=(uint32_t)(n>1024?1024:n);web_render(k);memcpy(l,out_l,k*sizeof(float));memcpy(r,out_r,k*sizeof(float));l+=k;r+=k;n-=(int)k;}}
void fmini1_cartucho_flush_audio(void){ring_r=ring_w;}
void fmini1_cartucho_tick(void){web_ms();}
/* o autosave do proprio FMini-1, agora (autosave_poll, project.c) */
int fmini1_cartucho_store_now(void){if(!flash_ok)return -1;project_capture(&proj_scratch);proj_wire_gen++;
if(!proj_pack(&proj_wire,&proj_scratch)||st_save(OBJ_AUTOSAVE,&proj_wire,sizeof proj_wire)!=0)return -1;as.saved=as.seen=autosave_sig();return 0;}
uint16_t fmini1_cartucho_pixel(int i){return i>=0&&i<240*240?web_fb[i]:0;}
void fmini1_cartucho_display_copy(uint16_t *dst){if(dst)memcpy(dst,web_fb,sizeof web_fb);}
uint32_t fmini1_cartucho_buttons(void){return web_smk_leds();}
uint32_t fmini1_cartucho_keys(void){return (uint32_t)(fm1_in.keys>>5);}
uint32_t fmini1_cartucho_pad_rgb(int i){return i>=0&&i<16?padled_rgb[i]:0;}
uint32_t fmini1_cartucho_ms(void){return fm1_ms;}
int fmini1_cartucho_test_persist(uint8_t v){uint8_t old=0;uint32_t off=0xBA000u;if(st_read(off,&old,1))return -1;if(v!=255u&&(st_erase(off)||st_prog(off,&v,1)))return -1;if(v!=255u&&st_read(off,&old,1))return -1;return v==255u?old:(old==v);}
'''
host.write_text(s)
