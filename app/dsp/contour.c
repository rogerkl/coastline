/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Contour: what changes once a call (times, Sustain, the gate); the per-sample step is in contour.h */
#include "contour.h"

float contour_onset_time(float knob)
{
    return ONSET_T_MIN * fm_exp2f(clampf(knob, 0.0f, 1.0f) * fm_log2f(ONSET_T_MAX / ONSET_T_MIN));
}

float contour_decay_time(float knob)
{
    return DECAY_T_MIN * fm_exp2f(clampf(knob, 0.0f, 1.0f) * fm_log2f(DECAY_T_MAX / DECAY_T_MIN));
}

void contour_control(contour_t *c, float onset, float sustain, float decay, float resp, float decay_cv)
{
    float r = clampf(resp, 0.0f, 1.0f), tf = fm_exp2f(r * fm_log2f(CONTOUR_EXPO_TIME));
    shape_set(&c->sh, r * CONTOUR_CURVE);
    c->dpo = 1.0f / (contour_onset_time(onset) * tf * COAST_FS);
    c->dpd = 1.0f / (contour_decay_time(decay) * tf * fm_exp2f(-decay_cv) * COAST_FS);
    c->sus = clampf(sustain, 0.0f, 1.0f) * SLOPE_V;
}

void contour_gate(contour_t *c, float gate)
{
    int hi = gate >= GATE_ON;
    if (hi && !c->gate_hi && c->stage != CON_ONSET) {         /* a new gate: the Onset, from where it is */
        float y = contour_value(c);
        c->stage = CON_ONSET;
        c->p = shape_inv(&c->sh, y * (1.0f / SLOPE_V));
    }
    c->gate_hi = (uint8_t)hi;
    c->pend = hi && c->sus > 0.0f ? 1.0f - shape_inv(&c->sh, c->sus * (1.0f / SLOPE_V)) : 1.0f;
    if (c->stage == CON_SUSTAIN && c->pend >= 1.0f) {         /* the gate gone (or Sustain at 0): on down to 0 V */
        c->stage = CON_DECAY;
        c->p = 1.0f - shape_inv(&c->sh, c->sus * (1.0f / SLOPE_V));
    }
}
