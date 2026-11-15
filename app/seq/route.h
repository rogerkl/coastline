/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Lanes into a voice (DESIGN.md section 6): what lane A and lane B (by its role) put on the voice's inputs, as normals.
 *   A: CV -> 1V/Oct (summed: the cables add to it, decision 1), gate -> Contour Gate.
 *   B, TRIG: gate -> Slope Trigger.
 *   B, OSC: CV -> Slope Time; with FOLLOW A, A's CV plus B's as an interval (B's C3 = unison, decision 10);
 *           gate -> Slope's phase reset.
 *   B, FREE: nothing (the matrix, milestone 4).
 * b_cv is B's CV as the lane plays it (lane_note_volts: C3 = 0 V, so it reads as an interval too). */
#pragma once
#include "lane.h"
#include "../dsp/voice.h"

static inline void lanes_to_voice(const lane_out_t *a, const lane_out_t *b, const lane_t *lb, voice_in_t *in)
{
    in->voct = a->cv;
    in->gate = a->gate;
    in->trig = 0.0f;
    in->sync = 0.0f;
    in->slope_time = 0.0f;
    if (lb->role == ROLE_TRIG) {
        in->trig = b->gate;
    } else if (lb->role == ROLE_OSC) {
        in->slope_time = lb->follow ? a->cv + b->cv : b->cv;
        in->sync = b->gate;
    }
}
