/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Shared helpers: Vari-Response curves, and the band-limiting corrections (2-point polyBLEP and polyBLAMP).
 *
 * Vari-Response, as measured on a 0-Coast (tune.h): the rate of change grows exponentially with the voltage,
 * rate ~ e^(B v) (v the voltage over its range, 0..1). B > 0 is expo (a rise starts slow and ends fast, a fall drops
 * fast and crawls to the bottom), B < 0 log, B = 0 linear. The rate at the bottom is the time knob's: so a curved
 * stage takes time() = (1 - e^-B) / B of the linear one's, which is how Vari-Response changes the overall time.
 *
 * A curve maps a stage's position x (0..1, its share of the stage's time) to how far along its voltage range the
 * output is, g(x) in 0..1:
 *   g(x) = -ln(1 - q x) / B,   q = 1 - e^-B
 * A fall runs g(1 - x). Slope and Contour run on position, so a stage restarted from any level (a retrigger, a release
 * from Sustain) keeps the rate it would have had there, as an analog function generator does.
 *
 * The corrections work one sample late: the caller keeps the previous sample, adds the correction an event (a step or
 * a corner between that sample and the current one) asks of both, and outputs the previous one. d is the time from
 * the event to the current sample, in samples (0..1). */
#pragma once
#include "coast.h"

typedef struct {
    float b2, q, rq, dk;          /* B / ln 2, 1 - e^-B, 1 / q, q / B */
    int lin;
} shape_t;

static inline void shape_set(shape_t *s, float b)
{
    s->lin = fm_fabsf(b) < 0.01f;
    s->b2 = b * 1.44269504f;
    s->q = s->lin ? 1.0f : 1.0f - fm_exp2f(-s->b2);
    s->rq = 1.0f / s->q;
    s->dk = s->lin ? 1.0f : s->q / b;
}
static inline float shape_time(const shape_t *s) { return s->dk; }  /* the stage's time, re a linear one's */
static inline float shape_g(const shape_t *s, float x)
{
    return s->lin ? x : -fm_log2f(fm_maxf(1.0f - s->q * x, 1e-7f)) / s->b2;
}
static inline float shape_dg(const shape_t *s, float x)   /* g'(x): the rate, relative to a linear stage of the same time */
{
    return s->lin ? 1.0f : s->dk / (1.0f - s->q * x);
}
static inline float shape_inv(const shape_t *s, float y)  /* the position where g reaches y (0..1) */
{
    y = clampf(y, 0.0f, 1.0f);
    return s->lin ? y : clampf((1.0f - fm_exp2f(-s->b2 * y)) * s->rq, 0.0f, 1.0f);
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
