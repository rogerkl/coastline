/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The matrix into the voices (DESIGN.md section 7): a block's sources, and a voice's inputs from them.
 *   A row is its normal (when on) plus its cables: amount x the source, in volts. The normals of 1V/OCT, CONTOUR GATE,
 *   SLOPE TRIG and SLOPE TIME (with OSC role's phase reset) come from the voice's lanes (seq/route.h), RANDOM CLOCK's
 *   from the clock; the others (Slope into Multiply, the Triangle into Balance, the offsets, Contour into Dynamics) are
 *   inside the voice, which the row's flag (voice_in_t.patched) turns off and the cables' sum adds to.
 *   The voices' outputs are last block's (decision 13); the lanes, the clock, MIDI and the offset this block's, to the
 *   sample. Control rows are read where the caller cuts the block (eval_cuts); the audio rows a sample each, and so are
 *   RANDOM CLOCK's cables (decision 37: eval_audio, into voice_in_t.clock_audio; its normal, the clock, is cut at). */
#pragma once
#include "matrix.h"
#include "../seq/lane.h"
#include "../dsp/voice.h"
#include "../lfo/lfo.h"

#define WRAP_PULSE 220u                         /* a lane's wrap pulse: 5 ms */
#define TICK 32u                                /* control rows taking a voice's output: read every 32 samples */

typedef struct {
    const float *vout[MX_VOICES][8];            /* last block's outputs, in voice_out_t's order (Random's too) */
    float vmath[MX_VOICES];                     /* last block's Math */
    lane_out_t lstart[MX_LANES];                /* each lane's outputs at the block's start, */
    const lane_change_t *lch[MX_LANES];         /* and its changes in the block */
    uint32_t nlch[MX_LANES];
    int32_t ov[MX_LANES];                       /* a held key or MIDI note over the lane (-1 none) */
    uint8_t ovg[MX_LANES];                      /* (no ov) its gate held up, its CV the lane's: a key on the voice's
                                                 * other lane, B in OSC with FOLLOW A (decision 49) */
    float hold_cv[MX_LANES];                    /* (no ov) a released key's or MIDI note's pitch, the lane's CV before */
    uint32_t hold_end[MX_LANES];                /* this sample: the lane's own next note (0: none; decision 50) */
    uint8_t mute[MX_LANES];
    uint32_t wrap_ago[MX_LANES];                /* samples from the lane's last wrap before the block to its start */
    uint8_t cl_start;                           /* the clock (16ths, high their first half) at the start, */
    const uint16_t *cl_off;                     /* and its edges */
    const uint8_t *cl_lv;
    uint32_t ncl;
    float midi[MX_VOICES][NMO];                 /* on each voice's MIDI channel: note (V), velocity, mod wheel, AT (0..8 V) */
    lfo_out_t lfo;                              /* the LFOs this block (read at any sample; every 32 on control rows) */
} srcctx_t;

lane_out_t ctx_lane(const srcctx_t *c, uint32_t l, uint32_t off);   /* as the voice takes it: a key over it (or its
                                                                     * gate: ovg), a mute */
float src_at(const srcctx_t *c, uint32_t src, uint32_t off);         /* V */
float row_cables(const matrix_t *m, uint32_t v, uint32_t d, const srcctx_t *c, uint32_t off);
/* voice v's inputs at off (the audio rows' pointers left to the caller: eval_audio; clock is RANDOM CLOCK's normal
 * only, its cables the caller's clock_audio) */
void eval_inputs(const matrix_t *m, uint32_t v, const lane_t *lb, const srcctx_t *c, uint32_t off, voice_in_t *in);
/* an audio row's cables (or RANDOM CLOCK's), a sample each, into buf (n samples): 0 when it has none (on) */
int eval_audio(const matrix_t *m, uint32_t v, uint32_t d, const srcctx_t *c, float *buf, uint32_t n);
/* where voice v's block must be cut: the next sample after pos (at most n) where one of its inputs may change */
uint32_t eval_next_cut(const matrix_t *m, uint32_t v, const srcctx_t *c, uint32_t pos, uint32_t n);
/* the same in two steps, the first once a block: what can cut it (the lanes to watch, the clock, every TICK) */
typedef struct {
    uint32_t lanes;                             /* bit l: lane l's changes */
    uint8_t clk, tick;
} cutplan_t;
void eval_cut_plan(const matrix_t *m, uint32_t v, cutplan_t *p);
uint32_t eval_next_cut_p(const cutplan_t *p, const srcctx_t *c, uint32_t pos, uint32_t n);
