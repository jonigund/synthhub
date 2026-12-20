/* Included at the end of the disposable upstream Felucca translation unit. */
#include "Snoop37Host.h"
static uint64_t cartucho_host_keys;
static uint16_t cartucho_host_pads;
static uint32_t cartucho_host_buttons;
static Snoop37HostInput cartucho_host_last_input;
static Snoop37HostFlash cartucho_host_flash;
static uint8_t cartucho_host_fader_last[4];
void isr_alnk0(void) {}

void snoop37_host_bind_flash(const Snoop37HostFlash *flash)
{
    if (flash) cartucho_host_flash = *flash;
}
const uint8_t *snoop37_host_flash_data(uint32_t offset)
{
    return cartucho_host_flash.data ? cartucho_host_flash.data(cartucho_host_flash.context, offset) : 0;
}
int snoop37_host_flash_erase(uint32_t offset)
{
    return cartucho_host_flash.erase ? cartucho_host_flash.erase(cartucho_host_flash.context, offset) : -1;
}
int snoop37_host_flash_write(uint32_t offset, const void *data, uint32_t size)
{
    return cartucho_host_flash.write ? cartucho_host_flash.write(cartucho_host_flash.context, offset, data, size) : -1;
}

void snoop37_host_init(void)
{
    /* The upstream target boots once, while Cartucho swaps and recreates
     * modules. Reset its singleton application state at every host init. */
    for (uint32_t key = 0; key < FM1_NKEY; ++key)
        smk__key_event(key, 0);
    for (uint32_t pad = 0; pad < SMK_NPAD; ++pad)
        smk__padq(pad, 0);
    fm1_in.buttons = fm1_in.pressed = fm1_in.released = 0;
    ui_input();
    daw_on = daw_local = daw_user = daw_rel = 0;
    daw_splash_t = daw_frame = 0;
    daw_splash_on = 0;
    daw_kbank = daw_fbank = daw_esel = 0;
    daw_bdown = 0;
    memset(daw_kval, 0, sizeof daw_kval);
    memset(daw_cv, 0, sizeof daw_cv);
    memset(daw_brel, 0, sizeof daw_brel);
    memset(daw_knob_t, 0, sizeof daw_knob_t);
    memset(daw_flast, 0xFF, sizeof daw_flast);
    memset(&song, 0, sizeof song);
    memset(trk, 0, sizeof trk);
    memset(&ui, 0, sizeof ui);
    memset(&panel, 0, sizeof panel);
    memset(&fm1_in, 0, sizeof fm1_in);
    memset(&fx, 0, sizeof fx);
    memset(dly_buf, 0, sizeof dly_buf);
    memset(cho_buf, 0, sizeof cho_buf);
    memset(rev_line, 0, sizeof rev_line);
    memset(rev_ap, 0, sizeof rev_ap);
    memset(rev_l, 0, sizeof rev_l);
    memset(rev_r, 0, sizeof rev_r);
    memset(wet_l, 0, sizeof wet_l);
    memset(wet_r, 0, sizeof wet_r);
    lc_l1 = lc_l2 = lc_r1 = lc_r2 = 0;
    dc_l = dc_r = dce_l = dce_r = 0;
    memset(lce, 0, sizeof lce);
    memset(usb_out, 0, sizeof usb_out);
    memset(vis_tap, 0, sizeof vis_tap);
    memset(&uo, 0, sizeof uo);
    memset(part_buf, 0, sizeof part_buf);
    memset(drum_buf, 0, sizeof drum_buf);
    memset(acc, 0, sizeof acc);
    memset(&djf, 0, sizeof djf);
    memset(tflt, 0, sizeof tflt);
    memset(ins, 0, sizeof ins);
    memset(eng_arena, 0, sizeof eng_arena);
    memset(eng_arena_own, 0, sizeof eng_arena_own);
    memset(&mkj, 0, sizeof mkj);
    memset((void *)mkj_band, 0, sizeof mkj_band);
    memset(note_hits, 0, sizeof note_hits);
    vis_hit = vis_kick_hit = 0;
    memset(vis_note, 0, sizeof vis_note);
    memset(esync_k, 0, sizeof esync_k);
    vage = 0;
    perf_bend = perf_modw = 0;
    memset(stq, 0, sizeof stq);
    memset(ext_note, 0, sizeof ext_note);
    memset(ext_trk, 0, sizeof ext_trk);
    kb_prev = 0;
    memset(kb_kind, 0, sizeof kb_kind);
    memset(kb_trk, 0, sizeof kb_trk);
    memset(kb_n, 0, sizeof kb_n);
    memset(kb_nt, 0, sizeof kb_nt);
    memset(kb_root, 0, sizeof kb_root);
    memset(kb_oct, 0, sizeof kb_oct);
    memset(mi_pen, 0, sizeof mi_pen);
    transport_req = panic_req = arp_keep_req = 0;
    memset(mo_set, 0, sizeof mo_set);
    memset(mo_ch, 0, sizeof mo_ch);
    mo_any = 0;
    memset(ly_bit, 0, sizeof ly_bit);
    memset(dyn_bit, 0, sizeof dyn_bit);
    ly_lock = LY_PLAY;
    kb_grid = 0;
    memset((void *)lk_q, 0, sizeof lk_q);
    lk_w = lk_r = 0;
    rec_wait = ci_on = ci_beat = rec_go = 0;
    ci_u = 0;
    ft_on = ft_bars = 0;
    ft_n = ft_t = ft_btn_mask = ft_drop_mask = ft_close_ms = 0;
    ft_trk = ft_btn_prev = ft_closed = 0;
    memset(ft_ev, 0, sizeof ft_ev);
    memset(held_key, 0, sizeof held_key);
    memset(held_dt, 0, sizeof held_dt);
    in_key = 0;
    memset(sus_on, 0, sizeof sus_on);
    memset(sus_wait, 0, sizeof sus_wait);
    memset(kh_set, 0, sizeof kh_set);
    memset(kh_mo, 0, sizeof kh_mo);
    memset(kh_mc, 0, sizeof kh_mc);
    memset(kh_phys, 0, sizeof kh_phys);
    pad_drum_on = 0;
    daw_isr = daw_edit = daw_oct = daw_pbank = 0;
    daw_kprev = 0;
    memset(daw_knote, 0, sizeof daw_knote);
    memset(daw_kch, 0, sizeof daw_kch);
    memset(daw_ktrk, 0, sizeof daw_ktrk);
    memset(daw_prel, 0, sizeof daw_prel);
    memset(daw_plocal, 0, sizeof daw_plocal);
    daw_pdown = daw_touch_pad = daw_last = daw_last_v = daw_last_n = 0;
    memset(daw_tog, 0, sizeof daw_tog);
    memset(daw_tog_t, 0, sizeof daw_tog_t);
    memset((void *)smk_extq, 0, sizeof smk_extq);
    memset(smk_pad_note, 0, sizeof smk_pad_note);
    smk_pad_pick = smk_pick_hits = 0;
    smk_pad_piano = smk_pad_grid = smk_pad_drums = smk_pad_steps = smk_pad_daw = 0;
    smk_extq_w = smk_extq_r = 0;
    fm1_remote_btn = 0;
    transport_req = 0;
    clk_beat = clk_pos = 0;
    knob_layout = 0;
    lim_classic = 0;
    rev_frz = fx_lowcut = 0;
    memset((void *)&lim_dac, 0, sizeof lim_dac);
    memset((void *)&lim_usb, 0, sizeof lim_usb);
    lim_dac.env = lim_usb.env = LIM_T;
    lim_dac.g = lim_usb.g = 32768;
    master_cur = -1;
    persist_boot();
    memset((void *)fm1_led, 0, sizeof fm1_led);
    memset((void *)padled_rgb, 0, sizeof padled_rgb);
    memset(snoop37_host_pixels, 0, sizeof snoop37_host_pixels);
    memset(&cartucho_host_last_input, 0, sizeof cartucho_host_last_input);
    fm1_ms = 0;
    settings_init();
    lcd_init();
    panel_init();
    for (uint32_t track = 0; track < G_COUNT; ++track)
        song.g[track] = GP[track].def;
    fm6_init();
    for (uint32_t track = 0; track < NTRK; ++track) {
        track_t *t = &trk[track];
        track_defaults(t);
        if (track < NPART) {
            set_engine_of(t, TRK_DEF[track][0]);
            apply_preset_to(t, TRK_DEF[track][1]);
            t->engine = t->eng_req;
        }
        track_defaults_steps(t);
    }
    TDRUM->p[P_E0] = DRUM_DEFAULT_KIT;
    song.sel = 0;
    song.master_q12 = 2048;
    autosave_resume(); /* so existe nas copias do Modo Live (snoop37_host_store_now) */
    layers_init();
    go_home();
    ui.force = 1;
    fm1_in.frames = 300;
    /* A primeira leitura vira o centro: a das rodas paradas (WheelReading.h), nao zero. */
    fm1_in.wheel[0] = 511;
    fm1_in.wheel[1] = 620;
    cartucho_host_keys = 0;
    cartucho_host_pads = 0;
    cartucho_host_buttons = 0;
    memset(cartucho_host_fader_last, 0xFF, sizeof cartucho_host_fader_last);
    ui_leds();
    ui_draw();
}

void snoop37_host_set_input(const Snoop37HostInput *input)
{
    if (!input)
        return;
    cartucho_host_last_input = *input;
    for (uint32_t key = 0; key < 37; ++key) {
        const uint64_t bit = (uint64_t)1 << key;
        if (((input->keys ^ cartucho_host_keys) & bit) != 0)
            smk__key_event(key, (input->keys & bit) ? input->keyVelocity[key] : 0);
        else if (input->keys & bit)
            fm1_in.key_vel[key] = input->keyVelocity[key];
    }
    cartucho_host_keys = input->keys;
    for (uint32_t pad = 0; pad < 16; ++pad) {
        const uint16_t bit = (uint16_t)(1u << pad);
        if (((input->pads ^ cartucho_host_pads) & bit) != 0)
            smk__padq(pad, (input->pads & bit) ? input->padVelocity[pad] : 0);
        else if (input->pads & bit)
            fm1_in.pad_press[pad] = input->padVelocity[pad];
    }
    cartucho_host_pads = input->pads;
    const uint32_t pressed = input->buttons & ~cartucho_host_buttons;
    const uint32_t released = cartucho_host_buttons & ~input->buttons;
    fm1_in.pressed |= pressed;
    fm1_in.released |= released;
    fm1_in.buttons = input->buttons;
    cartucho_host_buttons = input->buttons;
    for (uint32_t role = 0; role < 7; ++role)
        fm1_in.enc_steps[knob_of(role)] = (int16_t)(fm1_in.enc_steps[knob_of(role)] + input->encoderRoleDelta[role]);
    smk_master = input->master;
    for (uint32_t i = 0; i < 4; ++i)
        fm1_in.fader[i] = input->faders[i];
    for (uint32_t i = 0; i < 2; ++i)
        fm1_in.wheel[i] = input->wheels[i];
    fm1_in.pedal = input->pedal;
}

void snoop37_host_copy_inputs(Snoop37HostInput *input)
{
    if (input)
        *input = cartucho_host_last_input;
}

static void smk_faders(void)
{
    if (daw_on) {
        smk_fbank_new = 1;
        return;
    }
    if (smk_fbank_new) {
        smk_fbank_new = 0;
        for (uint32_t i = 0; i < 4; ++i) cartucho_host_fader_last[i] = 0xFF;
    }
    for (uint32_t i = 0; i < 4; ++i) {
        const uint8_t value = fm1_in.fader[i];
        int16_t *parameter;
        if (cartucho_host_fader_last[i] == 0xFF || fm1_in.frames < 200u) { cartucho_host_fader_last[i] = value; continue; }
        if (value == cartucho_host_fader_last[i]) continue;
        cartucho_host_fader_last[i] = value;
        if (smk_fbank == 1) parameter = &trk[i].p[P_TFLT];
        else if (smk_fbank == 2) parameter = i == TRK_DRUM ? &song.g[G_DRREV] : &trk[i].p[P_REV];
        else if (smk_fbank == 3) parameter = i == TRK_DRUM ? &song.g[G_DRDLY] : &trk[i].p[P_DLY];
        else parameter = i == TRK_DRUM ? &song.g[G_DRLVL] : &trk[i].p[P_LEVEL];
        *parameter = smk_fbank == 1 ? (int16_t)((int32_t)value - 64) : (int16_t)value;
        ui.force = 1;
    }
}

static void smk_wheels(void)
{
    static smk_pw_t pitch;
    static smk_mw_t mod;
    static uint8_t generation;
    if (fm1_in.frames < 300u) return;
    if (generation != wcal_gen) {
        const smk_pw_t p = {0}; const smk_mw_t m = {0};
        pitch = p; mod = m; generation = wcal_gen;
    }
    if (daw_on) {
        const int32_t bend = smk_pw_bend(&pitch, &wcal, fm1_in.wheel[0], fm1_ms, 2, 2);
        const int32_t wheel = smk_mw_val(&mod, &wcal, fm1_in.wheel[1]);
        daw_wheels(bend, wheel);
        perf_bend = daw_local ? (bend > 0 ? bend * (int32_t)bend_up : bend * (int32_t)bend_dn) / 2 : 0;
        perf_modw = daw_local ? wheel : 0;
        return;
    }
    perf_bend = smk_pw_bend(&pitch, &wcal, fm1_in.wheel[0], fm1_ms, bend_up, bend_dn);
    perf_modw = smk_mw_val(&mod, &wcal, fm1_in.wheel[1]);
}

void snoop37_host_tick_ui(void)
{
    fm1_ms += 33;
    fm1_in.frames += 1;
    ui_input();
    ui_leds();
    smk_faders();
    smk_wheels();
    /* The device main loop samples MASTER from the ADC and applies the native
     * SMK-37 five-power knob curve every UI tick. The host input is already
     * normalized to the same 0..1023 raw value. */
    if (!smk_master_hold)
        song.master_q12 = smk_master_q12((uint32_t)smk_master, lim_classic);
    ui_draw();
    padled_flush();
}

void snoop37_host_render(float *stereo)
{
    static uint64_t frames;
    int32_t block[CTL * 2];
    if (!stereo)
        return;
    /* TIMER4: 24 MHz, ou 80000/147 por amostra a 44,1 kHz. */
    frames += CTL;
    snoop37_host_ticks = (uint32_t)(frames * 80000u / 147u);
    mix_block(block, CTL);
    for (uint32_t i = 0; i < CTL * 2; ++i)
        stereo[i] = (float)clamp(block[i], -32768, 32767) / 32768.0f;
}

void snoop37_host_copy_display(uint16_t *pixels)
{
    if (pixels)
        memcpy(pixels, snoop37_host_pixels, sizeof snoop37_host_pixels);
}
void snoop37_host_copy_leds(uint8_t *buttons, uint32_t *pads)
{
    if (buttons)
        memcpy(buttons, fm1_led, sizeof fm1_led);
    if (pads)
        memcpy(pads, padled_rgb, sizeof padled_rgb);
}
void snoop37_host_play(int on) { transport_req = on ? 1u : 2u; }
size_t snoop37_host_pattern_size(void) { return sizeof(step_t) * NTRK * NSTEP; }
void snoop37_host_pattern_read(void *destination, size_t size)
{
    if (!destination || size != snoop37_host_pattern_size())
        return;
    step_t *out = (step_t *)destination;
    for (uint32_t t = 0; t < NTRK; ++t)
        memcpy(out + t * NSTEP, trk[t].step, sizeof trk[t].step);
}
void snoop37_host_pattern_write(const void *source, size_t size)
{
    if (!source || size != snoop37_host_pattern_size())
        return;
    const step_t *in = (const step_t *)source;
    for (uint32_t t = 0; t < NTRK; ++t)
        memcpy(trk[t].step, in + t * NSTEP, sizeof trk[t].step);
}
void snoop37_host_seed_sequence(void)
{
    step_t *step = &trk[0].step[0];
    memset(step, 0, sizeof(*step));
    step->note[0] = 60;
    step->n = 1;
    step->time = ST_NOTE;
    step->vel = 127;
    step->lvl = LV_NORM;
    step->rat = 0;
    trk[0].seq_active = 1;
    trk[0].p[P_LEVEL] = 127;
    song.g[G_BPM] = 120;
    transport_req = 1;
}
/* O projeto de trabalho na flash ligada agora (o autosave do Snoop37, project.c, que o laco deste host nao roda). */
int snoop37_host_store_now(void)
{
    if (!flash_ok)
        return -1;
    proj_capture(&autosave_buf);
    return st_save(OBJ_AUTOSAVE, &autosave_buf, sizeof autosave_buf);
}
