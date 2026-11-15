/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Oversampling: halfband decimators, 2 -> 1. The oscillator, Overtone, Multiply and the Balance mix run at 2x or 4x
 * (qualities 2 and 3) and come down through these; nothing is upsampled (the oscillator is made at the high rate,
 * band-limited there too: its naive corners were what aliased most at 2x).
 *
 * Minimax halfbands (Lawson's reweighted least squares, tools/halfband.py), passband to 18 kHz:
 *   HB39: 39 taps (10 coefficients), the last stage 88.2 -> 44.1 kHz, stopband from 26.1 kHz at -64.6 dB
 *   HB11: 11 taps (3), 4x's first stage 176.5 -> 88.2 kHz, stopband from 70.2 kHz at -67.5 dB
 * A halfband's taps are 0.5 at the centre, zero at the other even offsets, and a_i at offsets +-(2i - 1); after a pair
 * (x_even, x_odd) the output is 0.5 x_even delayed M - 1 pairs, plus sum a_i (o[M - 1 + i] + o[M - i]) over the last
 * 2M odd samples o[0 .. 2M - 1], oldest first. */
#pragma once
#include "coast.h"

#define HB39_M 10
#define HB11_M 3

static const float HB39[HB39_M] = {
    3.163312597e-01f, -1.002895929e-01f, 5.436580240e-02f, -3.323691570e-02f, 2.086513006e-02f,
    -1.290028229e-02f, 7.634509664e-03f, -4.201942602e-03f, 2.063578849e-03f, -9.246960746e-04f};
static const float HB11[HB11_M] = {2.988145806e-01f, -5.852315936e-02f, 9.918282291e-03f};

typedef struct {
    float o[4 * HB39_M];          /* the odd samples, written twice (w and w + 2M) so the last 2M read in one run */
    float e[HB39_M];              /* the even samples' delay line (M - 1 pairs) */
    uint32_t w, we;
} hb_t;

static inline __attribute__((always_inline)) float hb_push(hb_t *h, float xe, float xo, const float *a, const uint32_t M)
{
    const float *o;
    float y, de;
    uint32_t i;
    h->w = h->w + 1u >= 2u * M ? 0u : h->w + 1u;
    h->o[h->w] = h->o[h->w + 2u * M] = xo;
    o = h->o + h->w + 1u;                         /* the last 2M, oldest first */
    h->e[h->we] = xe;
    h->we = h->we + 1u >= M ? 0u : h->we + 1u;
    de = h->e[h->we];                             /* written M - 1 pairs ago */
    y = 0.5f * de;
    for (i = 1; i <= M; i++)
        y += a[i - 1] * (o[M - 1u + i] + o[M - i]);
    return y;
}

static inline float hb39(hb_t *h, float xe, float xo) { return hb_push(h, xe, xo, HB39, HB39_M); }
static inline float hb11(hb_t *h, float xe, float xo) { return hb_push(h, xe, xo, HB11, HB11_M); }
