/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The four LFOs (app/lfo; DESIGN.md section 9, decision 29): FREE at 1 Hz makes 10 cycles in 10 s; CLOCK 1/4 at 120
 * BPM a 0.5 s period, phase 0 at the transport's start, still on the clock's beat after 60 s; QUAD 90 degrees apart at
 * their levels; PHASE's shifts; DIVIDE /2 and /3 rising every 2 and 3 master cycles, on the master's; the waves' values;
 * 0..5 V; the rate's ends. Built by test/run.sh */
#include "test.h"
#include "lfo.h"

#define BLK 256u
#define SEC 44118L

static lfo_t st;
static lfo_par_t par;
static clk_t clk;
static float tl[NLFO][SEC * 62];                /* each LFO's SIN, a sample each */

static void run(long n, int running)
{
    long pos;
    lfo_out_t o;
    clk_init(&clk, 120.0f);
    if (running)
        clk_start(&clk);
    lfo_init(&st);
    for (pos = 0; pos < n; pos += BLK) {
        uint32_t i, k;
        clk_block_begin(&clk, BLK);
        lfo_block(&st, &par, &clk, BLK, &o);
        for (k = 0; k < NLFO; k++)
            for (i = 0; i < BLK && pos + (long)i < n; i++)
                tl[k][pos + (long)i] = lfo_wave(&o.l[k], LW_SIN, (float)i);
        clk_block_end(&clk, BLK);
    }
}

static long rises(int k, long a, long b, long *first)   /* upward zero crossings of LFO k's SIN */
{
    long i, c = 0;
    *first = -1;
    for (i = a + 1; i < b; i++)
        if (tl[k][i - 1] < 0.0f && tl[k][i] >= 0.0f) {
            if (*first < 0)
                *first = i;
            c++;
        }
    return c;
}

static float rate_for_hz(float hz) { return (float)(log10(hz / 0.01) / 4.0); }

int main(void)
{
    long f, f2, c;
    lfo_one_t one;

    /* FREE at 1 Hz: 10 cycles in 10 s; the rate's ends */
    lfo_defaults(&par);
    CHECK(lfo_par_ok(&par), "the defaults make sense");
    par.f[LFP_RATE] = rate_for_hz(1.0f);
    run(SEC * 10, 1);
    c = rises(0, 0, SEC * 10, &f);
    CHECK(c == 10 || c == 9, "FREE 1 Hz: %ld cycles in 10 s", c);
    CHECK(fabsf(lfo_hz(0.0f) - 0.01f) < 1e-4f && fabsf(lfo_hz(1.0f) - 100.0f) < 0.5f, "0.01 .. 100 Hz: %.4f %.2f",
          (double)lfo_hz(0.0f), (double)lfo_hz(1.0f));

    /* CLOCK 1/4 at 120 BPM: 0.5 s, from 0 at the start, on the beat after 60 s */
    lfo_defaults(&par);
    par.sync[0] = 1;
    par.f[LFP_RATE] = 8.0f / 16.0f;             /* the 9th division: 1/4 */
    CHECK(lfo_sync_ticks(par.f[LFP_RATE]) == 96u && !strcmp(lfo_sync_name(par.f[LFP_RATE]), "1/4"), "CLOCK 1/4");
    run(SEC * 61, 1);
    CHECK(fabsf(tl[0][0]) < 0.05f && tl[0][200] > 0.0f, "from 0 at the start, rising: %.3f", (double)tl[0][0]);
    c = rises(0, SEC * 60 - 100, SEC * 61 - 100, &f);
    {
        double beat = (double)COAST_FS * 0.5, at = fmod((double)f, beat);   /* (the clock runs at the FM-1 rate) */
        CHECK(c == 2 && (at < 3.0 || beat - at < 3.0), "after 60 s: 2 cycles a second, on the beat (%.1f samples off)",
              at < beat / 2 ? at : at - beat);
    }

    /* QUAD: 90 degrees apart, at their levels */
    lfo_defaults(&par);
    par.mode = LFO_QUAD;
    par.f[LFP_RATE] = rate_for_hz(1.0f);
    par.f[LFP_LEVEL + 2] = 0.5f;
    run(SEC * 3, 1);
    rises(0, SEC, SEC * 3, &f);
    rises(1, f - SEC / 2, f + SEC, &f2);
    {
        long d = (f - f2 + SEC) % SEC;         /* 2 a quarter cycle ahead of 1 */
        CHECK(labs(d - SEC / 4) < 60, "QUAD: LFO 2 a quarter cycle on (%ld samples, %ld)", d, SEC / 4);
    }
    {
        float m = 0.0f;
        long i;
        for (i = SEC; i < SEC * 2; i++)
            m = fmaxf(m, tl[2][i]);
        CHECK(fabsf(m - 2.5f) < 0.05f, "QUAD: LFO 3 at its level (%.2f V)", (double)m);
    }

    /* PHASE: LFO 4 shifted by a tenth */
    lfo_defaults(&par);
    par.mode = LFO_PHASE;
    par.f[LFP_RATE] = rate_for_hz(1.0f);
    par.f[LFP_PHASE + 3] = 0.1f;
    run(SEC * 3, 1);
    rises(0, SEC, SEC * 3, &f);
    rises(3, f - SEC / 2, f + SEC, &f2);
    CHECK(labs((f - f2 + SEC) % SEC - SEC / 10) < 60, "PHASE: LFO 4 a tenth on (%ld)", (f - f2 + SEC) % SEC);

    /* DIVIDE: /2 and /3, starting on the master's cycles */
    lfo_defaults(&par);
    par.mode = LFO_DIVIDE;
    par.f[LFP_RATE] = rate_for_hz(2.0f);
    par.div[1] = 0;                             /* /2 */
    par.div[2] = 1;                             /* /3 */
    run(SEC * 13, 1);
    c = rises(1, SEC / 10, SEC * 12 + SEC / 10, &f);
    CHECK(c == 12, "DIVIDE /2 of 2 Hz: %ld cycles in 12 s", c);
    c = rises(2, SEC / 10, SEC * 12 + SEC / 10, &f2);
    CHECK(c == 8, "DIVIDE /3: %ld cycles in 12 s", c);
    {
        long m1;
        rises(0, f - 100, f + 100, &m1);
        CHECK(m1 >= 0 && labs(m1 - f) <= 2, "the /2 cycle starts on the master's (%ld, %ld)", f, m1);
        rises(0, f2 - 100, f2 + 100, &m1);
        CHECK(m1 >= 0 && labs(m1 - f2) <= 2, "the /3 cycle too (%ld, %ld)", f2, m1);
    }

    /* the waves at 0, 1/4, 1/2, 3/4; 0..5 V */
    one.inc = 0.0f;
    one.amp = 1.0f;
    one.uni = 0;
    {
        static const float PH[4] = {0.0f, 0.25f, 0.5f, 0.75f};
        static const float SIN[4] = {0, 5, 0, -5}, SQR[4] = {5, 5, -5, -5}, RAMP[4] = {-5, -2.5f, 0, 2.5f},
                           SAW[4] = {5, 2.5f, 0, -2.5f}, TRI[4] = {0, 5, 0, -5}, TRAP[4] = {0, 5, 0, -5};
        static const float *const ASG[LSH_N] = {RAMP, SAW, TRI, TRAP};
        int k, sh, ok = 1;
        for (k = 0; k < 4; k++) {
            one.ph0 = PH[k];
            one.shape = LSH_TRI;
            ok &= fabsf(lfo_wave(&one, LW_SIN, 0.0f) - SIN[k]) < 0.01f && fabsf(lfo_wave(&one, LW_SQR, 0.0f) - SQR[k]) < 0.01f;
            for (sh = 0; sh < (int)LSH_N; sh++) {
                one.shape = (uint8_t)sh;
                ok &= fabsf(lfo_wave(&one, LW_ASG, 0.0f) - ASG[sh][k]) < 0.01f;
            }
        }
        CHECK(ok, "SIN, SQR, RAMP, SAW, TRI, TRAP at 0, 1/4, 1/2, 3/4");
        one.ph0 = 0.125f;
        one.shape = LSH_TRAP;
        CHECK(fabsf(lfo_wave(&one, LW_ASG, 0.0f) - 5.0f) < 0.01f, "TRAP flat at the top from 1/8");
        one.uni = 1;
        one.ph0 = 0.75f;
        CHECK(fabsf(lfo_wave(&one, LW_SIN, 0.0f)) < 0.01f, "0..5 V: the bottom at 0 V");
        one.ph0 = 0.25f;
        CHECK(fabsf(lfo_wave(&one, LW_SIN, 0.0f) - 5.0f) < 0.01f, "and the top at 5 V");
    }
    par.mode = 9;
    CHECK(!lfo_par_ok(&par), "a bad mode refused");
    return done("lfo");
}
