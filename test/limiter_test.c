/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The output's soft clipper (app/dsp/limiter.h): unchanged below -3 dBFS, never over full scale, monotonic, odd, and
 * no step in its slope at the knee. Built and run by test/run.sh */
#include "test.h"
#include "limiter.h"

int main(void)
{
    float x, prev = -2.0f;
    long bad_mono = 0, over = 0, below = 0;
    double worst_slope = 0.0;
    for (x = -20.0f; x <= 20.0f; x += 0.0005f) {
        float y = soft_clip(x);
        if (y < prev)
            bad_mono++;
        if (fabsf(y) > 1.0f)
            over++;
        if (fabsf(x) <= LIM_KNEE && y != x)
            below++;
        if (soft_clip(-x) != -y)
            below++;
        prev = y;
    }
    for (x = LIM_KNEE - 0.01f; x < LIM_KNEE + 0.01f; x += 0.0001f) {   /* the slope either side of the knee */
        double s = ((double)soft_clip(x + 1e-4f) - (double)soft_clip(x)) / 1e-4;
        if (fabs(s - 1.0) > worst_slope)
            worst_slope = fabs(s - 1.0);
    }
    CHECK(bad_mono == 0, "not monotonic at %ld points", bad_mono);
    CHECK(over == 0, "over full scale at %ld points", over);
    CHECK(below == 0, "changed below the knee, or not odd, at %ld points", below);
    CHECK(worst_slope < 0.02, "the slope jumps by %.4f at the knee", worst_slope);
    CHECK(soft_clip(4.0f) > 0.99f, "4x over full scale only reaches %.4f", (double)soft_clip(4.0f));
    return done("limiter");
}
