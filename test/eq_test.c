/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A voice's EQ (app/dsp/eq.h, DESIGN.md decision 41): each band's gain where it should be, measured on sines; the
 * screen's curve (eq_mag_db) agreeing; flat bypassed and bit-exact; the glide; stable at the extremes; silence. */
#include "test.h"
#include "eq.h"

#define BLK 256
#define SEC 44118L

static float x_b[BLK], y_b[BLK];

/* a sine of hz (amplitude 1) for n samples through a fresh EQ set to g[4], s[4]: the gain (dB) over the last third */
static double gain_db(const float *g, const float *s, double hz, long n)
{
    eq_t e;
    long pos;
    double sx = 0.0, sy = 0.0;
    eq_init(&e);
    for (pos = 0; pos < n; pos += BLK) {
        const float *y;
        int i;
        for (i = 0; i < BLK; i++)
            x_b[i] = (float)sin(2.0 * M_PI * hz * (double)(pos + i) / (double)COAST_FS);
        y = eq_render(&e, g, s, x_b, y_b, BLK);
        if (pos >= 2 * n / 3)
            for (i = 0; i < BLK; i++) {
                sx += (double)x_b[i] * x_b[i];
                sy += (double)y[i] * y[i];
            }
    }
    return 10.0 * log10(sy / sx);
}

static double semi_of(double hz) { return 12.0 * log2(hz / (double)EQ_HZ0); }

int main(void)
{
    const float flat[EQ_BANDS] = {0.0f, 0.0f, 0.0f, 0.0f};
    float s[EQ_BANDS], g[EQ_BANDS];
    uint32_t b;
    for (b = 0; b < EQ_BANDS; b++)
        s[b] = EQ_SEMI_DEF[b];

    /* the grid: 20 Hz x 2^(s/12); the defaults 101 Hz, 403 Hz, 2.03 kHz, 8.13 kHz (the nearest semitones) */
    CHECK(fabs(eq_band_hz(28.0f) - 100.8) < 0.1 && fabs(eq_band_hz(EQ_SEMI_DEF[EQ_HIGH]) - 8127.0) < 2.0 &&
              fabs(eq_band_hz(EQ_SEMI_HI[EQ_HIGH]) - 19331.0) < 5.0,
          "the grid: %.1f Hz, %.0f Hz, %.0f Hz", (double)eq_band_hz(28.0f), (double)eq_band_hz(EQ_SEMI_DEF[EQ_HIGH]),
          (double)eq_band_hz(EQ_SEMI_HI[EQ_HIGH]));

    /* flat: the input handed back, untouched; a frequency moved meanwhile costs nothing either */
    {
        eq_t e;
        int i;
        eq_init(&e);
        for (i = 0; i < BLK; i++)
            x_b[i] = (float)sin((double)i * 0.3);
        s[EQ_LMID] = 60.0f;
        CHECK(eq_render(&e, flat, s, x_b, y_b, BLK) == x_b && e.on == 0 && e.s[EQ_LMID] == 60.0f,
              "flat: its input back (on %u), the frequency taken at once", e.on);
        s[EQ_LMID] = EQ_SEMI_DEF[EQ_LMID];
    }

    /* a bell at +12 dB on 1 kHz: +12 there, near 0 three octaves either side */
    {
        double at, lo, hi;
        memcpy(g, flat, sizeof g);
        g[EQ_LMID] = 12.0f;
        s[EQ_LMID] = (float)semi_of(1000.0);
        at = gain_db(g, s, 1000.0, SEC);
        lo = gain_db(g, s, 100.0, SEC);
        hi = gain_db(g, s, 10000.0, SEC);
        CHECK(fabs(at - 12.0) < 0.3 && fabs(lo) < 1.0 && fabs(hi) < 1.0,
              "a bell +12 dB at 1 kHz: %.2f dB there, %.2f at 100 Hz, %.2f at 10 kHz", at, lo, hi);
        {
            eq_coef_t c;
            eq_coef(EQ_LMID, 12.0f, s[EQ_LMID], &c);
            CHECK(fabs((double)eq_mag_db(&c, 1000.0f) - at) < 0.2 && fabs((double)eq_mag_db(&c, 100.0f) - lo) < 0.2,
                  "the curve agrees: %.2f / %.2f dB", (double)eq_mag_db(&c, 1000.0f), (double)eq_mag_db(&c, 100.0f));
        }
        s[EQ_LMID] = EQ_SEMI_DEF[EQ_LMID];
    }

    /* the other bell, HI MID, cut -9 dB at 3 kHz */
    {
        double at;
        memcpy(g, flat, sizeof g);
        g[EQ_HMID] = -9.0f;
        s[EQ_HMID] = (float)semi_of(3000.0);
        at = gain_db(g, s, 3000.0, SEC);
        CHECK(fabs(at + 9.0) < 0.3, "a bell -9 dB at 3 kHz: %.2f dB", at);
        s[EQ_HMID] = EQ_SEMI_DEF[EQ_HMID];
    }

    /* a low shelf at -10 dB on 100 Hz: about -10 below, 0 above */
    {
        double lo, mid, hi;
        eq_coef_t c;
        memcpy(g, flat, sizeof g);
        g[EQ_LOW] = -10.0f;
        s[EQ_LOW] = (float)semi_of(100.0);
        lo = gain_db(g, s, 25.0, 2 * SEC);
        mid = gain_db(g, s, 100.0, SEC);
        hi = gain_db(g, s, 2000.0, SEC);
        CHECK(fabs(lo + 10.0) < 1.0 && fabs(mid + 5.0) < 0.5 && fabs(hi) < 0.3,
              "a low shelf -10 dB at 100 Hz: %.2f dB at 25 Hz, %.2f at 100 Hz (half), %.2f at 2 kHz", lo, mid, hi);
        eq_coef(EQ_LOW, -10.0f, s[EQ_LOW], &c);
        CHECK(fabs((double)eq_mag_db(&c, 25.0f) - lo) < 0.2, "the shelf's curve agrees: %.2f dB",
              (double)eq_mag_db(&c, 25.0f));
        s[EQ_LOW] = EQ_SEMI_DEF[EQ_LOW];
    }

    /* a high shelf at +6 dB on 8 kHz: about +6 above, 0 below */
    {
        double lo, hi;
        memcpy(g, flat, sizeof g);
        g[EQ_HIGH] = 6.0f;
        s[EQ_HIGH] = (float)semi_of(8000.0);
        hi = gain_db(g, s, 18000.0, SEC);
        lo = gain_db(g, s, 500.0, SEC);
        CHECK(fabs(hi - 6.0) < 1.0 && fabs(lo) < 0.3, "a high shelf +6 dB at 8 kHz: %.2f dB at 18 kHz, %.2f at 500 Hz", hi,
              lo);
        s[EQ_HIGH] = EQ_SEMI_DEF[EQ_HIGH];
    }

    /* the glide: 0 to +15 dB on LO MID: under way after 5 ms, there by 50 ms; no step in the output (a 1 kHz sine at
     * up to +15 dB moves at most 0.8 a sample) */
    {
        eq_t e;
        long pos;
        double mid = -1.0, step = 0.0, prev = 0.0;
        memcpy(g, flat, sizeof g);
        g[EQ_LMID] = 15.0f;
        s[EQ_LMID] = (float)semi_of(1000.0);
        eq_init(&e);
        for (pos = 0; pos < SEC / 10; pos += BLK) {
            const float *y;
            int i;
            for (i = 0; i < BLK; i++)
                x_b[i] = (float)sin(2.0 * M_PI * 1000.0 * (double)(pos + i) / (double)COAST_FS);
            y = eq_render(&e, g, s, x_b, y_b, BLK);
            for (i = 0; i < BLK; i++) {
                if (pos + i > 0)
                    step = fmax(step, fabs((double)y[i] - prev));
                prev = y[i];
            }
            if (mid < 0.0 && pos + BLK >= SEC / 200)
                mid = e.g[EQ_LMID];
            if (pos + BLK >= SEC / 20 && pos < SEC / 20)
                CHECK(e.g[EQ_LMID] == 15.0f, "the gain there by 50 ms (%.3f dB)", (double)e.g[EQ_LMID]);
        }
        CHECK(mid > 1.0 && mid < 14.0, "under way after 5 ms: %.2f dB", mid);
        CHECK(step < 0.85, "no step: the output moved at most %.3f a sample", step);
        s[EQ_LMID] = EQ_SEMI_DEF[EQ_LMID];
    }

    /* the extremes: every band at +-15 dB at each end of its range, white noise for a second: finite, bounded */
    {
        int end, sign;
        for (end = 0; end < 2; end++)
            for (sign = -1; sign <= 1; sign += 2) {
                eq_t e;
                long pos;
                double peak = 0.0;
                int bad = 0;
                uint32_t r = 12345u;
                for (b = 0; b < EQ_BANDS; b++) {
                    g[b] = (float)sign * EQ_DB;
                    s[b] = end ? EQ_SEMI_HI[b] : EQ_SEMI_LO[b];
                }
                eq_init(&e);
                for (pos = 0; pos < SEC; pos += BLK) {
                    const float *y;
                    int i;
                    for (i = 0; i < BLK; i++) {
                        r = r * 1664525u + 1013904223u;
                        x_b[i] = (float)((double)(r >> 8) / 8388608.0 - 1.0);
                    }
                    y = eq_render(&e, g, s, x_b, y_b, BLK);
                    for (i = 0; i < BLK; i++) {
                        if (!isfinite(y[i]))
                            bad = 1;
                        peak = fmax(peak, fabs((double)y[i]));
                    }
                }
                CHECK(!bad && peak < 60.0, "every band %+d dB at its %s: finite (%d), peak %.1f", sign * 15,
                      end ? "top" : "bottom", !bad, peak);
            }
        for (b = 0; b < EQ_BANDS; b++)
            s[b] = EQ_SEMI_DEF[b];
    }

    /* silence after sound: the states to 0 (no denormals); flat again: out of the path, its input back */
    {
        eq_t e;
        long pos;
        int i;
        const float *y = 0;
        for (b = 0; b < EQ_BANDS; b++)
            g[b] = 9.0f;
        eq_init(&e);
        for (pos = 0; pos < SEC / 4; pos += BLK) {
            for (i = 0; i < BLK; i++)
                x_b[i] = (float)sin(2.0 * M_PI * 440.0 * (double)(pos + i) / (double)COAST_FS);
            eq_render(&e, g, s, x_b, y_b, BLK);
        }
        for (i = 0; i < BLK; i++)
            x_b[i] = 0.0f;
        for (pos = 0; pos < 4 * SEC; pos += BLK)
            y = eq_render(&e, g, s, x_b, y_b, BLK);
        CHECK(y[BLK - 1] == 0.0f && e.z1[EQ_LOW] == 0.0f && e.z2[EQ_HIGH] == 0.0f, "silence: to 0 (%g)",
              (double)y[BLK - 1]);
        for (pos = 0; pos < SEC / 5; pos += BLK)
            y = eq_render(&e, flat, s, x_b, y_b, BLK);
        CHECK(e.on == 0 && y == x_b, "flat again: out of the path (on %u)", e.on);
    }
    return done("eq");
}
