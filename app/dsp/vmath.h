/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Voltage Math (manual p. 20, 35): channel 1 at unity, channel 2 through an attenuverter and normalled to an offset,
 * so with nothing patched the knob is an offset. Both outputs carry the same sum. (Named vmath.h: math.h is the C
 * library's.) */
#pragma once
#include "coast.h"
#include "tune.h"

/* ch1, ch2: the inputs (V: their cables); ch2_off: channel 2's normal (the offset) off; att -1..1 */
static inline float vmath(float ch1, float ch2, int ch2_off, float att)
{
    return ch1 + ((ch2_off ? 0.0f : MATH_OFFSET_V) + ch2) * clampf(att, -1.0f, 1.0f);
}
