#!/usr/bin/env python3
"""Build an isolated, resettable host copy of SMKSYNTH's real SMK-37 application."""
import shutil
import sys
from pathlib import Path

source, out = (Path(value).resolve() for value in sys.argv[1:])
tree = out / "source"
shutil.rmtree(tree, ignore_errors=True)
(tree / "firmware/src").mkdir(parents=True)
(tree / "firmware/gen").mkdir(parents=True)
(tree / "tests").mkdir(parents=True)
for path in (source / "firmware/src").glob("*"):
    if path.suffix in (".c", ".h"):
        shutil.copy2(path, tree / "firmware/src" / path.name)
for path in (source / "firmware/gen").glob("*.h"):
    if path.name not in ("smksynth_brand.h", "obv_splash.h"):
        shutil.copy2(path, tree / "firmware/gen" / path.name)
# engine_init() can run again when the host recreates a cartridge. Rewind the
# upstream effect-memory allocator before rebuilding its delay lines.
fx_header = tree / "firmware/src/obv_fx.h"
fx_contents = fx_header.read_text()
fx_contents = fx_contents.replace(
    "static void fx_init(void)\n{\n    line_init",
    "static void fx_init(void)\n{\n    fx_used = 0;\n    memset(fx_mem, 0, sizeof fx_mem);\n    line_init",
    1,
)
fx_header.write_text(fx_contents)
# O app manda a roda de afinação com curso de +-511 (WheelReading.h), não o curto da roda física.
wheel = tree / "firmware/src/smk_wheel.h"
wheel_text = wheel.read_text()
assert "#define SMK_PW_SPAN0 80 " in wheel_text
wheel.write_text(wheel_text.replace("#define SMK_PW_SPAN0 80 ", "#define SMK_PW_SPAN0 511 ", 1))
host = (source / "tests/host.c").read_text()
# Keep the host's input, LCD and MIDI shims, while replacing its script/audio-file
# driver with the firmware's 30 Hz UI clock.
host = host.replace('static int mm_store_save(unsigned i,const void *p,unsigned n){if(host_mm_fail)',
                    'static int mm_store_save(unsigned i,const void *p,unsigned n){host_write_count[3]++;if(host_mm_fail)')
host = host.replace("static void host_qput(int i, int32_t v) { host_q[i][host_qw[i]++ % 64u] = v; }\nstatic int32_t host_qtake(int i) { return host_qr[i] == host_qw[i] ? -1 : host_q[i][host_qr[i]++ % 64u]; }", """static void host_qput(int i, int32_t v) {
    uint32_t w=__atomic_load_n(&host_qw[i],__ATOMIC_RELAXED),r=__atomic_load_n(&host_qr[i],__ATOMIC_ACQUIRE);
    if(w-r>=64u)return;host_q[i][w%64u]=v;__atomic_store_n(&host_qw[i],w+1u,__ATOMIC_RELEASE);
}
static int32_t host_qtake(int i) {
    uint32_t r=__atomic_load_n(&host_qr[i],__ATOMIC_RELAXED),w=__atomic_load_n(&host_qw[i],__ATOMIC_ACQUIRE);
    if(r==w)return -1;int32_t v=host_q[i][r%64u];__atomic_store_n(&host_qr[i],r+1u,__ATOMIC_RELEASE);return v;
}""")
host = host.replace("""    uint32_t b = host_edges;
    host_edges = 0;
    *released = host_rel;
    host_rel = host_rel_next;
    host_rel_next = 0;""", """    uint32_t b = __atomic_exchange_n(&host_edges, 0u, __ATOMIC_ACQ_REL);
    *released = __atomic_exchange_n(&host_rel, 0u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&host_rel, __atomic_exchange_n(&host_rel_next, 0u, __ATOMIC_ACQ_REL), __ATOMIC_RELEASE);""")
host = host.replace("static int32_t fm1_enc_take(uint32_t e) { int32_t v = host_enc[e % HOST_NENC]; host_enc[e % HOST_NENC] = 0; return v; }", "static int32_t fm1_enc_take(uint32_t e) { return __atomic_exchange_n(&host_enc[e % HOST_NENC], 0, __ATOMIC_ACQ_REL); }")
host = host.replace('''static void midi_send(uint32_t st, uint32_t d1, uint32_t d2) {
    unsigned i=host_midi_count++%256u;host_midi_sent[i][0]=st;host_midi_sent[i][1]=d1;host_midi_sent[i][2]=d2;
    printf("%6u ms  MIDI out %02X %u %u\\n", fm1_ms, st, d1, d2); }
''', '''static void midi_send(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; }
''')
host = "\n".join(line for line in host.splitlines() 
                 if not ("printf(" in line and " saved" in line)) + "\n"  # gravar roda na thread de audio: sem console
host = host.replace("static volatile uint32_t fm1_ms;", "static volatile uint32_t fm1_ms;\nstatic uint32_t smk_ui_clock_remainder;")
start = host.index("static void platform_poll(void)                 /* one call = one millisecond */")
end = host.index("\nint main(int argc, char **argv)", start)
host = host[:start] + r'''static void platform_poll(void)
{
    uint32_t elapsed = 33u;
    smk_ui_clock_remainder += 10u;
    if (smk_ui_clock_remainder >= 30u) { smk_ui_clock_remainder -= 30u; elapsed++; }
    fm1_ms += elapsed;
#if BOARD_SMK37
    fm1_in.frames += elapsed;
#endif
}
''' + host[end:]
host = host.replace("int main(int argc, char **argv)", "int smksynth_unused_host_main(int argc, char **argv)")
(tree / "tests/host.c").write_text(host)
app = tree / "firmware/src/obervave.c"
contents = (source / "firmware/src/obervave.c").read_text()
contents = contents.replace("ui_splash();", "lcd_fill(0, 0, 240, 240, C_PANEL); /* branded splash art is not redistributed */")
main_at = contents.index("static void app_main(void)\n{")
loop_at = contents.index("    for (;;) {", main_at)
loop_end = contents.index("\n    }\n}", loop_at)
boot = contents[main_at:loop_at]
boot = boot.replace("static void app_main(void)", "static void smk_app_boot(void)", 1)
boot = boot.replace("    uint32_t k, i, t_led = 0, t_scope = 0, t_page = 0, t_hdr = 0, leds_q = 1;\n    uint32_t swap_seen = 0, leds_prev = 0xFFFFFFFFu, glow = 0, glow_prev = 0xFFFFFFFFu, t_steps = 0, ticks_seen = 0;\n", "")
boot = boot.replace("    uint32_t smk_control_seen = smk_control_context();", "    smk_control_seen = smk_control_context();")
step_body = contents[loop_at + len("    for (;;) {\n"):loop_end]
for before, after in (
    ("if(mm_on){mm_poll();continue;}", "if(mm_on){mm_poll();return;}"),
    ("if(mm_return_poll())continue;", "if(mm_return_poll())return;"),
    ("b1_shown=1;}continue;}", "b1_shown=1;}return;}"),
    ("fm1_in.buttons)continue;", "fm1_in.buttons)return;"),
    ("if(dc_diag_poll(b,rel)){rec_down=0;continue;}", "if(dc_diag_poll(b,rel)){rec_down=0;return;}"),
    ("if(mm_on)continue;", "if(mm_on)return;"),
):
    step_body = step_body.replace(before, after)
state = """#if BOARD_SMK37
static uint32_t smk_control_seen;
static uint32_t smk_ui_step_reset = 1;
#endif
"""
contents = contents[:main_at] + state + boot + "}\n\nstatic void smk_app_step(void)\n{\n" + "    static uint32_t k, i, t_led, t_scope, t_page, t_hdr, leds_q = 1;\n    static uint32_t swap_seen, leds_prev = 0xFFFFFFFFu, glow, glow_prev = 0xFFFFFFFFu, t_steps, ticks_seen;\n" + "    if (smk_ui_step_reset) { k=i=t_led=t_scope=t_page=t_hdr=swap_seen=glow=t_steps=ticks_seen=0; leds_q=1; leds_prev=glow_prev=0xFFFFFFFFu; smk_ui_step_reset=0; }\n" + step_body + "\n}\n\nstatic void app_main(void) { smk_app_boot(); }\n" + contents[loop_end + len("\n    }\n}"):]
contents += r'''

/* Cartucho host bridge: all functions below call the upstream application and engine. */
void smksynth_cartucho_reset(void) {
    fm1_ms=0; memset(&fm1_in,0,sizeof fm1_in);
    smk_ui_clock_remainder=0; smk_ui_step_reset=1;
    dirty_hdr=dirty_page=dirty_tags=dirty_steps=1; /* sem isto a tela reaberta fica em branco */
    fm1_in.wheel[0]=511; fm1_in.wheel[1]=620;
    host_leds=0; host_glow=0; host_edges=host_rel=host_rel_next=0;
    memset(host_enc,0,sizeof host_enc); memset(host_q,0,sizeof host_q); host_qw[0]=host_qw[1]=host_qr[0]=host_qr[1]=0;
    keys_prev=clk_n=clk_t0=clk_last=idle_ok=0; memset(held_key,0,sizeof held_key); memset(key_step,0,sizeof key_step);
    page=PG_PERFORM; layer=layer_lock=layer_used=layer_t=layer_btn=rec_from_arp=0;
    seq_trk=seq_view=slot_sel=pat_used=pat_next=arm_k=arm_t=entry_n=pat_edit_t=pend_slot=pat_save_say=0;
    rec=pat_edited=pat_dirty=rec_down=rec_down_t=beat_seen=beat_t=rec_wait=0;
    step_held=-1; toast=0; smk_pads_held=smk_pad_t0=smk_step_vel=0;
}
void smksynth_cartucho_boot(void) { smk_app_boot(); }
void smksynth_cartucho_step(void) { smk_app_step(); }
void smksynth_cartucho_audio(int32_t *out, uint32_t n) {
    uint32_t dirty=0;
    keys_in(1);
    smk_outer((uint32_t)(KEY0 + 12 * keyboard_base_octave()),1,&dirty);
    smk_sustain_poll();
    smk_wheels();
    memset(out, 0, n * 2u * sizeof *out); /* o motor soma: platform.c tambem entrega zerado */
    app_audio(out, n);
}
void smksynth_cartucho_controls(uint32_t buttons, uint32_t notes, uint64_t keys,
    const int32_t *enc, const uint8_t *vel, const uint8_t *faders,
    uint16_t pitch, uint16_t mod, uint16_t pedal, uint16_t master)
{
    fm1_in.buttons = buttons; fm1_in.notes = notes; fm1_in.keys = keys;
    for (unsigned i=0;i<37u;i++) fm1_in.key_vel[i]=vel[i];
    for (unsigned i=0;i<4u;i++) fm1_in.fader[i]=faders[i];
    fm1_in.wheel[0]=pitch; fm1_in.wheel[1]=mod; fm1_in.pedal=pedal;
    smk_master=master;
    for (unsigned i=0;i<8u;i++) __atomic_fetch_add(&host_enc[i],enc[i],__ATOMIC_RELEASE);
}
void smksynth_cartucho_pad(int pad, int velocity)
{ if (pad>=0 && pad<16) host_qput(0, (pad<<8)|(velocity&0x7f)); }
void smksynth_cartucho_outer(int key, int velocity)
{ if (key>=0 && key<37) host_qput(1, (key<<8)|(velocity&0x7f)); }
void smksynth_cartucho_events(uint32_t pressed,uint32_t released)
{ __atomic_fetch_or(&host_edges,pressed,__ATOMIC_RELEASE); __atomic_fetch_or(&host_rel_next,released,__ATOMIC_RELEASE); }
uint64_t smksynth_cartucho_leds(void) { return host_leds; }
uint64_t smksynth_cartucho_glow(void) { return host_glow; }
uint32_t smksynth_cartucho_pad_rgb(int p) { return p>=0 && p<16 ? padled_rgb[p] : 0; }
uint16_t smksynth_cartucho_pixel(int p) { return p>=0 && p<240*240 ? fb[p] : 0; }
void smksynth_cartucho_display_copy(uint16_t *dst) { if (dst) memcpy(dst, fb, sizeof fb); }
uint32_t smksynth_cartucho_ms(void) { return fm1_ms; }
uint32_t smksynth_cartucho_generation(void) { return host_write_count[0]+host_write_count[1]+host_write_count[2]+host_write_count[3]; }
int smksynth_cartucho_test_store(uint8_t value) { uint8_t previous=0; int rc=settings_load(&previous,1); if(settings_save(&value,1)) return -1; return rc ? 0 : previous; }
uint32_t smksynth_cartucho_store_size(void) { return 8u+sizeof host_store+sizeof host_slot+sizeof host_perf+sizeof host_perf_len+sizeof host_mm+sizeof host_mm_len; }
void smksynth_cartucho_store_export(void *dst,uint32_t n) {
    uint8_t *p=(uint8_t *)dst; uint32_t magic=0x534D4B53u, size=n;
    if(!p||n!=smksynth_cartucho_store_size()) return;
    memcpy(p,&magic,4); memcpy(p+4,&size,4); p+=8;
    memcpy(p,host_store,sizeof host_store); p+=sizeof host_store;
    memcpy(p,host_slot,sizeof host_slot); p+=sizeof host_slot;
    memcpy(p,host_perf,sizeof host_perf); p+=sizeof host_perf;
    memcpy(p,host_perf_len,sizeof host_perf_len); p+=sizeof host_perf_len;
    memcpy(p,host_mm,sizeof host_mm); p+=sizeof host_mm;
    memcpy(p,host_mm_len,sizeof host_mm_len);
}
void smksynth_cartucho_store_import(const void *src,uint32_t n) {
    const uint8_t *p=(const uint8_t *)src; uint32_t magic=0,size=0;
    if(!p||n!=smksynth_cartucho_store_size()) { memset(host_store,0,sizeof host_store); memset(host_slot,0,sizeof host_slot); memset(host_perf,0,sizeof host_perf); memset(host_perf_len,0,sizeof host_perf_len); memset(host_mm,0,sizeof host_mm); memset(host_mm_len,0,sizeof host_mm_len); return; }
    memcpy(&magic,p,4); memcpy(&size,p+4,4); if(magic!=0x534D4B53u||size!=n) { smksynth_cartucho_store_import(0,0); return; } p+=8;
    memcpy(host_store,p,sizeof host_store); p+=sizeof host_store;
    memcpy(host_slot,p,sizeof host_slot); p+=sizeof host_slot;
    memcpy(host_perf,p,sizeof host_perf); p+=sizeof host_perf;
    memcpy(host_perf_len,p,sizeof host_perf_len); p+=sizeof host_perf_len;
    memcpy(host_mm,p,sizeof host_mm); p+=sizeof host_mm;
    memcpy(host_mm_len,p,sizeof host_mm_len);
}
/* O som de agora (os quatro timbres editados, o mixer, o padrao) numa imagem a parte: o que o usuario salvou fica igual.
 * Um padrao guarda junto os seus quatro sons (pattern_slot_save), e o boot volta a ele. */
int smksynth_cartucho_store_now(void *dst,uint32_t n) {
    static uint8_t keep_store[sizeof host_store], keep_slot[HOST_BLOB_SZ];
    static psnd_t keep_snd;
    uint32_t counts[4], at=set.pat%NPAT, dirty=snd_dirty, chg=snd_chg_t; int bad;
    memcpy(keep_store,host_store,sizeof host_store); memcpy(keep_slot,host_slot[at],sizeof keep_slot);
    memcpy(counts,host_write_count,sizeof counts); keep_snd=psnd[at];
    snd_capture(at);
    bad=settings_save(&set,sizeof set)||pattern_slot_save(at,&pat,&psnd[at]);
    if(!bad) smksynth_cartucho_store_export(dst,n);
    memcpy(host_store,keep_store,sizeof host_store); memcpy(host_slot[at],keep_slot,sizeof keep_slot);
    memcpy(host_write_count,counts,sizeof counts); psnd[at]=keep_snd; snd_dirty=dirty; snd_chg_t=chg;
    return bad;
}
'''
app.write_text(contents)
# The source's built-in SMK splash is backed by an unlicensed supplied logo; draw a neutral host splash instead.
ui = tree / "firmware/src/obv_ui.h"
contents = ui.read_text()
contents = contents.replace('#include "smksynth_brand.h"', '')
old = 'unsigned at=0;for(unsigned j=0;j<sizeof BRAND_RLE;j+=2){unsigned n=BRAND_RLE[j];uint16_t c=BRAND_PAL[BRAND_RLE[j+1]];while(n--){cv_px[at++]=swap16(blend565(C_PANEL,c,fade>256?256:fade));}}'
contents = contents.replace(old, 'for(unsigned y=0;y<120u;y++)for(unsigned x=0;x<240u;x++)cv_px[y*240u+x]=swap16(C_PANEL);')
ui.write_text(contents)
