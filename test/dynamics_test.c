/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Balance and Dynamics (app/dsp/dynamics.h, dynamics.c; manual p. 25-26): closed is silent; open passes the level and
 * the top end; the brightness rises with the control; a long silence leaves no denormals; Balance's ends pass one side.
 * Built and run by test/run.sh */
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

    CHECK(gain_at(0.0f, 1000.0) < 1e-5, "closed: gain %.2e at 1 kHz", gain_at(0.0f, 1000.0));
    CHECK(fabs(20.0 * log10(gain_at(1.0f, 100.0))) < 0.5, "open: %.2f dB at 100 Hz", 20.0 * log10(gain_at(1.0f, 100.0)));
    CHECK(20.0 * log10(gain_at(1.0f, 10000.0)) > -3.0, "open: %.2f dB at 10 kHz", 20.0 * log10(gain_at(1.0f, 10000.0)));
    for (c = 0.2f; c <= 1.0f; c += 0.2f) {        /* brightness: 5 kHz relative to 100 Hz grows with c */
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
        CHECK(fpclassify((double)l.ic1) != FP_SUBNORMAL && fpclassify((double)l.ic2) != FP_SUBNORMAL &&
              fabsf(l.ic1) < 1e-6f, "states after silence: %g %g", (double)l.ic1, (double)l.ic2);
    }
    {                                             /* a ramp of the control: no step bigger than the signal's own */
        lpg_t l;
        long i;
        double worst = 0.0;
        memset(&l, 0, sizeof l);
        lpg_reset(&l, 0.0f);
        for (i = 0; i < N; i++) {
            if (i % LPG_STEP == 0)
                lpg_target(&l, (float)i / (float)N, LPG_STEP);
            y[i] = lpg_tick(&l, 5.0f);
            if (i && fabs((double)(y[i] - y[i - 1])) > worst)
                worst = fabs((double)(y[i] - y[i - 1]));
        }
        CHECK(worst < 0.01, "opening on DC: a step of %.4f V", worst);
    }
    CHECK(balance_mix(1.0f, -1.0f, 0.0f) == 1.0f && balance_mix(1.0f, -1.0f, 1.0f) == -1.0f,
          "Balance's ends pass one side only");
    CHECK(balance_mix(1.0f, -1.0f, 0.5f) == 0.0f, "Balance's middle: half each");
    return done("dynamics");
}
