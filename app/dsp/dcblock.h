/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A DC blocker on each voice's audio (DESIGN.md decision 51): a one-pole high-pass at DC_HZ after the voice's output
 * (the matrix's DYN source stays DC-coupled, a CV as before), before its EQ, LEVEL, PAN and SEND. The FM-1's analogue
 * outputs block DC with their capacitors; USB audio carries every bit, so a Slope (0..8 V) into BAL IN reached a
 * recording as an offset.
 *   y[n] = DC_G (x[n] - x[n-1]) + DC_R y[n-1], DC_R = exp(-2 pi DC_HZ / fs), DC_G = (1 + DC_R) / 2 (unity at Nyquist):
 *   -3 dB at 5 Hz, -0.26 dB at 20 Hz, nothing above. */
#pragma once
#include <stdint.h>

#define DC_HZ 5.0f
#define DC_R 0.99928816f                  /* exp(-2 pi 5 / 44,117.647) */
#define DC_G 0.99964408f                  /* (1 + DC_R) / 2 */

typedef struct {
    float x1, y1;                         /* the last input and output */
} dcblock_t;

void dc_init(dcblock_t *d);
/* n samples of in through it into out (out may be in) */
void dc_render(dcblock_t *d, const float *in, float *out, uint32_t n);
