/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The voices' DC blocker (app/dsp/dcblock.h, DESIGN.md decision 51): an offset gone within a second; -3 dB at 5 Hz,
 * a quarter dB at 20 Hz and nothing heard above, measured on sines; a Slope-like 0..8 V ramp into it centred on 0;
 * in place the same as out of place; silence ends at exactly 0 (no denormals). Built and run by test/run.sh */
#include "test.h"
#include "dcblock.h"

#define BLK 256
#define SEC 44118L

static float x_b[BLK], y_b[BLK];

/* a sine of hz (amplitude 1) for n samples: the gain (dB) over the last half */
static double gain_db(double hz, long n)
{
    dcblock_t d;
    long pos;
    double sx = 0.0, sy = 0.0;
    dc_init(&d);
    for (pos = 0; pos < n; pos += BLK) {
        int i;
        for (i = 0; i < BLK; i++)
            x_b[i] = (float)sin(2.0 * M_PI * hz * (double)(pos + i) / (double)COAST_FS);
        dc_render(&d, x_b, y_b, BLK);
        if (pos >= n / 2)
            for (i = 0; i < BLK; i++) {
                sx += (double)x_b[i] * x_b[i];
                sy += (double)y_b[i] * y_b[i];
            }
    }
    return 10.0 * log10(sy / sx);
}

int main(void)
{
    dcblock_t d, e;
    long pos;
    int i;
    double g, mean = 0.0;
    float peak = 0.0f;

    /* an offset: 4 V from the start, gone */
    dc_init(&d);
    for (pos = 0; pos < SEC; pos += BLK) {
        for (i = 0; i < BLK; i++)
            x_b[i] = 4.0f;
        dc_render(&d, x_b, y_b, BLK);
    }
    CHECK(fabsf(y_b[BLK - 1]) < 4.0f * 0.001f, "4 V of DC after a second: %g V", (double)y_b[BLK - 1]);
    CHECK(y_b[0] > 0.0f, "and it decays from above, no ringing");

    /* the response */
    g = gain_db(5.0, 20 * SEC);
    CHECK(fabs(g + 3.01) < 0.1, "5 Hz: %.3f dB (-3)", g);
    g = gain_db(20.0, 4 * SEC);
    CHECK(g < -0.2 && g > -0.33, "20 Hz: %.3f dB (-0.26)", g);
    g = gain_db(40.0, 2 * SEC);
    CHECK(g > -0.1, "40 Hz: %.3f dB", g);
    g = gain_db(1000.0, SEC);
    CHECK(fabs(g) < 0.001, "1 kHz: %.4f dB", g);
    g = gain_db(15000.0, SEC);
    CHECK(fabs(g) < 0.01, "15 kHz: %.4f dB", g);

    /* a Slope cycling 0..8 V at 220 Hz into it (BAL IN's offset): centred on 0 once settled, its swing kept */
    dc_init(&d);
    for (pos = 0; pos < 4 * SEC; pos += BLK) {
        for (i = 0; i < BLK; i++) {
            double ph = fmod(220.0 * (double)(pos + i) / (double)COAST_FS, 1.0);
            x_b[i] = (float)(ph < 0.5 ? 16.0 * ph : 16.0 * (1.0 - ph));
        }
        dc_render(&d, x_b, y_b, BLK);
        if (pos >= 3 * SEC)
            for (i = 0; i < BLK; i++) {
                mean += (double)y_b[i];
                if (fabsf(y_b[i]) > peak)
                    peak = fabsf(y_b[i]);
            }
    }
    mean /= (double)(SEC / BLK * BLK);
    CHECK(fabs(mean) < 0.01, "a 0..8 V triangle: its mean %.4f V", mean);
    CHECK(peak > 3.9f && peak < 4.1f, "and its swing, +-%.3f V", (double)peak);

    /* in place: the same */
    dc_init(&d);
    dc_init(&e);
    for (i = 0; i < BLK; i++)
        x_b[i] = (float)(i % 37) * 0.1f - 1.0f;
    dc_render(&d, x_b, y_b, BLK);
    dc_render(&e, x_b, x_b, BLK);
    CHECK(!memcmp(x_b, y_b, sizeof x_b), "in place: bit-exact");

    /* silence after a signal: exactly 0 in the end */
    for (pos = 0; pos < 60 * SEC; pos += BLK) {
        memset(x_b, 0, sizeof x_b);
        dc_render(&d, x_b, y_b, BLK);
    }
    CHECK(d.y1 == 0.0f && y_b[BLK - 1] == 0.0f, "a minute of silence: 0 (%g)", (double)d.y1);
    return done("dcblock");
}
