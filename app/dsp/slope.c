/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Slope: what changes once a call (times, Track, the trigger and Cycle); the per-sample step is in slope.h */
#include "slope.h"
#include "law.h"

#define T_TINY 1e-8f                  /* a stage at least this long (s): a Lock skew of 0 or 1 is a ramp */

float slope_stage_time(float knob)
{
    return law_log(SLOPE_T, 11u, knob);
}

float slope_curve(float resp)
{
    float r = clampf(resp, -1.0f, 1.0f);
    return law_lin(SLOPE_B, 11u, r < 0.0f ? SLOPE_RESP_LIN * (1.0f + r) : SLOPE_RESP_LIN + (1.0f - SLOPE_RESP_LIN) * r);
}

static float resp_time(float resp)            /* Vari-Response's factor on the time */
{
    shape_t sh;
    shape_set(&sh, slope_curve(resp));
    return shape_time(&sh);
}

/* Cal: the offset on Time (V) that makes the calibration point's period one of C3 at 0 V */
static float cal_volts(void)
{
    return fm_log2f(C3_HZ * (slope_stage_time(0.0f) + slope_stage_time(SLOPE_CAL_FALL)));
}

int slope_lock_interval(float fall)
{
    return (int)fm_floorf(clampf(fall, 0.0f, 1.0f) * 48.0f - 24.0f + 0.5f);
}

float slope_cal_cents(float rise, float fall, float resp)
{
    float t0 = slope_stage_time(0.0f) + slope_stage_time(SLOPE_CAL_FALL);
    float t = (slope_stage_time(rise) + slope_stage_time(fall)) * resp_time(resp);
    return 1200.0f * fm_log2f(t0 / t);
}

void slope_control(slope_t *s, float rise, float fall, float resp, int track, float vtime)
{
    float tr, tf, b = slope_curve(resp), lim;
    shape_set(&s->sh, b);
    if (track == TRACK_LOCK) {
        float per = 1.0f / (C3_HZ * fm_exp2f(vtime + (float)slope_lock_interval(fall) * (1.0f / 12.0f)));
        tr = per * clampf(rise, 0.0f, 1.0f);
        tf = per - tr;
    } else {
        float sc = shape_time(&s->sh) * fm_exp2f(-(vtime + (track == TRACK_CAL ? cal_volts() : 0.0f)));
        tr = slope_stage_time(rise) * sc;
        tf = slope_stage_time(fall) * sc;
    }
    s->dpr = 1.0f / (fm_maxf(tr, T_TINY) * COAST_FS);
    s->dpf = 1.0f / (fm_maxf(tf, T_TINY) * COAST_FS);
    /* at audio rate the curve rounds: |B| at most ln(the shorter stage's samples), so the rate changes by no more than
     * about twice in a sample and the corners' band-limiting holds (the times keep the full curve's) */
    lim = fm_logf(fm_maxf(fm_minf(tr, tf) * COAST_FS, 1.0f));
    if (fm_fabsf(b) > lim)
        shape_set(&s->sh, b > 0.0f ? lim : -lim);
}

void slope_sync(slope_t *s)
{
    float y = slope_value(s), before = slope_rate(s);
    s->stage = SLOPE_RISE;
    s->p = 0.0f;
    /* at the previous sample (d = 1): the step down to 0 V (its polyBLEP's half there) and the corner into the rise */
    s->prev += -y * 0.5f + (slope_rate(s) - before) * (1.0f / 6.0f);
}

void slope_gate(slope_t *s, float trig, int cycle)
{
    int hi = trig >= GATE_ON;
    int start = (hi && !s->trig_hi && s->stage != SLOPE_RISE) || (cycle && s->stage == SLOPE_IDLE);
    s->trig_hi = (uint8_t)hi;
    s->cycle = (uint8_t)cycle;
    if (start) {                                  /* the rise, from where it is: a corner at the previous sample */
        float y = slope_value(s), before = slope_rate(s);
        s->stage = SLOPE_RISE;
        s->p = shape_inv(&s->sh, y * (1.0f / SLOPE_V));
        s->prev += (slope_rate(s) - before) * (1.0f / 6.0f);
    }
}
