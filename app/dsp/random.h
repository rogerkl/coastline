/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Stepped Random (manual p. 32): a new random voltage, 0..10 V, on each rising edge of its clock (normalled to the
 * global clock), held until the next. The voice runs it a sample at a time (voice.c random_run), so an audio-rate
 * clock (a square) makes clocked noise (decision 37). */
#pragma once
#include "coast.h"

typedef struct {
    uint32_t x;                   /* xorshift32 state (never 0) */
    float v;                      /* the value held (V) */
    uint8_t hi;                   /* the clock was high */
} rnd_t;

static inline void rnd_seed(rnd_t *r, uint32_t seed)
{
    r->x = seed ? seed : 0x9E3779B9u;
    r->v = 0.0f;
    r->hi = 0;
}

static inline uint32_t rnd_next(rnd_t *r)
{
    uint32_t x = r->x;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return r->x = x;
}

/* the clock input's level (V); a rising edge takes a new value */
static inline float rnd_clock(rnd_t *r, float clock)
{
    int hi = clock >= GATE_ON;
    if (hi && !r->hi)
        r->v = (float)(rnd_next(r) >> 8) * (RANDOM_V / 16777216.0f);
    r->hi = (uint8_t)hi;
    return r->v;
}
