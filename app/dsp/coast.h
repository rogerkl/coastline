/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* COASTLINE's voice: units and fixed constants. Signals inside a voice are floats in volts (1.0f = 1 V), so the
 * 0-Coast's numbers map directly: Triangle and Square +-5 V, Slope and Contour 0..8 V, Random 0..10 V, gates 0 / 8 V.
 * What is a guess about the hardware (time ranges, curves) is in tune.h, not here. */
#pragma once
#include <stdint.h>
#include "fastmath.h"

#define COAST_FS 44117.647f                 /* the FM-1's rate: not 44.1 kHz (0.7 cents apart) */
#define INV_FS (1.0f / COAST_FS)
#define VOICE_MAXN 256u               /* frames per voice_render call at most (app.h APP_BLOCK) */

#define C3_HZ 130.812783f             /* 0 V on 1V/Oct with Pitch at 0: MIDI 48 */
#define OSC_V 5.0f                    /* Triangle and Square: +-5 V */
#define SLOPE_V 8.0f                  /* Slope and Contour: 0..8 V */
#define GATE_V 8.0f                   /* a gate output's high */
#define GATE_ON 2.0f                  /* a gate input reads high above this (manual p. 18: 0 V to 2 V or higher) */
#define RANDOM_V 10.0f
#define CV_FULL 8.0f                  /* a CV that sweeps a knob's whole range (a unipolar 0..8 V source at +1) */

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float fracf(float x) { return x - fm_floorf(x); }
