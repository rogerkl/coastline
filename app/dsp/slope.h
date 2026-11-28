/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Slope (manual p. 24, 33): rises 0 -> 8 V, then falls straight back, no sustain. A trigger's rising edge starts the
 * rise from wherever it is (ignored while rising); Cycle starts it again after each fall. EOC is high whenever the Slope
 * is not falling. Vari-Response bends the curve (log <-> linear <-> expo) and with it the overall time (shape.h: the
 * rate at 0 V stays). The Time input scales both times: +1 V halves them. The times and curves are a 0-Coast's
 * (tune.h).
 *
 * Track (DESIGN.md section 5, slope-calibration.md):
 *   OFF   as above.
 *   CAL   the same laws, and the Time input offset as the 0-Coast's calibration leaves MIDI B's CV: at Rise min, Fall
 *         SLOPE_CAL_FALL, Response linear the note on Time sounds exactly; moving them detunes by a constant offset
 *         (slope_cal_cents). Cycle is on.
 *   LOCK  the period follows the note on Time, Fall's interval added (-24..+24 semitones); Rise sets the skew (the
 *         rise's share of the period); Response bends the shape only. Cycle is on.
 *
 * It runs on position (shape.h) with the time left over at the end of a stage carried into the next, so a cycling Slope
 * keeps its period to the sample's fraction; its corners are band-limited (polyBLAMP), so it is one sample late. */
#pragma once
#include "shape.h"
#include "tune.h"

enum { SLOPE_IDLE, SLOPE_RISE, SLOPE_FALL };
enum { TRACK_OFF, TRACK_CAL, TRACK_LOCK, TRACK_N };

typedef struct {
    uint8_t stage, cycle, trig_hi;
    float p;                      /* position in the stage, 0..1 */
    float dpr, dpf;               /* position per sample, rising and falling (slope_control) */
    float prev, eoc_prev;         /* the previous sample (V), being corrected, and its EOC */
    shape_t sh;
} slope_t;

/* Per call, before slope_tick: times from the panel (rise, fall 0..1, resp -1..1), track, and the Time input (V) */
void slope_control(slope_t *s, float rise, float fall, float resp, int track, float vtime);
/* the trigger input's level (V) and whether it cycles; a rising edge (or Cycle turned on while idle) starts the rise */
void slope_gate(slope_t *s, float trig, int cycle);
/* a phase reset (hard sync: lane B's gate in OSC role): the rise again from 0 V, the step band-limited */
void slope_sync(slope_t *s);
/* for the screen: Cal's offset from the note in cents; Lock's interval in semitones */
float slope_cal_cents(float rise, float fall, float resp);
int slope_lock_interval(float fall);
float slope_stage_time(float knob);           /* s, Off's law, at linear Response (tune.h SLOPE_T) */
float slope_curve(float resp);                /* Vari-Response's B (shape.h) for the panel's -1 log .. 0 .. +1 expo */

static inline float slope_value(const slope_t *s)
{
    if (s->stage == SLOPE_RISE)
        return SLOPE_V * shape_g(&s->sh, s->p);
    if (s->stage == SLOPE_FALL)
        return SLOPE_V * shape_g(&s->sh, 1.0f - s->p);
    return 0.0f;
}
static inline float slope_rate(const slope_t *s)       /* V per sample now */
{
    if (s->stage == SLOPE_RISE)
        return SLOPE_V * shape_dg(&s->sh, s->p) * s->dpr;
    if (s->stage == SLOPE_FALL)
        return -SLOPE_V * shape_dg(&s->sh, 1.0f - s->p) * s->dpf;
    return 0.0f;
}

/* one sample: returns the previous one (V, band-limited), *eoc its EOC (0 / 8 V) */
static inline __attribute__((always_inline)) float slope_tick(slope_t *s, float *eoc)
{
    float rem = 1.0f, cp = 0.0f, cc = 0.0f, out;
    int corners = 4;                              /* at most this many stage ends a sample (beyond: ultrasonic) */
    while (corners-- > 0) {
        float before, dp;
        if (s->stage == SLOPE_RISE) {
            dp = s->dpr;
            if (s->p + dp * rem < 1.0f) {
                s->p += dp * rem;
                break;
            }
            rem -= (1.0f - s->p) / dp;              /* the time left after the top */
            before = SLOPE_V * shape_dg(&s->sh, 1.0f) * dp;
            s->stage = SLOPE_FALL;
            s->p = 0.0f;
            rem = clampf(rem, 0.0f, 1.0f);
            blamp(slope_rate(s) - before, rem, &cp, &cc);
        } else if (s->stage == SLOPE_FALL) {
            dp = s->dpf;
            if (s->p + dp * rem < 1.0f) {
                s->p += dp * rem;
                break;
            }
            rem -= (1.0f - s->p) / dp;
            before = -SLOPE_V * shape_dg(&s->sh, 0.0f) * dp;
            s->p = 0.0f;
            rem = clampf(rem, 0.0f, 1.0f);
            if (s->cycle) {
                s->stage = SLOPE_RISE;
                blamp(slope_rate(s) - before, rem, &cp, &cc);
            } else {
                s->stage = SLOPE_IDLE;
                blamp(-before, rem, &cp, &cc);
                break;
            }
        } else {
            break;
        }
    }
    out = s->prev + cp;
    *eoc = s->eoc_prev;
    s->prev = slope_value(s) + cc;
    s->eoc_prev = s->stage == SLOPE_FALL ? 0.0f : GATE_V;
    return out;
}
