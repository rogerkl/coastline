/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The oscillator (app/dsp/osc.h): 1V/Oct within +-1 cent over C1..C6 at the FM-1's rate, its levels, the Square high
 * while the Triangle is above 0, the band-limited Square aliasing less than the naive one, and Lin FM: tracking at
 * moderate levels, drifting when overdriven (manual p. 32). Built and run by test/run.sh */
#include "test.h"
#include "osc.h"

#define N (2L * 44118L)                /* 2 s */
static float tri[N], sq[N];

/* n samples of the band-limited oscillator at a pitch (V above C3), Lin FM from a sine of `fm_v` volts at fm_hz */
static void run(double volts, long n, float fm_v, float fm_hz, float level, int overdrive)
{
    osc_t o;
    float inc = osc_inc((float)volts);
    long i;
    memset(&o, 0, sizeof o);
    for (i = 0; i < n; i++) {
        float x = fm_v * (float)sin(2.0 * M_PI * (double)fm_hz * (double)i / (double)COAST_FS);
        float bus = linfm_bus(linfm_ac(&o, x), level, overdrive);
        float t, s;
        osc_tick_bl(&o, clampf(inc * (1.0f + bus), 0.0f, 0.5f), &t, &s);
        tri[i] = t;
        sq[i] = s;
    }
}

int main(void)
{
    int oct;
    long i, bad;
    double c;

    for (oct = -2; oct <= 3; oct++) {             /* C1 .. C6 */
        run((double)oct, N, 0.0f, 0.0f, 0.0f, 0);
        c = cents(freq_zc(tri, N, 0.0), note_hz((double)oct));
        CHECK(fabs(c) < 1.0, "C%d: %.3f cents off", oct + 3, c);
        c = cents(freq_zc(sq, N, 0.0), note_hz((double)oct));
        CHECK(fabs(c) < 1.0, "C%d square: %.3f cents off", oct + 3, c);
    }

    run(-1.0, N, 0.0f, 0.0f, 0.0f, 0);            /* C2: levels, and the Square high while the Triangle is up */
    CHECK(peak_abs(tri, N) > 0.99 && peak_abs(tri, N) < 1.01, "triangle peak %.4f (1 = 5 V)", peak_abs(tri, N));
    CHECK(peak_abs(sq, N) > 0.99 && peak_abs(sq, N) < 1.06, "square peak %.4f", peak_abs(sq, N));
    for (i = 0, bad = 0; i < N; i++)
        if (fabs((double)tri[i]) > 0.05 && (tri[i] > 0.0f) != (sq[i] > 0.0f))
            bad++;
    CHECK(bad == 0, "square disagrees with the triangle's sign at %ld samples", bad);
    for (i = 0, bad = 0; i < 1000; i++) {
        float ph = (float)i / 1000.0f;
        if (ph != 0.25f && ph != 0.75f && (osc_tri(ph) > 0.0f) != (osc_sq(ph) > 0.0f))
            bad++;
    }
    CHECK(bad == 0, "naive square disagrees with the naive triangle at %ld phases", bad);

    {                                             /* band-limited vs naive Square at 2.5 kHz */
        static float nv[65536];
        float inc = 2500.0f * INV_FS, ph = 0.0f;
        double bl, na;
        run(log2(2500.0 / (double)C3_HZ), 65536, 0.0f, 0.0f, 0.0f, 0);
        for (i = 0; i < 65536; i++) {
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            nv[i] = osc_sq(ph);
        }
        bl = alias_db(sq, 65536, 2500.0);
        na = alias_db(nv, 65536, 2500.0);
        printf("osc: square at 2.5 kHz, aliasing %.1f dB band-limited, %.1f dB naive\n", bl, na);
        CHECK(bl < na - 10.0, "band-limiting gains only %.1f dB", na - bl);
    }

    /* Lin FM: a 5 V sine at 317 Hz on C3, level 0.5: the mean pitch stays (the frequency moves +-25 %) */
    run(0.0, N, 5.0f, 317.0f, 0.5f, 1);
    c = cents(freq_zc(tri, N, 0.0), note_hz(0.0));
    CHECK(fabs(c) < 1.0, "Lin FM at 0.5: the mean pitch moved %.3f cents", c);
    run(0.0, N, 5.0f, 317.0f, 0.95f, 0);          /* level 0.95, overdrive off: still tracks */
    c = cents(freq_zc(tri, N, 0.0), note_hz(0.0));
    CHECK(fabs(c) < 1.0, "Lin FM at 0.95 without overdrive: moved %.3f cents", c);
    run(0.0, N, 5.0f, 317.0f, 0.95f, 1);          /* overdriven: no longer tracks */
    c = cents(freq_zc(tri, N, 0.0), note_hz(0.0));
    printf("osc: Lin FM overdriven at 0.95: %.1f cents\n", c);
    CHECK(fabs(c) > 5.0, "Lin FM at 0.95 overdriven: only %.3f cents (expected to drift)", c);
    CHECK(linfm_bus(3.0f, 0.5f, 1) == linfm_bus(3.0f, 0.5f, 0), "below 0.8 the overdrive switch changes nothing");
    return done("osc");
}
