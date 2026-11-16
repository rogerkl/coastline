/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Balance and Dynamics (app/dsp/dynamics.h, dynamics.c; manual p. 25-26; a 0-Coast measured: tune.h): shut below
 * c 0.14; the measured cutoff (-3 dB) and gain at their points; one pole (6 dB an octave above the cutoff); open
 * (c 1.2) passes the top end; the brightness rises with the control; a long silence leaves no
 * denormals; opening on DC makes no step; Balance's measured weights. Built and run by test/run.sh */
#include "test.h"
#include "dynamics.h"

#define N 44118L
static float y[N];

/* the gain (linear) at f Hz with the gate held at c */
static double gain_at(float c, double f)
{
    lpg_t l;
    long i;
    memset(&l, 0, sizeof l);
    lpg_reset(&l, c);
    for (i = 0; i < N; i++)
        y[i] = lpg_tick(&l, (float)sin(2.0 * M_PI * f * (double)i / (double)COAST_FS));
    return amp_at(y + N / 2, N / 2, f);
}

int main(void)
{
    double prev = 0.0;
    float c;

    CHECK(gain_at(0.0f, 1000.0) < 1e-5 && gain_at(0.1f, 1000.0) < 1e-5, "shut: gain %.2e at 1 kHz",
          gain_at(0.1f, 1000.0));
    {                                             /* c 0.5 (the table's point): 401 Hz, gain 0.479 */
        double lo = gain_at(0.5f, 20.0), at = gain_at(0.5f, 401.0), up = gain_at(0.5f, 3208.0);
        CHECK(fabs(lo - 0.479) < 0.01, "c 0.5: gain %.3f, measured 0.479", lo);
        CHECK(fabs(20.0 * log10(at / lo) + 3.0) < 0.3, "c 0.5: %.2f dB at 401 Hz, the cutoff", 20.0 * log10(at / lo));
        CHECK(fabs(20.0 * log10(up / lo) + 18.1) < 1.0, "c 0.5: %.2f dB three octaves up (one pole: -18)",
              20.0 * log10(up / lo));
    }
    CHECK(fabs(20.0 * log10(gain_at(1.0f, 100.0))) < 0.5, "c 1: %.2f dB at 100 Hz", 20.0 * log10(gain_at(1.0f, 100.0)));
    CHECK(20.0 * log10(gain_at(1.2f, 10000.0)) > -3.5, "open (the top of c): %.2f dB at 10 kHz",
          20.0 * log10(gain_at(1.2f, 10000.0)));
    for (c = 0.2f; c <= 1.2f; c += 0.2f) {        /* brightness: 5 kHz relative to 100 Hz grows with c */
        double b = gain_at(c, 5000.0) / gain_at(c, 100.0);
        printf("dynamics: c %.1f: %.1f dB at 100 Hz, 5 kHz %.1f dB below it\n", (double)c,
               20.0 * log10(gain_at(c, 100.0)), -20.0 * log10(b));
        CHECK(b > prev, "c %.1f: no brighter than below (%.4f)", (double)c, b);
        prev = b;
    }
    {                                             /* a burst, then 10 s of silence: no denormals in the states */
        lpg_t l;
        long i;
        memset(&l, 0, sizeof l);
        lpg_reset(&l, 0.5f);
        for (i = 0; i < 441000L; i++) {
            lpg_tick(&l, i < 1000 ? 5.0f : 0.0f);
            if (i % 256 == 0)
                lpg_flush(&l);
        }
        CHECK(fpclassify((double)l.s) != FP_SUBNORMAL && fabsf(l.s) < 1e-6f, "the state after silence: %g", (double)l.s);
    }
    {                                             /* a ramp of the control: no step bigger than the signal's own */
        lpg_t l;
        long i;
        double worst = 0.0;
        memset(&l, 0, sizeof l);
        lpg_reset(&l, 0.0f);
        for (i = 0; i < N; i++) {
            if (i % LPG_STEP == 0)
                lpg_target(&l, LPG_C_MAX * (float)i / (float)N, LPG_STEP);
            y[i] = lpg_tick(&l, 5.0f);
            if (i && fabs((double)(y[i] - y[i - 1])) > worst)
                worst = fabs((double)(y[i] - y[i - 1]));
        }
        CHECK(worst < 0.01, "opening on DC: a step of %.4f V", worst);
    }
    {
        float wf, wo;
        balance_weights(0.0f, &wf, &wo);
        CHECK(wf == 1.0f && wo == 0.0f, "Balance at 0: the Fundamental only");
        balance_weights(1.0f, &wf, &wo);
        CHECK(wf == 0.0f && wo == 1.0f, "Balance at 1: the Overtone path only");
        balance_weights(0.4f, &wf, &wo);
        CHECK(fabsf(wf - 0.387f) < 1e-4f && fabsf(wo - 0.543f) < 1e-4f, "Balance at 0.4: %.3f / %.3f, measured .387 / .543",
              (double)wf, (double)wo);
        balance_weights(0.85f, &wf, &wo);
        CHECK(wf == 0.0f && wo > 0.9f, "Balance at 0.85: all Overtone (%.3f)", (double)wo);
        CHECK(balance_mix(1.0f, -1.0f, 0.5f, 0.25f) == 0.25f, "balance_mix weighs each side");
    }
    return done("dynamics");
}
