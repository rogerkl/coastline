/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Multiply (app/dsp/multiply.h): the folder is sin(pi/2 v) to 1e-5 for any v and bounded, its antiderivative's slope
 * is the folder (ADAA), and the overtones grow in number as the knob turns (manual p. 23). Aliasing per quality is
 * measured on the whole voice (voice_test.c). Built and run by test/run.sh */
#include "test.h"
#include "multiply.h"

#define PER 400L
#define N (PER * 50L)
static float y[N];

static int harmonics(float m)                 /* the harmonics of a folded sine within 40 dB of the strongest */
{
    double a[64], top = 0.0;
    long i;
    int h, count = 0;
    for (i = 0; i < N; i++)
        y[i] = folder(mult_gain(m) * (float)sin(2.0 * M_PI * (double)(i % PER) / (double)PER));
    for (h = 1; h < 64; h++) {
        a[h] = amp_at(y, N, (double)h * (double)COAST_FS / (double)PER);
        if (a[h] > top)
            top = a[h];
    }
    for (h = 1; h < 64; h++)
        if (a[h] > top * 0.01)
            count++;
    return count;
}

int main(void)
{
    double worst = 0.0, dworst = 0.0;
    float v;
    int prev = 0, m10;

    for (v = -20.0f; v <= 20.0f; v += 0.001f) {
        double e = fabs((double)folder(v) - sin(M_PI / 2.0 * (double)v));
        double h = 1e-3, d = ((double)folder_F((float)(v + h)) - (double)folder_F((float)(v - h))) / (2.0 * h);
        if (e > worst)
            worst = e;
        if (fabs(d - (double)folder(v)) > dworst)
            dworst = fabs(d - (double)folder(v));
    }
    CHECK(worst < 1e-5, "folder vs sin(pi/2 v): %.2e", worst);
    CHECK(dworst < 2e-3, "folder_F' vs folder: %.2e", dworst);
    for (v = -20.0f; v <= 20.0f; v += 0.01f)
        CHECK(fabsf(folder(v)) <= 1.00001f, "folder(%.2f) = %.6f out of bounds", (double)v, (double)folder(v));

    for (m10 = 0; m10 <= 10; m10 += 2) {
        int n = harmonics((float)m10 / 10.0f);
        printf("multiply: m %.1f: %d harmonics within 40 dB\n", (double)m10 / 10.0, n);
        CHECK(n >= prev, "m %.1f: %d harmonics, fewer than %d before", (double)m10 / 10.0, n, prev);
        prev = n;
    }
    CHECK(prev >= harmonics(0.0f) + 4, "Multiply at the top adds only %d harmonics", prev - harmonics(0.0f));

    {                                             /* ADAA follows the folder on a slow input */
        adaa_t a = {0.0f, folder_F(0.0f)};
        long i;
        double e = 0.0;
        for (i = 0; i < N; i++) {
            float x = 3.0f * (float)sin(2.0 * M_PI * (double)i / 2000.0), r = folder_adaa(&a, x);
            float xm = 3.0f * (float)sin(2.0 * M_PI * ((double)i - 0.5) / 2000.0);
            if (i > 0 && fabs((double)r - (double)folder(xm)) > e)
                e = fabs((double)r - (double)folder(xm));
        }
        CHECK(e < 0.01, "ADAA strays %.4f from the folder half a sample back", e);
    }
    return done("multiply");
}
