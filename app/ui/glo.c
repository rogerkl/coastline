/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* GLO: global settings over four pages (GLO again, or SELECT, for the next):
 *   GLOBAL: the CPU debug line (CLAUDE.md); K1 QUALITY (alias control), K2 Lin FM OVERDRIVE, K3 DRIFT, K4 WOODINESS.
 *   CLOCK: K1 BPM (the internal clock), K2 SOURCE (INT, or MIDI clock in: tempo and transport from MIDI), K3 SWITCH
 *          (the project's: when a scene asked for while playing starts: at the BAR, at each lane's next STEP, when
 *          lane 1A ENDs its cycle; decision 33).
 *   LFO, LFO SET: the four global LFOs (ui/lfo.c).
 *   MIDI: K1..K4 the MIDI channel that plays voice 1..4 (its A lane: decision 5), or OFF.
 *   BENCH: K1 quality, K2 voices rendered (1..4), K3 the worst case on them (OFF, ON, ON + FX: every send full, the
 *          delay's and the plate's longest); the cores (always two, decision 42: one only after the second failed, and
 *          why). OCT+ runs AUTO: every quality with 1..4 voices, worst case on, then 4 with the FX, 2 s each, into a
 *          table (also over USB: tools/fm1_remote.py log).
 * Part of app.c (the unity build). */

#define GLO_PAGES 6u
enum { GP_GLOBAL, GP_CLOCK, GP_LFO, GP_LFOSET, GP_MIDI, GP_BENCH };
static const char *const GLO_TABS[GLO_PAGES] = {"GLOBAL", "CLOCK", "LFO", "LFO SET", "MIDI", "BENCH"};
static const char *const QUALITY_NAME[QUALITY_N] = {"NONE", "ADAA", "2X", "4X"};

/* AUTO: every quality with 1..4 voices, the worst case on, then 4 + FX; 0.4 s to settle and 2 s measured each */
#define NBC (NVOICES + 1u)                       /* the table's columns: 1..4 voices, 4 + FX */
static struct {
    uint8_t on, q, c, measuring, have;
    uint32_t t;
    uint16_t peak10[QUALITY_N][NBC], avg10[QUALITY_N][NBC];
    uint8_t keep_quality, keep_voices, keep_worst, keep_running;
} bench;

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
    text_cat(t, ", worst case, quality x voices");
    line(t);
    for (q = 0; q < QUALITY_N; q++)
        for (c = 0; c < NBC; c++) {
            if (q * NBC + c >= bench.have)
                return;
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
            return;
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
        else
            return;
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
    if (save_us) {                               /* the last save (the flash stops the sound meanwhile) */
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

static void ch_text(uint32_t v, char *t)
{
    if (set.midi_ch[v] >= MIDI_OFF) {
        t[0] = 0;
        text_cat(t, "OFF");
    } else {
        fixed_text(set.midi_ch[v] + 1, 0, 0, t);
    }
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
        } else {
            cv_text(6, 48, &FONT_XS, "A NOTE ON A VOICE'S CHANNEL PLAYS ITS A LANE", C_DIM);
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
        static const char *const KN[4] = {"K1 QUALITY", "K2 VOICES", "K3 WORST CASE", "CORES"};
        static const char *const WHY[6] = {"", "MISREAD", "LATE", "BARRED", "FAULT", "NO ANSWER"};
        for (q = 0; q < 4u; q++) {
            int32_t y = 40 + (int32_t)q * 17;
            t[0] = 0;
            if (q == 0)
                text_cat(t, QUALITY_NAME[set.quality]);
            else if (q == 1)
                fixed_text(set.bench_voices, 0, 0, t);
            else if (q == 2)
                text_cat(t, set.worst == 2u ? "ON + FX" : set.worst ? "ON" : "OFF");
            else {                               /* (no knob: two, or one after the second core failed, and why) */
                int32_t why = plat_cpu2_gave_up();
                fixed_text((int32_t)cores_now(), 0, 0, t);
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
        fixed_text(bench.c < NVOICES ? bench.c + 1 : NVOICES, 0, 0, u);
        text_cat(t, u);
        if (bench.c == NVOICES)
            text_cat(t, " + FX");
    }
    cv_text(6, 112, &FONT_XS, t, bench.on ? C_WHITE : C_GRAY);
    cv_text(6, 130, &FONT_T, "PEAK / MEAN % OF A BLOCK, WORST CASE", C_DIM);
    cv_blit(0, 22);
    cv_begin(240, 74, C_BLACK);                  /* the table: quality down, voices across */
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
