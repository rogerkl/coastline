/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A DC blocker (dcblock.h) */
#include "dcblock.h"
#include "fastmath.h"

void dc_init(dcblock_t *d) { d->x1 = d->y1 = 0.0f; }

void dc_render(dcblock_t *d, const float *in, float *out, uint32_t n)
{
    float x1 = d->x1, y1 = d->y1;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float x = in[i];
        y1 = DC_G * (x - x1) + DC_R * y1;
        x1 = x;
        out[i] = y1;
    }
    d->x1 = x1;
    d->y1 = fm_flush(y1);                 /* no denormals in a long silence */
}
