/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The shared send effect (DESIGN.md section 9's FX, decisions 4 and 24): a stereo ping-pong delay of up to 1 s and a
 * plate reverb (Dattorro's topology: J. Dattorro, "Effect Design, Part 1: Reverberator and Other Filters", JAES 45(9),
 * 1997), both at half the FM-1's rate (22.06 kHz: the send comes down through dsp/os.h's HB39 halfband and the returns
 * go back up through the same filter as an interpolator). Signals in volts; the lines are 16-bit (about 21.8 V of
 * headroom), truncated towards zero so a tail always dies (no limit cycle). The delay's time glides (tape-like); TONE
 * darkens what goes into its lines; FROM DELAY feeds its repeats into the plate.
 *
 * Every parameter is 0..1 (FXP_*), so a macro can learn it. The caller gives the lines' memory (FX_DLEN x 2 and
 * FX_RLEN int16s, the pool) and, while the send is silent (below FX_QUIET_V) and fx_idle, may skip fx_render
 * altogether (no CPU). */
#pragma once
#include <stdint.h>
#include "../dsp/coast.h"
#include "../dsp/os.h"
#include "fxpar.h"

#define FX_FS (COAST_FS * 0.5f)                 /* the effects' rate */
#define FX_DMAX 1.0f                            /* the delay's longest time, s */
#define FX_DLEN 22064u                          /* a delay line: 1 s at FX_FS and room to interpolate */
#define FX_RLEN 16700u                          /* the plate's twelve lines together */
#define FX_NDIV 12u                             /* SYNC's divisions, 1/32 .. 1/2 */
#define FX_QUIET_V 5e-5f                        /* below this (-100 dB re 5 V) a send or a return is silence */
#define FX_MAXN 256u                            /* the passes' samples at most (fx_render: any, that many at a time) */

typedef struct {
    float x, y;                                 /* a quadrature oscillator (the plate's modulation) */
} fx_lfo_t;

typedef struct {
    /* the parameters: targets, and their values now (glided a block at a time) */
    float tgt[FXP_N], par[FXP_N];
    float dlen, dlen_tgt;                       /* the delay's read distance (low-rate samples), gliding */
    float dlev, rlev;                           /* the returns' levels now (ramped a sample at a time) */
    /* the delay */
    int16_t *dl, *dr;
    uint32_t dw;
    float tone_l, tone_r, hp_l, hp_r;           /* TONE's low-pass and the 60 Hz high-pass states */
    /* the plate */
    int16_t *rb;                                /* its twelve lines, one after another (fx.c LOFF, LLEN) */
    uint32_t lw[12];                            /* each one's next write */
    float bw, dampl, dampr;
    fx_lfo_t lfo;
    /* the rate converters */
    hb_t down;
    float upx[2][4 * HB39_M];                   /* the returns' interpolators, left and right (one write index) */
    uint32_t upw;
    float xe, pend_l, pend_r;                   /* half a pair: the even input, the odd outputs to come */
    uint32_t half;
    uint32_t quiet;                             /* blocks with no send and nothing out */
    /* between the passes (fx_render_delay, then fx_render_plate): the pairs' parity at the block's start, the send's
     * peak, and each low-rate sample's plate input and repeats as heard */
    uint32_t half0;
    float peak_in;
    float px[FX_MAXN / 2u + 1u], pho[FX_MAXN / 2u + 1u], phr[FX_MAXN / 2u + 1u];
    float k_tone, k_damp, k_decay;              /* derived a block at a time */
    float late;                                 /* fx_late's, in low-rate samples */
} fx_t;

void fx_init(fx_t *f, int16_t *dline, int16_t *rline);   /* dline: 2 x FX_DLEN, rline: FX_RLEN; cleared */
uint32_t fx_div(float dtime);                   /* SYNC: the division of DTIME, 0..FX_NDIV-1 */
const char *fx_div_name(uint32_t div);          /* "1/8D" */
float fx_delay_s(float dtime, int sync, float bpm, int *maxed);   /* the delay's time, s (clamped to FX_DMAX: *maxed) */
float fx_rt60(float decay);                     /* the plate's RT60 for DECAY, s */
void fx_set(fx_t *f, const float *par, float delay_s);   /* the parameters and the delay's time for the next blocks */
/* the caller adds the returns n samples (the FM-1's rate, even) after the send they come from (the effect runs a block
 * behind, on the second core: decision 43): the delay's repeats are heard from that much nearer, so they still come
 * exactly its time apart from the send (its feedback goes round the whole time), and the plate starts that much later */
void fx_late(fx_t *f, uint32_t n);
void fx_render(fx_t *f, const float *send, float *l, float *r, uint32_t n);   /* send: mono, V; adds the returns */
/* the same in two passes, for two cores (decision 43): the delay pass first (the send down to the effects' rate and
 * through the delay), then the plate pass (the plate and the returns, added into l and r), over the same n (at most
 * FX_MAXN). Nothing of the plate's goes back into the delay, so they may run on different cores, one after the other;
 * the samples are fx_render's */
void fx_render_delay(fx_t *f, const float *send, uint32_t n);
void fx_render_plate(fx_t *f, float *l, float *r, uint32_t n);
int fx_idle(const fx_t *f);                     /* nothing sent and nothing left to hear: fx_render may be skipped */
