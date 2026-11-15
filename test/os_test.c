/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The decimators (app/dsp/os.h): unity in the passband (to 18 kHz), and whatever would fold back into it at least
 * 60 dB down (what lands at 18..22 kHz is not protected). Built and run by test/run.sh */
#include "test.h"
#include "os.h"

#define N 32768L
static float y[N];

/* a sine at f (Hz, at the high rate os x COAST_FS) through the decimator(s): its amplitude at the output's rate */
static double through(int os, double f)
{
    hb_t a, b;
    long i;
    double fo;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    for (i = 0; i < N; i++) {
        double t = (double)i * (double)os;
        float x[4];
        int j;
        for (j = 0; j < os; j++)
            x[j] = (float)sin(2.0 * M_PI * f * (t + (double)j) / ((double)COAST_FS * (double)os));
        if (os == 2) {
            y[i] = hb39(&b, x[0], x[1]);
        } else {
            float u0 = hb11(&a, x[0], x[1]), u1 = hb11(&a, x[2], x[3]);
            y[i] = hb39(&b, u0, u1);
        }
    }
    fo = fmod(f, (double)COAST_FS);                 /* where it lands at the output's rate */
    if (fo > (double)COAST_FS / 2.0)
        fo = (double)COAST_FS - fo;
    return amp_at(y + 1024, N - 1024, fo);
}

int main(void)
{
    double f, worst_pass = 0.0, worst_stop = -999.0;
    int os;
    for (os = 2; os <= 4; os += 2) {
        worst_pass = 0.0;
        worst_stop = -999.0;
        for (f = 100.0; f <= 18000.0; f += 997.0) {
            double g = 20.0 * log10(through(os, f));
            if (fabs(g) > worst_pass)
                worst_pass = fabs(g);
        }
        for (f = 26200.0; f <= (double)COAST_FS * (double)os / 2.0 - 100.0; f += 499.0) {
            double fo = fmod(f, (double)COAST_FS), g;
            if (fo > (double)COAST_FS / 2.0)
                fo = (double)COAST_FS - fo;
            if (fo > 18000.0)                     /* lands above the passband: not protected */
                continue;
            g = 20.0 * log10(through(os, f) + 1e-12);
            if (g > worst_stop)
                worst_stop = g;
        }
        printf("os: %dx: passband within %.2f dB, folding content at most %.1f dB\n", os, worst_pass, worst_stop);
        CHECK(worst_pass < 0.5, "%dx passband %.2f dB", os, worst_pass);
        CHECK(worst_stop < -60.0, "%dx stopband %.1f dB", os, worst_stop);
    }
    return done("os");
}
