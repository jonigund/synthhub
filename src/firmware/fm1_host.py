"""Peças comuns aos prepare_*.py dos firmwares que usam o simulador da família Dinghy (Fm1HostModule.h)."""


def replace(text, old, new, who):
    if old not in text:
        raise SystemExit(f"prepare_{who}: trecho não encontrado: {old[:70]!r}")
    return text.replace(old, new, 1)


def direct_pitch_wheel(text, who):
    """A roda do app já vem centrada e calibrada: sem o aprendizado de curso da roda física."""
    text = replace(text, "#define SMK_PW_SPAN0 80 ", "#define SMK_PW_SPAN0 16384 ", who)
    text = replace(text, "w->plo = p - SMK_PW_SPAN0;", "w->plo = 32768 - SMK_PW_SPAN0;", who)
    text = replace(text, "w->phi = p + SMK_PW_SPAN0;", "w->phi = 32768 + SMK_PW_SPAN0;", who)
    return replace(text, "w->pc = p ? p : 1;", "w->pc = 32768;", who)


def split_loop(text, declarations, who, returns=()):
    """O laço infinito de app_main vira <id>_boot + <id>_step, um passo por quadro."""
    main_at = text.index("static void app_main(void)\n{")
    loop_at = text.index("    for (;;) {", main_at)
    loop_end = text.index("\n    }\n}", loop_at)
    boot = replace(text[main_at:loop_at], declarations, "", who)
    boot = replace(boot, "static void app_main(void)", f"static void {who}_boot(void)", who)
    step = text[loop_at + len("    for (;;) {\n"):loop_end]
    for old, new in returns:
        step = replace(step, old, new, who)
    return (text[:main_at] + boot + f"}}\n\nstatic void {who}_step(void)\n{{\n" +
            declarations.replace("    uint32_t", "    static uint32_t") + step +
            f"\n}}\n\nstatic void app_main(void) {{ {who}_boot(); }}\n" + text[loop_end + len("\n    }\n}"):])


def quiet_host(source, who, savers):
    """Host do projeto: mantém entradas, tela e armazenamento em RAM; troca o roteiro por um relógio de 30 Hz."""
    host = source.read_text()
    host = replace(host, 'static void midi_send(uint32_t st, uint32_t d1, uint32_t d2) { printf("%6u ms  MIDI out %02X %u %u\\n", fm1_ms, st, d1, d2); }',
                   "static void midi_send(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; }", who)
    host = "\n".join(line for line in host.splitlines() if " saved" not in line or "printf" not in line) + "\n"
    host = replace(host, "static volatile uint32_t fm1_ms;",
                   "static volatile uint32_t fm1_ms;\nstatic uint32_t host_clock_remainder, host_generation;", who)
    host = replace(host, ".wheel = {535, 620}", ".wheel = {32768, 620}", who)   # rodas paradas (host_pitch_raw)
    for name in savers:
        host = replace(host, f"static int {name}\n{{\n", f"static int {name}\n{{\n    host_generation++;\n", who)
    start = host.index("static void platform_poll(void)                 /* one call = one millisecond */")
    end = host.index("int main(int argc, char **argv)", start)
    host = host[:start] + """static void platform_poll(void)                 /* um quadro de interface: 1/30 s */
{
    uint32_t elapsed = 33u;
    host_clock_remainder += 10u;
    if (host_clock_remainder >= 30u) { host_clock_remainder -= 30u; elapsed++; }
    fm1_ms += elapsed;
#if BOARD_SMK37
    fm1_in.frames += elapsed;
#endif
}
""" + host[end:]
    return replace(host, "int main(int argc, char **argv)", "int host_unused_main(int argc, char **argv)", who)


# O volume (K5) anda amostra a amostra até o valor pedido; no máximo é exatamente 1.
MASTER = r'''
static float host_gain = -1.0f;
static float host_gain_to(uint32_t master) { float v = (float)master / 1023.0f; return v * v; }
static float host_gain_step(float target)
{
    float d = target - host_gain;
    if (host_gain < 0.0f || (d < 1e-5f && d > -1e-5f)) host_gain = target;
    else host_gain += d * 0.004f;
    return host_gain;
}
'''

CONTROLS = r'''
typedef struct { uint32_t buttons, pressed, released; uint64_t keys; uint16_t pitch, mod, pedal; int32_t encoders[7]; } host_controls_t;
static uint16_t host_pitch_raw(uint16_t v) { return (uint16_t)(32768 + ((int32_t)v - 511) * 32); }
static uint16_t host_mod_raw(uint16_t v) { return (uint16_t)(v ? 608u - (uint32_t)v * 123u / 1023u : 620u); }  /* para cima = leitura menor */
'''


def obv_bridge(who, store):
    """Ponte C da família OberVave: tudo chama o aplicativo e o motor originais, sempre na thread de áudio."""
    copy_out = " ".join(f"memcpy(p, &{name}, sizeof {name}); p += sizeof {name};" for name in store)
    copy_in = " ".join(f"memcpy(&{name}, p, sizeof {name}); p += sizeof {name};" for name in store)
    size = " + ".join(f"sizeof {name}" for name in store)
    return MASTER + CONTROLS + r'''
void @_cartucho_step(void) { @_step(); }
void @_cartucho_controls(const host_controls_t *c)
{
    fm1_in.buttons = c->buttons; fm1_in.keys = c->keys; fm1_in.notes = (uint32_t)(c->keys >> 5) & 0x07FFFFFFu;
    fm1_in.wheel[0] = host_pitch_raw(c->pitch); fm1_in.wheel[1] = host_mod_raw(c->mod);
    host_edges |= c->pressed; host_rel_next |= c->released;
    for (unsigned i = 0; i < 7u; i++) host_enc[i + 1u] += c->encoders[i];   /* 0 e o volume */
}
void @_cartucho_key(int key, int velocity)
{
    if (velocity) fm1_in.key_vel[key] = (uint8_t)velocity;
    if (key < 5 || key >= 32) host_qput(1, (key << 8) | velocity);   /* as das pontas vao por fila */
}
void @_cartucho_pad(int pad, int velocity) { host_qput(0, (pad << 8) | velocity); }
void @_cartucho_fader(int fader, int value) { fm1_in.fader[fader] = (uint8_t)value; }
void @_cartucho_master(uint32_t value) { smk_master = (int32_t)value; }
void @_cartucho_render(float *left, float *right, uint32_t n)
{
    static int32_t pcm[2u * HALF_FRAMES];
    uint32_t at, i;
    keys_in(1);
    smk_pads((uint32_t)(KEY0 + 12 * set.oct), &dirty_steps);   /* pads, pontas e rodas sem esperar o quadro */
    smk_wheels();
    for (at = 0; at < n;) {
        uint32_t k = n - at > HALF_FRAMES ? HALF_FRAMES : n - at;
        float target = host_gain_to((uint32_t)smk_master);
        memset(pcm, 0, sizeof pcm);                            /* o motor espera a saida zerada */
        app_audio(pcm, k);
        for (i = 0; i < k; i++) {
            float g = host_gain_step(target) / 32768.0f;
            left[at + i] = (float)pcm[2u * i] * g;
            right[at + i] = (float)pcm[2u * i + 1u] * g;
        }
        at += k;
    }
}
void @_cartucho_screen(uint16_t *dst) { memcpy(dst, fb, sizeof fb); }
void @_cartucho_lights(uint32_t *buttons, uint32_t *dim, uint32_t *keys, uint32_t *pads)
{
    unsigned i;
    *buttons = (uint32_t)host_leds & 0x3FFFFu; *dim = (uint32_t)host_glow & 0x3FFFFu; *keys = 0;
    for (i = 0; i < 16u; i++) {                                 /* verde << 16 | vermelho << 8 | azul */
        uint32_t c = padled_rgb[i];
        pads[i] = (c & 0x00FF00u) << 8 | (c & 0xFF0000u) >> 8 | (c & 0xFFu);
    }
}
uint32_t @_cartucho_generation(void) { return host_generation; }
uint32_t @_cartucho_store_size(void) { return (uint32_t)(SIZE); }
void @_cartucho_store_export(void *dst) { uint8_t *p = (uint8_t *)dst; COPY_OUT }
void @_cartucho_store_import(const void *src) { const uint8_t *p = (const uint8_t *)src; COPY_IN }
'''.replace("@", who).replace("SIZE", size).replace("COPY_OUT", copy_out).replace("COPY_IN", copy_in)
