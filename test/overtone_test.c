/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Overtone (app/dsp/overtone.h), as a 0-Coast measured (tune.h OVT_*): at 0 a flat-topped triangle (the 3rd harmonic
 * about 22 dB under the fundamental); at 0.3 near a sine; at the top (the Slope idle) the spikes alone, about 27 dB
 * under the Triangle, a flat spectrum, the even harmonics under the odd; below 0.8 the Slope adds nothing, at the
 * top it is added (its own frequency, no strong sum and difference tones); through Multiply a Slope tuned to the
 * oscillator stays harmonic, a detuned one makes products. Built and run by test/run.sh */
#include "test.h"
#include "overtone.h"
#include "multiply.h"

#define PER 400L                       /* the oscillator's period in samples: f0 = COAST_FS / 400, about 110 Hz */
#define N (PER * 100L)
static float y[N];

/* the Overtone path's output at knob k, Slope s = a triangle at `ratio` x f0 (0: none), through Multiply at m
 * (m < 0: no Multiply) */
static void run(float k, double ratio, float m)
{
    ovt_t o;
    ovt_rate_t r;
    ovt_lev_t l;
    float g = mult_gain(m < 0.0f ? 0.0f : m), gn = mult_norm(g);
    long i;
    ovt_rate(&r, COAST_FS);
    ovt_levels(&l, k);
    ovt_wake(&o, 0.0f);
    for (i = -4 * PER; i < N; i++) {              /* (a few periods to settle) */
        long j = i < 0 ? i + 8 * PER : i;
        float ph = (float)(j % PER) / (float)PER;
        float s = ratio > 0.0 ? osc_tri((float)fmod((double)j * ratio / (double)PER, 1.0)) : 0.0f;
        float x = ovt_tick(&o, &r, &l, osc_tri(ph), ovt_inv(1.0f / (float)PER), s);
        if (i >= 0)
            y[i] = m < 0.0f ? x : (folder(g * (1.0f / MULT_FS) * x + MULT_BIAS) - mult_ofs()) * gn;
    }
}

static double db(double a, double b) { return 20.0 * log10(a / b); }

int main(void)
{
    double f0 = (double)COAST_FS / (double)PER, tri_h1 = 8.0 / (M_PI * M_PI), h1, h3, h5, harm, other, odd, even;
    float pk;
    long i;
    int h;

    run(0.0f, 0.0, -1.0f);                        /* 7:00: the Triangle clipped */
    h1 = amp_at(y, N, f0);
    h3 = amp_at(y, N, 3.0 * f0);
    for (i = 0, pk = 0.0f; i < N; i++)
        pk = fm_maxf(pk, y[i]);
    printf("overtone: k 0:   H1 %.1f dB re the Triangle, H3 %.1f dB re H1, peak %.3f\n", db(h1, tri_h1), db(h3, h1), (double)pk);
    CHECK(db(h3, h1) > -27.0 && db(h3, h1) < -19.0, "k 0: H3 %.1f dB re H1, measured -22", db(h3, h1));
    CHECK(fabs(db(h1, tri_h1) + 3.9) < 1.0, "k 0: H1 %.1f dB re the Triangle, measured -3.9", db(h1, tri_h1));
    CHECK(pk < OVT_CLIP_UP * 1.01f, "k 0: flat-topped at the clipper (%.3f)", (double)pk);

    run(0.3f, 0.0, -1.0f);                        /* 10:00: near a sine */
    h1 = amp_at(y, N, f0);
    h3 = amp_at(y, N, 3.0 * f0);
    h5 = amp_at(y, N, 5.0 * f0);
    printf("overtone: k 0.3: H3 %.1f, H5 %.1f dB re H1\n", db(h3, h1), db(h5, h1));
    CHECK(db(h3, h1) < -20.0 && db(h5, h1) < -40.0, "k 0.3: near a sine (H3 %.1f, H5 %.1f dB)", db(h3, h1), db(h5, h1));

    run(1.0f, 0.0, -1.0f);                        /* 5:00, the Slope idle: the spikes alone */
    h1 = amp_at(y, N, f0);
    for (h = 1, odd = even = 0.0; h <= 8; h++) {
        double a = db(amp_at(y, N, (double)h * f0), h1);
        CHECK(a > -12.0 && a < 3.0, "k 1: H%d %.1f dB re H1 (a flat spectrum)", h, a);
        if (h & 1)
            odd += a / 4.0;
        else
            even += a / 4.0;
    }
    printf("overtone: k 1:   H1 %.1f dB re the Triangle; even harmonics %.1f dB under the odd\n", db(h1, tri_h1), odd - even);
    CHECK(fabs(db(h1, tri_h1) + 27.0) < 2.0, "k 1: H1 %.1f dB re the Triangle, measured -27", db(h1, tri_h1));
    CHECK(odd - even > 3.0 && odd - even < 10.0, "k 1: the even harmonics %.1f dB under the odd, measured about 6",
          odd - even);

    run(0.6f, 1.37, -1.0f);                       /* below 0.8 the Slope adds nothing */
    CHECK(amp_at(y, N, 1.37 * f0) < 0.001, "k 0.6: the Slope heard already (%.4f at its frequency)", amp_at(y, N, 1.37 * f0));
    run(1.0f, 1.37, -1.0f);                       /* at the top it is added, not multiplied */
    {
        double s = amp_at(y, N, 1.37 * f0), prod = amp_at(y, N, 0.37 * f0) + amp_at(y, N, 2.37 * f0);
        printf("overtone: k 1, Slope at 1.37 f0: %.4f, sum and difference %.5f\n", s, prod);
        CHECK(s > 0.5 * OVT_SLOPE[10] * tri_h1 && prod < 0.1 * s, "k 1: the Slope added (%.4f, products %.5f)", s, prod);
    }

    /* through Multiply: a Slope tuned to f0 gives only harmonics; at 1.37 f0, products between them */
    run(1.0f, 1.0, 0.5f);
    for (h = 1, harm = 0.0; h <= 20; h++)
        harm += amp_at(y, N, (double)h * f0);
    other = amp_at(y, N, 0.37 * f0) + amp_at(y, N, 1.37 * f0) + amp_at(y, N, 2.37 * f0) + amp_at(y, N, 0.63 * f0);
    CHECK(other < 0.001 * harm, "tuned Slope: inharmonic %.5f vs harmonic %.3f", other, harm);
    run(1.0f, 1.37, 0.5f);
    other = amp_at(y, N, 0.37 * f0) + amp_at(y, N, 2.37 * f0) + amp_at(y, N, 0.63 * f0) + amp_at(y, N, 1.74 * f0);
    printf("overtone: k 1, Slope at 1.37 f0 through Multiply: products %.4f\n", other);
    CHECK(other > 0.005, "detuned Slope through Multiply: no intermodulation (%.4f)", other);
    return done("overtone");
}
