/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Dynamics: the low-pass gate's coefficients for a control value (dynamics.h) */
#include "dynamics.h"

static void coefs(float c, float *a1, float *a2, float *a3, float *gain)
{
    float fc, g;
    c = clampf(c, 0.0f, 1.0f);
    fc = fm_minf(LPG_FC_MIN * fm_powf(LPG_FC_SPAN, c), 0.45f * COAST_FS);
    g = fm_tanf(FM_PI * fc * INV_FS);
    *a1 = 1.0f / (1.0f + g * (g + 2.0f));   /* k = 1 / Q = 2: no resonance */
    *a2 = g * *a1;
    *a3 = g * *a2;
    *gain = c > 0.0f ? fm_powf(c, LPG_GAIN_EXP) : 0.0f;
}

void lpg_target(lpg_t *l, float c, uint32_t steps)
{
    float a1, a2, a3, gain, k = 1.0f / (float)(steps ? steps : 1u);
    coefs(c, &a1, &a2, &a3, &gain);
    l->d1 = (a1 - l->a1) * k;
    l->d2 = (a2 - l->a2) * k;
    l->d3 = (a3 - l->a3) * k;
    l->dg = (gain - l->gain) * k;
    l->left = steps;
}

void lpg_reset(lpg_t *l, float c)
{
    l->ic1 = l->ic2 = 0.0f;
    coefs(c, &l->a1, &l->a2, &l->a3, &l->gain);
    l->d1 = l->d2 = l->d3 = l->dg = 0.0f;
    l->left = 0;
}

void lpg_flush(lpg_t *l)
{
    l->ic1 = fm_flush(l->ic1);
    l->ic2 = fm_flush(l->ic2);
}
