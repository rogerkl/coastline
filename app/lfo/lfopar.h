/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The four LFOs' settings (lfo.h), apart from their DSP: what a project keeps and a macro can learn (the floats). */
#pragma once
#include <stdint.h>

#define NLFO 4u
enum { LFO_FREE, LFO_QUAD, LFO_PHASE, LFO_DIVIDE, LFO_MODES };
enum { LW_SIN, LW_SQR, LW_ASG, NLW };           /* each LFO's waves (matrix sources) */
enum { LSH_RAMP, LSH_SAW, LSH_TRI, LSH_TRAP, LSH_N };   /* the assignable wave */
#define LFO_NSYNC 17u                           /* CLOCK's divisions, 8 bars .. 1/32 */
#define LFO_NDIV 10u                            /* DIVIDE's divisions */
/* the floats, 0..1 each: RATE (FREE: 0.01..100 Hz; CLOCK: a division), LEVEL (QUAD), PHASE (PHASE), four of each */
enum { LFP_RATE = 0, LFP_LEVEL = 4, LFP_PHASE = 8, LFP_N = 12 };

typedef struct {
    float f[LFP_N];
    uint8_t mode;                               /* LFO_* */
    uint8_t div[NLFO];                          /* DIVIDE: the division's index */
    uint8_t shape[NLFO];                        /* the assignable wave, LSH_* */
    uint8_t sync[NLFO];                         /* 1: on the clock */
    uint8_t uni[NLFO];                          /* 1: 0..5 V, else +-5 V */
    uint8_t rsv[3];
} lfo_par_t;

void lfo_defaults(lfo_par_t *p);                /* FREE, about 0.6, 1.3, 2.5 and 5 Hz; levels full, QUAD-like phases; TRI */
int lfo_par_ok(const lfo_par_t *p);
