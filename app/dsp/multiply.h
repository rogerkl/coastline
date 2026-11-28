/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Multiply (manual p. 23): the overtone signal is multiplied, adding overtones one by one as the knob turns, the
 * opposite of a low-pass filter. Modelled as a sine folder, as measured on a 0-Coast (tune.h MULT_G): its full scale
 * MULT_FS (the Overtone path's clipper), its input a little off centre (MULT_BIAS, taken off again at the output), the
 * gain g from 0 at m = 0 to 10.7 at the top; below g 1 the output is scaled back up (mult_norm), so at m = 0 the signal
 * passes as it is and at g 1 a triangle comes out a sine; above, a triangle comes out with its strongest harmonic near
 * g.
 *
 * sin(pi/2 v) = sin(pi/2 fold4(v)): a triangle fold brings any v into -1..1, where a polynomial is exact to 4e-6.
 * Quality 1 uses first-order antiderivative anti-aliasing (ADAA): F(v) = -(2/pi) cos(pi/2 v). */
#pragma once
#include "coast.h"
#include "tune.h"
#include "law.h"

static inline float fold4(float x)            /* a triangle fold of x into -1..1 (period 4; identity on -1..1) */
{
    float u = (x + 1.0f) * 0.25f;
    u -= fm_floorf(u);
    return 1.0f - fm_fabsf(4.0f * u - 2.0f);
}
static inline float sin_half_pi(float s)      /* sin(pi/2 s), s in -1..1: Taylor to s^9 */
{
    float s2 = s * s;
    return s * (1.5707963f + s2 * (-0.64596409f + s2 * (0.079692626f + s2 * (-0.0046817541f + s2 * 0.00016044118f))));
}
static inline float folder(float v) { return sin_half_pi(fold4(v)); }
static inline float folder_F(float v) { return -0.63661977f * sin_half_pi(fold4(v + 1.0f)); }

static inline float mult_gain(float m) { return fm_maxf(law_lin(MULT_G, 11u, m), 0.01f); }
static inline float mult_ofs(void) { return folder(MULT_BIAS); }   /* the bias's own output, taken off */
/* the output's scale for gain g: below 1 brought back so a full-scale input comes out full scale (as at g 1 above).
 * From g 1 up it is a constant, worked out by the compiler: a branch, so a sample there costs no fold, sine or divide
 * (the same value as working it out) */
static inline float mult_norm(float g)
{
    if (g >= 1.0f)
        return MULT_FS / (folder(1.0f + MULT_BIAS) - mult_ofs());
    return MULT_FS / (folder(g + MULT_BIAS) - mult_ofs());
}

typedef struct {
    float v1, F1;                 /* the last input and F of it */
} adaa_t;
static inline float folder_adaa(adaa_t *a, float v)
{
    float F = folder_F(v), dv = v - a->v1, y;
    y = fm_fabsf(dv) > 0.01f ? (F - a->F1) / dv : folder(0.5f * (v + a->v1));
    a->v1 = v;
    a->F1 = F;
    return y;
}
