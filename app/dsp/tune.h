/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The voice model's numbers that describe the 0-Coast. Most come from measuring one unit (documentation/
 * 0coast-measurements.md, "Results: the first unit", 2026-11-16; the takes named are in documentation/private/
 * recordings/); the rest are still guesses, marked so. The measured laws are tables (tune.c), one point a clock hour
 * from 7:00 to 5:00 unless said otherwise, read with law.h. The unit tests check these laws; retuning from another
 * unit is editing tune.c and the tests' numbers (tools/model_compare.py puts the model beside the recordings). */
#pragma once
#include <stdint.h>

/* Oscillator */
#define PITCH_RANGE 36.0f             /* Pitch: +-36 semitones round the note (the 0-Coast's goes up from the note, about
                                         6 octaves: pitch-knob-c4; DESIGN.md decision 30 keeps ours) */
#define FINE_RANGE 100.0f             /* Fine: +-100 cents (a guess) */
#define LINFM_AC_HZ 5.0f              /* the Lin FM input is AC-coupled (a guess) */
#define LINFM_DRIVE_AT 0.8f           /* above this Lin FM level the bus overdrives (manual p. 32), with the GLO switch */
#define LINFM_POS_DRIVE 1.6f          /* the overdriven bus clips its two sides unequally, so the pitch drifts (guesses) */
#define LINFM_NEG_DRIVE 0.6f
#define FUND_SINE 0.36f               /* the Fundamental (Balance's FUND side) is this much a sine, the rest Triangle: its
                                         odd harmonics 3.5 dB under an ideal triangle's (triangle-fs2) */

/* Overtone (overtone-fs2, overtone-slope-cycling-fs2: the spectra of each hour fitted; overtone.h): the Triangle's
 * level, the spikes' and the Slope's over the knob; a soft clipper (+OVT_CLIP_UP, -OVT_CLIP_DN of the Triangle's
 * swing); the spikes: a jump of OVT_SPIKE_UP decaying in OVT_SPIKE_UP_S where the Triangle turns down, OVT_SPIKE_DN in
 * OVT_SPIKE_DN_S where it turns up; the path's low-pass */
extern const float OVT_TRI[11];
extern const float OVT_SPIKE[11];
extern const float OVT_SLOPE[11];
#define OVT_CLIP_UP 0.461f
#define OVT_CLIP_DN 0.497f
#define OVT_SPIKE_UP 0.97f
#define OVT_SPIKE_UP_S 0.000147f
#define OVT_SPIKE_DN 0.515f
#define OVT_SPIKE_DN_S 0.000090f
#define OVT_LP_HZ 8500.0f
#define OVT_SLOPE_HP_HZ 20.0f         /* Slope into Overtone without its DC (an idle Slope adds nothing) */

/* Multiply: a sine folder (multiply.h) whose full scale is the Overtone's clipper, a little off centre (MULT_BIAS: the
 * even harmonics a real one makes); the gain over the knob, 0 a straight pass (multiply-ovt12-fs2, each hour's
 * spectrum fitted: 7:00 passes the signal as it is, 8:00 rounds it to a sine, the strongest harmonic 3, 5, 7, 9 at
 * 11:00, 1:00, 3:00, 5:00; the folded spectra within 4-8 dB, the real one keeps more fundamental at the top) */
extern const float MULT_G[11];
#define MULT_FS 0.479f
#define MULT_BIAS 0.1f

/* Slope: a stage's time at linear Response (s): slope-rise-fall7-direct, slope-rise-slow-fall7-direct */
extern const float SLOPE_T[11];
/* Vari-Response: the rate grows with the voltage, rate ~ e^(B V / 8 V) (shape.h); B over the panel knob, the time
 * follows from it ((1 - e^-B) / B, rate at 0 V kept). From the cycle's time at each position (slope-response-rf11-
 * direct), the same law as the Contour's (where both the curve and the time were measured). The panel's linear is at
 * 10:00 (SLOPE_RESP_LIN of the travel); the UI keeps linear at its middle and maps each side (DESIGN.md decision 30). */
extern const float SLOPE_B[11];
#define SLOPE_RESP_LIN 0.3f
#define SLOPE_CAL_FALL 0.5f           /* Cal's calibration point: Rise min, Fall here, Response linear */

/* Contour: Onset and Decay at linear Response (s) (contour-onset-c1: the 10-90 % rise / 0.8; contour-decay-c1,
 * contour-decay-max-c1; Onset at 7:00 and Decay at 7:00 and 8:00 too fast for the pitch method: filled in) */
extern const float ONSET_T[11];
extern const float DECAY_T[11];
extern const float CONTOUR_B[11];     /* Vari-Response's B, 0 (linear) fully CCW (contour-response-c1: the fall's t50/t90) */
extern const float SUSTAIN_V[11];     /* the level held (V), above the Onset's peak at full (contour-sustain-c1) */
#define RETRIG_FROM 4.2f              /* a gate from above this (V) sends the Onset past 8 V, by RETRIG_GAIN of the */
#define RETRIG_GAIN 0.5f              /* excess (contour-decay-c1: from 5.1 V to 8.7, from 7.3 V to 9.8) */

/* Dynamics: a one-pole low-pass and a gain, both of c = knob x CV / 8 V, LPG_N points from 0 to LPG_C_MAX
 * (dynamics-spikes-fs2, with the Contour's Sustain at 9.1 V: c = 1.14 x the knob; closed below about 0.14; the level
 * full from about 0.83, the panel's mark at 2:00) */
#define LPG_N 13u
#define LPG_C_MAX 1.2f
extern const float LPG_FC[LPG_N];
extern const float LPG_GAIN[LPG_N];

/* Balance: the Fundamental's and the Overtone path's weights over the balance (balance-ovt12-fs2) */
extern const float BAL_FUND[11];
extern const float BAL_OVR[11];

/* Voltage Math: channel 2's offset with nothing patched (a guess: not measured) */
#define MATH_OFFSET_V 8.0f

/* Glide (UTIL): a time constant from GLIDE_T_MIN to GLIDE_T_MAX (s), exponential on the knob; 0 is off */
#define GLIDE_T_MIN 0.002f
#define GLIDE_T_MAX 2.0f

/* Character (GLO), not on the 0-Coast: */
#define DRIFT_CENTS 6.0f              /* drift at 100 %: each voice's pitch wanders within +-this */
#define DRIFT_HZ 0.3f                 /* about how often it heads somewhere new (its targets every 1/DRIFT_HZ s or so) */
#define WOOD_T_RISE 0.001f            /* woodiness: Dynamics opens with this time constant (s) */
#define WOOD_T_MAX 0.4f               /* and closes with up to this one at 100 % (a vactrol's tail) */
