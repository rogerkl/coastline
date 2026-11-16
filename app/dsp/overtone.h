/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Overtone (manual p. 23), as measured on a 0-Coast (documentation/0coast-measurements.md, tune.h OVT_*): the knob
 * lowers the Triangle and brings in spikes at its turning points, and at the top the Slope is added to the path
 * (DESIGN.md decision 7):
 *   7:00-10:00  the Triangle into a soft clipper (+-0.46 / 0.50 of the Triangle's swing): flat-topped at 7:00, a sine
 *               at 10:00 as the level drops;
 *   11:00-3:00  a smaller Triangle, which the clipper leaves alone, and the spikes growing;
 *   4:00-5:00   the spikes alone: a narrow pulse where the Triangle turns down (clipped, flat-topped) and a smaller one
 *               where it turns up (a flat spectrum, the even harmonics 6 dB under the odd); the Slope added from 3:00.
 * Multiply then folds what comes out (multiply.h). The path ends in a low-pass, two one-poles at OVT_LP_HZ (the
 * fitted one-pole at 6 kHz in the measured band, steeper above it: less for Multiply to fold into aliases).
 *
 * The spikes come from the band-limited Triangle: its slope's sign flips at the turning points (a band-limited step),
 * and each step starts a decay (a one-pole high-pass, its own time each way). Units: the Triangle is +-1. */
#pragma once
#include "osc.h"
#include "law.h"

typedef struct {
    float t_p, q_p;               /* the last Triangle sample, and the last turning square (+1 falling, -1 rising) */
    float up, dn;                 /* the spikes' decays */
    float lp1, lp2;               /* the path's low-pass, two one-poles */
} ovt_t;

typedef struct {
    float r_up, r_dn, a_lp;       /* per sample at the rate the path runs at (ovt_rate) */
} ovt_rate_t;

static inline void ovt_rate(ovt_rate_t *r, float fs)
{
    r->r_up = fm_expf(-1.0f / (OVT_SPIKE_UP_S * fs));
    r->r_dn = fm_expf(-1.0f / (OVT_SPIKE_DN_S * fs));
    r->a_lp = 1.0f - fm_expf(-FM_TWO_PI * OVT_LP_HZ / fs);
}

/* after a silence: from where the phase is, no spike */
static inline void ovt_wake(ovt_t *o, float ph)
{
    o->t_p = osc_tri(ph);
    o->q_p = ph < 0.5f ? -1.0f : 1.0f;
    o->up = o->dn = o->lp1 = o->lp2 = 0.0f;
}

/* the knob's levels for k (0..1): the Triangle's, the spikes', the Slope's */
typedef struct {
    float tri, spike, slope;
} ovt_lev_t;
static inline void ovt_levels(ovt_lev_t *l, float k)
{
    l->tri = law_lin(OVT_TRI, 11u, k);
    l->spike = law_lin(OVT_SPIKE, 11u, k);
    l->slope = law_lin(OVT_SLOPE, 11u, k);
}

/* the soft clipper (fitted: x / (1 + (x / L)^8)^(1/8), within 0.8 % of L): straight up to a quadratic knee of
 * half-width 0.35 L round 0.995 L, then flat; its level L one way up, another down */
#define CLIP_K(L) (0.995f * (L))
#define CLIP_W(L) (0.35f * (L))
static inline float ovt_clip_side(float a, float lk, float w)
{
    if (a <= lk - w)
        return a;
    if (a >= lk + w)
        return lk;
    return a - (a - lk + w) * (a - lk + w) * (0.25f / w);
}
static inline float ovt_clip(float x)
{
    return x >= 0.0f ? ovt_clip_side(x, CLIP_K(OVT_CLIP_UP), CLIP_W(OVT_CLIP_UP))
                     : -ovt_clip_side(-x, CLIP_K(OVT_CLIP_DN), CLIP_W(OVT_CLIP_DN));
}

/* 1 / (4 inc) for ovt_tick, once a sample (inc: the phase's step, 0 when stopped) */
static inline float ovt_inv(float inc) { return inc > 1e-7f ? 0.25f / inc : 0.0f; }

/* one sample: t the band-limited Triangle (+-1) after a step whose ovt_inv is iv, s the Slope without its DC (+-1) */
static inline float ovt_tick(ovt_t *o, const ovt_rate_t *r, const ovt_lev_t *l, float t, float iv, float s)
{
    float q = clampf(iv > 0.0f ? (o->t_p - t) * iv : o->q_p, -1.0f, 1.0f), dq = q - o->q_p, x;
    o->up = o->up * r->r_up + (dq > 0.0f ? 0.5f * dq : 0.0f);
    o->dn = o->dn * r->r_dn + (dq < 0.0f ? -0.5f * dq : 0.0f);
    o->t_p = t;
    o->q_p = q;
    x = l->tri * t + l->spike * (OVT_SPIKE_UP * o->up - OVT_SPIKE_DN * o->dn) + l->slope * s;
    o->lp1 += (ovt_clip(x) - o->lp1) * r->a_lp;
    o->lp2 += (o->lp1 - o->lp2) * r->a_lp;
    return o->lp2;
}
