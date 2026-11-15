/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Contour (manual p. 27-28, 33): a gate starts the Onset to 8 V; then Decay falls to the Sustain level, held while the
 * gate is high, and falls on to 0 V at the same rate once it is low. With Sustain at 0 it is an AD and the gate's length
 * does not matter: the Onset always runs to the top. Vari-Response goes linear <-> expo and also changes the time (expo
 * faster). The Decay input: +1 V halves the Decay time. EON is high from the end of the Onset until the Contour is back
 * at 0 V (manual: "goes Low after the Decay portion is finished"; to check on a 0-Coast).
 *
 * Positions and curves as Slope's (shape.h): a stage restarted from any level keeps its rate there. */
#pragma once
#include "shape.h"
#include "tune.h"

enum { CON_IDLE, CON_ONSET, CON_DECAY, CON_SUSTAIN };

typedef struct {
    uint8_t stage, gate_hi;
    float p;                      /* position in Onset (0..1 = 0..8 V) or Decay (0..1 = 8..0 V) */
    float dpo, dpd;               /* position per sample (contour_control) */
    float sus;                    /* Sustain level (V) */
    float pend;                   /* where Decay stops: at Sustain while the gate is high, else at 0 V */
    shape_t sh;
} contour_t;

/* per call: onset, sustain, decay, resp 0..1 (the panel), Decay input (V); then the gate input's level (V) */
void contour_control(contour_t *c, float onset, float sustain, float decay, float resp, float decay_cv);
void contour_gate(contour_t *c, float gate);
float contour_onset_time(float knob);         /* s, at linear */
float contour_decay_time(float knob);

static inline float contour_value(const contour_t *c)
{
    switch (c->stage) {
    case CON_ONSET:
        return SLOPE_V * shape_g(&c->sh, c->p);
    case CON_DECAY:
        return SLOPE_V * shape_g(&c->sh, 1.0f - c->p);
    case CON_SUSTAIN:
        return c->sus;
    default:
        return 0.0f;
    }
}

/* one sample: the Contour (V), *eon (0 / 8 V) */
static inline float contour_tick(contour_t *c, float *eon)
{
    if (c->stage == CON_ONSET) {
        c->p += c->dpo;
        if (c->p >= 1.0f) {                       /* the top: on into Decay, the time left over carried */
            c->p = (c->p - 1.0f) * c->dpd / c->dpo;
            c->stage = CON_DECAY;
        }
    } else if (c->stage == CON_DECAY) {
        c->p += c->dpd;
    }
    if (c->stage == CON_DECAY && c->p >= c->pend) {   /* at Sustain (gate high), or back at 0 V */
        if (c->pend < 1.0f) {
            c->stage = CON_SUSTAIN;
        } else {
            c->stage = CON_IDLE;
            c->p = 0.0f;
        }
    }
    *eon = c->stage == CON_DECAY || c->stage == CON_SUSTAIN ? GATE_V : 0.0f;
    return contour_value(c);
}
