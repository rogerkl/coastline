/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Multiply (app/dsp/multiply.h; a 0-Coast measured: tune.h MULT_G): the folder is sin(pi/2 v) to 1e-5 for any v and
 * bounded, its antiderivative's slope is the folder (ADAA); the overtones grow in number as the knob turns (manual
 * p. 23); at 0 the signal passes as it is, at 0.1 a triangle comes out a sine, and a triangle at 80 % of full scale
 * (Overtone at 12:00, as measured) comes out with its strongest harmonic 3, 5, 7, 9 at 0.4, 0.6, 0.8, 1. Aliasing per
 * quality is measured on the whole voice (voice_test.c). Built and run by test/run.sh */
#include "test.h"
#include "multiply.h"

#define PER 400L
#define N (PER * 50L)
static float y[N];

/* Multiply at m on a wave (0 sine, 1 triangle) at `amp` of full scale (MULT_FS), the output re full scale */
static void fold_wave(float m, int tri, float amp)
{
    float g = mult_gain(m), gn = mult_norm(g);
    long i;
    for (i = 0; i < N; i++) {
        double ph = (double)(i % PER) / (double)PER;
        float x = amp * (tri ? 1.0f - 4.0f * fabsf((float)ph - 0.5f) : (float)sin(2.0 * M_PI * ph));
        y[i] = (folder(g * x + MULT_BIAS) - mult_ofs()) * gn * (1.0f / MULT_FS);
    }
}

static int strongest(void)
{
    double top = 0.0;
    int h, best = 1;
    for (h = 1; h < 40; h++) {
        double a = amp_at(y, N, (double)h * (double)COAST_FS / (double)PER);
        if (a > top) {
            top = a;
            best = h;
        }
    }
    return best;
}

static int harmonics(float m)                 /* the harmonics of a folded sine within 40 dB of the strongest */
{
    double a[64], top = 0.0;
    int h, count = 0;
    fold_wave(m, 0, 1.0f);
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

    {
        double f0 = (double)COAST_FS / (double)PER, h1, h3;
        static const float M[4] = {0.4f, 0.6f, 0.8f, 1.0f};
        static const int WANT[4] = {3, 5, 7, 9};
        int k;
        fold_wave(0.0f, 1, 1.0f);                 /* 0: the triangle as it is (its own H3, 19.1 dB down) */
        h1 = amp_at(y, N, f0);
        h3 = amp_at(y, N, 3.0 * f0);
        CHECK(fabs(20.0 * log10(h1 / (8.0 / (M_PI * M_PI)))) < 0.1 && fabs(20.0 * log10(h3 / h1) + 19.08) < 0.3,
              "m 0 passes the signal: H1 %.2f dB, H3 %.2f dB", 20.0 * log10(h1 / (8.0 / (M_PI * M_PI))), 20.0 * log10(h3 / h1));
        fold_wave(0.1f, 1, 1.0f);                 /* 0.1 (g 1): a sine */
        h1 = amp_at(y, N, f0);
        h3 = amp_at(y, N, 3.0 * f0);
        CHECK(20.0 * log10(h3 / h1) < -40.0, "m 0.1: a triangle should come out a sine (H3 %.1f dB)", 20.0 * log10(h3 / h1));
        for (k = 0; k < 4; k++) {
            fold_wave(M[k], 1, 0.8f);
            CHECK(strongest() == WANT[k], "m %.1f: the strongest harmonic H%d, measured H%d", (double)M[k], strongest(), WANT[k]);
        }
    }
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
