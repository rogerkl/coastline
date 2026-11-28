/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* BENCH's VOICE view: what each piece of a voice's loop costs on the FM-1's core, each timed on its own over 256 calls
 * in the main loop (the best of 8 runs), on a sounding voice's kind of input: Slope (LOCK, cycling) and Contour a
 * sample each, Lin FM's AC coupling and bus, Multiply's gain and scale, the band-limited oscillator, and at 2X's rate
 * the band-limited Triangle, Overtone, the folder (ADAA) and the sine the Fundamental is made with, the 2X halfband,
 * the low-pass gate, the EQ with its four bands on, and a whole voice at 2X (BENCH's worst case: its gate open). In
 * cycles a call at the clock it runs at, x 10 (on its own a piece keeps its values in registers that the voice's loop
 * may not: the voice's own split is the in-place one, voice.h VT_*). The host has none of it: all 0. */
#pragma once
#include <stdint.h>

enum { VPR_SLOPE, VPR_CONTOUR, VPR_LINFM, VPR_MULT, VPR_OSC, VPR_BLTRI, VPR_OVT, VPR_FOLD, VPR_SINE, VPR_HB39, VPR_LPG,
       VPR_EQ, VPR_VOICE, VPR_N };
extern const char *const VPROBE_NAME[VPR_N];

void vprobe_run(uint16_t *c10);                  /* about 10 ms; c10[k]: piece k's cycles a call x 10 */
