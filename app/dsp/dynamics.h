/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Balance and Dynamics (manual p. 25-26, 34; measured: documentation/0coast-measurements.md).
 *
 * Balance blends the Fundamental (the Balance input, normalled to the Triangle) and the Overtone path (Multiply's
 * output) with a 0-Coast's weights (tune.h BAL_FUND, BAL_OVR: nearly a crossfade, the even mix a little before the
 * middle, all Overtone from 0.8). Its knob is an attenuator on the Balance CV, which is normalled to an offset, so with
 * nothing patched the knob sets the balance.
 *
 * Dynamics is a low-pass gate: one control opens the level and the brightness together. Its knob is an attenuator on
 * the Dynamics CV (normalled to Contour): c = knob x CV / 8 V, up to LPG_C_MAX (Sustain at full is 9.1 V). As
 * measured, a one-pole low-pass (a TPT one-pole) whose cutoff (LPG_FC: about 100 Hz shut to 11 kHz) and gain
 * (LPG_GAIN: shut below 0.14, full from about 0.83) are tables of c; the coefficients are worked out every LPG_STEP
 * samples and ramped between. The 0-Coast's is transistor-based, not a vactrol: no slow tail here (the GLO
 * "woodiness" adds one). */
#pragma once
#include "coast.h"
#include "tune.h"

#define LPG_STEP 8u

/* the Fundamental's and the Overtone path's weights for a balance b (0..1) */
void balance_weights(float b, float *wf, float *wo);
static inline float balance_mix(float fund, float ovr, float wf, float wo) { return fund * wf + ovr * wo; }

typedef struct {
    float s;                      /* the filter's state */
    float a, gain;                /* now (a: the one-pole's g / (1 + g)), and their steps a sample to the next target */
    float da, dg;
    uint32_t left;                /* samples until the next target */
    float c_last, a_last, g_last; /* the last control lpg_target worked out, and what it gave (a held gate's next target
                                     the same: not worked out again) */
    uint8_t c_ok;
} lpg_t;

/* the control c (0..LPG_C_MAX) to reach in `steps` samples */
void lpg_target(lpg_t *l, float c, uint32_t steps);
void lpg_reset(lpg_t *l, float c);
void lpg_flush(lpg_t *l);                     /* once a call: no denormals in a long silence */

static inline float lpg_tick(lpg_t *l, float x)
{
    float v = (x - l->s) * l->a, y = v + l->s;
    l->s = y + v;
    y *= l->gain;
    l->a += l->da;
    l->gain += l->dg;
    return y;
}
