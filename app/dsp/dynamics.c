/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Dynamics: the low-pass gate's coefficients for a control value; Balance's weights (dynamics.h) */
#include "dynamics.h"
#include "law.h"

void balance_weights(float b, float *wf, float *wo)
{
    *wf = law_lin(BAL_FUND, 11u, b);
    *wo = law_lin(BAL_OVR, 11u, b);
}

static void coefs(float c, float *a, float *gain)
{
    float k = clampf(c, 0.0f, LPG_C_MAX) * (1.0f / LPG_C_MAX);
    float g = fm_tanf(FM_PI * fm_minf(law_log(LPG_FC, LPG_N, k), 0.45f * COAST_FS) * INV_FS);
    *a = g / (1.0f + g);
    *gain = law_lin(LPG_GAIN, LPG_N, k);
}

void lpg_target(lpg_t *l, float c, uint32_t steps)
{
    float a, gain, k = 1.0f / (float)(steps ? steps : 1u);
    if (l->c_ok && c == l->c_last) {              /* (the same control: the same coefficients, a tangent saved) */
        a = l->a_last;
        gain = l->g_last;
    } else {
        coefs(c, &a, &gain);
        l->c_last = c;
        l->a_last = a;
        l->g_last = gain;
        l->c_ok = 1;
    }
    l->da = (a - l->a) * k;
    l->dg = (gain - l->gain) * k;
    l->left = steps;
}

void lpg_reset(lpg_t *l, float c)
{
    l->s = 0.0f;
    coefs(c, &l->a, &l->gain);
    l->da = l->dg = 0.0f;
    l->left = 0;
}

void lpg_flush(lpg_t *l)
{
    l->s = fm_flush(l->s);
}
