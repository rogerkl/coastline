/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The voice pages (DESIGN.md section 9) for the voice ALGORITHM picks: EDIT's OSC, TIMBRE, OUT, EQ, UTIL, and ENV's
 * SLOPE and CONTOUR (decision 39: on ENV only). K1..K4 set the page's four controls (on EQ the bands' gains; SCL held,
 * their frequencies: decision 41). Each button shows its page as it was (EDIT's set.page, ENV's set.env_page); again, or
 * SELECT, turns it: EDIT's five, ENV's two.
 * The top shows the voice in its colour and the button's pages, the middle a graph, the bottom the four knobs.
 * Part of app.c (the unity build). */

enum { PG_OSC, PG_TIMBRE, PG_SLOPE, PG_CONTOUR, PG_OUT, PG_UTIL, PG_EQ, NPAGES };   /* (set.page keeps these numbers) */
static const char *const PAGE_NAME[NPAGES] = {"OSC", "TIMBRE", "SLOPE", "CONTOUR", "OUT", "UTIL", "EQ"};
#define EDIT_PAGES 5u
#define ENV_PAGES 2u
static const uint8_t EDIT_PG[EDIT_PAGES] = {PG_OSC, PG_TIMBRE, PG_OUT, PG_EQ, PG_UTIL};
static const char *const EDIT_TABS[EDIT_PAGES] = {"OSC", "TIMBRE", "OUT", "EQ", "UTIL"};
static const char *const ENV_TABS[ENV_PAGES] = {"SLOPE", "CONTOUR"};

static int voice_group(void) { return set.group == GRP_EDIT || set.group == GRP_ENV; }   /* a voice page shows */
static uint32_t voice_page(void)                 /* the voice page showing (EDIT's, or ENV's) */
{
    return set.group == GRP_ENV ? PG_SLOPE + set.env_page : set.page;
}
static uint32_t edit_tab(void)                   /* EDIT's page, 0..4 */
{
    uint32_t i;
    for (i = 0; i < EDIT_PAGES && EDIT_PG[i] != set.page; i++)
        ;
    return i < EDIT_PAGES ? i : 0u;
}

enum { F_NONE, F_SEMI, F_CENT, F_PCT, F_BIP, F_RISE, F_FALL, F_RESP, F_ONSET, F_DECAY, F_MODE, F_PAN, F_GLIDE, F_DB,
       F_HZ };
#define K_MODE (-1)                      /* SLOPE's Mode: Cycle and Track on one knob (decision 9) */
#define K_NONE (-2)
typedef struct {
    const char *name;
    int8_t idx;                          /* VP_*, K_MODE or K_NONE */
    uint8_t fmt;                         /* F_*: how it reads */
    float lo, hi, step;                  /* range, and a detent's step (before acceleration) */
} knob_t;
#define NO_KNOB {"", K_NONE, F_NONE, 0.0f, 0.0f, 0.0f}
static const knob_t KNOBS[NPAGES][4] = {
    {{"PITCH", VP_PITCH, F_SEMI, -PITCH_RANGE, PITCH_RANGE, 1.0f}, {"FINE", VP_FINE, F_CENT, -FINE_RANGE, FINE_RANGE, 1.0f},
     {"LIN FM", VP_LINFM, F_PCT, 0.0f, 1.0f, 0.01f}, NO_KNOB},
    {{"OVERTONE", VP_OVERTONE, F_PCT, 0.0f, 1.0f, 0.01f}, {"OVT CV", VP_OVT_ATT, F_PCT, 0.0f, 1.0f, 0.01f},
     {"MULTIPLY", VP_MULTIPLY, F_PCT, 0.0f, 1.0f, 0.01f}, {"MULT CV", VP_MULT_ATT, F_BIP, -1.0f, 1.0f, 0.01f}},
    {{"RISE", VP_RISE, F_RISE, 0.0f, 1.0f, 0.005f}, {"FALL", VP_FALL, F_FALL, 0.0f, 1.0f, 0.005f},
     {"RESPONSE", VP_SLOPE_RESP, F_RESP, -1.0f, 1.0f, 0.02f}, {"MODE", K_MODE, F_MODE, 0.0f, 3.0f, 1.0f}},
    {{"ONSET", VP_ONSET, F_ONSET, 0.0f, 1.0f, 0.005f}, {"SUSTAIN", VP_SUSTAIN, F_PCT, 0.0f, 1.0f, 0.01f},
     {"DECAY", VP_DECAY, F_DECAY, 0.0f, 1.0f, 0.005f}, {"RESPONSE", VP_CONTOUR_RESP, F_PCT, 0.0f, 1.0f, 0.01f}},
    {{"BALANCE", VP_BALANCE, F_PCT, 0.0f, 1.0f, 0.01f}, {"DYNAMICS", VP_DYNAMICS, F_PCT, 0.0f, 1.0f, 0.01f},
     {"LEVEL", VP_LEVEL, F_PCT, 0.0f, 1.0f, 0.01f}, {"PAN", VP_PAN, F_PAN, -1.0f, 1.0f, 0.02f}},
    {{"MATH CH2", VP_MATH_ATT, F_BIP, -1.0f, 1.0f, 0.01f}, {"GLIDE", VP_GLIDE, F_GLIDE, 0.0f, 1.0f, 0.005f}, NO_KNOB,
     NO_KNOB},
    {{"LOW", VP_EQ_G1, F_DB, -EQ_DB, EQ_DB, EQ_DB_STEP}, {"LO MID", VP_EQ_G2, F_DB, -EQ_DB, EQ_DB, EQ_DB_STEP},
     {"HI MID", VP_EQ_G3, F_DB, -EQ_DB, EQ_DB, EQ_DB_STEP}, {"HIGH", VP_EQ_G4, F_DB, -EQ_DB, EQ_DB, EQ_DB_STEP}},
};
/* the EQ's frequencies (SCL held on EQ: decision 41), a semitone a detent within each band's range (eq.h) */
static const knob_t EQF_KNOBS[EQ_BANDS] = {
    {"LOW", VP_EQ_F1, F_HZ, 0.0f, 68.0f, 1.0f}, {"LO MID", VP_EQ_F2, F_HZ, 16.0f, 96.0f, 1.0f},
    {"HI MID", VP_EQ_F3, F_HZ, 40.0f, 116.0f, 1.0f}, {"HIGH", VP_EQ_F4, F_HZ, 68.0f, 119.0f, 1.0f}};

static const knob_t *knob_of(int vp)             /* the EDIT pages' knob for a parameter (its step, how it reads) */
{
    uint32_t p, i;
    static knob_t other;                         /* one with no EDIT knob (SEND): a percentage */
    for (p = 0; p < NPAGES; p++)
        for (i = 0; i < 4u; i++)
            if (KNOBS[p][i].idx == vp)
                return &KNOBS[p][i];
    for (i = 0; i < EQ_BANDS; i++)
        if (EQF_KNOBS[i].idx == vp)
            return &EQF_KNOBS[i];
    other.name = macro_param_name(vp);
    other.idx = (int8_t)vp;
    other.fmt = F_PCT;
    other.lo = macro_param_lo(vp);
    other.hi = macro_param_hi(vp);
    other.step = 0.01f;
    return &other;
}

enum { MODE_ONESHOT, MODE_CYCLE, MODE_CAL, MODE_LOCK };
static const char *const MODE_NAME[4] = {"ONE-SHOT", "CYCLE", "CAL", "LOCK"};
static int mode_of(const voice_panel_t *p)
{
    return p->track == TRACK_LOCK ? MODE_LOCK : p->track == TRACK_CAL ? MODE_CAL : p->cycle ? MODE_CYCLE : MODE_ONESHOT;
}
static void mode_set(voice_panel_t *p, int m)
{
    p->cycle = m != MODE_ONESHOT;
    p->track = m == MODE_CAL ? TRACK_CAL : m == MODE_LOCK ? TRACK_LOCK : TRACK_OFF;
}

/* ------------------------------------------------------------------ values --- */
static void pct_text(float v, int plus, char *t)
{
    fixed_text(roundi(v * 100.0f), 0, plus, t);
    text_cat(t, "%");
}

static void hz_text(float hz, char *t)            /* (t: empty) */
{
    char u[16];
    if (hz < 1000.0f) {
        fixed_text(roundi(hz), 0, 0, u);
        text_cat(t, u);
        text_cat(t, " HZ");
    } else {
        fixed_text(hz < 10000.0f ? roundi(hz * 0.01f) : roundi(hz * 0.001f), hz < 10000.0f ? 1 : 0, 0, u);
        text_cat(t, u);
        text_cat(t, " KHZ");
    }
}

static float resp_factor(float b)               /* Vari-Response's factor on a stage's time (shape.h) */
{
    shape_t sh;
    shape_set(&sh, b);
    return shape_time(&sh);
}

static void knob_value(const voice_panel_t *p, const knob_t *k, char *t)
{
    float v = k->idx >= 0 ? p->f[k->idx] : 0.0f;
    char u[16];
    t[0] = 0;
    switch (k->fmt) {
    case F_SEMI:
        fixed_text(roundi(v * 10.0f), 1, 1, t);
        text_cat(t, " ST");
        break;
    case F_CENT:
        fixed_text(roundi(v), 0, 1, t);
        text_cat(t, " C");
        break;
    case F_PCT:
        pct_text(v, 0, t);
        break;
    case F_BIP:
        pct_text(v, 1, t);
        break;
    case F_RISE:
        if (p->track == TRACK_LOCK)              /* Lock: the rise's share of the period */
            pct_text(v, 0, t);
        else
            time_text(slope_stage_time(v) * resp_factor(slope_curve(p->f[VP_SLOPE_RESP])), t);
        break;
    case F_FALL:
        if (p->track == TRACK_LOCK) {            /* Lock: the interval */
            fixed_text(slope_lock_interval(v), 0, 1, t);
            text_cat(t, " ST");
        } else if (p->track == TRACK_CAL) {      /* Cal: how far off the note */
            fixed_text(roundi(slope_cal_cents(p->f[VP_RISE], v, p->f[VP_SLOPE_RESP])), 0, 1, t);
            text_cat(t, " C");
        } else {
            time_text(slope_stage_time(v) * resp_factor(slope_curve(p->f[VP_SLOPE_RESP])), t);
        }
        break;
    case F_RESP:
        if (v < -0.02f || v > 0.02f) {
            text_cat(t, v < 0.0f ? "LOG " : "EXP ");
            fixed_text(roundi(fm_fabsf(v) * 100.0f), 0, 0, u);
            text_cat(t, u);
        } else {
            text_cat(t, "LIN");
        }
        break;
    case F_ONSET:
        time_text(contour_onset_time(v) * resp_factor(contour_curve(p->f[VP_CONTOUR_RESP])), t);
        break;
    case F_DECAY:
        time_text(contour_decay_time(v) * resp_factor(contour_curve(p->f[VP_CONTOUR_RESP])), t);
        break;
    case F_MODE:
        text_cat(t, MODE_NAME[mode_of(p)]);
        break;
    case F_PAN:
        if (v < -0.02f || v > 0.02f) {
            text_cat(t, v < 0.0f ? "L" : "R");
            fixed_text(roundi(fm_fabsf(v) * 100.0f), 0, 0, u);
            text_cat(t, u);
        } else {
            text_cat(t, "C");
        }
        break;
    case F_GLIDE:
        if (v <= 0.001f)
            text_cat(t, "OFF");
        else
            time_text(voice_glide_time(v), t);
        break;
    case F_DB:                                   /* +3.5 DB, -12 DB, 0 DB */
        if (fm_fabsf(v - (float)roundi(v)) > 0.01f)
            fixed_text(roundi(v * 10.0f), 1, 1, u);
        else
            fixed_text(roundi(v), 0, roundi(v) != 0, u);
        text_cat(t, u);
        text_cat(t, " DB");
        break;
    case F_HZ:                                   /* 120 HZ, 2.4 KHZ, 12 KHZ */
        hz_text(eq_band_hz(v), t);
        break;
    default:
        break;
    }
}

static float knob_frac(const voice_panel_t *p, const knob_t *k)   /* how far round its arc */
{
    if (k->idx == K_MODE)
        return (float)mode_of(p) / 3.0f;
    return (p->f[k->idx] - k->lo) / (k->hi - k->lo);
}

static void knob_turn(voice_panel_t *p, const knob_t *k, int32_t e)
{
    float *v;
    if (k->idx == K_MODE) {
        mode_set(p, clamp(mode_of(p) + e, MODE_ONESHOT, MODE_LOCK));
        return;
    }
    v = &p->f[k->idx];
    if (k->fmt == F_FALL && p->track == TRACK_LOCK)          /* Lock: a semitone a detent */
        *v = (float)(clamp(slope_lock_interval(*v) + accel(e), -24, 24) + 24) * (1.0f / 48.0f);
    else if (k->fmt == F_FALL && p->track == TRACK_CAL)      /* Cal: about a cent a detent */
        *v = clampf(*v + (float)accel(e) * 0.00005f, k->lo, k->hi);
    else
        *v = clampf(*v + (float)accel(e) * k->step, k->lo, k->hi);
}

/* ------------------------------------------------------------------- input --- */
static void edit_button(void)                    /* EDIT: its page as it was; again, the next one (the presets sheet
                                                  * open on EDIT or ENV: closes, EDIT's page as it was) */
{
    int closed = voice_group() && presets_close();
    if (set.group == GRP_EDIT && !closed)
        set.page = EDIT_PG[(edit_tab() + 1u) % EDIT_PAGES];
    set.group = GRP_EDIT;
}

static void env_button(void)                     /* ENV: its page as it was; again, the other one (the presets sheet
                                                  * open on EDIT or ENV: closes, ENV's page as it was) */
{
    int closed = voice_group() && presets_close();
    if (set.group == GRP_ENV && !closed)
        set.env_page ^= 1u;
    set.group = GRP_ENV;
}

/* MODE to CAL or LOCK while the voice's B lane is not in OSC role: OCT+ in the next 4 s puts it there (DESIGN.md
 * section 5: "turning Track on also offers to set the Lane B role to OSC in one step") */
static uint32_t offer_until;
static uint8_t offer_lane;
static void offer_osc(uint32_t v)
{
    static const char *const LB[NVOICES] = {"1B TO OSC", "2B TO OSC", "3B TO OSC", "4B TO OSC"};
    if (lanes[2u * v + 1u].role == ROLE_OSC)
        return;
    offer_lane = (uint8_t)(2u * v + 1u);
    app_say("OCT+:", LB[v]);
    offer_until = ui.msg_until = plat_ms() + 4000u;
}
static int offer_take(void)
{
    if (!offer_until || plat_ms() >= offer_until)
        return 0;
    offer_until = 0;
    lanes[offer_lane].role = ROLE_OSC;
    set_dirty = 1;
    app_say("LANE B", "OSC");
    return 1;
}

static void edit_turn(uint32_t enc, int32_t e)
{
    if (enc == EN_SELECT) {
        if (set.group == GRP_ENV)
            set.env_page = (uint8_t)((set.env_page + (uint32_t)(e & 1)) & 1u);
        else
            set.page = EDIT_PG[((int32_t)edit_tab() + e % (int32_t)EDIT_PAGES + (int32_t)EDIT_PAGES) % (int32_t)EDIT_PAGES];
    } else if (enc >= EN_K1 && enc <= EN_K4) {
        const knob_t *k = &KNOBS[voice_page()][enc - EN_K1];
        float before;
        if (k->idx == K_NONE)
            return;
        before = k->idx >= 0 ? prj.panel[set.voice].f[k->idx] : 0.0f;
        knob_turn(&prj.panel[set.voice], k, e);
        set_dirty = 1;
        if (k->idx >= 0)                         /* (a macro learning takes it) */
            learn_param(set.voice, k->idx, before, prj.panel[set.voice].f[k->idx]);
        if (k->idx == K_MODE && mode_of(&prj.panel[set.voice]) >= MODE_CAL)
            offer_osc(set.voice);
    }
}

/* SCL held + K1..K4 on EQ (decision 41): the bands' frequencies, as their knobs (macro learn and scene locks take
 * them); 1 taken (SCL then toggles no keyboard mode on its release) */
static int eq_on_page(void) { return set.group == GRP_EDIT && set.page == PG_EQ; }
static int eq_scl_turn(uint32_t enc, int32_t e)
{
    const knob_t *k;
    float *f, before;
    if (!eq_on_page() || enc < EN_K1 || enc > EN_K4)
        return 0;
    k = &EQF_KNOBS[enc - EN_K1];
    f = &prj.panel[set.voice].f[k->idx];
    before = *f;
    knob_turn(&prj.panel[set.voice], k, e);
    if (*f != before)
        set_dirty = 1;
    learn_param(set.voice, k->idx, before, *f);
    return 1;
}

/* SCL held on SLOPE in LOCK (decision 38): the keys play the interval, a note's distance from C4 (C5 +12, C3 -12),
 * latched; the keys' octave reaches the rest of -24..+24 (C2 at OCT -2, C6 at OCT +1) */
static int slope_keys(uint32_t btn)
{
    return ((btn >> B_SEL) & 1u) && set.group == GRP_ENV && set.env_page == 0u &&
           prj.panel[set.voice].track == TRACK_LOCK;
}

static int slope_key_of(int32_t interval)       /* the key that plays an interval now (-1: out of the keys' range) */
{
    int32_t k = interval + 60 - 53 - 12 * set.octave;
    return k >= 0 && k < (int32_t)NKEYS ? (int)k : -1;
}

static void slope_key(int32_t note)              /* a key down: its interval into FALL, as a knob turned to it */
{
    float *f = &prj.panel[set.voice].f[VP_FALL], before = *f;
    int32_t iv = note - 60;
    if (iv < -24 || iv > 24) {
        app_say("INTERVAL", "-24..+24");
        return;
    }
    *f = (float)(iv + 24) * (1.0f / 48.0f);
    if (*f != before)
        set_dirty = 1;
    learn_param(set.voice, VP_FALL, before, *f);   /* (a macro learning, a scene's lock: as the knob) */
}

/* ------------------------------------------------------------------- draw --- */
#define GH 116                           /* the graph's height */
#define GMID 62                          /* its middle line */

/* the ring as the Triangle's periods show it: back from a while ago (the render keeps writing), the last two rising
 * crossings give a period; two of them (one, for a very low note) end at the later crossing, spread over 232 px. No
 * crossing (silence, a still Triangle): the latest 232 samples. scale: px a volt */
#define RING(i) ((uint32_t)(i) & (SCOPE_N - 1u))
static void plot_scope(const int16_t *x, float scale, uint16_t c)   /* (a ring: V x SCOPE_Q) */
{
    uint32_t w = scope_w, end = w - 512u, c1 = 0, c0 = 0, len = 232u, start, i;
    int32_t prev = GMID;
    for (i = end; i != w - SCOPE_N + 2u; i--) {  /* the latest two rising crossings before `end` */
        if (scope_tri[RING(i - 1u)] < 0 && scope_tri[RING(i)] >= 0) {
            if (!c1) {
                c1 = i;
            } else {
                c0 = i;
                break;
            }
        }
    }
    if (c0 && c1) {
        uint32_t per = c1 - c0;
        len = 2u * per <= SCOPE_N - 1024u ? 2u * per : per;
        start = c1 - len;
    } else {
        start = end - len;
    }
    cv_rect(4, GMID, 232, 1, C_LINE);
    for (i = 0; i < 232u; i++) {
        int32_t y = clamp(GMID - roundi((float)x[RING(start + i * len / 232u)] * (scale / SCOPE_Q)), 12, GH - 2);
        if (i)
            cv_line(3 + (int32_t)i, prev, 4 + (int32_t)i, y, c);
        prev = y;
    }
}

/* a stage of a function generator: v0 -> v1 (V, 0..8) over w px from x, shaped by the curve (position-based, as the
 * voice runs it: a fall reads its curve backwards) */
static int32_t plot_stage(int32_t x, int32_t w, const shape_t *sh, float p0, float p1, int falling, uint16_t c)
{
    int32_t i, prev = -1;
    for (i = 0; i <= w; i++) {
        float p = p0 + (p1 - p0) * (float)i / (float)(w ? w : 1);
        float v = SLOPE_V * shape_g(sh, falling ? 1.0f - p : p);
        int32_t y = GH - 8 - roundi(v * 11.0f);
        if (prev >= 0)
            cv_line(x + i - 1, prev, x + i, y, c);
        prev = y;
    }
    return x + w;
}

static void level_bar(float v, float full, uint16_t c)   /* a live level at the right edge */
{
    int32_t h = clamp(roundi(v / full * 88.0f), 0, 88);
    cv_rect(232, GH - 8 - 88, 4, 88, C_LINE);
    cv_rect(232, GH - 8 - h, 4, h, c);
}

/* the EQ's response (decision 41): 20 Hz..20 kHz across EQW px from EQX0, 2.8 px a dB about GMID; worked out again
 * only when one of its eight values changes */
#define EQX0 8
#define EQW 224
#define EQ_PX_DB 2.8f
static float eq_curve[EQW];
static float eq_drawn[2u * EQ_BANDS] = {-1000.0f};
static int32_t eq_x(float semi) { return EQX0 + roundi(semi * ((float)(EQW - 1) / (12.0f * 9.96578428f))); }
static int32_t eq_y(float db) { return clamp(GMID - roundi(db * EQ_PX_DB), 14, GH - 14); }

static void eq_curve_update(const voice_panel_t *p)
{
    eq_coef_t c[EQ_BANDS];
    uint32_t i, b;
    for (i = 0; i < 2u * EQ_BANDS && eq_drawn[i] == p->f[VP_EQ_G1 + i]; i++)
        ;
    if (i == 2u * EQ_BANDS)
        return;
    for (i = 0; i < 2u * EQ_BANDS; i++)
        eq_drawn[i] = p->f[VP_EQ_G1 + i];
    for (b = 0; b < EQ_BANDS; b++)
        eq_coef(b, p->f[VP_EQ_G1 + b], p->f[VP_EQ_F1 + b], &c[b]);
    for (i = 0; i < EQW; i++) {
        float hz = EQ_HZ0 * fm_exp2f((float)i * (9.96578428f / (float)(EQW - 1))), db = 0.0f;
        for (b = 0; b < EQ_BANDS; b++)
            if (p->f[VP_EQ_G1 + b] != 0.0f)
                db += eq_mag_db(&c[b], hz);
        eq_curve[i] = db;
    }
}

static void draw_eq(const voice_panel_t *p, uint16_t c)   /* the curve, its grid, a numbered mark at each band */
{
    static const float MARK[3] = {38.04f, 77.90f, 117.76f};   /* 100 Hz, 1 kHz, 10 kHz (semitones above 20 Hz) */
    static const char *const MARK_T[3] = {"100", "1K", "10K"};
    int32_t x, prev = 0, i;
    eq_curve_update(p);
    cv_rect(EQX0, GMID, EQW, 1, C_LINE);
    for (x = EQX0; x < EQX0 + EQW; x += 4) {     /* +-12 dB, dotted */
        cv_rect(x, eq_y(12.0f), 1, 1, C_LINE);
        cv_rect(x, eq_y(-12.0f), 1, 1, C_LINE);
    }
    for (i = 0; i < 3; i++) {
        int32_t mx = eq_x(MARK[i]), y;
        for (y = 16; y < GH - 14; y += 4)
            cv_rect(mx, y, 1, 1, C_LINE);
        cv_text(mx - text_w(&FONT_XS, MARK_T[i]) / 2, GH - 11, &FONT_XS, MARK_T[i], C_DIM);
    }
    for (i = 0; i < EQW; i++) {
        int32_t y = eq_y(eq_curve[i]);
        if (i)
            cv_line(EQX0 + i - 1, prev, EQX0 + i, y, c);
        prev = y;
    }
    for (i = 0; i < (int32_t)EQ_BANDS; i++) {
        float s = fm_clampf(p->f[VP_EQ_F1 + i], EQ_SEMI_LO[i], EQ_SEMI_HI[i]);
        int32_t bx = eq_x(s), by = eq_y(eq_curve[clamp(bx - EQX0, 0, EQW - 1)]);
        char d[2] = {(char)('1' + i), 0};
        int on = p->f[VP_EQ_G1 + i] != 0.0f;
        cv_rect(bx - 2, by - 2, 5, 5, on ? c : C_GRAY);
        cv_text(bx - text_w(&FONT_XS, d) / 2, by - 12, &FONT_XS, d, on ? C_WHITE : C_GRAY);
    }
}

static void draw_edit(void)
{
    const voice_panel_t *p = &prj.panel[set.voice];
    uint16_t c = VOICE_RGB[set.voice];
    char t[40], u[24];
    uint32_t i;
    static const char *const TAG[NVOICES] = {"V1", "V2", "V3", "V4"};
    uint32_t pg = voice_page();
    if (set.group == GRP_ENV)
        draw_top(TAG[set.voice], c, ENV_TABS, ENV_PAGES, set.env_page);
    else
        draw_top(TAG[set.voice], c, EDIT_TABS, EDIT_PAGES, edit_tab());

    cv_begin(240, GH, C_BLACK);
    switch (pg) {
    case PG_OSC: {                               /* the Triangle, its (last) note and frequency */
        int32_t note = shown_note[set.voice];
        plot_scope(scope_tri, 10.0f, c);
        note_text(note, t);
        if (note >= 0) {
            float hz = C3_HZ * fm_exp2f(((float)(note - 48) + p->f[VP_PITCH] + p->f[VP_FINE] * 0.01f) / 12.0f);
            text_cat(t, "  ");
            fixed_text(roundi(hz * 10.0f), 1, 0, u);
            text_cat(t, u);
            text_cat(t, " HZ");
        }
        cv_text(6, 2, &FONT_XS, t, C_GRAY);
        break;
    }
    case PG_TIMBRE:
    case PG_OUT: {                               /* the output: scaled to fill (TIMBRE), or as it is (OUT) */
        float peak = 0.0f, scale = 10.0f;
        for (i = 0; i < SCOPE_N; i++)
            peak = fm_maxf(peak, fm_fabsf((float)scope_dyn[i] * (1.0f / SCOPE_Q)));
        if (pg == PG_TIMBRE)
            scale = peak > 0.02f ? 48.0f / peak : 0.0f;
        plot_scope(scope_dyn, scale, c);
        cv_text(6, 2, &FONT_XS, pg == PG_TIMBRE ? "THE TIMBRE, SCALED" : "THE OUTPUT", C_GRAY);
        break;
    }
    case PG_SLOPE: {                             /* one cycle: the rise's share as the knobs set it, the curve */
        shape_t sh;
        float tr, tf, share;
        int m = mode_of(p);
        shape_set(&sh, slope_curve(p->f[VP_SLOPE_RESP]));
        if (m == MODE_LOCK) {
            share = p->f[VP_RISE];
        } else {
            tr = slope_stage_time(p->f[VP_RISE]);
            tf = slope_stage_time(p->f[VP_FALL]);
            share = tr / (tr + tf);
        }
        i = (uint32_t)plot_stage(10, roundi(210.0f * share), &sh, 0.0f, 1.0f, 0, c);
        plot_stage((int32_t)i, 210 - roundi(210.0f * share), &sh, 0.0f, 1.0f, 1, c);
        level_bar(scope_slope, SLOPE_V, c);
        t[0] = 0;
        text_cat(t, MODE_NAME[m]);
        if (m == MODE_LOCK || m == MODE_CAL) {
            text_cat(t, m == MODE_LOCK ? "  INTERVAL " : "  OFF BY ");
            knob_value(p, &KNOBS[PG_SLOPE][1], u);
            text_cat(t, u);
        } else {
            float per = (slope_stage_time(p->f[VP_RISE]) + slope_stage_time(p->f[VP_FALL])) * shape_time(&sh);
            text_cat(t, "  PERIOD ");
            time_text(per, u);
            text_cat(t, u);
        }
        cv_text(6, 2, &FONT_XS, t, C_GRAY);
        if (m == MODE_LOCK)                      /* (decision 38: ui/keys.c) */
            cv_text(6, 11, &FONT_XS, "SCL + KEYS", C_DIM);
        break;
    }
    case PG_CONTOUR: {                           /* Onset, Decay to Sustain, a hold, the fall to 0 V */
        shape_t sh;
        float sus = fm_minf(contour_sustain(p->f[VP_SUSTAIN]) * (1.0f / SLOPE_V), 1.0f), pend;
        int32_t wo = 10 + roundi(60.0f * p->f[VP_ONSET]), wd = 20 + roundi(70.0f * p->f[VP_DECAY]), x;
        shape_set(&sh, contour_curve(p->f[VP_CONTOUR_RESP]));
        pend = 1.0f - shape_inv(&sh, sus);
        x = plot_stage(10, wo, &sh, 0.0f, 1.0f, 0, c);
        x = plot_stage(x, roundi((float)wd * pend), &sh, 0.0f, pend, 1, c);
        x = plot_stage(x, 40, &sh, pend, pend, 1, c);
        plot_stage(x, roundi((float)wd * (1.0f - pend)), &sh, pend, 1.0f, 1, c);
        level_bar(scope_contour, SLOPE_V, c);
        cv_text(6, 2, &FONT_XS, "ONSET, DECAY, SUSTAIN, RELEASE", C_GRAY);
        break;
    }
    case PG_EQ: {                                /* the response, the four bands */
        int scl = (ui.btn >> B_SEL) & 1u;
        draw_eq(p, c);
        cv_text(6, 2, &FONT_XS, "EQ", C_GRAY);
        cv_text(24, 2, &FONT_XS, scl ? "FREQUENCY: K1-K4" : "SCL + KNOBS: FREQUENCY", scl ? C_WHITE : C_DIM);
        break;
    }
    default: {                                   /* UTIL: Voltage Math's and Random's outputs */
        float m = clampf(scope_math, -10.0f, 10.0f);
        int32_t w = roundi(fm_fabsf(m) * 10.0f);
        cv_text(6, 4, &FONT_XS, "MATH", C_GRAY);
        cv_rect(20, 36, 200, 10, C_LINE);
        cv_rect(m < 0.0f ? 120 - w : 120, 36, w, 10, c);
        fixed_text(roundi(scope_math * 10.0f), 1, 1, t);
        text_cat(t, " V");
        cv_text(232 - text_w(&FONT_XS, t), 4, &FONT_XS, t, C_WHITE);
        cv_text(6, 60, &FONT_XS, "RANDOM", C_GRAY);
        cv_rect(20, 92, 200, 10, C_LINE);
        cv_rect(20, 92, roundi(clampf(scope_random, 0.0f, 10.0f) * 20.0f), 10, c);
        fixed_text(roundi(scope_random * 10.0f), 1, 0, t);
        text_cat(t, " V");
        cv_text(232 - text_w(&FONT_XS, t), 60, &FONT_XS, t, C_WHITE);
        break;
    }
    }
    name_text(prj.vname[set.voice], t);          /* the voice's name (VOICE PRESETS) */
    if (t[0])
        cv_text(234 - text_w(&FONT_XS, t), 2, &FONT_XS, t, c);
    cv_blit(0, 22);

    cv_begin(240, 102, C_BLACK);
    for (i = 0; i < 4u; i++) {
        const knob_t *k = pg == PG_EQ && ((ui.btn >> B_SEL) & 1u) ? &EQF_KNOBS[i] : &KNOBS[pg][i];   /* (SCL held on
                                                                                    * EQ: the frequencies) */
        if (k->idx == K_NONE)
            continue;
        knob_value(p, k, t);
        draw_knob(30 + 60 * (int32_t)i, 28, knob_frac(p, k), k->lo < 0.0f, c, k->name, t);
        if (k->idx >= 0 && locked(MT_PARAM, set.voice, k->idx, 0))
            lock_mark(30 + 60 * (int32_t)i, 28, 19);   /* (locked in the scene playing, ui/scene.c) */
    }
    cv_blit(0, 138);
}
