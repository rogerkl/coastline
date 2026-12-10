/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* GLO: global settings over four pages (GLO again, or SELECT, for the next):
 *   GLOBAL: the CPU debug line (CLAUDE.md); K1 QUALITY (alias control), K2 Lin FM OVERDRIVE, K3 DRIFT, K4 WOODINESS.
 *   CLOCK: K1 BPM (the internal clock), K2 SOURCE (INT, or MIDI clock in: tempo and transport from MIDI), K3 SWITCH
 *          (the project's: when a scene asked for while playing starts: at the BAR, at each lane's next STEP, when
 *          lane 1A ENDs its cycle; decision 33), K4 CPU (360 or 396 MHz, the unit's, from the next start once saved:
 *          app_cpu_396; decision 45).
 *   LFO, LFO SET: the four global LFOs (ui/lfo.c).
 *   MIDI: K1..K4 the MIDI channel that plays voice 1..4's A lane, its B lane on the next (1+2; decisions 5, 49), or OFF.
 *   BENCH: K1 quality, K2 voices rendered (1..4), K3 the worst case on them (OFF, ON, ON + FX: every send full, the
 *          delay's and the plate's longest; each voice's gate held open), K4 the view below: TABLE (AUTO's), PROFILE
 *          (where the render's time goes: the mean us a block of each part over the last second), CPU (what an
 *          operation costs on this core: bench/probe.h, run as the view opens), VOICE (the voices' own parts in us a
 *          block, voice.h VT_*, and each piece of the voice's loop in cycles a call: bench/vprobe.h, as it opens); the cores (always two, decision 42:
 *          one only after the second failed, and why). OCT+ runs AUTO: every quality with 1..4 voices, worst case on,
 *          then 4 with the FX, 2 s each, into the table (also over USB: tools/fm1_remote.py log, with the profile and
 *          the probe).
 *   USB: K1 PORT (decision 54): COMPUTER (a device: MIDI, audio and files with a computer) or HEADPHONES (the port a
 *          host: USB headphones play the output at MASTER, the speaker and jack muted; a USB MIDI device plays the
 *          voices as a computer's MIDI does). Not saved: every start a computer's. The state, and the stream's
 *          counters under the debug line (plat_usb_host_audio_stats, once a second).
 * Part of app.c (the unity build). */

#define GLO_PAGES 7u
enum { GP_GLOBAL, GP_CLOCK, GP_LFO, GP_LFOSET, GP_MIDI, GP_BENCH, GP_USB };
static const char *const GLO_TABS[GLO_PAGES] = {"GLOBAL", "CLOCK", "LFO", "LFO SET", "MIDI", "BENCH", "USB"};

/* the USB page's port (not saved) and what the host said */
static struct {
    uint8_t host;                                /* K1 PORT: 0 COMPUTER, 1 HEADPHONES (plat_usb_host) */
    uint8_t msg;                                 /* the host's last news since PORT: USBH_MSG_* (not ON, OFF) */
    uint32_t t_stats;
    plat_usbh_audio_t st;                        /* the stream's counters, read once a second */
} usbp;

static void usb_port(int host)
{
    usbp.host = (uint8_t)(host != 0);
    usbp.msg = USBH_MSG_NONE;
    usbp.st = (plat_usbh_audio_t){0};
    plat_usb_host(usbp.host);
    app_say("PORT", usbp.host ? "HEADPHONES" : "COMPUTER");
}

static void usb_frame(uint32_t now)              /* every frame: the host's news, said; the counters once a second */
{
    int m = plat_usb_host_msg();
    if (m != USBH_MSG_NONE && m != USBH_MSG_ON && m != USBH_MSG_OFF) {
        const char *nm = plat_usb_host_name();
        usbp.msg = (uint8_t)m;
        plat_usb_host_audio_stats(&usbp.st);     /* (after NO MIDI: whether it answered at all) */
        if (m == USBH_MSG_AUDIO)
            app_say("PLAYING", nm[0] ? nm : "HEADPHONES");
        else if (m == USBH_MSG_MIDI)
            app_say("MIDI DEVICE", nm);
        else if (m == USBH_MSG_LOST)
            app_say("USB", "LOST");
        else
            app_say("USB", "NOT SUPPORTED");
        if (set.group == GRP_GLO && set.glo_page == GP_USB)
            ui.redraw = 1;
    }
    if (usbp.host && now - usbp.t_stats >= 1000u) {
        usbp.t_stats = now;
        plat_usb_host_audio_stats(&usbp.st);
        if (set.group == GRP_GLO && set.glo_page == GP_USB)
            ui.redraw = 1;
    }
}
static const char *const QUALITY_NAME[QUALITY_N] = {"NONE", "ADAA", "2X", "4X"};

/* AUTO: every quality with 1..4 voices, the worst case on, then 4 + FX; 0.4 s to settle and 2 s measured each */
#define NBC (NVOICES + 1u)                       /* the table's columns: 1..4 voices, 4 + FX */
static struct {
    uint8_t on, q, c, measuring, have;
    uint32_t t;
    uint16_t peak10[QUALITY_N][NBC], avg10[QUALITY_N][NBC];
    uint8_t keep_quality, keep_voices, keep_worst, keep_running;
    uint8_t view;                                /* K4: BV_* (not kept) */
    uint16_t probe[PR_N];                        /* the CPU view's (cycles x 10) */
    uint16_t vprobe[VPR_N];                      /* the VOICE view's (cycles x 10) */
} bench;
enum { BV_TABLE, BV_PROFILE, BV_CPU, BV_VOICE, BV_N };
static const char *const BV_NAME[BV_N] = {"TABLE", "PROFILE", "CPU", "VOICE"};

static void bench_apply(void)
{
    set.quality = bench.q;
    set.bench_voices = (uint8_t)(bench.c < NVOICES ? bench.c + 1u : NVOICES);
    set.worst = bench.c < NVOICES ? 1u : 2u;
    bench.measuring = 0;
    bench.t = plat_ms();
    ui.redraw = 1;
}

static void bench_toggle(void)
{
    if (bench.on) {                              /* stopped (or done): as it was */
        bench.on = 0;
        set.quality = bench.keep_quality;
        set.bench_voices = bench.keep_voices;
        set.worst = bench.keep_worst;
        if (!bench.keep_running)
            tr_req = 2;
        app_say("AUTO", "STOPPED");
        return;
    }
    bench.keep_quality = set.quality;
    bench.keep_voices = set.bench_voices;
    bench.keep_worst = set.worst;
    bench.keep_running = clk.running;
    set.worst = 1;
    if (!clk.running)
        tr_req = 1;
    bench.on = 1;
    bench.have = 0;
    bench.q = 0;
    bench.c = 0;
    bench_apply();
    app_say("AUTO", "RUNNING");
}

static void bench_step(void)
{
    uint32_t now = plat_ms();
    if (!bench.on)
        return;
    if (!bench.measuring) {
        if (now - bench.t >= 400u) {             /* settled: measure */
            meas_reset = 1;
            bench.measuring = 1;
            bench.t = now;
        }
        return;
    }
    if (now - bench.t < 2000u || meas_reset)
        return;
    bench.peak10[bench.q][bench.c] = (uint16_t)meas_peak10;
    bench.avg10[bench.q][bench.c] = (uint16_t)(meas_n ? meas_sum10 / meas_n : 0u);
    bench.have++;
    if (++bench.c >= NBC) {
        bench.c = 0;
        bench.q++;
    }
    if (bench.q >= QUALITY_N) {
        bench_toggle();
        app_say("AUTO", "DONE");
        return;
    }
    bench_apply();
}

void app_log(void (*line)(const char *t))       /* the table over USB-MIDI (tools/fm1_remote.py log) */
{
    char t[48], u[16];
    uint32_t q, c;
    line("COASTLINE BENCH: % of a block, peak/mean");
    t[0] = 0;
    text_cat(t, "cores ");
    fixed_text((int32_t)cores_now(), 0, 0, u);
    text_cat(t, u);
    text_cat(t, plat_cpu_396() ? " at 396 MHz" : " at 360 MHz");
    text_cat(t, ", worst case, quality x voices");
    line(t);
    for (q = 0; q < QUALITY_N; q++)
        for (c = 0; c < NBC; c++) {
            if (q * NBC + c >= bench.have)
                goto rest;
            t[0] = 0;
            text_cat(t, QUALITY_NAME[q]);
            text_cat(t, " x");
            fixed_text(c < NVOICES ? (int32_t)c + 1 : (int32_t)NVOICES, 0, 0, u);
            text_cat(t, u);
            if (c == NVOICES)
                text_cat(t, " + FX");
            text_cat(t, ": ");
            fixed_text(bench.peak10[q][c], 1, 0, u);
            text_cat(t, u);
            text_cat(t, " / ");
            fixed_text(bench.avg10[q][c], 1, 0, u);
            text_cat(t, u);
            line(t);
        }
rest:
    {                                            /* the profile (us a block; log lines are short) and the probe */
        static const char *const W[4] = {"core: ", "matrix: ", "voice: ", "eq: "};
        line("profile, us: core = seq wait mix fx out mix2 fxd");
        for (c = 0; c < 4u; c++) {
            uint32_t a = c ? PF_MX + (c - 1u) * NVOICES : 0u, b = c ? a + NVOICES : PF_MX;
            t[0] = 0;
            text_cat(t, W[c]);
            for (q = a; q < b; q++) {
                fixed_text(pf_us[q], 0, 0, u);
                text_cat(t, u);
                text_cat(t, " ");
            }
            line(t);
        }
        t[0] = 0;                                /* (the sliced erase fell back to one window, decision 21) */
        text_cat(t, "erases that held the sound: ");
        fixed_text((int32_t)plat_flash_held(), 0, 0, u);
        text_cat(t, u);
        line(t);
        t[0] = 0;
        text_cat(t, "delay pass on core 1: ");
        fixed_text((int32_t)fxd1_shown, 0, 0, u);
        text_cat(t, u);
        text_cat(t, " % of blocks");
        line(t);
        t[0] = 0;                                /* the voices' own parts, then the voice probe */
        text_cat(t, "voices us: set ctl aud lpg sil: ");
        line(t);
        t[0] = 0;
        for (q = 0; q < VT_N; q++) {
            fixed_text(vt_us[q], 0, 0, u);
            text_cat(t, u);
            text_cat(t, " ");
        }
        line(t);
        line("voice probe, cycles a call x 10:");
        for (q = 0; q < VPR_N; q++) {
            t[0] = 0;
            text_cat(t, VPROBE_NAME[q]);
            text_cat(t, " ");
            fixed_text(bench.vprobe[q], 0, 0, u);
            text_cat(t, u);
            line(t);
        }
        line("probe, cycles an operation x 10:");
        for (q = 0; q < PR_N; q++) {
            t[0] = 0;
            text_cat(t, PROBE_NAME[q]);
            text_cat(t, " ");
            fixed_text(bench.probe[q], 0, 0, u);
            text_cat(t, u);
            line(t);
        }
    }
}

/* ------------------------------------------------------------------- input --- */
static void glo_button(void)                     /* GLO: the global pages; again, the next */
{
    if (set.group != GRP_GLO)
        set.group = GRP_GLO;
    else
        set.glo_page = (uint8_t)((set.glo_page + 1u) % GLO_PAGES);
}

static int glo_oct(uint32_t b)                   /* OCT+ on BENCH: AUTO (1: taken) */
{
    if (set.group != GRP_GLO || b != B_OCTUP || set.glo_page != GP_BENCH)
        return 0;
    bench_toggle();
    return 1;
}

static void midi_ch_turn(uint32_t v, int32_t e)  /* 1..16, then OFF */
{
    set.midi_ch[v] = (uint8_t)clamp((int32_t)set.midi_ch[v] + e, 0, MIDI_OFF);
}

static void glo_turn(uint32_t enc, int32_t e)
{
    int unit = 1;                                /* the unit's setting, or the project's (decision 20) */
    if (enc == EN_SELECT) {
        set.glo_page = (uint8_t)clamp((int32_t)set.glo_page + e, 0, GLO_PAGES - 1);
        return;
    }
    if (set.glo_page == GP_LFO) {                /* (ui/lfo.c: the project's, as their own) */
        lfo_page_turn(enc, e);
        return;
    }
    if (set.glo_page == GP_LFOSET) {
        lfoset_turn(enc, e);
        return;
    }
    if (enc < EN_K1)
        return;
    switch (set.glo_page) {
    case GP_USB:                                 /* (not saved) */
        if (enc == EN_K1 && (e > 0) != usbp.host)
            usb_port(e > 0);
        ui.redraw = 1;
        return;
    case GP_GLOBAL:
        if (enc == EN_K1)
            set.quality = (uint8_t)clamp((int32_t)set.quality + e, 0, QUALITY_N - 1);
        else if (enc == EN_K2)
            prj.overdrive = e > 0, unit = 0;
        else if (enc == EN_K3)
            prj.drift = (uint8_t)clamp((int32_t)prj.drift + accel(e), 0, 100), unit = 0;
        else
            prj.wood = (uint8_t)clamp((int32_t)prj.wood + accel(e), 0, 100), unit = 0;
        break;
    case GP_CLOCK:
        if (enc == EN_K1)
            prj.bpm = clampf((float)roundi(prj.bpm) + (float)accel(e), 20.0f, 300.0f), unit = 0;
        else if (enc == EN_K2)
            set.clock_src = e > 0 ? CLK_MIDI : CLK_INT;
        else if (enc == EN_K3)
            prj.sw = (uint8_t)clamp((int32_t)prj.sw + e, 0, SW_N - 1), unit = 0;
        else
            set.cpu396 = e > 0;
        break;
    case GP_MIDI:
        midi_ch_turn(enc - EN_K1, e);
        break;
    default:
        if (bench.on)
            return;
        if (enc == EN_K1)
            set.quality = (uint8_t)clamp((int32_t)set.quality + e, 0, QUALITY_N - 1);
        else if (enc == EN_K2)
            set.bench_voices = (uint8_t)clamp((int32_t)set.bench_voices + e, 1, NVOICES);
        else if (enc == EN_K3)
            set.worst = (uint8_t)clamp((int32_t)set.worst + e, 0, 2);
        else {                                   /* the view (not a setting) */
            bench.view = (uint8_t)clamp((int32_t)bench.view + e, 0, BV_N - 1);
            if (bench.view == BV_CPU)
                probe_run(bench.probe);
            else if (bench.view == BV_VOICE)
                vprobe_run(bench.vprobe);
            ui.redraw = 1;
            return;
        }
        break;
    }
    if (unit)
        unit_dirty = 1;
    else
        set_dirty = 1;
}

/* ------------------------------------------------------------------- draw --- */
static void debug_line(int32_t y)                /* CPU, the last second's peak, xruns; the last block's render */
{
    char t[48], u[16];
    uint32_t budget = APP_BLOCK * 1000000u / 44118u;
    t[0] = 0;
    text_cat(t, "CPU ");
    fixed_text((int32_t)plat_cpu_pct(), 0, 0, u);
    text_cat(t, u);
    text_cat(t, "%  PEAK ");
    fixed_text((int32_t)cpu_peak10, 1, 0, u);
    text_cat(t, u);
    text_cat(t, "%  XRUN ");
    fixed_text((int32_t)plat_xruns(), 0, 0, u);
    text_cat(t, u);
    cv_text(6, y, &FONT_XS, t, C_WHITE);
    if (save_us) {                               /* the last save (the flash erased in 1 ms windows, decision 21) */
        t[0] = 0;
        text_cat(t, "SAVE ");
        fixed_text((int32_t)((save_us + 500u) / 1000u), 0, 0, u);
        text_cat(t, u);
        text_cat(t, " MS");
        cv_text(234 - text_w(&FONT_T, t), y + 2, &FONT_T, t, C_GRAY);
    }
    t[0] = 0;
    text_cat(t, "RENDER ");
    fixed_text((int32_t)cpu_us, 0, 0, u);
    text_cat(t, u);
    text_cat(t, " OF ");
    fixed_text((int32_t)budget, 0, 0, u);
    text_cat(t, u);
    text_cat(t, " US  MEAN ");
    fixed_text((int32_t)cpu_avg10, 1, 0, u);
    text_cat(t, u);
    text_cat(t, "%  CORES ");
    fixed_text((int32_t)cores_now(), 0, 0, u);
    text_cat(t, u);
    cv_text(6, y + 16, &FONT_T, t, C_GRAY);
}

static void num_at(int32_t x, int32_t y, int32_t v, int dec, uint32_t col)   /* right-aligned at x */
{
    char t[16];
    fixed_text(v, dec, 0, t);
    cv_text(x - text_w(&FONT_T, t), y, &FONT_T, t, col);
}

static void draw_profile(void)                   /* the voices' parts down the left, core 1's own on the right */
{
    static const char *const RN[4] = {"SEQ", "MIX", "FX", "OUT"};
    static const uint8_t RI[4] = {PF_SEQ, PF_MIX, PF_FX, PF_OUT};
    static const char *const VN[NVOICES] = {"V1", "V2", "V3", "V4"};
    uint32_t v;
    cv_text(36, 4, &FONT_T, "MATRIX", C_GRAY);
    cv_text(90, 4, &FONT_T, "VOICE", C_GRAY);
    cv_text(128, 4, &FONT_T, "EQ", C_GRAY);
    cv_text(160, 4, &FONT_T, "WAIT", C_GRAY);
    num_at(234, 4, pf_us[PF_WAIT], 0, C_HI);
    for (v = 0; v < NVOICES; v++) {
        int32_t y = 18 + (int32_t)v * 13;
        cv_text(6, y, &FONT_T, VN[v], VOICE_RGB[v]);
        num_at(72, y, pf_us[PF_MX + v], 0, C_HI);
        num_at(114, y, pf_us[PF_VO + v], 0, C_HI);
        num_at(146, y, pf_us[PF_EQ + v], 0, C_HI);
        cv_text(160, y, &FONT_T, RN[v], C_GRAY);
        num_at(234, y, pf_us[RI[v]] + (RI[v] == PF_MIX ? pf_us[PF_MIX2] : RI[v] == PF_FX ? pf_us[PF_FXD] : 0u), 0,
               C_HI);                            /* (MIX and FX: both cores') */
    }
}

static void draw_probe(void)                     /* two columns of six */
{
    uint32_t k;
    for (k = 0; k < PR_N; k++) {
        int32_t x = k < 6u ? 6 : 124, y = 3 + (int32_t)(k % 6u) * 11;
        cv_text(x, y, &FONT_T, PROBE_NAME[k], C_GRAY);
        num_at(x + 108, y, bench.probe[k], 1, C_HI);
    }
}

static void draw_vprobe(void)                    /* the voices' own split (us a block, the four), then the pieces */
{
    static const char *const VT[VT_N] = {"SET", "CTL", "AUD", "LPG", "SIL"};
    uint32_t k;
    for (k = 0; k < VT_N; k++) {
        cv_text(6 + (int32_t)k * 46, 3, &FONT_T, VT[k], C_GRAY);
        num_at(46 + (int32_t)k * 46, 3, vt_us[k], 0, C_HI);
    }
    for (k = 0; k < VPR_N; k++) {
        int32_t x = 6 + (int32_t)(k / 5u) * 78, y = 16 + (int32_t)(k % 5u) * 11;
        cv_text(x, y, &FONT_T, VPROBE_NAME[k], C_GRAY);
        num_at(x + 72, y, bench.vprobe[k], 1, C_HI);
    }
}

static void ch_text(uint32_t v, char *t)
{
    if (set.midi_ch[v] >= MIDI_OFF) {
        t[0] = 0;
        text_cat(t, "OFF");
    } else {                                     /* lane A's, and lane B's after it (decision 49): 1+2 */
        fixed_text(set.midi_ch[v] + 1, 0, 0, t);
        if (midi_b_ch(set.midi_ch[v]) < MIDI_OFF) {
            char b[4];
            fixed_text((int32_t)midi_b_ch(set.midi_ch[v]) + 1, 0, 0, b);
            text_cat(t, "+");
            text_cat(t, b);
        }
    }
}

static void draw_usb(void)                       /* the page below the debug line */
{
    char t[80], u[16];                           /* (the counters' lines: 68 characters at most) */
    const int st = plat_usb_host_state(), hp = plat_usb_host_audio();
    const char *nm = plat_usb_host_name(), *big, *small;
    uint32_t col = C_HI;
    if (!usbp.host) {
        big = "COMPUTER";
        small = "MIDI, USB AUDIO AND FILES WITH A COMPUTER";
    } else if (st == USBH_CONNECTED) {
        big = hp ? "PLAYING" : "MIDI DEVICE";
        small = nm[0] ? nm : hp ? "HEADPHONES" : "";
    } else {
        const int bad = usbp.msg == USBH_MSG_LOST || usbp.msg == USBH_MSG_NOMIDI || usbp.msg == USBH_MSG_LOW;
        big = usbp.msg == USBH_MSG_LOST ? "LOST" : bad ? "NOT SUPPORTED" : "LOOKING";
        small = usbp.msg == USBH_MSG_LOW ? "A LOW-SPEED DEVICE" :
                usbp.msg != USBH_MSG_NOMIDI ? "POWER THEM: A POWERED ADAPTER OR HUB" :
                usbp.st.answered ? "NO 16-BIT STEREO AT 48 KHZ" : "NO ANSWER: ARE THEY POWERED?";
        col = bad ? C_WHITE : C_GRAY;
    }
    cv_text(6, 40, &FONT_B, big, col);
    cv_text(6, 64, &FONT_XS, small, C_DIM);
    if (!usbp.host) {
        cv_text(6, 82, &FONT_XS, "HEADPHONES: THE PORT A HOST,", C_DIM);
        cv_text(6, 96, &FONT_XS, "NO COMPUTER MEANWHILE", C_DIM);
        return;
    }
    t[0] = 0;                                    /* the stream's counters (plat_usb_host_audio_stats) */
    text_cat(t, "PKT ");
    fixed_text((int32_t)usbp.st.pkts, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  MISS ");
    fixed_text((int32_t)usbp.st.missed, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  DRY ");
    fixed_text((int32_t)usbp.st.dry, 0, 0, u);
    text_cat(t, u);
    if (usbp.st.frozen)                          /* the port's frame number stood still: paced by the port alone */
        text_cat(t, "  FN STILL");
    cv_text(6, 82, &FONT_T, t, C_GRAY);
    t[0] = 0;
    text_cat(t, "FILL ");
    fixed_text((int32_t)usbp.st.fill_lo, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "-");
    fixed_text((int32_t)usbp.st.fill_hi, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  TRIM ");
    fixed_text(usbp.st.ppm, 0, 0, u);
    text_cat(t, u);
    text_cat(t, " PPM  REF ");
    fixed_text((int32_t)usbp.st.refused, 0, 0, u);
    text_cat(t, u);
    cv_text(6, 96, &FONT_T, t, C_GRAY);
}

static void draw_glo(void)
{
    char t[40], u[16];
    uint32_t q, c;
    draw_top("GLO", C_HI, GLO_TABS, GLO_PAGES, set.glo_page);
    if (set.glo_page == GP_LFO || set.glo_page == GP_LFOSET) {   /* (ui/lfo.c; no debug line) */
        if (set.glo_page == GP_LFO)
            draw_lfo();
        else
            draw_lfoset();
        return;
    }
    if (set.glo_page != GP_BENCH) {
        cv_begin(240, 116, C_BLACK);
        debug_line(4);
        if (set.glo_page == GP_GLOBAL) {
            cv_text(6, 48, &FONT_XS, "QUALITY: ALIAS CONTROL OF ALL VOICES", C_DIM);
            cv_text(6, 64, &FONT_XS, "DRIFT, WOODINESS: CHARACTER", C_DIM);
        } else if (set.glo_page == GP_CLOCK) {
            t[0] = 0;
            text_cat(t, clk.running ? "PLAYING  " : "STOPPED  ");
            fixed_text(roundi(clk_bpm_now(&clk) * 10.0f), 1, 0, u);
            text_cat(t, u);
            text_cat(t, " BPM");
            cv_text(6, 48, &FONT_B, t, clk.running ? C_HI : C_GRAY);
            cv_text(6, 72, &FONT_XS, set.clock_src == CLK_MIDI ? "MIDI CLOCK: TEMPO AND START/STOP FROM MIDI" :
                                                               "PLAY STARTS AND STOPS", C_DIM);
            if ((int)set.cpu396 != plat_cpu_396())   /* (the start reads the saved choice) */
                cv_text(6, 90, &FONT_XS, set.cpu396 ? "CPU 396 MHZ FROM THE NEXT START: SAVE FIRST" :
                                                      "CPU 360 MHZ FROM THE NEXT START: SAVE FIRST", C_WHITE);
        } else if (set.glo_page == GP_USB) {
            draw_usb();
        } else {
            cv_text(6, 48, &FONT_XS, "A VOICE'S CHANNEL PLAYS ITS A LANE,", C_DIM);
            cv_text(6, 64, &FONT_XS, "THE NEXT CHANNEL ITS B LANE (1+2)", C_DIM);
        }
        cv_blit(0, 22);
        cv_begin(240, 102, C_BLACK);
        if (set.glo_page == GP_GLOBAL) {
            draw_knob(30, 28, (float)set.quality / 3.0f, 0, C_HI, "QUALITY", QUALITY_NAME[set.quality]);
            draw_knob(90, 28, prj.overdrive ? 1.0f : 0.0f, 0, C_HI, "OVERDRIVE", prj.overdrive ? "ON" : "OFF");
            fixed_text(prj.drift, 0, 0, t);
            text_cat(t, "%");
            draw_knob(150, 28, (float)prj.drift * 0.01f, 0, C_HI, "DRIFT", t);
            fixed_text(prj.wood, 0, 0, t);
            text_cat(t, "%");
            draw_knob(210, 28, (float)prj.wood * 0.01f, 0, C_HI, "WOODINESS", t);
        } else if (set.glo_page == GP_CLOCK) {
            fixed_text(roundi(prj.bpm), 0, 0, t);
            draw_knob(30, 28, (prj.bpm - 20.0f) / 280.0f, 0, C_HI, "BPM", t);
            draw_knob(90, 28, set.clock_src == CLK_MIDI ? 1.0f : 0.0f, 0, C_HI, "SOURCE",
                      set.clock_src == CLK_MIDI ? "MIDI" : "INT");
            draw_knob(150, 28, (float)prj.sw / (float)(SW_N - 1u), 0, C_HI, "SWITCH", SW_NAME[prj.sw % SW_N]);
            draw_knob(210, 28, set.cpu396 ? 1.0f : 0.0f, 0, C_HI, "CPU", set.cpu396 ? "396 MHZ" : "360 MHZ");
        } else if (set.glo_page == GP_USB) {
            draw_knob(42, 28, usbp.host ? 1.0f : 0.0f, 0, C_HI, "PORT", usbp.host ? "HEADPHONES" : "COMPUTER");   /* (the
                                                 * longer value clear of the edge) */
        } else {
            static const char *const V[NVOICES] = {"VOICE 1", "VOICE 2", "VOICE 3", "VOICE 4"};
            for (c = 0; c < NVOICES; c++) {
                ch_text(c, t);
                draw_knob(30 + 60 * (int32_t)c, 28, (float)set.midi_ch[c] / (float)MIDI_OFF, 0, VOICE_RGB[c], V[c], t);
            }
        }
        cv_blit(0, 138);
        return;
    }
    cv_begin(240, 144, C_BLACK);
    debug_line(4);
    {
        static const char *const KN[5] = {"K1 QUALITY", "K2 VOICES", "K3 WORST CASE", "K4 VIEW", "CORES"};
        static const char *const WHY[6] = {"", "MISREAD", "LATE", "BARRED", "FAULT", "NO ANSWER"};
        for (q = 0; q < 5u; q++) {
            int32_t y = 38 + (int32_t)q * 15;
            t[0] = 0;
            if (q == 0)
                text_cat(t, QUALITY_NAME[set.quality]);
            else if (q == 1)
                fixed_text(set.bench_voices, 0, 0, t);
            else if (q == 2)
                text_cat(t, set.worst == 2u ? "ON + FX" : set.worst ? "ON" : "OFF");
            else if (q == 3)
                text_cat(t, BV_NAME[bench.view]);
            else {                               /* (no knob: two, or one after the second core failed, and why) */
                int32_t why = plat_cpu2_gave_up();
                fixed_text((int32_t)cores_now(), 0, 0, t);
                text_cat(t, plat_cpu_396() ? " AT 396 MHZ" : " AT 360 MHZ");
                if (cores_now() == 1u && why >= 1 && why <= 5) {
                    text_cat(t, ": ");
                    text_cat(t, WHY[why]);
                }
            }
            cv_text(6, y, &FONT_XS, KN[q], C_GRAY);
            cv_text(234 - text_w(&FONT_XS, t), y, &FONT_XS, t, C_HI);
        }
    }
    t[0] = 0;
    text_cat(t, bench.on ? "OCT+ STOP   AUTO: " : "OCT+ AUTO");
    if (bench.on) {
        text_cat(t, QUALITY_NAME[bench.q]);
        text_cat(t, " X");
        fixed_text((int32_t)(bench.c < NVOICES ? bench.c + 1u : NVOICES), 0, 0, u);
        text_cat(t, u);
        if (bench.c == NVOICES)
            text_cat(t, " + FX");
    }
    cv_text(6, 114, &FONT_XS, t, bench.on ? C_WHITE : C_GRAY);
    cv_text(6, 130, &FONT_T, bench.view == BV_VOICE ? "VOICES: US A BLOCK; PIECES: CYCLES A CALL" :
                             bench.view == BV_PROFILE ? "MEAN US A BLOCK, THE LAST SECOND" :
                             bench.view == BV_CPU ? (plat_cpu_396() ? "CYCLES AN OPERATION AT 396 MHZ" :
                                                                      "CYCLES AN OPERATION AT 360 MHZ") :
                                                    "PEAK / MEAN % OF A BLOCK, WORST CASE", C_DIM);
    cv_blit(0, 22);
    cv_begin(240, 74, C_BLACK);
    if (bench.view == BV_PROFILE) {
        draw_profile();
        cv_blit(0, 166);
        return;
    }
    if (bench.view == BV_CPU) {
        draw_probe();
        cv_blit(0, 166);
        return;
    }
    if (bench.view == BV_VOICE) {
        draw_vprobe();
        cv_blit(0, 166);
        return;
    }
    /* the table: quality down, voices across */
    for (c = 0; c < NBC; c++) {
        if (c < NVOICES)
            fixed_text((int32_t)c + 1, 0, 0, u);
        else
            u[0] = '4', u[1] = '+', u[2] = 'F', u[3] = 'X', u[4] = 0;
        cv_text(42 + (int32_t)c * 39, 4, &FONT_T, u, C_GRAY);
    }
    for (q = 0; q < QUALITY_N; q++) {
        cv_text(6, 18 + (int32_t)q * 13, &FONT_T, QUALITY_NAME[q], C_GRAY);
        for (c = 0; c < NBC; c++) {
            if (q * NBC + c >= bench.have)
                continue;
            fixed_text(bench.peak10[q][c] / 10u, 0, 0, t);
            text_cat(t, "/");
            fixed_text(bench.avg10[q][c] / 10u, 0, 0, u);
            text_cat(t, u);
            cv_text(42 + (int32_t)c * 39, 18 + (int32_t)q * 13, &FONT_T, t, C_HI);
        }
    }
    cv_blit(0, 166);
}
