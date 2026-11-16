/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Contour: what changes once a call (times, Sustain, the gate); the per-sample step is in contour.h */
#include "contour.h"
#include "law.h"

float contour_onset_time(float knob) { return law_log(ONSET_T, 11u, knob); }
float contour_decay_time(float knob) { return law_log(DECAY_T, 11u, knob); }
float contour_curve(float resp) { return law_lin(CONTOUR_B, 11u, resp); }
float contour_sustain(float knob) { return law_lin(SUSTAIN_V, 11u, knob); }

/* Decay's position for a level v (V): below 0 above the top */
static float decay_pos(const contour_t *c, float v)
{
    return v > c->top ? -(v - c->top) / (c->top * c->dg1) : 1.0f - shape_inv(&c->sh, v / c->top);
}

void contour_control(contour_t *c, float onset, float sustain, float decay, float resp, float decay_cv)
{
    float tf;
    shape_set(&c->sh, contour_curve(clampf(resp, 0.0f, 1.0f)));
    tf = shape_time(&c->sh);
    c->dg1 = shape_dg(&c->sh, 1.0f);
    c->dpo = 1.0f / (contour_onset_time(onset) * tf * COAST_FS);
    c->dpd = 1.0f / (contour_decay_time(decay) * tf * fm_exp2f(-decay_cv) * COAST_FS);
    c->sus = contour_sustain(sustain);
    if (c->top < SLOPE_V)
        c->top = SLOPE_V;
}

void contour_gate(contour_t *c, float gate)
{
    int hi = gate >= GATE_ON;
    if (hi && !c->gate_hi && c->stage != CON_ONSET) {         /* a new gate: the Onset, from where it is */
        float y = contour_value(c);
        c->top = SLOPE_V + RETRIG_GAIN * fm_maxf(y - RETRIG_FROM, 0.0f);
        c->stage = CON_ONSET;
        c->p = shape_inv(&c->sh, y / c->top);
    }
    c->gate_hi = (uint8_t)hi;
    c->pend = hi && c->sus > 0.0f ? decay_pos(c, c->sus) : 1.0f;
    if (c->stage == CON_SUSTAIN && c->pend >= 1.0f) {         /* the gate gone (or Sustain at 0): on down to 0 V */
        c->stage = CON_DECAY;
        c->p = decay_pos(c, c->sus);
    }
}
