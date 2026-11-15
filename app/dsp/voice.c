/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* One voice (voice.h): the per-call set-up, then a loop specialised for each quality, or the light one of a silent
 * voice. */
#include "voice.h"

#define GLIDE_S 0.008f                /* the panel's glide: time constant (s) */
#define SLOPE_HP_A (1.0f / (1.0f + FM_TWO_PI * OVT_SLOPE_HP_HZ * INV_FS))
#define SILENT 1e-6f                  /* a gate gain below this is silence */

void voice_panel_default(voice_panel_t *p)
{
    static const float DEF[VP_N] = {
        [VP_PITCH] = 0.0f, [VP_FINE] = 0.0f, [VP_LINFM] = 0.0f,
        [VP_OVERTONE] = 0.5f, [VP_OVT_ATT] = 0.0f, [VP_MULTIPLY] = 0.35f, [VP_MULT_ATT] = 0.25f,
        [VP_RISE] = 0.55f, [VP_FALL] = 0.6f, [VP_SLOPE_RESP] = 0.0f,
        [VP_ONSET] = 0.05f, [VP_SUSTAIN] = 0.35f, [VP_DECAY] = 0.4f, [VP_CONTOUR_RESP] = 0.5f,
        [VP_BALANCE] = 0.35f, [VP_DYNAMICS] = 0.85f, [VP_MATH_ATT] = 0.0f, [VP_LEVEL] = 0.8f, [VP_PAN] = 0.0f,
        [VP_GLIDE] = 0.0f};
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
    v->adaa.F1 = folder_F(0.0f);
    v->quality = QUALITY_2X;
}

/* what the loops take from the call's set-up */
typedef struct {
    float inc0, inc1;             /* the phase increment at the call's start and end (pitch, glide, drift) */
    float wood_rise, wood_fall;   /* woodiness: the gate's control per LPG_STEP, opening and closing (0: off) */
    int need_odd, need_even;      /* Overtone's partials this call */
} ctl_t;

/* the gate's next target, reached in LPG_STEP samples (woodiness on the way) */
static inline void gate_step(voice_t *v, const ctl_t *k, float c)
{
    c = clampf(c, 0.0f, 1.0f);
    if (k->wood_fall > 0.0f) {
        v->wood_c += (c - v->wood_c) * (c > v->wood_c ? k->wood_rise : k->wood_fall);
        c = v->wood_c;
    } else {
        v->wood_c = c;
    }
    lpg_target(&v->lpg, c, LPG_STEP);
    v->lpg_left = LPG_STEP;
}

/* the loop, one copy for each quality (q is a constant in each) */
static inline __attribute__((always_inline)) void render(voice_t *v, const voice_panel_t *a, const voice_in_t *in,
                                                         const voice_out_t *out, uint32_t off, uint32_t n,
                                                         const ctl_t *k_, const int q)
{
    const voice_panel_t *b = &v->sm;
    const float rn = 1.0f / (float)n;
    const float *ext = in->balance_audio;        /* the Balance input's cables (0: none) */
    const int fund_n = !(in->patched & IN_BAL_IN);   /* the Triangle into it: its normal */
    const float b_cv = (((in->patched & IN_BAL_CV) ? 0.0f : CV_FULL) + in->balance_cv) * (1.0f / CV_FULL);
    const int mult_cv = (in->patched & IN_MULT_CV) != 0, dyn_cv = (in->patched & IN_DYN_CV) != 0;
    const int need_odd = k_->need_odd, need_even = k_->need_even;
    const float ovt_cv = in->overtone_cv * (1.0f / CV_FULL);
    const int od = v->overdrive;
    float inc = k_->inc0, dinc = (k_->inc1 - inc) * rn;
    float lfm = a->f[VP_LINFM], dlfm = (b->f[VP_LINFM] - lfm) * rn;
    float ovt = a->f[VP_OVERTONE], dovt = (b->f[VP_OVERTONE] - ovt) * rn;
    float ovta = a->f[VP_OVT_ATT], dovta = (b->f[VP_OVT_ATT] - ovta) * rn;
    float mul = a->f[VP_MULTIPLY], dmul = (b->f[VP_MULTIPLY] - mul) * rn;
    float mula = a->f[VP_MULT_ATT], dmula = (b->f[VP_MULT_ATT] - mula) * rn;
    float bal = a->f[VP_BALANCE], dbal = (b->f[VP_BALANCE] - bal) * rn;
    float dyn = a->f[VP_DYNAMICS], ddyn = (b->f[VP_DYNAMICS] - dyn) * rn;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float eoc, eon, s = slope_tick(&v->slope, &eoc), c = contour_tick(&v->con, &eon);
        float fmx = in->linfm_audio ? in->linfm_audio[i] : in->linfm;
        float inc_i = clampf(inc * (1.0f + linfm_bus(linfm_ac(&v->osc, fmx), lfm, od)), 0.0f, 0.5f);
        float sac, m, k, bb, tri, sq, mix;
        v->s_hy = SLOPE_HP_A * (v->s_hy + s - v->s_hx);      /* Slope into Overtone, no DC: about +-1 */
        v->s_hx = s;
        sac = v->s_hy * (2.0f / SLOPE_V);
        m = clampf(mul + mula * ((mult_cv ? 0.0f : s) + in->multiply_cv) * (1.0f / CV_FULL), 0.0f, 1.0f);
        k = clampf(ovt + ovta * ovt_cv, 0.0f, 1.0f);
        bb = clampf(bal * b_cv, 0.0f, 1.0f);
        if (q == QUALITY_NONE) {
            float ph = osc_step(&v->osc, inc_i), ovr;
            tri = osc_tri(ph);
            sq = osc_sq(ph);
            ovr = folder(mult_gain(m) * overtone(tri, need_odd ? ovt_odd(ph) : 0.0f, need_even ? ovt_even(ph) : 0.0f,
                                                 sac, k));
            mix = balance_mix((fund_n ? tri : 0.0f) + (ext ? ext[i] * (1.0f / OSC_V) : 0.0f), ovr, bb);
        } else if (q == QUALITY_ADAA) {
            float ph0 = v->osc.ph, odd = 0.0f, even = 0.0f, ovr, fund;
            osc_tick_bl(&v->osc, inc_i, &tri, &sq);
            if (need_odd)
                odd = -bltri_tick(&v->osc.odd_p, fracf(3.0f * ph0), 3.0f * inc_i);
            if (need_even)
                even = -bltri_tick(&v->osc.even_p, fracf(2.0f * ph0), 2.0f * inc_i);
            ovr = folder_adaa(&v->adaa, mult_gain(m) * overtone(tri, odd, even, sac, k));
            fund = (fund_n ? 0.5f * (tri + v->t_last) : 0.0f) + (ext ? ext[i] * (1.0f / OSC_V) : 0.0f);
            v->t_last = tri;
            mix = balance_mix(fund, ovr, bb);
        } else {                                  /* 2x or 4x: from the last sample to this one in os steps */
            const int os = q == QUALITY_2X ? 2 : 4;
            const float ros = 1.0f / (float)os;
            float ph0 = v->osc.ph, sub = inc_i * ros, y[4];
            int j;
            osc_tick_bl(&v->osc, inc_i, &tri, &sq);   /* the outputs, band-limited at the base rate */
            for (j = 0; j < os; j++) {               /* band-limited at the high rate too: the corners alias there */
                float fr = (float)(j + 1) * ros, ph = fracf(ph0 + sub * (float)j);
                float t = bltri_tick(&v->osc.os_t_p, ph, sub), odd = 0.0f, even = 0.0f, ovr;
                if (need_odd)
                    odd = -bltri_tick(&v->osc.os_odd_p, fracf(3.0f * ph), 3.0f * sub);
                if (need_even)
                    even = -bltri_tick(&v->osc.os_even_p, fracf(2.0f * ph), 2.0f * sub);
                ovr = folder_adaa(&v->adaa, mult_gain(lerpf(v->m_last, m, fr)) *
                                                overtone(t, odd, even, lerpf(v->s_last, sac, fr), lerpf(v->k_last, k, fr)));
                y[j] = fund_n ? balance_mix(t, ovr, bb) : ovr * bb;
            }
            if (os == 2) {
                mix = hb39(&v->hb2, y[0], y[1]);
            } else {                              /* (in order: the two first-stage pairs share one filter) */
                float u0 = hb11(&v->hb1, y[0], y[1]), u1 = hb11(&v->hb1, y[2], y[3]);
                mix = hb39(&v->hb2, u0, u1);
            }
            if (ext)
                mix += ext[i] * (1.0f / OSC_V) * (1.0f - bb);
            v->m_last = m;
            v->k_last = k;
            v->s_last = sac;
        }
        if (v->lpg_left == 0)
            gate_step(v, k_, dyn * ((dyn_cv ? 0.0f : c) + in->dynamics_cv) * (1.0f / CV_FULL));
        v->lpg_left--;
        out->dyn[off + i] = lpg_tick(&v->lpg, mix * OSC_V);
        out->tri[off + i] = tri * OSC_V;
        out->sq[off + i] = sq * OSC_V;
        out->slope[off + i] = s;
        out->eoc[off + i] = eoc;
        out->contour[off + i] = c;
        out->eon[off + i] = eon;
        inc += dinc;
        lfm += dlfm;
        ovt += dovt;
        ovta += dovta;
        mul += dmul;
        mula += dmula;
        bal += dbal;
        dyn += ddyn;
    }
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
    v->osc.odd_p = v->osc.even_p = v->osc.os_odd_p = v->osc.os_even_p = 0.0f;   /* (seeded below, when made) */
    v->osc.os_t_p = osc_tri(v->osc.ph);
    v->adaa.v1 = 0.0f;
    v->adaa.F1 = folder_F(0.0f);
    for (b = (uint8_t *)&v->hb1, i = 0; i < sizeof v->hb1; i++)
        b[i] = 0;
    for (b = (uint8_t *)&v->hb2, i = 0; i < sizeof v->hb2; i++)
        b[i] = 0;
    v->t_last = v->osc.tri_p;
    lpg_reset(&v->lpg, 0.0f);
    v->lpg_left = 0;
    v->had_odd = v->had_even = 0;
}

static float pitch_volts(float voct, const voice_panel_t *p, float cents)
{
    return voct + (p->f[VP_PITCH] + (p->f[VP_FINE] + cents) * 0.01f) * (1.0f / 12.0f);
}

void voice_render(voice_t *v, const voice_panel_t *target, const voice_in_t *in, const voice_out_t *out, uint32_t off,
                  uint32_t n)
{
    voice_panel_t a = v->sm;                      /* where the panel starts this call */
    const voice_panel_t *b = &v->sm;
    float g, g0, d0, kmin, kmax, ovt_cv;
    ctl_t k;
    uint32_t i;
    int silent;
    if (n == 0)
        return;
    g = 1.0f - fm_expf(-(float)n * (1.0f / (GLIDE_S * COAST_FS)));
    for (i = 0; i < VP_N; i++)
        v->sm.f[i] += (target->f[i] - v->sm.f[i]) * g;
    v->sm.cycle = target->cycle;
    v->sm.track = target->track;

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

    /* Overtone's partials: only those its knob's range this call needs (k is linear in both knobs: the ends) */
    ovt_cv = in->overtone_cv * (1.0f / CV_FULL);
    kmin = fm_minf(a.f[VP_OVERTONE] + a.f[VP_OVT_ATT] * ovt_cv, b->f[VP_OVERTONE] + b->f[VP_OVT_ATT] * ovt_cv);
    kmax = fm_maxf(a.f[VP_OVERTONE] + a.f[VP_OVT_ATT] * ovt_cv, b->f[VP_OVERTONE] + b->f[VP_OVT_ATT] * ovt_cv);
    k.need_odd = kmin < OVT_EVEN_AT;
    k.need_even = kmax > OVT_ODD_END;

    slope_control(&v->slope, b->f[VP_RISE], b->f[VP_FALL], b->f[VP_SLOPE_RESP], b->track, in->slope_time);
    if (in->sync >= GATE_ON && !v->sync_hi)
        slope_sync(&v->slope);
    v->sync_hi = in->sync >= GATE_ON;
    slope_gate(&v->slope, in->trig, b->cycle || in->cycle >= GATE_ON || b->track != TRACK_OFF);
    contour_control(&v->con, b->f[VP_ONSET], b->f[VP_SUSTAIN], b->f[VP_DECAY], b->f[VP_CONTOUR_RESP], in->decay_cv);
    contour_gate(&v->con, in->gate);
    v->random = rnd_clock(&v->rnd, in->clock);
    v->math = vmath(in->math1, in->math2, (in->patched & IN_MATH2) != 0, b->f[VP_MATH_ATT]);

    /* silent: nothing into Dynamics (no cables; Contour, its normal, off or idle: no gate this call can start it, its
     * edges are at a call's start), and the gate shut */
    silent = !v->no_skip && fm_fabsf(in->dynamics_cv) < SILENT && ((in->patched & IN_DYN_CV) || v->con.stage == CON_IDLE) &&
             fm_fabsf(v->lpg.gain) < SILENT && fm_fabsf(v->lpg.dg) < SILENT;
    if (silent) {
        v->skipping = 1;
        v->wood_c = 0.0f;
        render_silent(v, &a, in, out, off, n, &k);
        return;
    }
    if (v->skipping) {
        v->skipping = 0;
        wake(v);
    }
    /* a partial made again after a pause starts from where the phase is, not from a stale sample */
    if (k.need_odd && !v->had_odd)
        v->osc.odd_p = v->osc.os_odd_p = osc_tri(fracf(3.0f * v->osc.ph));
    if (k.need_even && !v->had_even)
        v->osc.even_p = v->osc.os_even_p = osc_tri(fracf(2.0f * v->osc.ph));
    v->had_odd = (uint8_t)k.need_odd;
    v->had_even = (uint8_t)k.need_even;

    switch (v->quality) {
    case QUALITY_NONE:
        render(v, &a, in, out, off, n, &k, QUALITY_NONE);
        break;
    case QUALITY_ADAA:
        render(v, &a, in, out, off, n, &k, QUALITY_ADAA);
        break;
    case QUALITY_2X:
        render(v, &a, in, out, off, n, &k, QUALITY_2X);
        break;
    default:
        render(v, &a, in, out, off, n, &k, QUALITY_4X);
        break;
    }
    lpg_flush(&v->lpg);
    v->osc.hp_y = fm_flush(v->osc.hp_y);
    v->s_hy = fm_flush(v->s_hy);
}
