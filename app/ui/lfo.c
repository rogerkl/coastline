/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* GLO's LFO and LFO SET pages: the four global LFOs (lfo/lfo.h; DESIGN.md section 9, decision 29).
 *   LFO: Batumi's four sliders on K1..K4, by the MODE (PRESETS): FREE the four rates; QUAD K1 the rate, K2..K4 the
 *   levels; PHASE K1 the rate, K2..K4 the phase shifts; DIVIDE K1 the rate, K2..K4 the divisions. Four panels: each
 *   LFO's assignable wave and where it is.
 *   LFO SET: K1 the LFO, K2 SYNC (FREE or CLOCK), K3 its assignable wave's SHAPE, K4 RANGE (+-5 V or 0..5 V); its three
 *   waves as the matrix has them.
 * The rates, levels and phases can be learned into macros (MT_LFO). Part of app.c (the unity build), before ui/glo.c. */

static uint8_t lfo_sel;                          /* LFO SET: the LFO */
static const char *const LFO_MODE_NAME[LFO_MODES] = {"FREE", "QUAD", "PHASE", "DIVIDE"};

static int lfo_knob(uint32_t k)                  /* the LFO page's knob k: its float (LFP_*), or -1 (DIVIDE's division) */
{
    if (prj.lfo.mode == LFO_FREE || k == 0u)
        return (int)(LFP_RATE + k);
    if (prj.lfo.mode == LFO_QUAD)
        return (int)(LFP_LEVEL + k);
    if (prj.lfo.mode == LFO_PHASE)
        return (int)(LFP_PHASE + k);
    return -1;
}

static void lfo_rate_text(uint32_t i, char *t)  /* "0.63 HZ", "12.5 HZ", "1/4" */
{
    float r = prj.lfo.f[LFP_RATE + i], hz;
    t[0] = 0;
    if (prj.lfo.sync[i]) {
        text_cat(t, lfo_sync_name(r));
        return;
    }
    hz = lfo_hz(r);
    if (hz < 10.0f)
        fixed_text(roundi(hz * 100.0f), 2, 0, t);
    else
        fixed_text(roundi(hz * 10.0f), 1, 0, t);
    text_cat(t, " HZ");
}

static void lfo_knob_text(uint32_t k, char *t)  /* the LFO page's knob k, as it reads */
{
    int i = lfo_knob(k);
    t[0] = 0;
    if (i < 0) {
        text_cat(t, "/");
        fixed_text((int32_t)lfo_div(prj.lfo.div[k]), 0, 0, t + 1);
    } else if (i < (int)LFP_LEVEL) {
        lfo_rate_text(k, t);
    } else if (i < (int)LFP_PHASE) {
        fixed_text(roundi(prj.lfo.f[i] * 100.0f), 0, 0, t);
        text_cat(t, "%");
    } else {
        fixed_text(roundi(prj.lfo.f[i] * 360.0f), 0, 0, t);
        text_cat(t, " DEG");
    }
}

static void lfo_page_turn(uint32_t enc, int32_t e)
{
    lfo_par_t *p = &prj.lfo;
    uint32_t k;
    int i;
    float before, after;
    if (enc == EN_PRESET) {                      /* the MODE */
        int32_t m = clamp((int32_t)p->mode + e, 0, LFO_MODES - 1);
        if ((uint32_t)m != p->mode) {
            p->mode = (uint8_t)m;
            set_dirty = 1;
            app_say("LFO MODE", LFO_MODE_NAME[m]);
        }
        return;
    }
    if (enc < EN_K1)
        return;
    k = enc - EN_K1;
    i = lfo_knob(k);
    if (i < 0) {                                 /* DIVIDE: a division at a time */
        p->div[k] = (uint8_t)clamp((int32_t)p->div[k] + e, 0, LFO_NDIV - 1);
        set_dirty = 1;
        return;
    }
    before = p->f[i];
    if (i < (int)LFP_LEVEL && p->sync[k])        /* on the clock: a division at a time */
        after = (float)clamp(roundi(before * (float)(LFO_NSYNC - 1u)) + e, 0, LFO_NSYNC - 1) / (float)(LFO_NSYNC - 1u);
    else
        after = clampf(before + (float)accel(e) * (i < (int)LFP_LEVEL ? 0.005f : 0.01f), 0.0f, 1.0f);
    p->f[i] = after;
    set_dirty = 1;
    learn_lfo(i, before, after);
}

static void lfoset_turn(uint32_t enc, int32_t e)
{
    lfo_par_t *p = &prj.lfo;
    if (enc == EN_K1) {
        lfo_sel = (uint8_t)clamp((int32_t)lfo_sel + e, 0, NLFO - 1);
        return;
    }
    if (enc == EN_K2)
        p->sync[lfo_sel] = e > 0;
    else if (enc == EN_K3)
        p->shape[lfo_sel] = (uint8_t)clamp((int32_t)p->shape[lfo_sel] + e, 0, LSH_N - 1);
    else if (enc == EN_K4)
        p->uni[lfo_sel] = e > 0;
    else
        return;
    set_dirty = 1;
}

/* ------------------------------------------------------------------- draw --- */
static void lfo_plot(uint32_t i, uint32_t wave, int32_t x0, int32_t y0, int32_t w, int32_t h, uint16_t c)
{                                                /* a cycle of LFO i's wave, and a dot where it is */
    lfo_one_t one = ctx.lfo.l[i];
    float ph = one.ph0 - fm_floorf(one.ph0), k = (float)h / (one.uni ? 5.0f : 10.0f);
    int32_t x, prev = 0, mid = one.uni ? y0 + h : y0 + h / 2;
    one.inc = 0.0f;
    cv_rect(x0, mid, w, 1, C_LINE);
    for (x = 0; x < w; x++) {
        int32_t y;
        one.ph0 = (float)x / (float)w;
        y = mid - roundi(lfo_wave(&one, wave, 0.0f) * k);
        if (x)
            cv_line(x0 + x - 1, prev, x0 + x, y, c);
        prev = y;
    }
    one.ph0 = ph;
    x = roundi(ph * (float)(w - 1));
    cv_rect(x0 + x - 1, mid - roundi(lfo_wave(&one, wave, 0.0f) * k) - 1, 3, 3, C_WHITE);
}

static void draw_lfo(void)
{
    char t[24];
    uint32_t i;
    cv_begin(240, 116, C_BLACK);
    t[0] = 0;
    text_cat(t, "MODE ");
    text_cat(t, LFO_MODE_NAME[prj.lfo.mode]);
    cv_text(6, 2, &FONT_XS, t, C_WHITE);
    cv_text(234 - text_w(&FONT_T, "PRESETS: MODE"), 4, &FONT_T, "PRESETS: MODE", C_DIM);
    for (i = 0; i < NLFO; i++) {                 /* the four, two by two */
        int32_t x0 = 4 + (int32_t)(i % 2u) * 118, y0 = 20 + (int32_t)(i / 2u) * 48;
        char u[16];
        t[0] = 'L';
        t[1] = 'F';
        t[2] = (char)('1' + i);
        t[3] = 0;
        cv_text(x0, y0, &FONT_T, t, C_HI);
        lfo_rate_text(prj.lfo.mode == LFO_FREE ? i : 0u, u);   /* (2..4 run at the master's rate, or its division) */
        if (prj.lfo.mode == LFO_DIVIDE && i > 0u) {
            t[0] = '/';
            fixed_text((int32_t)lfo_div(prj.lfo.div[i]), 0, 0, t + 1);
            text_cat(u, " ");
            text_cat(u, t);
        }
        cv_text(x0 + 110 - text_w(&FONT_T, u), y0, &FONT_T, u, C_GRAY);
        lfo_plot(i, LW_ASG, x0, y0 + 12, 110, 30, C_HI);
    }
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    for (i = 0; i < NLFO; i++) {
        static const char *const R[NLFO] = {"RATE 1", "RATE 2", "RATE 3", "RATE 4"},
                                 *const L[NLFO] = {"RATE", "LEVEL 2", "LEVEL 3", "LEVEL 4"},
                                 *const P[NLFO] = {"RATE", "PHASE 2", "PHASE 3", "PHASE 4"},
                                 *const D[NLFO] = {"RATE", "DIV 2", "DIV 3", "DIV 4"};
        int k = lfo_knob(i);
        float f = k >= 0 ? prj.lfo.f[k] : (float)prj.lfo.div[i] / (float)(LFO_NDIV - 1u);
        lfo_knob_text(i, t);
        draw_knob(30 + 60 * (int32_t)i, 28, f, 0, C_HI,
                  prj.lfo.mode == LFO_FREE ? R[i] : prj.lfo.mode == LFO_QUAD ? L[i] : prj.lfo.mode == LFO_PHASE ? P[i] : D[i],
                  t);
        if (k >= 0 && locked(MT_LFO, 0, k, 0))
            lock_mark(30 + 60 * (int32_t)i, 28, 19);
    }
    cv_blit(0, 138);
}

static void draw_lfoset(void)
{
    char t[24];
    uint32_t w, i = lfo_sel;
    cv_begin(240, 116, C_BLACK);
    for (w = 0; w < NLW; w++) {                  /* its three waves, as PATCH lists them */
        int32_t y0 = 2 + (int32_t)w * 36;
        src_name(SRC_LFO(i, w), t);
        cv_text(6, y0 + 10, &FONT_XS, t, C_GRAY);
        lfo_plot(i, w, 64, y0 + 2, 170, 28, C_HI);
    }
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    t[0] = 'L';
    t[1] = 'F';
    t[2] = (char)('1' + i);
    t[3] = 0;
    draw_knob(30, 28, (float)i / 3.0f, 0, C_HI, "LFO", t);
    draw_knob(90, 28, prj.lfo.sync[i] ? 1.0f : 0.0f, 0, C_HI, "SYNC", prj.lfo.sync[i] ? "CLOCK" : "FREE");
    draw_knob(150, 28, (float)prj.lfo.shape[i] / (float)(LSH_N - 1u), 0, C_HI, "SHAPE", lfo_shape_name(prj.lfo.shape[i]));
    draw_knob(210, 28, prj.lfo.uni[i] ? 1.0f : 0.0f, 0, C_HI, "RANGE", prj.lfo.uni[i] ? "0..5 V" : "+-5 V");
    if (prj.lfo.mode != LFO_FREE && i > 0u)      /* (2..4 follow the master) */
        cv_text(6, 90, &FONT_T, "THE MODE TIES IT TO LFO 1: ITS SYNC IS LFO 1'S", C_DIM);
    cv_blit(0, 138);
}
