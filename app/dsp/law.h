/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A measured law (tune.h): a table of n points evenly over the knob (or a control) from 0 to 1; most have 11, one a
 * clock hour from 7:00 (0) to 5:00 (1), the way a 0-Coast was measured. law_lin interpolates straight; law_log in the
 * logarithm, for times and frequencies (positive tables only). */
#pragma once
#include "coast.h"

static inline float law_lin(const float *t, uint32_t n, float k)
{
    float x = clampf(k, 0.0f, 1.0f) * (float)(n - 1u), f;
    uint32_t i = (uint32_t)x;
    if (i >= n - 1u)
        return t[n - 1u];
    f = x - (float)i;
    return t[i] + (t[i + 1u] - t[i]) * f;
}

static inline float law_log(const float *t, uint32_t n, float k)
{
    float x = clampf(k, 0.0f, 1.0f) * (float)(n - 1u), f;
    uint32_t i = (uint32_t)x;
    if (i >= n - 1u)
        return t[n - 1u];
    f = x - (float)i;
    return t[i] * fm_exp2f(f * fm_log2f(t[i + 1u] / t[i]));
}
