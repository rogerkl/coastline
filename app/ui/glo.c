/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* GLO: global settings, and BENCH (GLO again, or SELECT).
 *   GLO: the CPU debug line (CLAUDE.md); K1 QUALITY (alias control), K2 Lin FM OVERDRIVE, K3 DRIFT, K4 WOODINESS.
 *   BENCH: K1 quality, K2 voices rendered (1..4), K3 the worst case on them, K4 cores (from the next start, SAVE first).
 *          OCT+ runs AUTO: every quality with 1..4 voices, worst case on, 2 s each, into a table (also over USB:
 *          tools/fm1_remote.py log).
 * Part of app.c (the unity build). */

static const char *const GLO_TABS[2] = {"GLOBAL", "BENCH"};
static const char *const QUALITY_NAME[QUALITY_N] = {"NONE", "ADAA", "2X", "4X"};

/* AUTO: every quality with 1..4 voices, the worst case on, 0.4 s to settle and 2 s measured each */
static struct {
    uint8_t on, q, c, measuring, have;
    uint32_t t;
    uint16_t peak10[QUALITY_N][NVOICES], avg10[QUALITY_N][NVOICES];
    uint8_t keep_quality, keep_voices, keep_worst, keep_playing;
} bench;

static void bench_apply(void)
{
    set.quality = bench.q;
    set.bench_voices = (uint8_t)(bench.c + 1u);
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
        set.playing = bench.keep_playing;
        app_say("AUTO", "STOPPED");
        return;
    }
    bench.keep_quality = set.quality;
    bench.keep_voices = set.bench_voices;
    bench.keep_worst = set.worst;
    bench.keep_playing = set.playing;
    set.worst = 1;
    set.playing = 1;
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
    if (++bench.c >= NVOICES) {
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
    fixed_text(two_cores ? 2 : 1, 0, 0, u);
    text_cat(t, u);
    text_cat(t, ", worst case, quality x voices");
    line(t);
    for (q = 0; q < QUALITY_N; q++)
        for (c = 0; c < NVOICES; c++) {
            if (q * NVOICES + c >= bench.have)
                return;
            t[0] = 0;
            text_cat(t, QUALITY_NAME[q]);
            text_cat(t, " x");
            fixed_text((int32_t)c + 1, 0, 0, u);
            text_cat(t, u);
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
static void glo_button(void)                     /* GLO: the global page; again, BENCH */
{
    if (set.group != GRP_GLO)
        set.group = GRP_GLO;
    else
        set.glo_page ^= 1u;
}

static void glo_press(uint32_t b)
{
    if (b == B_OCTUP && set.glo_page == 1u)
        bench_toggle();
}

static void glo_turn(uint32_t enc, int32_t e)
{
    if (enc == EN_SELECT) {
        set.glo_page = (uint8_t)clamp((int32_t)set.glo_page + e, 0, 1);
        return;
    }
    if (set.glo_page == 0u) {
        if (enc == EN_K1)
            set.quality = (uint8_t)clamp((int32_t)set.quality + e, 0, QUALITY_N - 1);
        else if (enc == EN_K2)
            set.overdrive = e > 0;
        else if (enc == EN_K3)
            set.drift = (uint8_t)clamp((int32_t)set.drift + accel(e), 0, 100);
        else if (enc == EN_K4)
            set.wood = (uint8_t)clamp((int32_t)set.wood + accel(e), 0, 100);
        else
            return;
    } else if (!bench.on) {
        if (enc == EN_K1)
            set.quality = (uint8_t)clamp((int32_t)set.quality + e, 0, QUALITY_N - 1);
        else if (enc == EN_K2)
            set.bench_voices = (uint8_t)clamp((int32_t)set.bench_voices + e, 1, NVOICES);
        else if (enc == EN_K3)
            set.worst = e > 0;
        else if (enc == EN_K4)
            set.cores = (uint8_t)clamp((int32_t)set.cores + e, 1, 2);
        else
            return;
    }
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
    fixed_text(two_cores ? 2 : 1, 0, 0, u);
    text_cat(t, u);
    cv_text(6, y + 16, &FONT_T, t, C_GRAY);
}

static void draw_glo(void)
{
    char t[40], u[16];
    uint32_t q, c;
    draw_top("GLO", C_HI, GLO_TABS, 2, set.glo_page);
    if (set.glo_page == 0u) {
        cv_begin(240, 116, C_BLACK);
        debug_line(4);
        cv_text(6, 48, &FONT_XS, "QUALITY: ALIAS CONTROL OF ALL VOICES", C_DIM);
        cv_text(6, 64, &FONT_XS, "DRIFT, WOODINESS: CHARACTER", C_DIM);
        cv_blit(0, 22);
        cv_begin(240, 102, C_BLACK);
        draw_knob(30, 28, (float)set.quality / 3.0f, 0, C_HI, "QUALITY", QUALITY_NAME[set.quality]);
        draw_knob(90, 28, set.overdrive ? 1.0f : 0.0f, 0, C_HI, "OVERDRIVE", set.overdrive ? "ON" : "OFF");
        fixed_text(set.drift, 0, 0, t);
        text_cat(t, "%");
        draw_knob(150, 28, (float)set.drift * 0.01f, 0, C_HI, "DRIFT", t);
        fixed_text(set.wood, 0, 0, t);
        text_cat(t, "%");
        draw_knob(210, 28, (float)set.wood * 0.01f, 0, C_HI, "WOODINESS", t);
        cv_blit(0, 138);
        return;
    }
    cv_begin(240, 144, C_BLACK);
    debug_line(4);
    {
        static const char *const KN[4] = {"K1 QUALITY", "K2 VOICES", "K3 WORST CASE", "K4 CORES"};
        for (q = 0; q < 4u; q++) {
            int32_t y = 40 + (int32_t)q * 17;
            t[0] = 0;
            if (q == 0)
                text_cat(t, QUALITY_NAME[set.quality]);
            else if (q == 1)
                fixed_text(set.bench_voices, 0, 0, t);
            else if (q == 2)
                text_cat(t, set.worst ? "ON" : "OFF");
            else {
                fixed_text(set.cores, 0, 0, t);
                if (set.cores != (two_cores ? 2u : 1u))
                    text_cat(t, " AT RESTART");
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
        fixed_text(bench.c + 1, 0, 0, u);
        text_cat(t, u);
    }
    cv_text(6, 112, &FONT_XS, t, bench.on ? C_WHITE : C_GRAY);
    cv_text(6, 130, &FONT_T, "PEAK / MEAN % OF A BLOCK, WORST CASE", C_DIM);
    cv_blit(0, 22);
    cv_begin(240, 74, C_BLACK);                  /* the table: quality down, voices across */
    for (c = 0; c < NVOICES; c++) {
        fixed_text((int32_t)c + 1, 0, 0, u);
        cv_text(52 + (int32_t)c * 47, 4, &FONT_T, u, C_GRAY);
    }
    for (q = 0; q < QUALITY_N; q++) {
        cv_text(6, 18 + (int32_t)q * 13, &FONT_T, QUALITY_NAME[q], C_GRAY);
        for (c = 0; c < NVOICES; c++) {
            if (q * NVOICES + c >= bench.have)
                continue;
            fixed_text(bench.peak10[q][c] / 10u, 0, 0, t);
            text_cat(t, "/");
            fixed_text(bench.avg10[q][c] / 10u, 0, 0, u);
            text_cat(t, u);
            cv_text(52 + (int32_t)c * 47, 18 + (int32_t)q * 13, &FONT_T, t, C_HI);
        }
    }
    cv_blit(0, 166);
}
