/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* One voice (voice.h): the per-call set-up, then a loop specialised for each quality. */
#include "voice.h"

#define GLIDE_S 0.008f                /* the panel's glide: time constant (s) */
#define SLOPE_HP_A (1.0f / (1.0f + FM_TWO_PI * OVT_SLOPE_HP_HZ * INV_FS))

void voice_panel_default(voice_panel_t *p)
{
    static const float DEF[VP_N] = {
        [VP_PITCH] = 0.0f, [VP_FINE] = 0.0f, [VP_LINFM] = 0.0f,
        [VP_OVERTONE] = 0.5f, [VP_OVT_ATT] = 0.0f, [VP_MULTIPLY] = 0.35f, [VP_MULT_ATT] = 0.25f,
        [VP_RISE] = 0.55f, [VP_FALL] = 0.6f, [VP_SLOPE_RESP] = 0.0f,
        [VP_ONSET] = 0.05f, [VP_SUSTAIN] = 0.35f, [VP_DECAY] = 0.4f, [VP_CONTOUR_RESP] = 0.5f,
        [VP_BALANCE] = 0.35f, [VP_DYNAMICS] = 0.85f, [VP_MATH_ATT] = 0.0f, [VP_LEVEL] = 0.8f, [VP_PAN] = 0.0f};
    uint32_t i;
    for (i = 0; i < VP_N; i++)
        p->f[i] = DEF[i];
    p->cycle = 1;
    p->track = TRACK_OFF;
}

void voice_init(voice_t *v, const voice_panel_t *p, uint32_t seed)
{
    uint8_t *b = (uint8_t *)v;
    uint32_t i;
    for (i = 0; i < sizeof *v; i++)
        b[i] = 0;
    v->sm = *p;
    rnd_seed(&v->rnd, seed);
    lpg_reset(&v->lpg, 0.0f);
    shape_set(&v->slope.sh, 0.0f);
    shape_set(&v->con.sh, 0.0f);
    v->con.pend = 1.0f;
    v->quality = QUALITY_2X;
}

static inline float pitch_volts(const voice_in_t *in, const voice_panel_t *p)
{
    return in->voct + (p->f[VP_PITCH] + p->f[VP_FINE] * 0.01f) * (1.0f / 12.0f);
}

/* the loop, one copy for each quality (q is a constant in each) */
static inline __attribute__((always_inline)) void render(voice_t *v, const voice_panel_t *a, const voice_in_t *in,
                                                         const voice_out_t *out, uint32_t off, uint32_t n, const int q)
{
    const voice_panel_t *b = &v->sm;
    const float rn = 1.0f / (float)n;
    const float *ext = (in->patched & IN_BAL_IN) ? in->balance_audio : 0;
    const float b_cv = (in->patched & IN_BAL_CV) ? in->balance_cv * (1.0f / CV_FULL) : 1.0f;
    const int mult_cv = (in->patched & IN_MULT_CV) != 0, dyn_cv = (in->patched & IN_DYN_CV) != 0;
    const float ovt_cv = in->overtone_cv * (1.0f / CV_FULL);
    const int od = v->overdrive;
    float inc = osc_inc(pitch_volts(in, a)), dinc = (osc_inc(pitch_volts(in, b)) - inc) * rn;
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
        float sac, m, k, bb, tri, sq, mix, cdyn;
        v->s_hy = SLOPE_HP_A * (v->s_hy + s - v->s_hx);      /* Slope into Overtone, no DC: about +-1 */
        v->s_hx = s;
        sac = v->s_hy * (2.0f / SLOPE_V);
        m = clampf(mul + mula * (mult_cv ? in->multiply_cv : s) * (1.0f / CV_FULL), 0.0f, 1.0f);
        k = clampf(ovt + ovta * ovt_cv, 0.0f, 1.0f);
        bb = clampf(bal * b_cv, 0.0f, 1.0f);
        if (q == QUALITY_NONE) {
            float ph = osc_step(&v->osc, inc_i), ovr;
            tri = osc_tri(ph);
            sq = osc_sq(ph);
            ovr = folder(mult_gain(m) * overtone(tri, ovt_odd(ph), ovt_even(ph), sac, k));
            mix = balance_mix(ext ? ext[i] * (1.0f / OSC_V) : tri, ovr, bb);
        } else if (q == QUALITY_ADAA) {
            float ph0 = v->osc.ph, odd, even, ovr, fund;
            osc_tick_bl(&v->osc, inc_i, &tri, &sq);
            odd = -bltri_tick(&v->osc.odd_p, fracf(3.0f * ph0), 3.0f * inc_i);
            even = -bltri_tick(&v->osc.even_p, fracf(2.0f * ph0), 2.0f * inc_i);
            ovr = folder_adaa(&v->adaa, mult_gain(m) * overtone(tri, odd, even, sac, k));
            fund = ext ? ext[i] * (1.0f / OSC_V) : 0.5f * (tri + v->t_last);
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
                float t = bltri_tick(&v->osc.os_t_p, ph, sub);
                float odd = -bltri_tick(&v->osc.os_odd_p, fracf(3.0f * ph), 3.0f * sub);
                float even = -bltri_tick(&v->osc.os_even_p, fracf(2.0f * ph), 2.0f * sub);
                float ovr = folder_adaa(&v->adaa, mult_gain(lerpf(v->m_last, m, fr)) *
                                        overtone(t, odd, even, lerpf(v->s_last, sac, fr), lerpf(v->k_last, k, fr)));
                y[j] = ext ? ovr * bb : balance_mix(t, ovr, bb);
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
        if (v->lpg_left == 0) {                   /* the gate's next target, reached in LPG_STEP samples */
            cdyn = dyn * (dyn_cv ? in->dynamics_cv : c) * (1.0f / CV_FULL);
            lpg_target(&v->lpg, cdyn, LPG_STEP);
            v->lpg_left = LPG_STEP;
        }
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

void voice_render(voice_t *v, const voice_panel_t *target, const voice_in_t *in, const voice_out_t *out, uint32_t off,
                  uint32_t n)
{
    voice_panel_t a = v->sm;                      /* where the panel starts this call */
    const voice_panel_t *b = &v->sm;
    float g;
    uint32_t i;
    if (n == 0)
        return;
    g = 1.0f - fm_expf(-(float)n * (1.0f / (GLIDE_S * FS)));
    for (i = 0; i < VP_N; i++)
        v->sm.f[i] += (target->f[i] - v->sm.f[i]) * g;
    v->sm.cycle = target->cycle;
    v->sm.track = target->track;

    slope_control(&v->slope, b->f[VP_RISE], b->f[VP_FALL], b->f[VP_SLOPE_RESP], b->track, in->slope_time);
    slope_gate(&v->slope, in->trig, b->cycle || in->cycle >= GATE_ON || b->track != TRACK_OFF);
    contour_control(&v->con, b->f[VP_ONSET], b->f[VP_SUSTAIN], b->f[VP_DECAY], b->f[VP_CONTOUR_RESP], in->decay_cv);
    contour_gate(&v->con, in->gate);
    v->random = rnd_clock(&v->rnd, in->clock);
    v->math = vmath(in->math1, in->math2, (in->patched & IN_MATH2) != 0, b->f[VP_MATH_ATT]);

    switch (v->quality) {
    case QUALITY_NONE:
        render(v, &a, in, out, off, n, QUALITY_NONE);
        break;
    case QUALITY_ADAA:
        render(v, &a, in, out, off, n, QUALITY_ADAA);
        break;
    case QUALITY_2X:
        render(v, &a, in, out, off, n, QUALITY_2X);
        break;
    default:
        render(v, &a, in, out, off, n, QUALITY_4X);
        break;
    }
    lpg_flush(&v->lpg);
    v->osc.hp_y = fm_flush(v->osc.hp_y);
    v->s_hy = fm_flush(v->s_hy);
}
