/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* One voice (voice.h): the per-call set-up, then three passes over the call's samples (the second specialised for
 * each quality), or the light loop of a silent voice. */
#include "voice.h"

#define GLIDE_S 0.008f                /* the panel's glide: time constant (s) */
#define SLOPE_HP_A (1.0f / (1.0f + FM_TWO_PI * OVT_SLOPE_HP_HZ * INV_FS))
#define SILENT 1e-6f                  /* a gate gain below this is silence */

uint32_t (*voice_clock)(void);                /* (BENCH's profile; 0: none) */

void voice_panel_default(voice_panel_t *p)
{
    static const float DEF[VP_N] = {
        [VP_PITCH] = 0.0f, [VP_FINE] = 0.0f, [VP_LINFM] = 0.0f,
        [VP_OVERTONE] = 0.5f, [VP_OVT_ATT] = 0.0f, [VP_MULTIPLY] = 0.35f, [VP_MULT_ATT] = 0.25f,
        [VP_RISE] = 0.61f, [VP_FALL] = 0.67f, [VP_SLOPE_RESP] = 0.0f,     /* (a 3 Hz Slope into Multiply) */
        [VP_ONSET] = 0.05f, [VP_SUSTAIN] = 0.39f, [VP_DECAY] = 0.28f, [VP_CONTOUR_RESP] = 0.5f,   /* (1 ms, 2.8 V, 0.1 s) */
        [VP_BALANCE] = 0.35f, [VP_DYNAMICS] = 1.0f, [VP_MATH_ATT] = 0.0f, [VP_LEVEL] = 0.8f, [VP_PAN] = 0.0f,
        [VP_GLIDE] = 0.0f, [VP_EQ_G1] = 0.0f, [VP_EQ_G2] = 0.0f, [VP_EQ_G3] = 0.0f, [VP_EQ_G4] = 0.0f,   /* (flat) */
        [VP_EQ_F1] = 28.0f, [VP_EQ_F2] = 52.0f, [VP_EQ_F3] = 80.0f, [VP_EQ_F4] = 104.0f};   /* (eq.h EQ_SEMI_DEF) */
    uint32_t i;
    for (i = 0; i < VP_N; i++)
        p->f[i] = DEF[i];
    p->cycle = 1;
    p->track = TRACK_OFF;
}

float voice_glide_time(float knob)
{
    return knob <= 0.001f ? 0.0f : GLIDE_T_MIN * fm_exp2f(clampf(knob, 0.0f, 1.0f) * fm_log2f(GLIDE_T_MAX / GLIDE_T_MIN));
}

void voice_init(voice_t *v, const voice_panel_t *p, uint32_t seed)
{
    uint8_t *b = (uint8_t *)v;
    uint32_t i;
    for (i = 0; i < sizeof *v; i++)
        b[i] = 0;
    v->sm = *p;
    rnd_seed(&v->rnd, seed);
    rnd_seed(&v->drift_rnd, seed * 2654435761u + 1u);
    lpg_reset(&v->lpg, 0.0f);
    shape_set(&v->slope.sh, 0.0f);
    shape_set(&v->con.sh, 0.0f);
    v->con.pend = 1.0f;
    v->adaa.v1 = MULT_BIAS;
    v->adaa.F1 = folder_F(MULT_BIAS);
    ovt_wake(&v->ovt, v->osc.ph);
    v->g_last = mult_gain(p->f[VP_MULTIPLY]);
    v->gn_last = mult_norm(v->g_last);
    v->quality = QUALITY_2X;
}

/* what the loops take from the call's set-up */
typedef struct {
    float inc0, inc1;             /* the phase increment at the call's start and end (pitch, glide, drift) */
    float wood_rise, wood_fall;   /* woodiness: the gate's control per LPG_STEP, opening and closing (0: off) */
} ctl_t;

/* the Fundamental (Balance's FUND side, normalled to the Triangle): rounder than the Triangle output, as measured
 * (tune.h FUND_SINE): part of it the sine with the Triangle's fundamental, which is sin(pi/2 tri) */
static inline float fund_wave(float tri)
{
    return tri * (1.0f - FUND_SINE) + (FUND_SINE * 0.810569469f) * sin_half_pi(clampf(tri, -1.0f, 1.0f));
}

/* the gate's next target, reached in LPG_STEP samples (woodiness on the way), into l (the pass's copy of v->lpg) */
static inline void gate_step(voice_t *v, const ctl_t *k, lpg_t *l, float c)
{
    c = clampf(c, 0.0f, LPG_C_MAX);
    if (k->wood_fall > 0.0f) {
        v->wood_c += (c - v->wood_c) * (c > v->wood_c ? k->wood_rise : k->wood_fall);
        c = v->wood_c;
    } else {
        v->wood_c = c;
    }
    lpg_target(l, c, LPG_STEP);
}

/* A call's samples in three passes over its buffers, each on copies of its state (registers, and no output's store can
 * reach them): the FM-1's core has 16 registers for everything, and one loop doing all of it kept most of its values in
 * memory, where a load costs two float operations and a store three (BENCH's CPU view). Each value is worked out as the
 * one loop did, in the same order, so the samples are the same to the bit.
 *   1  render_ctl, in two loops of its own: Slope and Contour, then the phase step (pitch, glide, Lin FM) and
 *      Multiply's gain and scale; Slope's, Contour's and their gates' outputs are final; the steps, gains and scales
 *      wait in the Triangle's, the Square's and Dynamics' buffers.
 *   2  render_audio, one copy for each quality (q a constant in each): the oscillator, Overtone, Multiply and Balance,
 *      from those; the Triangle and the Square final, the mix in Dynamics' buffer.
 *   3  render_gate: the low-pass gate on it, in place. */
static void render_ctl(voice_t *v, const voice_panel_t *a, const voice_in_t *in, const voice_out_t *out, uint32_t off,
                       uint32_t n, const ctl_t *k_)
{
    const voice_panel_t *b = &v->sm;
    const float rn = 1.0f / (float)n;
    uint32_t i;
    {                                            /* 1a: Slope and Contour (their states alone in the registers) */
        float *restrict o_s = out->slope + off, *restrict o_eoc = out->eoc + off, *restrict o_c = out->contour + off;
        float *restrict o_eon = out->eon + off;
        slope_t sl = v->slope;
        contour_t con = v->con;
        for (i = 0; i < n; i++) {
            float eoc, eon, s = slope_tick(&sl, &eoc), c = contour_tick(&con, &eon);
            o_s[i] = s;
            o_eoc[i] = eoc;
            o_c[i] = c;
            o_eon[i] = eon;
        }
        v->slope = sl;
        v->con = con;
    }
    {                                            /* 1b: the phase step and Multiply's gain, from 1a's Slope */
        const float *lin_a = in->linfm_audio, lin_c = in->linfm, mcv = in->multiply_cv;
        const int mult_cv = (in->patched & IN_MULT_CV) != 0, od = v->overdrive;
        float inc = k_->inc0, dinc = (k_->inc1 - inc) * rn;
        float lfm = a->f[VP_LINFM], dlfm = (b->f[VP_LINFM] - lfm) * rn;
        float mul = a->f[VP_MULTIPLY], dmul = (b->f[VP_MULTIPLY] - mul) * rn;
        float mula = a->f[VP_MULT_ATT], dmula = (b->f[VP_MULT_ATT] - mula) * rn;
        const float *restrict o_s = out->slope + off;
        float *restrict o_inc = out->tri + off, *restrict o_g = out->sq + off, *restrict o_gn = out->dyn + off;
        osc_t ac = v->osc;                       /* (Lin FM's AC coupling: its two fields) */
        for (i = 0; i < n; i++) {
            float fmx = lin_a ? lin_a[i] : lin_c, s = o_s[i], m, g;
            o_inc[i] = clampf(inc * (1.0f + linfm_bus(linfm_ac(&ac, fmx), lfm, od)), 0.0f, 0.5f);
            m = clampf(mul + mula * ((mult_cv ? 0.0f : s) + mcv) * (1.0f / CV_FULL), 0.0f, 1.0f);
            g = mult_gain(m);
            o_g[i] = g;
            o_gn[i] = mult_norm(g);
            inc += dinc;
            lfm += dlfm;
            mul += dmul;
            mula += dmula;
        }
        v->osc.hp_x = ac.hp_x;
        v->osc.hp_y = ac.hp_y;
    }
}

static inline __attribute__((always_inline)) void render_audio(voice_t *v, const voice_panel_t *a,
                                                               const voice_in_t *in, const voice_out_t *out,
                                                               uint32_t off, uint32_t n, const int q)
{
    const voice_panel_t *b = &v->sm;
    const float rn = 1.0f / (float)n;
    const float *ext = in->balance_audio;        /* the Balance input's cables (0: none) */
    const int fund_n = !(in->patched & IN_BAL_IN);   /* the Triangle into it: its normal */
    const float b_cv = (((in->patched & IN_BAL_CV) ? 0.0f : CV_FULL) + in->balance_cv) * (1.0f / CV_FULL);
    const ovt_rate_t orate = v->orate;
    const float mofs = mult_ofs();
    const float ovt_cv = in->overtone_cv * (1.0f / CV_FULL);
    float *restrict o_tri = out->tri + off, *restrict o_sq = out->sq + off, *restrict o_dyn = out->dyn + off;
    const float *restrict o_s = out->slope + off;
    osc_t osc = v->osc;
    ovt_t ovt = v->ovt;
    adaa_t adaa = v->adaa;
    float s_hx = v->s_hx, s_hy = v->s_hy, s_last = v->s_last, g_last = v->g_last, gn_last = v->gn_last;
    float t_last = v->t_last;
    /* Overtone's levels and Balance's weights at the call's ends, ramped between (their knobs ramp, their CVs hold) */
    ovt_lev_t lv, l1;
    float wf, wo, wf1, wo1, dwf, dwo;
    struct { float tri, spike, slope; } dl;
    uint32_t i;
    ovt_levels(&lv, clampf(a->f[VP_OVERTONE] + a->f[VP_OVT_ATT] * ovt_cv, 0.0f, 1.0f));
    ovt_levels(&l1, clampf(b->f[VP_OVERTONE] + b->f[VP_OVT_ATT] * ovt_cv, 0.0f, 1.0f));
    dl.tri = (l1.tri - lv.tri) * rn;
    dl.spike = (l1.spike - lv.spike) * rn;
    dl.slope = (l1.slope - lv.slope) * rn;
    balance_weights(clampf(a->f[VP_BALANCE] * b_cv, 0.0f, 1.0f), &wf, &wo);
    balance_weights(clampf(b->f[VP_BALANCE] * b_cv, 0.0f, 1.0f), &wf1, &wo1);
    dwf = (wf1 - wf) * rn;
    dwo = (wo1 - wo) * rn;
    for (i = 0; i < n; i++) {
        float inc_i = o_tri[i], g = o_sq[i], gn = o_dyn[i], s = o_s[i];   /* (pass 1's) */
        float sac, iv, tri, sq, mix;
        s_hy = SLOPE_HP_A * (s_hy + s - s_hx);   /* Slope into Overtone, no DC: about +-1 */
        s_hx = s;
        sac = s_hy * (2.0f / SLOPE_V);
        if (q == QUALITY_NONE) {
            float ph = osc_step(&osc, inc_i), ovr;
            tri = osc_tri(ph);
            sq = osc_sq(ph);
            ovr = (folder(g * (1.0f / MULT_FS) * ovt_tick(&ovt, &orate, &lv, tri, ovt_inv(inc_i), sac) + MULT_BIAS) -
                   mofs) * gn;
            mix = balance_mix((fund_n ? fund_wave(tri) : 0.0f) + (ext ? ext[i] * (1.0f / OSC_V) : 0.0f), ovr, wf, wo);
        } else if (q == QUALITY_ADAA) {
            float ovr, fund;
            osc_tick_bl(&osc, inc_i, &tri, &sq);
            ovr = (folder_adaa(&adaa, g * (1.0f / MULT_FS) * ovt_tick(&ovt, &orate, &lv, tri, ovt_inv(inc_i), sac) +
                               MULT_BIAS) - mofs) * gn;
            fund = fund_wave(tri);
            mix = balance_mix((fund_n ? 0.5f * (fund + t_last) : 0.0f) + (ext ? ext[i] * (1.0f / OSC_V) : 0.0f), ovr,
                              wf, wo);
            t_last = fund;
        } else {                                  /* 2x or 4x: from the last sample to this one in os steps */
            const int os = q == QUALITY_2X ? 2 : 4;
            const float ros = 1.0f / (float)os;
            float ph0 = osc.ph, sub = inc_i * ros, y[4];
            int j;
            iv = ovt_inv(sub);
            osc_tick_bl(&osc, inc_i, &tri, &sq);   /* the outputs, band-limited at the base rate */
            for (j = 0; j < os; j++) {               /* band-limited at the high rate too: the corners alias there */
                float fr = (float)(j + 1) * ros, ph = fracf(ph0 + sub * (float)j);
                float t = bltri_tick(&osc.os_t_p, ph, sub), ovr;
                float o = ovt_tick(&ovt, &orate, &lv, t, iv, lerpf(s_last, sac, fr));
                ovr = (folder_adaa(&adaa, lerpf(g_last, g, fr) * (1.0f / MULT_FS) * o + MULT_BIAS) - mofs) *
                      lerpf(gn_last, gn, fr);
                y[j] = fund_n ? balance_mix(fund_wave(t), ovr, wf, wo) : ovr * wo;
            }
            if (os == 2) {
                mix = hb39(&v->hb2, y[0], y[1]);
            } else {                              /* (in order: the two first-stage pairs share one filter) */
                float u0 = hb11(&v->hb1, y[0], y[1]), u1 = hb11(&v->hb1, y[2], y[3]);
                mix = hb39(&v->hb2, u0, u1);
            }
            if (ext)
                mix += ext[i] * (1.0f / OSC_V) * wf;
            g_last = g;
            gn_last = gn;
            s_last = sac;
        }
        o_tri[i] = tri * OSC_V;
        o_sq[i] = sq * OSC_V;
        o_dyn[i] = mix;
        lv.tri += dl.tri;
        lv.spike += dl.spike;
        lv.slope += dl.slope;
        wf += dwf;
        wo += dwo;
    }
    v->osc = osc;
    v->ovt = ovt;
    v->adaa = adaa;
    v->s_hx = s_hx;
    v->s_hy = s_hy;
    v->s_last = s_last;
    v->g_last = g_last;
    v->gn_last = gn_last;
    v->t_last = t_last;
}

static void render_gate(voice_t *v, const voice_panel_t *a, const voice_in_t *in, const voice_out_t *out, uint32_t off,
                        uint32_t n, const ctl_t *k_)
{
    const voice_panel_t *b = &v->sm;
    const float rn = 1.0f / (float)n;
    const int dyn_cv = (in->patched & IN_DYN_CV) != 0;
    const float dcv = in->dynamics_cv;
    float dyn = a->f[VP_DYNAMICS], ddyn = (b->f[VP_DYNAMICS] - dyn) * rn;
    float *restrict o_dyn = out->dyn + off;
    const float *restrict o_c = out->contour + off;
    lpg_t lpg = v->lpg;
    uint32_t left = v->lpg_left, i;
    for (i = 0; i < n; i++) {
        if (left == 0) {
            gate_step(v, k_, &lpg, dyn * ((dyn_cv ? 0.0f : o_c[i]) + dcv) * (1.0f / CV_FULL));
            left = LPG_STEP;
        }
        left--;
        o_dyn[i] = lpg_tick(&lpg, o_dyn[i] * OSC_V);
        dyn += ddyn;
    }
    v->lpg = lpg;
    v->lpg_left = left;
}

/* a silent voice: the oscillator (its outputs), Slope and Contour as above; nothing through Overtone to the gate */
static void render_silent(voice_t *v, const voice_panel_t *a, const voice_in_t *in, const voice_out_t *out,
                          uint32_t off, uint32_t n, const ctl_t *k_)
{
    const voice_panel_t *b = &v->sm;
    const float rn = 1.0f / (float)n;
    float inc = k_->inc0, dinc = (k_->inc1 - inc) * rn;
    float lfm = a->f[VP_LINFM], dlfm = (b->f[VP_LINFM] - lfm) * rn;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float eoc, eon, s = slope_tick(&v->slope, &eoc), c = contour_tick(&v->con, &eon);
        float fmx = in->linfm_audio ? in->linfm_audio[i] : in->linfm;
        float inc_i = clampf(inc * (1.0f + linfm_bus(linfm_ac(&v->osc, fmx), lfm, v->overdrive)), 0.0f, 0.5f);
        float tri, sq;
        v->s_hy = SLOPE_HP_A * (v->s_hy + s - v->s_hx);
        v->s_hx = s;
        if (v->quality == QUALITY_NONE) {
            float ph = osc_step(&v->osc, inc_i);
            tri = osc_tri(ph);
            sq = osc_sq(ph);
        } else {
            osc_tick_bl(&v->osc, inc_i, &tri, &sq);
        }
        out->dyn[off + i] = 0.0f;
        out->tri[off + i] = tri * OSC_V;
        out->sq[off + i] = sq * OSC_V;
        out->slope[off + i] = s;
        out->eoc[off + i] = eoc;
        out->contour[off + i] = c;
        out->eon[off + i] = eon;
        inc += dinc;
        lfm += dlfm;
    }
}

/* the states the silent loop leaves alone, cleared as the voice sounds again (its gate is still shut, so the attack
 * starts from a cleared gate and decimator: no click, though not the very samples a voice that never skipped makes) */
static void wake(voice_t *v)
{
    uint8_t *b;
    uint32_t i;
    v->osc.os_t_p = osc_tri(v->osc.ph);
    ovt_wake(&v->ovt, v->osc.ph);
    v->adaa.v1 = MULT_BIAS;
    v->adaa.F1 = folder_F(MULT_BIAS);
    for (b = (uint8_t *)&v->hb1, i = 0; i < sizeof v->hb1; i++)
        b[i] = 0;
    for (b = (uint8_t *)&v->hb2, i = 0; i < sizeof v->hb2; i++)
        b[i] = 0;
    v->t_last = fund_wave(v->osc.tri_p);
    lpg_reset(&v->lpg, 0.0f);
    v->lpg_left = 0;
}

static float pitch_volts(float voct, const voice_panel_t *p, float cents)
{
    return voct + (p->f[VP_PITCH] + (p->f[VP_FINE] + cents) * 0.01f) * (1.0f / 12.0f);
}

/* Random, n samples into r (0: not kept): a new value on each rising edge of its clock, to the sample. With no
 * audio-rate cables the clock is steady for the call (the caller cuts at its edges): one edge at most, at its start */
static void random_run(voice_t *v, const voice_in_t *in, float *r, uint32_t n)
{
    uint32_t i;
    if (!in->clock_audio) {
        float x = rnd_clock(&v->rnd, in->clock);
        if (r)
            for (i = 0; i < n; i++)
                r[i] = x;
    } else if (r) {
        for (i = 0; i < n; i++)
            r[i] = rnd_clock(&v->rnd, in->clock + in->clock_audio[i]);
    } else {
        for (i = 0; i < n; i++)
            rnd_clock(&v->rnd, in->clock + in->clock_audio[i]);
    }
    v->random = v->rnd.v;
}

void voice_render(voice_t *v, const voice_panel_t *target, const voice_in_t *in, const voice_out_t *out, uint32_t off,
                  uint32_t n)
{
    voice_panel_t a = v->sm;                      /* where the panel starts this call */
    const voice_panel_t *b = &v->sm;
    float g, g0, d0;
    ctl_t k;
    uint32_t i, t0, t1;
    int silent;
    if (n == 0)
        return;
    t0 = voice_clock ? voice_clock() : 0u;
    g = 1.0f - fm_expf(-(float)n * (1.0f / (GLIDE_S * COAST_FS)));
    for (i = 0; i < VP_EQ_G1; i++)                /* (the EQ's values: the EQ glides them itself, eq.h) */
        v->sm.f[i] += (target->f[i] - v->sm.f[i]) * g;
    v->sm.cycle = target->cycle;
    v->sm.track = target->track;
    if (target->track == TRACK_LOCK)              /* Lock's Fall is an interval: it steps (a glide would run through
                                                   * every semitone between; decision 38) */
        v->sm.f[VP_FALL] = target->f[VP_FALL];

    /* the pitch: Glide on lane A's (the 1V/Oct input), drift on top */
    if (!v->glide_set || b->f[VP_GLIDE] <= 0.001f) {   /* (off: the new pitch at once, from the call's start) */
        v->glide_v = in->voct;
        v->glide_set = 1;
    }
    g0 = v->glide_v;
    if (b->f[VP_GLIDE] > 0.001f)
        v->glide_v += (in->voct - v->glide_v) * (1.0f - fm_expf(-(float)n / (voice_glide_time(b->f[VP_GLIDE]) * COAST_FS)));
    else
        v->glide_v = in->voct;
    d0 = v->drift_2 * v->drift_amt * DRIFT_CENTS;
    if (v->drift_amt > 0.0f) {                    /* heading somewhere new every 1/DRIFT_HZ s or so, smoothed twice */
        float sm = 1.0f - fm_expf(-(float)n * (FM_TWO_PI * DRIFT_HZ / COAST_FS));
        v->drift_left -= (int32_t)n;
        if (v->drift_left <= 0) {
            v->drift_t = (float)(rnd_next(&v->drift_rnd) >> 8) * (2.0f / 16777216.0f) - 1.0f;
            v->drift_left = (int32_t)(COAST_FS / DRIFT_HZ * (0.5f + (float)(rnd_next(&v->drift_rnd) >> 8) *
                                                             (1.0f / 16777216.0f)));
        }
        v->drift_1 += (v->drift_t - v->drift_1) * sm;
        v->drift_2 += (v->drift_1 - v->drift_2) * sm;
    }
    k.inc0 = osc_inc(pitch_volts(g0, &a, d0));
    k.inc1 = osc_inc(pitch_volts(v->glide_v, b, v->drift_2 * v->drift_amt * DRIFT_CENTS));

    /* woodiness: per LPG_STEP, opening and closing */
    k.wood_rise = k.wood_fall = 0.0f;
    if (v->wood_amt > 0.0f) {
        k.wood_rise = 1.0f - fm_expf(-(float)LPG_STEP / (WOOD_T_RISE * COAST_FS));
        k.wood_fall = 1.0f - fm_expf(-(float)LPG_STEP / (v->wood_amt * WOOD_T_MAX * COAST_FS));
    }

    /* the Overtone path's filters at the rate it runs at (worked out again when the quality changes it) */
    {
        float fs = COAST_FS * (v->quality == QUALITY_2X ? 2.0f : v->quality == QUALITY_4X ? 4.0f : 1.0f);
        if (fs != v->orate_fs) {
            ovt_rate(&v->orate, fs);
            v->orate_fs = fs;
        }
    }

    /* Slope's and Contour's set-ups depend on these alone (Contour's once its first has set top): the same again, as
     * they are */
    if (!v->slope_ok || v->slope_in[0] != b->f[VP_RISE] || v->slope_in[1] != b->f[VP_FALL] ||
        v->slope_in[2] != b->f[VP_SLOPE_RESP] || v->slope_in[3] != in->slope_time || v->slope_track != b->track) {
        slope_control(&v->slope, b->f[VP_RISE], b->f[VP_FALL], b->f[VP_SLOPE_RESP], b->track, in->slope_time);
        v->slope_in[0] = b->f[VP_RISE];
        v->slope_in[1] = b->f[VP_FALL];
        v->slope_in[2] = b->f[VP_SLOPE_RESP];
        v->slope_in[3] = in->slope_time;
        v->slope_track = b->track;
        v->slope_ok = 1;
    }
    if (in->sync >= GATE_ON && !v->sync_hi)
        slope_sync(&v->slope);
    v->sync_hi = in->sync >= GATE_ON;
    slope_gate(&v->slope, in->trig, b->cycle || in->cycle >= GATE_ON || b->track != TRACK_OFF);
    if (!v->con_ok || v->con_in[0] != b->f[VP_ONSET] || v->con_in[1] != b->f[VP_SUSTAIN] ||
        v->con_in[2] != b->f[VP_DECAY] || v->con_in[3] != b->f[VP_CONTOUR_RESP] || v->con_in[4] != in->decay_cv) {
        contour_control(&v->con, b->f[VP_ONSET], b->f[VP_SUSTAIN], b->f[VP_DECAY], b->f[VP_CONTOUR_RESP],
                        in->decay_cv);
        v->con_in[0] = b->f[VP_ONSET];
        v->con_in[1] = b->f[VP_SUSTAIN];
        v->con_in[2] = b->f[VP_DECAY];
        v->con_in[3] = b->f[VP_CONTOUR_RESP];
        v->con_in[4] = in->decay_cv;
        v->con_ok = 1;
    }
    contour_gate(&v->con, in->gate);
    random_run(v, in, out->rnd ? out->rnd + off : 0, n);
    v->math = vmath(in->math1, in->math2, (in->patched & IN_MATH2) != 0, b->f[VP_MATH_ATT]);

    /* silent: nothing into Dynamics (no cables; Contour, its normal, off or idle: no gate this call can start it, its
     * edges are at a call's start), and the gate shut */
    silent = !v->no_skip && fm_fabsf(in->dynamics_cv) < SILENT && ((in->patched & IN_DYN_CV) || v->con.stage == CON_IDLE) &&
             fm_fabsf(v->lpg.gain) < SILENT && fm_fabsf(v->lpg.dg) < SILENT;
    t1 = voice_clock ? voice_clock() : 0u;
    v->pt[VT_SETUP] += t1 - t0;
    if (silent) {
        v->skipping = 1;
        v->wood_c = 0.0f;
        render_silent(v, &a, in, out, off, n, &k);
        if (voice_clock)
            v->pt[VT_SILENT] += voice_clock() - t1;
        return;
    }
    if (v->skipping) {
        v->skipping = 0;
        wake(v);
    }

    render_ctl(v, &a, in, out, off, n, &k);
    t0 = voice_clock ? voice_clock() : 0u;
    v->pt[VT_CTL] += t0 - t1;
    switch (v->quality) {
    case QUALITY_NONE:
        render_audio(v, &a, in, out, off, n, QUALITY_NONE);
        break;
    case QUALITY_ADAA:
        render_audio(v, &a, in, out, off, n, QUALITY_ADAA);
        break;
    case QUALITY_2X:
        render_audio(v, &a, in, out, off, n, QUALITY_2X);
        break;
    default:
        render_audio(v, &a, in, out, off, n, QUALITY_4X);
        break;
    }
    t1 = voice_clock ? voice_clock() : 0u;
    v->pt[VT_AUDIO] += t1 - t0;
    render_gate(v, &a, in, out, off, n, &k);
    if (voice_clock)
        v->pt[VT_GATE] += voice_clock() - t1;
    lpg_flush(&v->lpg);
    v->osc.hp_y = fm_flush(v->osc.hp_y);
    v->s_hy = fm_flush(v->s_hy);
}
