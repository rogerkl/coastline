/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The output's soft clipper: four voices summed can go past full scale. Linear up to LIM_KNEE, then a tanh-shaped curve
 * that joins it with the same slope and only approaches full scale: never over it, and no step in level or slope.
 * Memoryless: no pumping, a little harmonic colour on the loudest peaks only. x and the result relative to full scale
 * (1.0). */
#pragma once
#include "coast.h"

#define LIM_KNEE 0.70794578f          /* -3 dBFS */

static inline float soft_clip(float x)
{
    const float r = 1.0f - LIM_KNEE;
    float a = fm_fabsf(x), y;
    if (a <= LIM_KNEE)
        return x;
    y = LIM_KNEE + r * fm_tanhf((a - LIM_KNEE) * (1.0f / r));
    return x < 0.0f ? -y : y;
}
