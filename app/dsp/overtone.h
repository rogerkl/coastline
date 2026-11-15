/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Overtone (manual p. 23): the Square adds an overtone to the Triangle. Turning the knob, the single overtone goes
 * from odd, through a transitional state, to even, and at the top the Slope is blended into the audio path:
 * ring-modulator-like when the Slope cycles at audio rate, unless it is tuned to the oscillator (DESIGN.md decision 7).
 *
 * The model (a proposal: tune.h, documentation/0coast-measurements.md): the overtones are triangles at 3f (odd: the 3rd
 * harmonic leads) and 2f (even: the octave; the Triangle rectified by the Square); the output is half the fundamental
 * Triangle, half the selected overtone. All +-1. */
#pragma once
#include "osc.h"

/* the 3f and 2f triangles from the oscillator's phase (naive: the oversampled path and quality 0) */
static inline float ovt_odd(float ph) { return -osc_tri(fracf(3.0f * ph)); }
static inline float ovt_even(float ph) { return -osc_tri(fracf(2.0f * ph)); }

/* t: the Triangle; odd, even: the overtones; s: the Slope without its DC, about +-1; k: the knob and CV, 0..1 */
static inline float overtone(float t, float odd, float even, float s, float k)
{
    float o;
    if (k <= OVT_ODD_END)
        o = odd;
    else if (k < OVT_EVEN_AT)
        o = lerpf(odd, even, (k - OVT_ODD_END) * (1.0f / (OVT_EVEN_AT - OVT_ODD_END)));
    else if (k <= OVT_SLOPE_AT)
        o = even;
    else
        o = lerpf(even, s, (k - OVT_SLOPE_AT) * (1.0f / (1.0f - OVT_SLOPE_AT)));
    return 0.5f * (t + o);
}
