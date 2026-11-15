/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Shared helpers: Vari-Response curves, and the band-limiting corrections (2-point polyBLEP and polyBLAMP).
 *
 * A curve maps a stage's position x (0..1) to how far along its voltage range the output is, g(x) in 0..1:
 *   g(x) = (2^(a x) - 1) / (2^a - 1)
 * a > 0: slow start, fast end ("expo": the rate grows with the voltage on a rise); a < 0 the reverse ("log"); a = 0
 * linear. Slope and Contour run on position, so a stage restarted from any level (a retrigger, a release from
 * Sustain) keeps the rate it would have had there, as an analog function generator does.
 *
 * The corrections work one sample late: the caller keeps the previous sample, adds the correction an event (a step or
 * a corner between that sample and the current one) asks of both, and outputs the previous one. d is the time from
 * the event to the current sample, in samples (0..1). */
#pragma once
#include "coast.h"

typedef struct {
    float a, inv;                 /* the curvature, and 1 / (2^a - 1) */
    int lin;
} shape_t;

static inline void shape_set(shape_t *s, float a)
{
    s->a = a;
    s->lin = fm_fabsf(a) < 0.01f;
    s->inv = s->lin ? 1.0f : 1.0f / (fm_exp2f(a) - 1.0f);
}
static inline float shape_g(const shape_t *s, float x)
{
    return s->lin ? x : (fm_exp2f(s->a * x) - 1.0f) * s->inv;
}
static inline float shape_dg(const shape_t *s, float x)   /* g'(x): the rate, relative to a linear stage */
{
    return s->lin ? 1.0f : s->a * FM_LN2 * fm_exp2f(s->a * x) * s->inv;
}
static inline float shape_inv(const shape_t *s, float y)  /* the position where g reaches y (0..1) */
{
    y = clampf(y, 0.0f, 1.0f);
    return s->lin ? y : clampf(fm_log2f(1.0f + y / s->inv) / s->a, 0.0f, 1.0f);
}

/* a step of size j at time d before the current sample */
static inline void blep(float j, float d, float *prev, float *cur)
{
    float e = 1.0f - d;
    *prev += j * 0.5f * d * d;
    *cur -= j * 0.5f * e * e;
}
/* a corner: the rate (per sample) changes by r at time d before the current sample */
static inline void blamp(float r, float d, float *prev, float *cur)
{
    float e = 1.0f - d;
    *prev += r * (1.0f / 6.0f) * d * d * d;
    *cur += r * (1.0f / 6.0f) * e * e * e;
}
