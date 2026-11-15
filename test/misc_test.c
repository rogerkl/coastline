/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Voltage Math and Random (app/dsp/vmath.h, random.h; manual p. 20, 32, 35): channel 1 at unity, channel 2 through
 * the attenuverter and normalled to the offset; Random takes a new value 0..10 V on each rising clock edge and holds it.
 * Built and run by test/run.sh */
#include "test.h"
#include "vmath.h"
#include "random.h"

int main(void)
{
    rnd_t r;
    long i, changes = 0, edges = 0;
    double sum = 0.0, lo = 99.0, hi = -99.0;
    float v = 0.0f, last = 0.0f;     /* (it starts at 0 V)*/

    CHECK(vmath(3.0f, 0.0f, 0, 0.0f) == 3.0f, "channel 1 alone at unity");
    CHECK(vmath(0.0f, 0.0f, 0, 1.0f) == MATH_OFFSET_V, "nothing in channel 2: the knob is an offset");
    CHECK(vmath(0.0f, 0.0f, 0, -0.5f) == -0.5f * MATH_OFFSET_V, "a negative offset");
    CHECK(vmath(1.0f, 4.0f, 1, -0.5f) == -1.0f, "channel 2 attenuverted and summed");
    CHECK(vmath(1.0f, 4.0f, 1, 2.0f) == 5.0f, "the attenuverter stops at +1");
    CHECK(vmath(0.0f, 2.0f, 0, 1.0f) == MATH_OFFSET_V + 2.0f, "the offset normal on and a cable: they add");

    rnd_seed(&r, 12345u);
    for (i = 0; i < 200000; i++) {
        float clock = (i / 50) % 2 ? 8.0f : 0.0f;   /* 50 samples low, 50 high */
        if (clock > 0.0f && (i % 50) == 0)
            edges++;
        v = rnd_clock(&r, clock);
        if (v != last) {
            CHECK(clock > 0.0f && (i % 50) == 0, "a new value away from a rising edge, at %ld", i);
            changes++;
            sum += (double)v;
            if (v < lo)
                lo = v;
            if (v > hi)
                hi = v;
        }
        last = v;
    }
    CHECK(changes >= edges - 2 && changes <= edges, "%ld values for %ld edges", changes, edges);
    CHECK(lo >= 0.0 && hi < 10.0 && lo < 0.1 && hi > 9.9, "range %.3f .. %.3f V", lo, hi);
    CHECK(fabs(sum / (double)changes - 5.0) < 0.1, "mean %.3f V", sum / (double)changes);
    return done("misc");
}
