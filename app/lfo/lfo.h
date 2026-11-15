/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Four global LFOs (DESIGN.md section 9, decision 29), after Xaoc Batumi: one MODE for the four,
 *   FREE    four independent LFOs;
 *   QUAD    LFO 1 the master, 2..4 at 90, 180, 270 degrees, each at its LEVEL;
 *   PHASE   LFO 1 the master, 2..4 shifted by their PHASE;
 *   DIVIDE  LFO 1 the master, 2..4 at a division of it, their cycles starting on the master's.
 * Each LFO runs FREE (0.01..100 Hz) or on the CLOCK (a division of it, its phase the clock's position: it restarts with
 * PLAY and follows MIDI clock; stopped, it runs on at the tempo); in QUAD, PHASE and DIVIDE only LFO 1's counts. Three
 * waves each (matrix sources): SIN, SQR and an assignable one (RAMP, SAW, TRI, TRAP), +-5 V or 0..5 V.
 * Once a block, lfo_block gives each LFO its phase at the block's start and its step a sample, so a wave can be read at
 * any sample (lfo_wave). */
#pragma once
#include <stdint.h>
#include "../seq/clock.h"
#include "lfopar.h"

typedef struct {
    float ph[NLFO];                             /* the phases running on their own (FREE, or the clock stopped) */
    uint32_t cyc;                               /* LFO 1's cycles so far (DIVIDE) */
} lfo_t;

typedef struct {
    float ph0, inc;                             /* the phase at the block's start (may be past 1), its step a sample */
    float amp;                                  /* QUAD's level, else 1 */
    uint8_t shape, uni;                         /* the assignable wave (LSH_*), 0..5 V */
} lfo_one_t;

typedef struct {
    lfo_one_t l[NLFO];
} lfo_out_t;

void lfo_init(lfo_t *s);
float lfo_hz(float rate);                       /* FREE: 0.01 .. 100 Hz */
uint32_t lfo_sync_ticks(float rate);            /* CLOCK: the division's length in clock ticks (96 a quarter) */
const char *lfo_sync_name(float rate);          /* "1/4", "2 BAR" */
uint32_t lfo_div(uint32_t i);                   /* DIVIDE: 2, 3, 4, 5, 6, 8, 12, 16, 24, 32 */
const char *lfo_shape_name(uint32_t s);         /* "TRI" */
void lfo_block(lfo_t *s, const lfo_par_t *p, const clk_t *c, uint32_t n, lfo_out_t *o);
float lfo_wave(const lfo_one_t *l, uint32_t wave, float off);   /* LW_* at sample off of the block, V */
