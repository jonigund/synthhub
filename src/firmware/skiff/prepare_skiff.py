#!/usr/bin/env python3
"""Prepare an isolated native host copy of Skiff and its generated UI/DSP assets."""
import shutil
import re
import subprocess
import sys
from pathlib import Path

source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
shutil.copytree(source, tree, ignore=shutil.ignore_patterns(".git", "build"))
# JieLi barriers are hardware instructions; host execution uses compiler fences only.
for name in ("fm1_usb.h", "fm1_uart.h"):
    header = tree / "firmware/hal" / name
    text = re.sub(r'__asm__ volatile\("(?:csync|ssync|cli|sti)[^"\n]*" ::: "memory"\);',
                  '__asm__ volatile("" ::: "memory");', header.read_text())
    header.write_text(text)
generated = out / "generated"
generated.mkdir(parents=True, exist_ok=True)

commands = [
    ("gen_aa_font.py", "ui_fonts.h", "--preset", "barlow-condensed"),
    ("gen_aa_icons.py", "ui_icons.h"),
    ("gen_aa_keycaps.py", "ui_keycaps.h"),
    ("gen_ui_palettes.py", "ui_palettes.h"),
    ("gen_pixel_font.py", "ui_pixfont.h"),
    ("gen_sprites.py", "ui_sprites.h"),
    ("gen_tables.py", "felucca_tables.h"),
    ("gen_fm6_patches.py", "felucca_fm6.h"),
    ("gen_samples.py", "felucca_samples.h"),
]
for command in commands:
    script, header, *args = command
    subprocess.run([sys.executable, str(tree / "tools" / script), str(generated / header), *args],
                   cwd=tree, check=True)

host = tree / "web/emu/felucca_web.c"
contents = host.read_text()
contents = contents.replace("#define FELUCCA_WEB 1", "#define FELUCCA_WEB 1\n#define FELUCCA_CPU2 0\n#define FELUCCA_ICONS 0")
# Include Skiff's real SMK control application in the host's normal UI frame.
contents = contents.replace('#include "../../firmware/src/ui_layer.c"',
                            '#include "../../firmware/src/ui_layer.c"')
contents = contents.replace('#include "../../firmware/src/bank.c"',
                            '#include "../../firmware/src/bank.c"\n'
                            'static uint32_t skiff_pad_rgb[16];\n'
                            'static void padled_set(uint32_t p,uint8_t r,uint8_t g,uint8_t b) { if(p<16u) skiff_pad_rgb[p]=(uint32_t)r<<16|(uint32_t)g<<8|b; }\n'
                            'static void padled_flush(void) {}\n'
                            'static int32_t skiff_pc,skiff_plo,skiff_phi,skiff_mlo,skiff_mhi,skiff_rest,skiff_prest,skiff_sb,skiff_sm,skiff_sp,skiff_sch,skiff_last; static uint32_t skiff_prev,skiff_moved;\n'
                            '#include "../../firmware/src/smk_ui.c"')
contents = contents.replace('#include "../../firmware/src/ui_input.c"',
    'static void fm1_led_key(uint32_t id,int on) { uint32_t c=id>>3; uint8_t m=(uint8_t)(1u<<(id&7u)); '
    'if(c<FM1_NCOL) { if(on) fm1_led[c]|=m; else fm1_led[c]&=(uint8_t)~m; } }\n'
    '#include "../../firmware/src/ui_input.c"')
contents = contents.replace('#include "../../firmware/src/main.c"',
    '#define SMK_TRIM_FLASH 0xC1000u\n'
    'static void smk_uart_tx_init(void) {}\nstatic void smk_uart_tx_tick(void) {}\n'
    'static int smk_trim_load(const uint8_t *p) { (void)p; return 0; }\n'
    '#include "../../firmware/src/main.c"')
# Lift state local to the SMK app into the generated unity so reset can clear it.
smk_ui = tree / "firmware/src/smk_ui.c"
smk = smk_ui.read_text()
smk = smk.replace('static int32_t pc, plo, phi, mlo, mhi, rest, prest, sb = 0, sm = 0, sp = 0, sch = -1;',
                  '/* Cartucho resettable file-scope state. */')
smk = smk.replace('static uint32_t prev;', '/* Cartucho resettable file-scope state. */')
smk = smk.replace('static int32_t last = -1;', '/* Cartucho resettable file-scope state. */')
smk = smk.replace('static uint32_t moved;', '/* Cartucho resettable file-scope state. */')
for name in ("pc", "plo", "phi", "mlo", "mhi", "rest", "prest", "sb", "sm", "sp", "sch", "prev", "last", "moved"):
    smk = re.sub(r"\b" + name + r"\b", "skiff_" + name, smk)
# O app manda a roda de afinação com curso de +-511 (WheelReading.h), não o curto da roda física.
assert "SPAN0 = 80," in smk
smk = smk.replace("SPAN0 = 80,", "SPAN0 = 511,", 1)
smk_ui.write_text(smk)
contents = contents.replace('    master_poll();\n', '    master_poll();\n    smk_ui_frame();\n')
contents = contents.replace('    fm1_ms++;\n', '    fm1_ms++;\n    fm1_in.frames++;\n')
contents = contents.replace('    panel_init();\n', '    panel_init();\n')
contents = contents.replace('    felucca_init();\n', '    felucca_init();\n    smk_ui_boot();\n')
contents = contents.replace('    fm1_in.frames++;\n', '    fm1_in.frames++;\n')
# Add SMK analog/control fields to the host simulator's input snapshot.
hostsim = tree / "tests/hostsim.c"
hostsim.write_text(hostsim.read_text().replace(
    'static struct { volatile uint32_t notes, buttons; uint8_t key_vel[37]; } fm1_in;',
    'static struct { volatile uint32_t notes, buttons; uint8_t key_vel[37]; '
    'uint8_t fader[4]; uint16_t wheel[2], pedal; uint32_t frames; } fm1_in;'))
contents = contents.replace('#define SMP_USER_XIP(k) ((const uint8_t *)nor + SMP_USER_BASE + (k) * SMP_USER_SIZE)',
                            'static const uint8_t *skiff_cartucho_xip(uint32_t);\n'
                            '#define SMP_USER_XIP(k) skiff_cartucho_xip(SMP_USER_BASE + (k) * SMP_USER_SIZE)')
# Replace local-only NOR access with calls into the persistent virtual flash.
contents = contents.replace('static uint32_t web_flash_writes;',
    'static uint32_t web_flash_writes;\n'
    'static void *skiff_flash_context;\n'
    'static const uint8_t *(*skiff_flash_data)(void *, uint32_t);\n'
    'static int (*skiff_flash_erase)(void *, uint32_t);\n'
    'static int (*skiff_flash_write)(void *, uint32_t, const void *, uint32_t);\n'
    'static int skiff_map_flash(uint32_t *off, uint32_t n) { uint32_t x=*off; '
    'if (x>=0x9D000u && x<=0xBB000u && n<=0xBB000u-x) { '
    '*off=x<0xB7000u ? 0xA3000u+(x-0x9D000u) : 0x97000u+(x-0xB7000u); return 1; } '
    'return x>=0xC2000u && x<=0xEB000u && n<=0xEB000u-x; }\n'
    'static const uint8_t *skiff_cartucho_xip(uint32_t off) { '
    'return skiff_flash_data ? skiff_flash_data(skiff_flash_context, off) : nor+off; }')
contents = contents.replace('static uint32_t web_booted, web_boot_ms, web_last_frame;',
                            'static uint64_t skiff_prev_keys; static uint32_t skiff_prev_pads;\n'
                            'static uint32_t web_booted, web_boot_ms, web_last_frame;')
contents = contents.replace('    memcpy(dst, nor + off, n);\n    return 0;',
    '    uint32_t mapped=off; if (skiff_flash_data && skiff_map_flash(&mapped,n)) { '
    'const uint8_t *p=skiff_flash_data(skiff_flash_context,mapped); if(!p) return -1; memcpy(dst,p,n); return 0; }\n'
    '    memcpy(dst, nor + off, n);\n    return 0;')
contents = contents.replace('    memset(nor + (off & ~4095u), 0xFF, 4096);\n    web_flash_writes++;\n    return 0;',
    '    uint32_t mapped=off & ~4095u; if (skiff_flash_erase && skiff_map_flash(&mapped,4096u)) { '
    'int rc=skiff_flash_erase(skiff_flash_context,mapped); if(rc) return rc; web_flash_writes++; return 0; }\n'
    '    memset(nor + (off & ~4095u), 0xFF, 4096);\n    web_flash_writes++;\n    return 0;')
contents = contents.replace('    for (i = 0; i < n; i++)\n        nor[off + i] &= s[i];\n    web_flash_writes++;\n    return 0;',
    '    uint32_t mapped=off; if (skiff_flash_write && skiff_map_flash(&mapped,n)) { '
    'int rc=skiff_flash_write(skiff_flash_context,mapped,src,n); if(rc) return rc; web_flash_writes++; return 0; }\n'
    '    for (i = 0; i < n; i++)\n        nor[off + i] &= s[i];\n    web_flash_writes++;\n    return 0;')
host.write_text(contents + r'''

/* Cartucho API. The engine, sequencing, panel UI, display and storage above are upstream Skiff code. */
void skiff_cartucho_bind_flash(void *ctx, const uint8_t *(*data)(void *, uint32_t),
                               int (*erase)(void *, uint32_t),
                               int (*write)(void *, uint32_t, const void *, uint32_t))
{ skiff_flash_context=ctx; skiff_flash_data=data; skiff_flash_erase=erase; skiff_flash_write=write; }
const uint8_t *skiff_cartucho_xip(uint32_t off);
void skiff_cartucho_init(void)
{
    skiff_pc=skiff_plo=skiff_phi=skiff_mlo=skiff_mhi=skiff_rest=skiff_prest=skiff_sb=skiff_sm=skiff_sp=skiff_prev=skiff_moved=0; skiff_sch=skiff_last=-1; smk_fbank=0;
    skiff_prev_keys=0; skiff_prev_pads=0;
    memset(smk_fd,0,sizeof smk_fd); memset(smk_extq,0,sizeof smk_extq); smk_extq_r=smk_extq_w=0;
    memset(smk_padq,0,sizeof smk_padq); smk_padq_r=smk_padq_w=0; memset(smk_pad_note,0,sizeof smk_pad_note);
    smk_pad_steps=smk_pedal=smk_kv_mode=0; memset(skiff_pad_rgb,0,sizeof skiff_pad_rgb);
    web_booted=0; web_boot_ms=web_last_frame=0; fm1_ms=0; web_ticks=0;
    web_half=web_samples_due=ring_w=ring_r=0; web_draws=web_flash_writes=0; web_master_adc=700;
    web_pressed=web_released=web_notes_pressed=0; memset(web_enc_steps,0,sizeof web_enc_steps);
    memset(fm1_led,0,sizeof fm1_led); memset(fm1_led_dim,0,sizeof fm1_led_dim);
    memset(fm1_led_breath,0,sizeof fm1_led_breath); memset(fm1_led_mid,0,sizeof fm1_led_mid);
    memset(fm1_in.key_vel,0,sizeof fm1_in.key_vel); memset(fm1_in.fader,0,sizeof fm1_in.fader);
    memset(fm1_in.wheel,0,sizeof fm1_in.wheel); fm1_in.notes=fm1_in.buttons=0;
    fm1_in.pedal=0; fm1_in.frames=0; memset(web_fb,0,sizeof web_fb);
    memset(ring,0,sizeof ring); web_power_on();
}
void skiff_cartucho_controls(uint32_t labels, uint32_t keys, const int32_t *enc, uint32_t master,
                             const uint8_t *faders, uint16_t pitch, uint16_t mod, uint16_t pedal,
                             uint64_t outer_keys, uint32_t pads, uint32_t extra_buttons,
                             const uint8_t *key_velocity, const uint8_t *pad_velocity)
{
    uint32_t i, mapped=0;
    static const uint8_t white[16]={0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
    web_buttons(labels & ((1u<<NB)-1u)); web_keys(keys & ((1u<<27)-1u));
    fm1_in.buttons |= extra_buttons & 15u;
    if (enc) for(i=0;i<NE;i++) web_enc(i,enc[i]);
    web_master(master>1023u?1023u:master);
    smk_master = master>1023u?1023u:master;
    for(i=0;i<4;i++) fm1_in.fader[i]=faders?faders[i]:0;
    fm1_in.wheel[0]=pitch; fm1_in.wheel[1]=615u-(mod*130u)/1023u; fm1_in.pedal=pedal;
    fm1_in.frames += 16;
    for(i=0;i<37;i++) if ((outer_keys>>i)&1u) {
        if(i>=5 && i<32) mapped |= 1u<<(i-5);
        if(key_velocity) fm1_in.key_vel[i]=key_velocity[i];
    }
    for(i=0;i<37;i++) if((i<5u || i>31u) && (((outer_keys^skiff_prev_keys)>>i)&1u)) {
        uint8_t v=(outer_keys&(1ull<<i)) && key_velocity ? key_velocity[i] : 0;
        smk_extq[smk_extq_w]=(uint16_t)(i<<8)|v; smk_extq_w=(uint8_t)((smk_extq_w+1u)%SMK_EXTQ);
    }
    skiff_prev_keys=outer_keys;
    if (smk_pad_steps) for(i=0;i<16;i++) if(((pads^skiff_prev_pads)>>i)&1u) {
        uint8_t v=(pads&(1u<<i)) ? (pad_velocity ? pad_velocity[i] : 100u) : 0u;
        smk_padq[smk_padq_w]=(uint16_t)(i<<8)|v; smk_padq_w=(uint8_t)((smk_padq_w+1u)%SMK_PADQ);
    }
    skiff_prev_pads=pads;
    for(i=0;i<16;i++) if((pads>>i)&1u) mapped |= 1u<<white[i];
    if (mapped) web_keys((keys | mapped) & ((1u<<27)-1u));
}
void skiff_cartucho_render(float *left,float *right,int count)
{ while(count>0) { uint32_t n=(uint32_t)(count>1024?1024:count),i; web_render(n); for(i=0;i<n;i++){left[i]=out_l[i];right[i]=out_r[i];} left+=n;right+=n;count-=(int)n; } }
void skiff_cartucho_flush_audio(void) { ring_r=ring_w; }
void skiff_cartucho_tick(void) { web_ms(); }
/* o autosave do proprio Skiff, agora: os padroes mexidos e depois o projeto (autosave_poll, project.c) */
int skiff_cartucho_store_now(void)
{
    int i, rc = 1;
    if (!flash_ok) return -1;
    for (i = 0; i < 64 && rc == 1; i++) rc = keep_poll();
    project_capture(&proj_scratch);
    proj_wire_gen++;
    if (!proj_pack2(&proj_wire, &proj_scratch, PROJ_SKF) || st_save(OBJ_AUTOSAVE, &proj_wire, PROJ_SKF->size) != 0)
        return -1;
    as.saved = as.seen = autosave_sig();
    as.round = as.soon = 0;
    return 0;
}
uint16_t skiff_cartucho_pixel(int i) { return web_fb[i]; }
void skiff_cartucho_display_copy(uint16_t *dst) { if (dst) memcpy(dst, web_fb, sizeof web_fb); }
uint32_t skiff_cartucho_buttons(void) { uint32_t b,m=0; for(b=0;b<NB;b++) { uint32_t id=panel.btn[b]; if((fm1_led[id>>3]>>(id&7u))&1u) m|=1u<<b; } for(b=0;b<4u;b++) if((fm1_led[b>>3]>>(b&7u))&1u) m|=1u<<(14u+b); return m; }
uint32_t skiff_cartucho_keys(void) { uint32_t i,m=0; for(i=0;i<27u;i++) { uint32_t id=24u+i; if((fm1_led[id>>3]>>(id&7u))&1u) m|=1u<<i; } return m; }
void skiff_cartucho_pad_rgb(int pad,uint8_t *r,uint8_t *g,uint8_t *b)
{ uint32_t c=skiff_pad_rgb[pad&15]; *r=(uint8_t)(c>>16); *g=(uint8_t)(c>>8); *b=(uint8_t)c; }
uint32_t skiff_cartucho_flash_writes(void) { return web_flash_writes; }
int skiff_cartucho_test_persist(uint8_t value)
{ uint8_t got=0; uint32_t off=0xB0000u; if(value!=0xFFu && (st_erase(off)||st_prog(off,&value,1))) return -1; if(st_read(off,&got,1)) return -1; return value==0xFFu ? got : got==value; }
''')
