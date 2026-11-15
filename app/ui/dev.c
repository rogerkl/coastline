/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Milestone 1's temporary pages (the EDIT pages replace VOICE in milestone 2):
 *   VOICE (EDIT): every panel parameter in a list: SELECT picks a row, K1 sets it, K2 finely. OCT-/OCT+ shift the keys.
 *   BENCH (GLO): the CPU debug line (CLAUDE.md); K1 quality, K2 copies (the voice rendered 1..4 times), K3 the worst
 *         case, K4 cores (from the next start). OCT+ runs AUTO: every quality with 1..4 copies, 2 s each, into a table
 *         (also over USB: tools/fm1_remote.py log).
 * Everywhere: PLAY starts and stops the pattern, SAVE saves the settings, the keys and MIDI play the voice.
 * Part of app.c (the unity build). */

enum { PAGE_VOICE, PAGE_BENCH };
enum { F_PCT, F_BIP, F_SEMI, F_CENT, F_RISE, F_FALL, F_RESP, F_ONSET, F_DECAY, F_ONOFF, F_TRACK, F_PAN };
#define R_CYCLE (-1)
#define R_TRACK (-2)
#define R_OD (-3)
typedef struct {
    const char *name;
    int8_t idx;                          /* VP_*, or R_* for the switches */
    uint8_t fmt;                         /* F_*: how it reads */
    float lo, hi, step, fine;            /* range, K1's step, K2's */
} row_t;
static const row_t ROWS[] = {
    {"PITCH", VP_PITCH, F_SEMI, -PITCH_RANGE, PITCH_RANGE, 1.0f, 0.1f},
    {"FINE", VP_FINE, F_CENT, -FINE_RANGE, FINE_RANGE, 5.0f, 1.0f},
    {"LIN FM", VP_LINFM, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"OVERTONE", VP_OVERTONE, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"OVERTONE CV", VP_OVT_ATT, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"MULTIPLY", VP_MULTIPLY, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"MULTIPLY CV", VP_MULT_ATT, F_BIP, -1.0f, 1.0f, 0.02f, 0.002f},
    {"RISE", VP_RISE, F_RISE, 0.0f, 1.0f, 0.01f, 0.0005f},
    {"FALL", VP_FALL, F_FALL, 0.0f, 1.0f, 0.01f, 0.0001f},
    {"SLOPE RESPONSE", VP_SLOPE_RESP, F_RESP, -1.0f, 1.0f, 0.05f, 0.01f},
    {"CYCLE", R_CYCLE, F_ONOFF, 0.0f, 0.0f, 0.0f, 0.0f},
    {"TRACK", R_TRACK, F_TRACK, 0.0f, 0.0f, 0.0f, 0.0f},
    {"ONSET", VP_ONSET, F_ONSET, 0.0f, 1.0f, 0.01f, 0.001f},
    {"SUSTAIN", VP_SUSTAIN, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"DECAY", VP_DECAY, F_DECAY, 0.0f, 1.0f, 0.01f, 0.001f},
    {"CONTOUR RESPONSE", VP_CONTOUR_RESP, F_PCT, 0.0f, 1.0f, 0.05f, 0.01f},
    {"BALANCE", VP_BALANCE, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"DYNAMICS", VP_DYNAMICS, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"MATH CH2", VP_MATH_ATT, F_BIP, -1.0f, 1.0f, 0.02f, 0.002f},
    {"LEVEL", VP_LEVEL, F_PCT, 0.0f, 1.0f, 0.02f, 0.002f},
    {"PAN", VP_PAN, F_PAN, -1.0f, 1.0f, 0.05f, 0.01f},
    {"LIN FM OVERDRIVE", R_OD, F_ONOFF, 0.0f, 0.0f, 0.0f, 0.0f},
};
#define NROWS ((uint32_t)(sizeof ROWS / sizeof ROWS[0]))
#define VIS_ROWS 9u
static const char *const QUALITY_NAME[QUALITY_N] = {"NONE", "ADAA", "2X", "4X"};
static const char *const TRACK_NAME[TRACK_N] = {"OFF", "CAL", "LOCK"};

static struct {
    uint8_t page, row, top, redraw;
    uint32_t btn, keys;
    char msg[2][24];
    uint32_t msg_until, drawn_at;
} ui;

/* AUTO: every quality with 1..4 copies, the worst case on, 0.4 s to settle and 2 s measured each */
static struct {
    uint8_t on, q, c, measuring, have;
    uint32_t t;
    uint16_t peak10[QUALITY_N][COPIES_MAX], avg10[QUALITY_N][COPIES_MAX];
    uint8_t keep_quality, keep_copies, keep_worst, keep_playing;
} bench;

/* ------------------------------------------------------------------- text --- */
static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

/* v / 10^dec in decimals ("12.3"), a '+' before a positive one if plus */
static void fixed_text(int32_t v, int dec, int plus, char *b)
{
    char t[16];
    int n = 0, digits = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
        if (++digits == dec)
            t[n++] = '.';
    } while (u || digits <= dec);
    if (v < 0)
        *b++ = '-';
    else if (plus && v > 0)
        *b++ = '+';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static int32_t roundi(float x) { return (int32_t)fm_floorf(x + 0.5f); }

static void time_text(float s, char *t)  /* 0.20MS, 12.3MS, 456MS, 1.23S, 12.3S */
{
    if (s < 0.001f) {
        fixed_text(roundi(s * 100000.0f), 2, 0, t);
        text_cat(t, "MS");
    } else if (s < 0.1f) {
        fixed_text(roundi(s * 10000.0f), 1, 0, t);
        text_cat(t, "MS");
    } else if (s < 1.0f) {
        fixed_text(roundi(s * 1000.0f), 0, 0, t);
        text_cat(t, "MS");
    } else {
        fixed_text(s < 10.0f ? roundi(s * 100.0f) : roundi(s * 10.0f), s < 10.0f ? 2 : 1, 0, t);
        text_cat(t, "S");
    }
}

static void note_text(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[8];
    b[0] = 0;
    if (note < 0) {
        text_cat(b, "--");
        return;
    }
    text_cat(b, N[note % 12]);
    fixed_text(note / 12 - 1, 0, 0, o);
    text_cat(b, o);
}

static void row_value(const row_t *r, char *t)
{
    float v = r->idx >= 0 ? set.panel.f[r->idx] : 0.0f;
    char u[16];
    t[0] = 0;
    switch (r->fmt) {
    case F_PCT:
        fixed_text(roundi(v * 100.0f), 0, 0, t);
        text_cat(t, "%");
        break;
    case F_BIP:
        fixed_text(roundi(v * 100.0f), 0, 1, t);
        text_cat(t, "%");
        break;
    case F_SEMI:
        fixed_text(roundi(v * 10.0f), 1, 1, t);
        text_cat(t, " ST");
        break;
    case F_CENT:
        fixed_text(roundi(v), 0, 1, t);
        text_cat(t, " C");
        break;
    case F_RISE:
        if (set.panel.track == TRACK_LOCK) {      /* Lock: the rise's share of the period */
            text_cat(t, "SKEW ");
            fixed_text(roundi(v * 100.0f), 0, 0, u);
            text_cat(t, u);
            text_cat(t, "%");
        } else {
            time_text(slope_stage_time(v), t);
        }
        break;
    case F_FALL:
        if (set.panel.track == TRACK_LOCK) {      /* Lock: the interval */
            fixed_text(slope_lock_interval(v), 0, 1, t);
            text_cat(t, " ST");
        } else if (set.panel.track == TRACK_CAL) {   /* Cal: off the note by */
            fixed_text(roundi(slope_cal_cents(set.panel.f[VP_RISE], v, set.panel.f[VP_SLOPE_RESP])), 0, 1, t);
            text_cat(t, " C");
        } else {
            time_text(slope_stage_time(v), t);
        }
        break;
    case F_RESP:
        if (v < -0.02f || v > 0.02f) {
            text_cat(t, v < 0.0f ? "LOG " : "EXPO ");
            fixed_text(roundi(fm_fabsf(v) * 100.0f), 0, 0, u);
            text_cat(t, u);
            text_cat(t, "%");
        } else {
            text_cat(t, "LINEAR");
        }
        break;
    case F_ONSET:
        time_text(contour_onset_time(v), t);
        break;
    case F_DECAY:
        time_text(contour_decay_time(v), t);
        break;
    case F_ONOFF:
        text_cat(t, (r->idx == R_CYCLE ? set.panel.cycle : set.overdrive) ? "ON" : "OFF");
        break;
    case F_TRACK:
        text_cat(t, TRACK_NAME[set.panel.track]);
        break;
    default:                                      /* F_PAN */
        if (v < -0.02f || v > 0.02f) {
            text_cat(t, v < 0.0f ? "L " : "R ");
            fixed_text(roundi(fm_fabsf(v) * 100.0f), 0, 0, u);
            text_cat(t, u);
        } else {
            text_cat(t, "CENTRE");
        }
        break;
    }
}

static void row_change(const row_t *r, int32_t d, int fine)
{
    if (r->idx == R_CYCLE) {
        set.panel.cycle = d > 0;
    } else if (r->idx == R_TRACK) {
        set.panel.track = (uint8_t)clamp((int32_t)set.panel.track + d, 0, TRACK_N - 1);
    } else if (r->idx == R_OD) {
        set.overdrive = d > 0;
    } else {
        float *v = &set.panel.f[r->idx];
        if (r->fmt == F_FALL && set.panel.track == TRACK_LOCK && !fine)   /* Lock: a semitone a detent */
            *v = (float)(clamp(slope_lock_interval(*v) + d, -24, 24) + 24) * (1.0f / 48.0f);
        else
            *v = clampf(*v + (float)d * (fine ? r->fine : r->step), r->lo, r->hi);
    }
    set_dirty = 1;
    ui.redraw = 1;
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {                              /* and to a screen reader (announce.c, fm1-reader) */
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

/* a screen reader that starts listening (or asks) hears the page and its row */
static void speak(void)
{
    char t[96], v[24];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        if (ui.page == PAGE_VOICE) {
            text_cat(t, "VOICE. ");
            text_cat(t, ROWS[ui.row].name);
            text_cat(t, " ");
            row_value(&ROWS[ui.row], v);
            text_cat(t, v);
        } else {
            text_cat(t, "BENCH. QUALITY ");
            text_cat(t, QUALITY_NAME[set.quality]);
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* ------------------------------------------------------------------ BENCH --- */
static void bench_apply(void)
{
    set.quality = bench.q;
    set.copies = (uint8_t)(bench.c + 1u);
    bench.measuring = 0;
    bench.t = plat_ms();
    ui.redraw = 1;
}

static void bench_toggle(void)
{
    if (bench.on) {                              /* stopped: as it was */
        bench.on = 0;
        set.quality = bench.keep_quality;
        set.copies = bench.keep_copies;
        set.worst = bench.keep_worst;
        set.playing = bench.keep_playing;
        app_say("AUTO", "STOPPED");
        return;
    }
    bench.keep_quality = set.quality;
    bench.keep_copies = set.copies;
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
    if (++bench.c >= COPIES_MAX) {
        bench.c = 0;
        bench.q++;
    }
    if (bench.q >= QUALITY_N) {
        bench_toggle();                          /* done: as it was */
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
    text_cat(t, ", worst case, quality x copies");
    line(t);
    for (q = 0; q < QUALITY_N; q++)
        for (c = 0; c < COPIES_MAX; c++) {
            if (q * COPIES_MAX + c >= bench.have)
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

/* ------------------------------------------------------------------ input --- */
static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), k;
    int32_t e;
    for (k = 0; k < NKEYS; k++) {                /* the keys: the last pressed wins (key 0 is F3, MIDI 53) */
        uint32_t bit = 1u << k;
        int32_t note = 53 + (int32_t)k + 12 * set.octave;
        if ((keys & bit) && !(ui.keys & bit))
            key_note = note;
        else if (!(keys & bit) && (ui.keys & bit) && key_note == note)
            key_note = -1;
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        if (k == B_EDIT) {
            ui.page = PAGE_VOICE;
        } else if (k == B_GLO) {
            ui.page = PAGE_BENCH;
        } else if (k == B_PLAY) {
            set.playing = (uint8_t)!set.playing;
            set_dirty = 1;
        } else if (k == B_SAVE) {
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
                set_dirty = 0;
                app_say("SAVED", "");
            } else {
                app_say("SAVE", "FAILED");
            }
        } else if (k == B_OCTUP && ui.page == PAGE_BENCH) {
            bench_toggle();
        } else if ((k == B_OCTDN || k == B_OCTUP) && ui.page == PAGE_VOICE) {
            int32_t o = clamp(set.octave + (k == B_OCTUP ? 1 : -1), -2, 2);
            char t[8];
            key_note = -1;                       /* a key held across the change would not find its note off */
            set.octave = (int8_t)o;
            set_dirty = 1;
            fixed_text(o, 0, 1, t);
            app_say("OCTAVE", t);
        }
        ui.redraw = 1;
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.redraw = 1;
        if (ui.page == PAGE_VOICE) {
            if (k == EN_SELECT) {
                ui.row = (uint8_t)clamp((int32_t)ui.row + e, 0, (int32_t)NROWS - 1);
                if (ui.row < ui.top)
                    ui.top = ui.row;
                if (ui.row >= ui.top + VIS_ROWS)
                    ui.top = (uint8_t)(ui.row - VIS_ROWS + 1u);
            } else if (k == EN_K1 || k == EN_K2) {
                row_change(&ROWS[ui.row], e, k == EN_K2);
            }
        } else if (!bench.on) {
            if (k == EN_K1)
                set.quality = (uint8_t)clamp((int32_t)set.quality + e, 0, QUALITY_N - 1);
            else if (k == EN_K2)
                set.copies = (uint8_t)clamp((int32_t)set.copies + e, 1, COPIES_MAX);
            else if (k == EN_K3)
                set.worst = e > 0;
            else if (k == EN_K4)
                set.cores = (uint8_t)clamp((int32_t)set.cores + e, 1, 2);
            set_dirty = 1;
        }
    }
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (set_dirty ? 1u << B_SAVE : 0u) | (set.playing ? 1u << B_PLAY : 0u) |
                  (ui.page == PAGE_VOICE ? 1u << B_EDIT : 1u << B_GLO),
              keys);
}

void app_input_only(void) { input(); }

/* -------------------------------------------------------------------- draw --- */
static void draw_header(const char *title)
{
    char t[24];
    cv_begin(240, 28, C_BLACK);
    if (plat_ms() < ui.msg_until) {
        int32_t x = cv_text(8, 6, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 6, &FONT_B, ui.msg[1], C_HI);
    } else {
        int32_t x = cv_text(8, 6, &FONT_B, title, C_WHITE);
        cv_text(x + 8, 10, &FONT_XS, QUALITY_NAME[set.quality], C_GRAY);
        note_text(now_note, t);
        cv_text(232 - text_w(&FONT_B, t), 6, &FONT_B, t, now_note >= 0 ? C_HI : C_DIM);
    }
    cv_rect(0, 27, 240, 1, C_LINE);
    cv_blit(0, 0);
}

static void draw_voice(void)
{
    char t[40], u[16];
    uint32_t r;
    draw_header("VOICE 1");
    cv_begin(240, 144, C_BLACK);
    for (r = ui.top; r < ui.top + VIS_ROWS && r < NROWS; r++) {
        int32_t y = (int32_t)(r - ui.top) * 16;
        int sel = r == ui.row;
        if (sel)
            cv_rect(0, y, 240, 16, C_LINE);
        cv_text(8, y, &FONT_XS, ROWS[r].name, sel ? C_WHITE : C_GRAY);
        row_value(&ROWS[r], t);
        cv_text(232 - text_w(&FONT_XS, t), y, &FONT_XS, t, sel ? C_WHITE : C_HI);
    }
    cv_blit(0, 30);
    cv_begin(240, 64, C_BLACK);
    cv_text(8, 4, &FONT_T, "SELECT ROW   K1 SET   K2 FINE", C_GRAY);
    t[0] = 0;
    text_cat(t, set.playing ? "PATTERN ON" : "PATTERN OFF");
    cv_text(8, 20, &FONT_XS, t, set.playing ? C_HI : C_DIM);
    t[0] = 0;
    text_cat(t, "KEYS OCT ");
    fixed_text(set.octave, 0, 1, u);
    text_cat(t, u);
    cv_text(120, 20, &FONT_XS, t, C_GRAY);
    if (set.panel.track != TRACK_OFF) {          /* Slope as an oscillator: where it sits */
        t[0] = 0;
        text_cat(t, "SLOPE ");
        text_cat(t, TRACK_NAME[set.panel.track]);
        text_cat(t, set.panel.track == TRACK_LOCK ? " INTERVAL " : " OFF BY ");
        row_value(&ROWS[8], u);
        text_cat(t, u);
        cv_text(8, 40, &FONT_XS, t, C_AMB);
    }
    cv_blit(0, 176);
}

static void draw_bench(void)
{
    char t[40], u[16];
    uint32_t q, c, budget = APP_BLOCK * 1000000u / 44118u;
    static const char *const KN[4] = {"K1 QUALITY", "K2 COPIES", "K3 WORST CASE", "K4 CORES"};
    draw_header("BENCH");
    cv_begin(240, 144, C_BLACK);
    t[0] = 0;                                    /* the debug line */
    text_cat(t, "CPU ");
    fixed_text((int32_t)plat_cpu_pct(), 0, 0, u);
    text_cat(t, u);
    text_cat(t, "%  PEAK ");
    fixed_text((int32_t)cpu_peak10, 1, 0, u);
    text_cat(t, u);
    text_cat(t, "%  XRUN ");
    fixed_text((int32_t)plat_xruns(), 0, 0, u);
    text_cat(t, u);
    cv_text(8, 0, &FONT_XS, t, C_WHITE);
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
    text_cat(t, "%");
    cv_text(8, 16, &FONT_T, t, C_GRAY);
    for (q = 0; q < 4u; q++) {
        int32_t y = 34 + (int32_t)q * 17;
        t[0] = 0;
        if (q == 0)
            text_cat(t, QUALITY_NAME[set.quality]);
        else if (q == 1)
            fixed_text(set.copies, 0, 0, t);
        else if (q == 2)
            text_cat(t, set.worst ? "ON" : "OFF");
        else {
            fixed_text(set.cores, 0, 0, t);
            if (set.cores != (two_cores ? 2u : 1u))
                text_cat(t, " AT RESTART");
        }
        cv_text(8, y, &FONT_XS, KN[q], C_GRAY);
        cv_text(232 - text_w(&FONT_XS, t), y, &FONT_XS, t, C_HI);
    }
    t[0] = 0;
    text_cat(t, bench.on ? "OCT+ STOP   AUTO: " : "OCT+ AUTO");
    if (bench.on) {
        text_cat(t, QUALITY_NAME[bench.q]);
        text_cat(t, " X");
        fixed_text(bench.c + 1, 0, 0, u);
        text_cat(t, u);
    }
    cv_text(8, 108, &FONT_XS, t, bench.on ? C_WHITE : C_GRAY);
    cv_text(8, 126, &FONT_T, "PEAK / MEAN % OF A BLOCK, WORST CASE", C_DIM);
    cv_blit(0, 30);
    cv_begin(240, 64, C_BLACK);                  /* the table: quality down, copies across */
    for (c = 0; c < COPIES_MAX; c++) {
        fixed_text((int32_t)c + 1, 0, 0, u);
        cv_text(52 + (int32_t)c * 47, 0, &FONT_T, u, C_GRAY);
    }
    for (q = 0; q < QUALITY_N; q++) {
        cv_text(8, 12 + (int32_t)q * 12, &FONT_T, QUALITY_NAME[q], C_GRAY);
        for (c = 0; c < COPIES_MAX; c++) {
            if (q * COPIES_MAX + c >= bench.have)
                continue;
            fixed_text(bench.peak10[q][c] / 10u, 0, 0, t);
            text_cat(t, "/");
            fixed_text(bench.avg10[q][c] / 10u, 0, 0, u);
            text_cat(t, u);
            cv_text(52 + (int32_t)c * 47, 12 + (int32_t)q * 12, &FONT_T, t, C_HI);
        }
    }
    cv_blit(0, 176);
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
}

void app_frame(void)
{
    uint32_t now = plat_ms();
    static int32_t last_note = -2;
    input();
    speak();
    bench_step();
    if (now_note != last_note) {
        last_note = now_note;
        ui.redraw = 1;
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (ui.page == PAGE_BENCH && now - ui.drawn_at >= 250u)   /* the numbers move */
        ui.redraw = 1;
    if (ui.redraw) {
        ui.redraw = 0;
        ui.drawn_at = now;
        if (ui.page == PAGE_VOICE)
            draw_voice();
        else
            draw_bench();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "row"))
        *got = ui.row;
    else if (what[0] == 'p' && what[1] >= '0' && what[1] <= '9')   /* pN: panel parameter N (VP_*) x 1000 */
        *got = (int)roundi(set.panel.f[atoi(what + 1) % VP_N] * 1000.0f);
    else if (!strcmp(what, "cycle"))
        *got = set.panel.cycle;
    else if (!strcmp(what, "track"))
        *got = set.panel.track;
    else if (!strcmp(what, "quality"))
        *got = set.quality;
    else if (!strcmp(what, "copies"))
        *got = set.copies;
    else if (!strcmp(what, "worst"))
        *got = set.worst;
    else if (!strcmp(what, "cores"))
        *got = set.cores;
    else if (!strcmp(what, "playing"))
        *got = set.playing;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "note"))              /* what sounds (MIDI number), -1 none */
        *got = now_note;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "auto"))
        *got = bench.on;
    else if (!strcmp(what, "auto_have"))         /* AUTO's cells measured */
        *got = bench.have;
    else
        return 0;
    return 1;
}
#endif
