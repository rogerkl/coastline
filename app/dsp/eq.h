/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A voice's EQ (DESIGN.md decision 41): four bands in series after the voice's output, before its LEVEL, PAN and SEND
 * (the matrix's DYN source stays before it): a low shelf, two bells (Q 0.9) and a high shelf, each -15..+15 dB at a
 * frequency on a twelfth-of-an-octave grid from 20 Hz (its own range: EQ_SEMI_LO..HI). Biquads after the Audio EQ
 * Cookbook's formulas (R. Bristow-Johnson), transposed direct form II.
 *
 * eq_render glides to the panel's values on its own (a one-pole every EQ_TICK samples, about 8 ms) and works the
 * coefficients out on those ticks only while a value moves. A band at 0 dB is skipped; all four flat, the EQ costs
 * nothing and hands back its input. */
#pragma once
#include <stdint.h>
#include "coast.h"

#define EQ_BANDS 4u
#define EQ_TICK 32u
#define EQ_DB 15.0f                   /* the gains' reach: -EQ_DB..+EQ_DB */
#define EQ_DB_STEP 0.5f               /* a knob's detent */
#define EQ_HZ0 20.0f                  /* the frequencies: semitones above it */
#define EQ_Q 0.9f                     /* the bells' (about 1.5 octaves) */
enum { EQ_LOW, EQ_LMID, EQ_HMID, EQ_HIGH };

/* each band's range and default, in semitones above EQ_HZ0: LOW 20 Hz..1 kHz (100 Hz), LO MID 50 Hz..5.1 kHz (400 Hz),
 * HI MID 200 Hz..16 kHz (2 kHz), HIGH 1 kHz..19.3 kHz (8 kHz) */
extern const float EQ_SEMI_LO[EQ_BANDS], EQ_SEMI_HI[EQ_BANDS], EQ_SEMI_DEF[EQ_BANDS];

typedef struct {
    float b0, b1, b2, a1, a2;         /* normalised (a0 = 1) */
} eq_coef_t;

typedef struct {
    float g[EQ_BANDS], s[EQ_BANDS];   /* the gains (dB) and frequencies (semitones) as the EQ has them now */
    eq_coef_t c[EQ_BANDS];
    float z1[EQ_BANDS], z2[EQ_BANDS]; /* the bands' states */
    uint8_t on;                       /* bit b: band b runs (its gain not 0 dB) */
    uint32_t left;                    /* samples to the next tick */
} eq_t;

float eq_band_hz(float semi);                    /* Hz */
void eq_coef(uint32_t band, float g_db, float semi, eq_coef_t *c);
float eq_mag_db(const eq_coef_t *c, float hz);   /* a band's response at hz (dB) */
void eq_init(eq_t *e);                           /* flat, at the default frequencies */
/* n (1..VOICE_MAXN) samples of in through the EQ, gliding to the gains g_db[4] and frequencies semi[4]: the buffer to
 * read (out, or in itself when all four are flat) */
const float *eq_render(eq_t *e, const float *g_db, const float *semi, const float *in, float *out, uint32_t n);
