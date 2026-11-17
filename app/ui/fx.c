/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* FX (DESIGN.md section 9's FX, decisions 4 and 24): the mixer and the send effect (fx/fx.h), five pages (FX again, or
 * SELECT, for the next):
 *   LEVEL, SEND, PAN: K1..K4 voice 1..4's (LEVEL and PAN are the OUT page's); four strips, each a level bar with its
 *   meter, the send and the pan.
 *   DELAY: K1 TIME (SYNC: a division of the clock; FREE: 10 ms .. 1 s; PRESETS between them), K2 FEEDBACK, K3 TONE,
 *   K4 LEVEL; the repeats, left and right.
 *   REVERB: K1 DECAY, K2 TONE, K3 FROM DELAY, K4 LEVEL; the plate's decay and its RT60.
 * Every knob can be learned into a macro (a voice's SEND, LEVEL, PAN; the FX parameters: MT_FX). Part of app.c (the unity
 * build). */

#define FX_PAGES 5u
enum { FP_LEVEL, FP_SEND, FP_PAN, FP_DELAY, FP_REVERB };
static const char *const FX_TABS[FX_PAGES] = {"LEVEL", "SEND", "PAN", "DELAY", "REVERB"};
static float meter_shown[NVOICES];               /* the meters as drawn: the render's peaks, falling */

static void fx_button(void)                      /* FX: the pages; again, the next */
{
    if (set.group != GRP_FX)
        set.group = GRP_FX;
    else
        set.fx_page = (uint8_t)((set.fx_page + 1u) % FX_PAGES);
}

static int fx_vp(uint32_t page) { return page == FP_LEVEL ? VP_LEVEL : page == FP_SEND ? VP_SEND : VP_PAN; }

static void fx_turn(uint32_t enc, int32_t e)
{
    uint32_t i;
    float before, after;
    if (enc == EN_SELECT) {
        set.fx_page = (uint8_t)clamp((int32_t)set.fx_page + e, 0, FX_PAGES - 1);
        return;
    }
    if (enc == EN_PRESET) {                      /* DELAY: SYNC or FREE */
        if (set.fx_page == FP_DELAY && prj.dsync != (e > 0)) {
            prj.dsync = (uint8_t)(e > 0);
            set_dirty = 1;
            app_say("DELAY", prj.dsync ? "SYNC" : "FREE");
        }
        return;
    }
    if (enc < EN_K1)
        return;
    i = enc - EN_K1;
    if (set.fx_page <= FP_PAN) {                 /* a voice's LEVEL, SEND or PAN */
        int vp = fx_vp(set.fx_page);
        float step = vp == VP_PAN ? 0.02f : 0.01f;
        before = prj.panel[i].f[vp];
        after = clampf(before + (float)accel(e) * step, macro_param_lo(vp), macro_param_hi(vp));
        prj.panel[i].f[vp] = after;
        set_dirty = 1;
        learn_param(i, vp, before, after);
        return;
    }
    i += set.fx_page == FP_DELAY ? (uint32_t)FXP_DTIME : (uint32_t)FXP_RDECAY;
    before = prj.fx[i];
    if (i == FXP_DTIME && prj.dsync)             /* a division at a time */
        after = (float)clamp((int32_t)fx_div(before) + e, 0, FX_NDIV - 1) / (float)(FX_NDIV - 1u);
    else
        after = clampf(before + (float)accel(e) * 0.01f, 0.0f, 1.0f);
    prj.fx[i] = after;
    set_dirty = 1;
    learn_fx((int)i, before, after);
}

/* ------------------------------------------------------------------- draw --- */
static void pct(float x, char *t)
{
    t[0] = 0;
    fixed_text(roundi(x * 100.0f), 0, 0, t);
    text_cat(t, "%");
}

static void delay_text(char *t)                  /* "1/8D 375 MS", "250 MS", "1/2 MAX" */
{
    int maxed;
    float s = fx_delay_s(prj.fx[FXP_DTIME], prj.dsync, clk_bpm_now(&clk), &maxed);
    char u[12];
    t[0] = 0;
    if (prj.dsync) {
        text_cat(t, fx_div_name(fx_div(prj.fx[FXP_DTIME])));
        text_cat(t, " ");
    }
    fixed_text(roundi(s * 1000.0f), 0, 0, u);
    text_cat(t, u);
    text_cat(t, maxed ? " MS MAX" : " MS");
}

static void draw_strips(void)                    /* LEVEL, SEND, PAN: the four voices */
{
    char t[16];
    uint32_t v;
    for (v = 0; v < NVOICES; v++) {
        const voice_panel_t *p = &prj.panel[v];
        uint16_t c = VOICE_RGB[v], dim = (uint16_t)((c >> 2) & 0x39E7u);
        int32_t x = (int32_t)v * 60, h;
        float m = meter_shown[v], db = m > 1e-4f ? 20.0f * fm_log2f(m * (1.0f / OSC_V)) * 0.30103f : -60.0f;
        static const char *const TAG[NVOICES] = {"V1", "V2", "V3", "V4"};
        cv_text(x + 6, 2, &FONT_XS, TAG[v], prj.vmute >> v & 1u ? C_DIM : c);
        if (prj.vmute >> v & 1u)
            cv_text(x + 26, 4, &FONT_T, "MUTE", C_DIM);
        cv_rect(x + 8, 20, 12, 80, C_LINE);      /* the level, and the meter over it */
        h = roundi(p->f[VP_LEVEL] * 80.0f);
        cv_rect(x + 8, 100 - h, 12, h, set.fx_page == FP_LEVEL ? dim : C_LINE);
        cv_rect(x + 6, 100 - h, 16, 2, set.fx_page == FP_LEVEL ? C_WHITE : C_GRAY);
        h = clamp(roundi((db + 48.0f) * (80.0f / 54.0f)), 0, 80);   /* -48 .. +6 dB re 5 V */
        cv_rect(x + 11, 100 - h, 6, h, c);
        pct(p->f[VP_SEND], t);                   /* the send */
        cv_text(x + 28, 30, &FONT_T, "SND", set.fx_page == FP_SEND ? C_WHITE : C_DIM);
        cv_text(x + 28, 42, &FONT_XS, t, set.fx_page == FP_SEND ? C_HI : C_GRAY);
        cv_text(x + 28, 62, &FONT_T, "PAN", set.fx_page == FP_PAN ? C_WHITE : C_DIM);   /* the pan */
        cv_rect(x + 28, 78, 26, 2, C_LINE);
        cv_rect(x + 28 + roundi((p->f[VP_PAN] + 1.0f) * 12.0f), 74, 2, 10, set.fx_page == FP_PAN ? C_WHITE : C_GRAY);
        /* where the matrix's rows have them now (decision 31), in the voice's colour */
        if (matrix_row_on(&prj.mx, (int)v, D_LEVEL)) {
            h = roundi(mix_now[v][0] * 80.0f);
            cv_rect(x + 2, 99 - h, 5, 3, c);
        }
        if (matrix_row_on(&prj.mx, (int)v, D_SEND))
            cv_rect(x + 28, 55, roundi(mix_now[v][2] * 26.0f), 2, c);
        if (matrix_row_on(&prj.mx, (int)v, D_PAN))
            cv_rect(x + 28 + roundi((mix_now[v][1] + 1.0f) * 12.0f), 86, 2, 4, c);
    }
}

static void draw_repeats(void)                   /* DELAY: the repeats, left up and right down, by FEEDBACK */
{
    char t[24];
    int maxed;
    float s = fx_delay_s(prj.fx[FXP_DTIME], prj.dsync, clk_bpm_now(&clk), &maxed), a = 1.0f,
          fb = 0.95f * prj.fx[FXP_DFB], px = 220.0f / 4.0f;   /* four repeats across */
    uint32_t k;
    (void)s;
    cv_rect(4, 62, 232, 1, C_LINE);
    cv_rect(8, 22, 2, 80, C_GRAY);               /* the sound sent */
    for (k = 1; k <= 8u && a > 0.02f; k++) {
        int32_t x = 8 + roundi(px * (float)k), h = roundi(a * 38.0f);
        if (x > 234)
            break;
        if (k & 1u)
            cv_rect(x, 61 - h, 3, h, C_HI);      /* L */
        else
            cv_rect(x, 63, 3, h, VOICE_RGB[1]);  /* R */
        a *= fb;
    }
    delay_text(t);
    cv_text(6, 2, &FONT_XS, t, C_WHITE);
    cv_text(234 - text_w(&FONT_T, prj.dsync ? "SYNC" : "FREE"), 4, &FONT_T, prj.dsync ? "SYNC" : "FREE", C_HI);
    cv_text(14, 24, &FONT_T, "L", C_DIM);
    cv_text(14, 92, &FONT_T, "R", C_DIM);
}

static void draw_decay(void)                     /* REVERB: the plate's decay over 8 s, -60 dB at the bottom */
{
    char t[24], u[12];
    float rt = fx_rt60(prj.fx[FXP_RDECAY]);
    int32_t x, prev = 20;
    for (x = 0; x < 228; x++) {
        float sec = (float)x * (8.0f / 228.0f), db = -60.0f * sec / rt;
        int32_t y = 20 + roundi(-db * (80.0f / 60.0f));
        if (y > 100)
            break;
        if (x)
            cv_line(6 + x - 1, prev, 6 + x, y, C_HI);
        prev = y;
    }
    cv_rect(6, 100, 228, 1, C_LINE);
    t[0] = 0;
    text_cat(t, "RT60 ");
    fixed_text(roundi(rt * 10.0f), 1, 0, u);
    text_cat(t, u);
    text_cat(t, " S");
    cv_text(6, 2, &FONT_XS, t, C_WHITE);
    cv_text(234 - text_w(&FONT_T, "8 S"), 104, &FONT_T, "8 S", C_DIM);
}

static void draw_fx(void)
{
    static const char *const DK[4] = {"TIME", "FEEDBACK", "TONE", "LEVEL"}, *const RK[4] = {"DECAY", "TONE",
                                                                                             "FROM DLY", "LEVEL"};
    char t[24];
    uint32_t i;
    for (i = 0; i < NVOICES; i++) {              /* the meters: the render's peaks, falling */
        meter_shown[i] = fm_maxf(vmeter[i], meter_shown[i] * 0.85f);
        vmeter[i] = 0.0f;
    }
    draw_top("FX", C_HI, FX_TABS, FX_PAGES, set.fx_page);
    cv_begin(240, 116, C_BLACK);
    if (set.fx_page <= FP_PAN)
        draw_strips();
    else if (set.fx_page == FP_DELAY)
        draw_repeats();
    else
        draw_decay();
    if (set.fx_page >= FP_DELAY)
        cv_text(234 - text_w(&FONT_T, fx_ran ? "RUNNING" : "IDLE"), set.fx_page == FP_DELAY ? 104 : 4, &FONT_T,
                fx_ran ? "RUNNING" : "IDLE", fx_ran ? C_HI : C_DIM);
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    for (i = 0; i < 4u; i++) {
        if (set.fx_page <= FP_PAN) {
            int vp = fx_vp(set.fx_page);
            float x = prj.panel[i].f[vp];
            static const char *const V[NVOICES] = {"VOICE 1", "VOICE 2", "VOICE 3", "VOICE 4"};
            if (vp == VP_PAN)
                knob_value(&prj.panel[i], knob_of(VP_PAN), t);
            else
                pct(x, t);
            draw_knob(30 + 60 * (int32_t)i, 28, vp == VP_PAN ? (x + 1.0f) * 0.5f : x, vp == VP_PAN, VOICE_RGB[i], V[i],
                      t);
            if (locked(MT_PARAM, i, vp, 0))
                lock_mark(30 + 60 * (int32_t)i, 28, 19);
        } else {
            uint32_t k = i + (set.fx_page == FP_DELAY ? (uint32_t)FXP_DTIME : (uint32_t)FXP_RDECAY);
            if (k == FXP_DTIME) {
                int maxed;
                float s = fx_delay_s(prj.fx[k], prj.dsync, clk_bpm_now(&clk), &maxed);
                if (prj.dsync) {
                    t[0] = 0;
                    text_cat(t, fx_div_name(fx_div(prj.fx[k])));
                } else {
                    fixed_text(roundi(s * 1000.0f), 0, 0, t);
                    text_cat(t, " MS");
                }
            } else if (k == FXP_RDECAY) {
                fixed_text(roundi(fx_rt60(prj.fx[k]) * 10.0f), 1, 0, t);
                text_cat(t, " S");
            } else {
                pct(prj.fx[k], t);
            }
            draw_knob(30 + 60 * (int32_t)i, 28, prj.fx[k], 0, C_HI, set.fx_page == FP_DELAY ? DK[i] : RK[i], t);
            if (locked(MT_FX, 0, (int)k, 0))
                lock_mark(30 + 60 * (int32_t)i, 28, 19);
        }
    }
    cv_blit(0, 138);
}
