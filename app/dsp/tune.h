/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Every constant of the voice model that is a guess about the 0-Coast: the manual gives no time ranges, and does not
 * say how Overtone makes its overtones. These are proposals, to be replaced by measurements of a real unit
 * (documentation/0coast-measurements.md). The unit tests check the laws (tracking, stage order, what rises with
 * what), not these numbers, so retuning is editing this file. */
#pragma once

/* Oscillator */
#define PITCH_RANGE 36.0f             /* Pitch: +-36 semitones */
#define FINE_RANGE 100.0f             /* Fine: +-100 cents */
#define LINFM_AC_HZ 5.0f              /* the Lin FM input is AC-coupled */
#define LINFM_DRIVE_AT 0.8f           /* above this Lin FM level the bus overdrives (manual p. 32), with the GLO switch */
#define LINFM_POS_DRIVE 1.6f          /* the overdriven bus clips its two sides unequally, so the pitch drifts */
#define LINFM_NEG_DRIVE 0.6f

/* Overtone: where on the knob each overtone is (0..1); the manual's order: odd, transitional, even, Slope */
#define OVT_ODD_END 0.25f             /* odd (3rd harmonic leads) up to here */
#define OVT_EVEN_AT 0.5f              /* crossfade to even (2nd harmonic leads), even from here */
#define OVT_SLOPE_AT 0.75f            /* from here Slope is blended in, all of it at full CW */
#define OVT_SLOPE_HP_HZ 20.0f         /* Slope into Overtone without its DC (an idle Slope adds nothing) */

/* Multiply: a sine folder, gain 1 + MULT_GAIN * multiply */
#define MULT_GAIN 6.0f

/* Slope: each stage's time at the knob's ends (s), exponential between */
#define SLOPE_T_MIN 0.0002f
#define SLOPE_T_MAX 20.0f
#define SLOPE_CURVE 5.0f              /* Vari-Response's curvature at the ends (octaves of rate across the stage) */
#define SLOPE_EXPO_TIME 0.5f          /* time factor at full expo (manual p. 24: expo is faster than linear) */
#define SLOPE_LOG_TIME 1.0f           /* at full log (not said) */
#define SLOPE_CAL_FALL 0.5f           /* Cal's calibration point: Rise min, Fall here, Response linear */

/* Contour */
#define ONSET_T_MIN 0.001f
#define ONSET_T_MAX 10.0f
#define DECAY_T_MIN 0.005f
#define DECAY_T_MAX 20.0f
#define CONTOUR_CURVE 5.0f            /* Vari-Response's curvature at full expo */
#define CONTOUR_EXPO_TIME 0.5f        /* time factor at full expo (manual p. 28: expo is faster) */

/* Dynamics: a 2-pole non-resonant low-pass gate */
#define LPG_FC_MIN 20.0f              /* cutoff when closed (Hz); open: LPG_FC_MIN * LPG_FC_SPAN */
#define LPG_FC_SPAN 1000.0f
#define LPG_GAIN_EXP 1.5f             /* gain = c^1.5 (c = Dynamics knob x CV / 8 V) */

/* Voltage Math: channel 2's offset with nothing patched */
#define MATH_OFFSET_V 8.0f

/* Glide (UTIL): a time constant from GLIDE_T_MIN to GLIDE_T_MAX (s), exponential on the knob; 0 is off */
#define GLIDE_T_MIN 0.002f
#define GLIDE_T_MAX 2.0f

/* Character (GLO), not on the 0-Coast: */
#define DRIFT_CENTS 6.0f              /* drift at 100 %: each voice's pitch wanders within +-this */
#define DRIFT_HZ 0.3f                 /* about how often it heads somewhere new (its targets every 1/DRIFT_HZ s or so) */
#define WOOD_T_RISE 0.001f            /* woodiness: Dynamics opens with this time constant (s) */
#define WOOD_T_MAX 0.4f               /* and closes with up to this one at 100 % (a vactrol's tail) */
