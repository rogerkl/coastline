/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The oscillator: a triangle core, and a Square that is high while the Triangle is above 0 V. Phase 0..1: the
 * Triangle is at its bottom at 0 and its top at 0.5; the Square goes up at 0.25 and down at 0.75.
 *
 * Normalised here (+-1); the voice scales to +-5 V. Two ways to step it: naive (osc_tri, osc_sq of a phase), and
 * band-limited, one sample late (osc_tick_bl: polyBLAMP at the Triangle's corners, polyBLEP at the Square's steps).
 * bltri_tick is the band-limited Triangle at any multiple of the phase (the Overtone circuit's 2f and 3f).
 *
 * Lin FM (manual p. 32): AC-coupled, a level control, the frequency changed in proportion to it (so the timbre tracks
 * the pitch), not through zero. Above LINFM_DRIVE_AT the bus overdrives and the pitch no longer tracks, with the GLO
 * switch on. */
#pragma once
#include "shape.h"
#include "tune.h"

typedef struct {
    float ph;                     /* 0..1 */
    float tri_p, sq_p;            /* the previous sample (band-limited path), still to be corrected */
    float odd_p, even_p;          /* the same for the 3f and 2f triangles (quality 1) */
    float os_t_p, os_odd_p, os_even_p;   /* the same at the oversampled rate (qualities 2, 3) */
    float hp_x, hp_y;             /* Lin FM's AC coupling */
} osc_t;

static inline float osc_tri(float ph) { return 1.0f - 4.0f * fm_fabsf(ph - 0.5f); }   /* ph 0..1 -> -1..1 */
static inline float osc_sq(float ph) { return ph > 0.25f && ph < 0.75f ? 1.0f : -1.0f; }

/* the phase increment for a pitch in volts above C3 (1V/Oct, Pitch and Fine already summed in) */
static inline float osc_inc(float volts) { return C3_HZ * INV_FS * fm_exp2f(volts); }

/* A triangle at phase ph0 (0..1) moving by inc this sample: its corners at the half-turns, band-limited.
 * *prev: the previous sample, corrected and returned; it becomes the current one (uncorrected yet). */
static inline float bltri_tick(float *prev, float ph0, float inc)
{
    float end = ph0 + inc, ph = end - fm_floorf(end), cur = osc_tri(ph), out;
    if (inc > 0.0f) {
        int k = (int)(ph0 * 2.0f) + 1;              /* the next half-turn after ph0 */
        float e = 0.5f * (float)k, cp = 0.0f, cc = 0.0f;
        while (e <= end) {
            float d = clampf((end - e) / inc, 0.0f, 1.0f);
            blamp((k & 1) ? -8.0f * inc : 8.0f * inc, d, &cp, &cc);   /* the top (odd k) or the bottom */
            k++;
            e += 0.5f;
        }
        *prev += cp;
        cur += cc;
    }
    out = *prev;
    *prev = cur;
    return out;
}

/* one sample of the band-limited Triangle and Square (one sample late); the phase moves by inc (0..0.5) */
static inline void osc_tick_bl(osc_t *o, float inc, float *tri, float *sq)
{
    float ph0 = o->ph, end = ph0 + inc, cur_s, cs = 0.0f, ps = 0.0f;
    *tri = bltri_tick(&o->tri_p, ph0, inc);
    o->ph = end >= 1.0f ? end - 1.0f : end;
    cur_s = osc_sq(o->ph);
    if (inc > 0.0f) {
        int k = (int)(ph0 * 4.0f) + 1;              /* the next quarter-turn after ph0 */
        float e = 0.25f * (float)k;
        while (e <= end) {
            if (k & 1)                                  /* 0.25: up, 0.75: down (the half-turns are the Triangle's) */
                blep((k & 3) == 1 ? 2.0f : -2.0f, clampf((end - e) / inc, 0.0f, 1.0f), &ps, &cs);
            k++;
            e += 0.25f;
        }
    }
    *sq = o->sq_p + ps;
    o->sq_p = cur_s + cs;
}

/* one naive step: the phase moves, nothing is corrected */
static inline float osc_step(osc_t *o, float inc)
{
    float end = o->ph + inc;
    o->ph = end >= 1.0f ? end - 1.0f : end;
    return o->ph;
}

/* Lin FM: the input's AC coupling (one-pole high-pass) */
static inline float linfm_ac(osc_t *o, float x)
{
    const float a = 1.0f / (1.0f + FM_TWO_PI * LINFM_AC_HZ * INV_FS);
    o->hp_y = a * (o->hp_y + x - o->hp_x);
    o->hp_x = x;
    return o->hp_y;
}
/* the bus: the relative change of frequency for input x (V, AC-coupled) at level 0..1 */
static inline float linfm_bus(float x, float level, int overdrive)
{
    float u = level * x * (1.0f / OSC_V);
    if (overdrive && level > LINFM_DRIVE_AT) {
        float e = (level - LINFM_DRIVE_AT) * (1.0f / (1.0f - LINFM_DRIVE_AT));
        float c = u > 0.0f ? fm_tanhf(u * LINFM_POS_DRIVE) * (1.0f / LINFM_POS_DRIVE)
                           : fm_tanhf(u * LINFM_NEG_DRIVE) * (1.0f / LINFM_NEG_DRIVE);
        u += (c - u) * e;
    }
    return u;
}
