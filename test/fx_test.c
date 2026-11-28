/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The send effect (app/fx; DESIGN.md section 9's FX): the delay comes back at its time (FREE and SYNC) at unity gain,
 * ping-pong (L, then R x FB); FB at its top stays bounded with either TONE; a time change glides (no step bigger than
 * the sound's own, the pitch at most 1.5 x); the plate is stereo (L and R little correlated), its RT60 rises with DECAY
 * and matches fx_rt60, DECAY at its top stays bounded, TONE damps the highs; idle once quiet; a block behind (fx_late)
 * the repeats exactly a block sooner and the plate as it was; the host's cost.
 * Built by test/run.sh */
#include "test.h"
#include "fx.h"

static int16_t dmem[2 * FX_DLEN], rmem[FX_RLEN];
static fx_t fx;
#define BLK 256u
#define MAXN (44118u * 62u)
static float snd[MAXN], ol[MAXN], or_[MAXN];

static void setup(float dtime, int sync, float bpm, float fb, float dtone, float dlev, float decay, float rtone,
                  float fromd, float rlev)
{
    float p[FXP_N];
    p[FXP_DTIME] = dtime;
    p[FXP_DFB] = fb;
    p[FXP_DTONE] = dtone;
    p[FXP_DLEVEL] = dlev;
    p[FXP_RDECAY] = decay;
    p[FXP_RTONE] = rtone;
    p[FXP_RFROMD] = fromd;
    p[FXP_RLEVEL] = rlev;
    fx_init(&fx, dmem, rmem);
    fx_set(&fx, p, fx_delay_s(dtime, sync, bpm, 0));
    fx.dlen = fx.dlen_tgt;                      /* (no glide from the start) */
    memcpy(fx.par, fx.tgt, sizeof fx.par);
    fx.dlev = p[FXP_DLEVEL];
    fx.rlev = p[FXP_RLEVEL];
}

static void run(uint32_t n)
{
    uint32_t i;
    memset(ol, 0, n * sizeof ol[0]);
    memset(or_, 0, n * sizeof or_[0]);
    for (i = 0; i < n; i += BLK)
        fx_render(&fx, snd + i, ol + i, or_ + i, n - i < BLK ? n - i : BLK);
}

static uint32_t peak_at(const float *x, uint32_t a, uint32_t b, float *v)
{
    uint32_t i, k = a;
    for (i = a; i < b; i++)
        if (fabsf(x[i]) > fabsf(x[k]))
            k = i;
    if (v)
        *v = x[k];
    return k;
}

static float peak(const float *x, uint32_t a, uint32_t b)
{
    float m = 0.0f;
    uint32_t i;
    for (i = a; i < b; i++)
        m = fmaxf(m, fabsf(x[i]));
    return m;
}

static double rt60_of(const float *l, const float *r, uint32_t start, uint32_t n)   /* Schroeder, -5 .. -25 dB */
{
    static double e[MAXN];
    double acc = 0.0, e0, t5 = -1, t25 = -1;
    uint32_t i;
    for (i = n; i-- > start;) {
        acc += (double)l[i] * l[i] + (double)r[i] * r[i];
        e[i] = acc;
    }
    e0 = e[start];
    for (i = start; i < n; i++) {
        double db = 10.0 * log10(e[i] / e0 + 1e-30);
        if (t5 < 0 && db <= -5.0)
            t5 = (double)(i - start);
        if (t25 < 0 && db <= -25.0) {
            t25 = (double)(i - start);
            break;
        }
    }
    return t5 < 0 || t25 < 0 ? -1.0 : 3.0 * (t25 - t5) / (double)COAST_FS;
}

static uint32_t rng = 12345u;
static float noise(void)
{
    rng = rng * 1664525u + 1013904223u;
    return (float)((int32_t)rng >> 8) * (1.0f / 8388608.0f);
}

int main(void)
{
    uint32_t i, n, k, T;
    float v, a, b;
    const float t250 = (float)(log(25.0) / log(100.0));   /* FREE 250 ms */

    /* the delay's time and gain: an impulse, FREE 250 ms (FB 0, TONE bright, the plate off) */
    setup(t250, 0, 120.0f, 0.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f);
    n = 44118u;
    memset(snd, 0, n * sizeof snd[0]);
    snd[1000] = 1.0f;
    run(n);
    T = (uint32_t)(0.25f * COAST_FS + 0.5f);
    k = peak_at(ol, 0, n, &v);
    printf("fx: an impulse back after %d samples (%u asked: the halfbands' %d late)\n", (int)k - 1000, T,
           (int)k - 1000 - (int)T);
    CHECK((int)k - 1000 - (int)T >= 0 && (int)k - 1000 - (int)T <= 44, "FREE 250 ms: back after %d samples, %u + at "
          "most 1 ms", (int)k - 1000, T);
    CHECK(fabsf(fx_delay_s(5.0f / 11.0f, 1, 120.0f, 0) - 0.25f) < 1e-6f, "SYNC 1/8 at 120 BPM: 250 ms");
    CHECK(!strcmp(fx_div_name(fx_div(5.0f / 11.0f)), "1/8") && !strcmp(fx_div_name(fx_div(7.0f / 11.0f)), "1/8D"),
          "division names");
    {
        int maxed;
        CHECK(fx_delay_s(1.0f, 1, 40.0f, &maxed) == 1.0f && maxed, "1/2 at 40 BPM: clamped to 1 s, MAX");
    }
    /* unity gain: 1 kHz at 1 V */
    setup(t250, 0, 120.0f, 0.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f);
    n = 44118u;
    for (i = 0; i < n; i++)
        snd[i] = sinf(2.0f * (float)M_PI * 1000.0f * (float)i / COAST_FS);
    run(n);
    a = peak(ol, n / 2, n);
    CHECK(fabs(20.0 * log10(a)) < 0.5, "1 kHz back at %.2f dB", 20.0 * log10(a));
    CHECK(peak(or_, n / 2, n) < 1e-3f, "FB 0: nothing on the right");

    /* ping-pong: L, then R one T later x FB, then L x FB^2 (a 20 ms burst at 1 kHz: each repeat's RMS) */
    setup(t250, 0, 120.0f, 0.5f / 0.95f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f);
    n = 44118u;
    memset(snd, 0, n * sizeof snd[0]);
    for (i = 0; i < 882u; i++)
        snd[100 + i] = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * (float)i / 882.0f)) *
                       sinf(2.0f * (float)M_PI * 1000.0f * (float)i / COAST_FS);
    run(n);
    {
        uint32_t lat = 39u, k1 = 100 + T + lat, k2 = k1 + T, k3 = k2 + T;
        double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
        for (i = 0; i < 882u; i++) {
            s0 += (double)snd[100 + i] * snd[100 + i];
            s1 += (double)ol[k1 + i] * ol[k1 + i];
            s2 += (double)or_[k2 + i] * or_[k2 + i];
            s3 += (double)ol[k3 + i] * ol[k3 + i];
        }
        s1 = sqrt(s1 / s0);
        s2 = sqrt(s2 / s0);
        s3 = sqrt(s3 / s0);
        CHECK(fabs(s1 - 1.0) < 0.05 && fabs(s2 / s1 - 0.5) < 0.03 && fabs(s3 / s1 - 0.25) < 0.03,
              "L x %.3f, then R x %.3f, then L x %.3f of it", s1, s2 / s1, s3 / s1);
        k = peak_at(or_, k2 - 200, k2 + 1082, 0);
        CHECK(abs((int)k - (int)(peak_at(ol, k1 - 200, k1 + 1082, 0) + T)) <= 2, "R exactly T after L");
    }

    /* FB at the top, either TONE: bounded, with a loud input all along and after it */
    for (k = 0; k < 2; k++) {
        setup(t250, 0, 120.0f, 1.0f, (float)k, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f);
        n = 44118u * 30u;
        for (i = 0; i < n; i++)
            snd[i] = i < n / 2 ? 8.0f * noise() : 0.0f;
        run(n);
        a = fmaxf(peak(ol, 0, n), peak(or_, 0, n));
        b = fmaxf(peak(ol, n - 44118u, n), peak(or_, n - 44118u, n));
        CHECK(a < 22.0f && b < peak(ol, n / 2, n / 2 + 44118u), "FB 95 %%, TONE %u: at most %.1f V, %.4f V at the end",
              k, (double)a, (double)b);
    }

    /* a time change glides: 300 Hz, 250 -> 400 ms */
    setup(t250, 0, 120.0f, 0.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f);
    n = 44118u * 3u;
    for (i = 0; i < n; i++)
        snd[i] = sinf(2.0f * (float)M_PI * 300.0f * (float)i / COAST_FS);
    memset(ol, 0, n * sizeof ol[0]);
    memset(or_, 0, n * sizeof or_[0]);
    {
        float p[FXP_N], step0 = 0.0f, step1 = 0.0f;
        memcpy(p, fx.tgt, sizeof p);
        for (i = 0; i < n; i += BLK) {
            if (i == 44118u)
                fx_set(&fx, p, 0.4f);
            fx_render(&fx, snd + i, ol + i, or_ + i, BLK);
        }
        for (i = 22059u; i < 44118u; i++)
            step0 = fmaxf(step0, fabsf(ol[i] - ol[i - 1]));
        for (i = 44118u; i < n; i++)
            step1 = fmaxf(step1, fabsf(ol[i] - ol[i - 1]));
        CHECK(step1 < 1.6f * step0, "the change glides: steps at most %.4f (%.4f steady)", (double)step1, (double)step0);
        CHECK(fabsf(fx.dlen - fx.dlen_tgt) < 1.0f, "and arrives");
    }

    /* the plate: stereo; RT60 rises with DECAY and matches fx_rt60; TONE damps */
    {
        double rt[3], c = 0, sl = 0, sr = 0;
        static const float DEC[3] = {0.2f, 0.5f, 0.8f};
        for (k = 0; k < 3; k++) {
            setup(0.5f, 0, 120.0f, 0.0f, 1.0f, 0.0f, DEC[k], 1.0f, 0.0f, 1.0f);
            n = (uint32_t)((fx_rt60(DEC[k]) * 1.2f + 0.5f) * COAST_FS);
            for (i = 0; i < n; i++)
                snd[i] = i < 2205u ? 3.0f * noise() : 0.0f;
            run(n);
            rt[k] = rt60_of(ol, or_, 2205u, n);
            printf("fx: DECAY %.1f: RT60 %.2f s measured, %.2f s said\n", (double)DEC[k], rt[k],
                   (double)fx_rt60(DEC[k]));
            CHECK(fabs(rt[k] / fx_rt60(DEC[k]) - 1.0) < 0.25, "RT60 at DECAY %.1f: %.2f s, not %.2f", (double)DEC[k],
                  rt[k], (double)fx_rt60(DEC[k]));
            if (k == 1) {
                for (i = 4410u; i < 44118u; i++) {
                    c += (double)ol[i] * or_[i];
                    sl += (double)ol[i] * ol[i];
                    sr += (double)or_[i] * or_[i];
                }
                c /= sqrt(sl * sr);
                CHECK(fabs(c) < 0.5, "stereo: L and R correlate %.2f", c);
            }
        }
        CHECK(rt[0] < rt[1] && rt[1] < rt[2], "RT60 rises with DECAY");
    }
    {
        double hf[2];
        for (k = 0; k < 2; k++) {
            double d = 0, e = 0;
            setup(0.5f, 0, 120.0f, 0.0f, 1.0f, 0.0f, 0.5f, (float)k, 0.0f, 1.0f);
            n = 44118u * 2u;
            memset(snd, 0, n * sizeof snd[0]);
            snd[10] = 5.0f;
            run(n);
            for (i = 22059u; i < n; i++) {
                d += (double)(ol[i] - ol[i - 1]) * (ol[i] - ol[i - 1]);
                e += (double)ol[i] * ol[i];
            }
            hf[k] = d / e;
        }
        CHECK(hf[0] < 0.5 * hf[1], "TONE damps: the highs' share %.4f dark, %.4f bright", hf[0], hf[1]);
    }
    /* DECAY at the top: bounded, with a loud input all along */
    setup(0.5f, 0, 120.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f);
    n = 44118u * 60u;
    for (i = 0; i < n; i++)
        snd[i] = 8.0f * noise();
    run(n);
    a = fmaxf(peak(ol, 0, n), peak(or_, 0, n));
    CHECK(a < 22.0f && peak(ol, n - 44118u, n) < 2.0f * peak(ol, n / 2, n / 2 + 44118u), "DECAY at the top: at most %.1f V",
          (double)a);

    /* idle: quiet once the tails are over (defaults) */
    {
        float p[FXP_N];
        fx_init(&fx, dmem, rmem);
        fx_defaults(p);
        fx_set(&fx, p, fx_delay_s(p[FXP_DTIME], 1, 120.0f, 0));
        n = 44118u * 30u;
        for (i = 0; i < n; i++)
            snd[i] = i < 22059u ? 5.0f * noise() : 0.0f;
        memset(ol, 0, n * sizeof ol[0]);
        memset(or_, 0, n * sizeof or_[0]);
        CHECK(fx_idle(&fx), "idle from the start");
        for (i = 0; i < 22272u; i += BLK)         /* the burst: no longer idle */
            fx_render(&fx, snd + i, ol + i, or_ + i, BLK);
        CHECK(!fx_idle(&fx), "not idle while sent to");
        for (; i < n && !fx_idle(&fx); i += BLK)
            fx_render(&fx, snd + i, ol + i, or_ + i, BLK);
        printf("fx: idle %.1f s after the send stopped (RT60 %.1f s)\n", (double)(i - 22059u) / COAST_FS,
               (double)fx_rt60(p[FXP_RDECAY]));
        CHECK(fx_idle(&fx) && i < n, "idle within %.0f s", (double)n / COAST_FS);
        CHECK(!fx_idle(&fx) || peak(ol, i - 44118u, i) < 5e-5f, "and quiet before it");
    }

    /* a block behind (fx_late, decision 43: the caller adds the returns 256 samples after their send): the delay's
     * repeats come 256 samples sooner, every one of them (FB 0.6: the third too), exactly, so they are on time once
     * added; the plate is the same as before, so a block late once added */
    {
        static float al[2u * 44118u], ar[2u * 44118u];
        uint32_t m = 2u * 44118u, bad = 0, j;
        int pass;
        for (pass = 0; pass < 2; pass++) {       /* the delay alone, then the plate alone (FROM DELAY on) */
            setup(t250, 0, 120.0f, 0.6f, 0.5f, pass ? 0.0f : 1.0f, 0.6f, 0.5f, 0.5f, pass ? 1.0f : 0.0f);
            for (i = 0; i < m; i++)
                snd[i] = i >= 1000u && i < 1882u ? 3.0f * noise() : 0.0f;
            run(m);
            memcpy(al, ol, m * sizeof al[0]);
            memcpy(ar, or_, m * sizeof ar[0]);
            setup(t250, 0, 120.0f, 0.6f, 0.5f, pass ? 0.0f : 1.0f, 0.6f, 0.5f, 0.5f, pass ? 1.0f : 0.0f);
            fx_late(&fx, 256u);
            run(m);
            for (j = 0; j + 256u < m; j++) {
                uint32_t t = pass ? j : j + 256u;   /* (the delay: 256 sooner; the plate: as it was) */
                if (ol[j] != al[t] || or_[j] != ar[t])
                    bad++;
            }
            CHECK(bad == 0 && peak(al, 0, m) > 0.1f, "a block behind: %s exactly (%u samples differ)",
                  pass ? "the plate as it was" : "the delay's repeats 256 samples sooner", bad);
            bad = 0;
        }
    }

    /* the host's cost: everything on, a loud send */
    {
        struct timespec t0, t1;
        double ms;
        setup(0.5f, 1, 120.0f, 0.9f, 0.5f, 1.0f, 0.9f, 0.5f, 0.5f, 1.0f);
        n = 44118u * 10u;
        for (i = 0; i < n; i++)
            snd[i] = 5.0f * noise();
        clock_gettime(CLOCK_MONOTONIC, &t0);
        run(n);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        ms = ((double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-6) / 10.0;
        printf("fx: host time per second of sound: %.2f ms (a 2X voice: about 4.2 ms, voice_test)\n", ms);
    }
    return done("fx");
}
