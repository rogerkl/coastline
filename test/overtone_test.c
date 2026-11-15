/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Overtone (app/dsp/overtone.h): the knob's order (manual p. 23): odd (the 3rd harmonic leads), even (the 2nd leads),
 * and at the top the Slope blended in: harmonic when the Slope is tuned to the oscillator, inharmonic
 * (ring-modulator-like, through Multiply) when it is not. Built and run by test/run.sh */
#include "test.h"
#include "overtone.h"
#include "multiply.h"

#define PER 400L                       /* the oscillator's period in samples: f0 = COAST_FS / 400, about 110 Hz */
#define N (PER * 100L)
static float y[N];

/* the Overtone circuit's output at knob k, Slope s = a triangle at `ratio` x f0 (0: none), through Multiply at m
 * (m < 0: no Multiply) */
static void run(float k, double ratio, float m)
{
    long i;
    for (i = 0; i < N; i++) {
        float ph = (float)(i % PER) / (float)PER;
        float s = ratio > 0.0 ? osc_tri((float)fmod((double)i * ratio / (double)PER, 1.0)) : 0.0f;
        float o = overtone(osc_tri(ph), ovt_odd(ph), ovt_even(ph), s, k);
        y[i] = m < 0.0f ? o : folder(mult_gain(m) * o);
    }
}

int main(void)
{
    double f0 = (double)COAST_FS / (double)PER, h1, h2, h3, harm, other;
    int h;

    run(0.0f, 0.0, -1.0f);                        /* odd */
    h1 = amp_at(y, N, f0);
    h2 = amp_at(y, N, 2.0 * f0);
    h3 = amp_at(y, N, 3.0 * f0);
    printf("overtone: k 0:   h1 %.3f h2 %.3f h3 %.3f\n", h1, h2, h3);
    CHECK(h3 > 0.2 * h1 && h2 < 0.01 * h3, "odd: the 3rd harmonic should lead the overtones (h2 %.4f h3 %.4f)", h2, h3);

    run(0.5f, 0.0, -1.0f);                        /* even */
    h1 = amp_at(y, N, f0);
    h2 = amp_at(y, N, 2.0 * f0);
    h3 = amp_at(y, N, 3.0 * f0);
    printf("overtone: k 0.5: h1 %.3f h2 %.3f h3 %.3f\n", h1, h2, h3);
    CHECK(h2 > 0.2 * h1 && h2 > 3.0 * h3, "even: the 2nd harmonic should lead (h2 %.4f h3 %.4f)", h2, h3);

    run(0.375f, 0.0, -1.0f);                      /* transitional: both */
    h2 = amp_at(y, N, 2.0 * f0);
    h3 = amp_at(y, N, 3.0 * f0);
    CHECK(h2 > 0.05 && h3 > 0.05, "transitional: both overtones (h2 %.4f h3 %.4f)", h2, h3);

    run(0.6f, 3.0, -1.0f);                        /* below OVT_SLOPE_AT the Slope adds nothing */
    CHECK(amp_at(y, N, 3.0 * f0) < 0.06, "k 0.6: Slope heard already (%.4f at its frequency)", amp_at(y, N, 3.0 * f0));

    /* the top, through Multiply: a Slope tuned to f0 gives only harmonics; at 1.37 f0, products between them */
    run(1.0f, 1.0, 0.5f);
    for (h = 1, harm = 0.0; h <= 20; h++)
        harm += amp_at(y, N, (double)h * f0);
    other = amp_at(y, N, 0.37 * f0) + amp_at(y, N, 1.37 * f0) + amp_at(y, N, 2.37 * f0) + amp_at(y, N, 0.63 * f0);
    CHECK(other < 0.001 * harm, "tuned Slope: inharmonic %.5f vs harmonic %.3f", other, harm);
    run(1.0f, 1.37, 0.5f);
    other = amp_at(y, N, 0.37 * f0) + amp_at(y, N, 2.37 * f0) + amp_at(y, N, 0.63 * f0) + amp_at(y, N, 1.74 * f0);
    printf("overtone: k 1, Slope at 1.37 f0 through Multiply: products %.3f\n", other);
    CHECK(other > 0.05, "detuned Slope: no intermodulation (%.4f)", other);
    return done("overtone");
}
