/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Balance and Dynamics (manual p. 25-26, 34).
 *
 * Balance blends the Fundamental (the Balance input, normalled to the Triangle) and the Overtone path (Multiply's
 * output): a linear crossfade. Its knob is an attenuator on the Balance CV, which is normalled to an offset, so with
 * nothing patched the knob sets the balance.
 *
 * Dynamics is a low-pass gate: one control opens the level and the brightness together. Its knob is an attenuator on
 * the Dynamics CV (normalled to Contour): c = knob x CV / 8 V. Modelled as a 2-pole non-resonant low-pass (a TPT state
 * variable filter, Q 0.5) whose cutoff goes LPG_FC_MIN .. x LPG_FC_SPAN, times a gain c^LPG_GAIN_EXP; the
 * coefficients are worked out every LPG_STEP samples and ramped between. The 0-Coast's is transistor-based, not a
 * vactrol: no slow tail here (the GLO "woodiness" adds one later). */
#pragma once
#include "coast.h"
#include "tune.h"

#define LPG_STEP 8u

static inline float balance_mix(float fund, float ovr, float b) { return fund + (ovr - fund) * b; }

typedef struct {
    float ic1, ic2;               /* the filter's two states */
    float a1, a2, a3, gain;       /* now, and their steps a sample until the next target */
    float d1, d2, d3, dg;
    uint32_t left;                /* samples until the next target */
} lpg_t;

/* the control c (0..1) to reach in `steps` samples */
void lpg_target(lpg_t *l, float c, uint32_t steps);
void lpg_reset(lpg_t *l, float c);
void lpg_flush(lpg_t *l);                     /* once a call: no denormals in a long silence */

static inline float lpg_tick(lpg_t *l, float x)
{
    float v3 = x - l->ic2, v1 = l->a1 * l->ic1 + l->a2 * v3, v2 = l->ic2 + l->a2 * l->ic1 + l->a3 * v3, y;
    l->ic1 = 2.0f * v1 - l->ic1;
    l->ic2 = 2.0f * v2 - l->ic2;
    y = v2 * l->gain;
    l->a1 += l->d1;
    l->a2 += l->d2;
    l->a3 += l->d3;
    l->gain += l->dg;
    return y;
}
