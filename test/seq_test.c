/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The sequencer's engine (app/seq): scales quantise to the nearest note and step through their degrees; the clock keeps
 * its tempo to a sample and follows MIDI clock (tempo, start, stop, continue, song position); lanes go in each
 * direction, keep their divisions' timing exactly and stay aligned with each other, and play gate lengths, ties,
 * ratchets, probability, swing and MOD as DESIGN.md section 6 defines them; a scene switch (decision 33) restarts a
 * lane at its tick, or at its wrap, or takes it from its next step where it is. Built and run by test/run.sh */
#include "test.h"
#include "scale.h"
#include "clock.h"
#include "lane.h"
#include "midich.h"

#define BLK 256u
#define N (44118L * 12L)
static float gate_tl[N], cv_tl[N], mod_tl[N];
static long wraps;

/* the lane for n samples from the transport's start at bpm; its outputs a sample each */
static void run_lane(const lane_t *l, float bpm, long n)
{
    clk_t c;
    lane_run_t r;
    lane_change_t ch[32];
    float g = 0.0f, cv = 0.0f, md = 0.0f;
    long pos;
    clk_init(&c, bpm);
    lane_run_init(&r, 7u);
    clk_start(&c);
    wraps = 0;
    for (pos = 0; pos < n; pos += BLK) {
        uint32_t k, cnt, i, at = 0;
        clk_block_begin(&c, BLK);
        cnt = lane_block(l, &r, &c, BLK, SC_CHROMATIC, 0, ch, 32);
        for (i = 0; i < BLK && pos + (long)i < n; i++) {
            for (k = at; k < cnt && ch[k].off == i; k++) {
                g = ch[k].o.gate;
                cv = ch[k].o.cv;
                md = ch[k].o.mod;
                wraps += ch[k].o.wrap;
                at = k + 1;
            }
            gate_tl[pos + (long)i] = g;
            cv_tl[pos + (long)i] = cv;
            mod_tl[pos + (long)i] = md;
        }
        clk_block_end(&c, BLK);
    }
}

/* the samples where the gate rises, up to max */
static long rises(long n, long *at, long max)
{
    long i, k = 0;
    for (i = 1; i < n && k < max; i++)
        if (gate_tl[i] > 1.0f && gate_tl[i - 1] < 1.0f)
            at[k++] = i;
    if (gate_tl[0] > 1.0f && k < max) {         /* (one at the very start) */
        memmove(at + 1, at, sizeof(long) * (size_t)(k < max ? k : max - 1));
        at[0] = 0;
        k++;
    }
    return k;
}

static void lane_notes(lane_t *l, int n)       /* steps 0..n-1 gated, note = 48 + index */
{
    int i;
    lane_default(l);
    l->length = (uint8_t)n;
    for (i = 0; i < (int)LANE_STEPS; i++) {
        l->step[i].note = (uint8_t)(48 + i);
        l->step[i].flags = STEP_GATE;
    }
}

static int step_of(long at) { return (int)lround((double)cv_tl[at] * 12.0); }   /* the step index from its CV */

/* lane a for n samples from the start at 120 BPM, switching to b as sw says (armed from sample arm on): the timeline
 * as run_lane's; the tick it switched at (sw->tick), 0xFFFFFFFF none. sw_b: run as a B lane (empty_c3) */
static uint8_t sw_b;
static uint32_t run_sw(const lane_t *a, const lane_t *b, lane_sw_t sw, long n, long arm)
{
    clk_t c;
    lane_run_t r;
    lane_change_t ch[32];
    const lane_t *l = a;
    float g = 0.0f, cv = 0.0f, md = 0.0f;
    long pos;
    uint32_t at_tick = 0xFFFFFFFFu;
    int gs = SC_CHROMATIC, gr = 0;              /* (the global scale: the switch's from there on) */
    clk_init(&c, 120.0f);
    lane_run_init(&r, 7u);
    r.empty_c3 = sw_b;
    clk_start(&c);
    sw.next = b;
    sw.done = 0;
    for (pos = 0; pos < n; pos += BLK) {
        uint32_t k, cnt, i, at = 0;
        clk_block_begin(&c, BLK);
        cnt = lane_block_sw(l, &r, &c, BLK, gs, gr, ch, 32, at_tick == 0xFFFFFFFFu && pos >= arm ? &sw : 0);
        if (at_tick == 0xFFFFFFFFu && sw.done) {
            at_tick = sw.tick;
            l = b;
            gs = sw.gscale;
            gr = sw.groot;
        }
        for (i = 0; i < BLK && pos + (long)i < n; i++) {
            for (k = at; k < cnt && ch[k].off == i; k++) {
                g = ch[k].o.gate;
                cv = ch[k].o.cv;
                md = ch[k].o.mod;
                at = k + 1;
            }
            gate_tl[pos + (long)i] = g;
            cv_tl[pos + (long)i] = cv;
            mod_tl[pos + (long)i] = md;
        }
        clk_block_end(&c, BLK);
    }
    return at_tick;
}
static long tick_at(uint32_t t) { return (long)ceil((double)t * COAST_FS * 60.0 / (120.0 * PPQN)); }   /* its sample */
static long rise_after(long from)              /* the first rise at or after sample from, -1 none */
{
    long i;
    for (i = from > 0 ? from : 1; i < N; i++)
        if (gate_tl[i] > 1.0f && gate_tl[i - 1] < 1.0f)
            return i;
    return -1;
}

int main(void)
{
    static long at[4096];
    lane_t l;
    long i, k;
    double step = 60.0 / 120.0 / 4.0 * (double)COAST_FS;   /* a 16th at 120 BPM, in samples */

    /* scales */
    {
        int sc, n, bad = 0;
        for (sc = 0; sc < SC_N; sc++)
            for (n = 24; n < 100; n++) {
                int q = scale_quantize(n, sc, 2), d;
                if (!scale_has(sc, 2, q))
                    bad++;
                for (d = 0; d < abs(q - n); d++)        /* nothing in the scale nearer */
                    if (scale_has(sc, 2, n - d) || scale_has(sc, 2, n + d))
                        bad++;
            }
        CHECK(bad == 0, "quantising: %d notes not the nearest in the scale", bad);
        CHECK(scale_quantize(49, SC_MAJOR, 0) == 48, "C# in C major: a tie goes down (got %d)", scale_quantize(49, SC_MAJOR, 0));
        CHECK(scale_step(48, SC_MAJOR, 0, 7) == 60 && scale_step(48, SC_MAJOR, 0, -7) == 36, "7 degrees of C major");
        CHECK(scale_step(48, SC_PENTA_MINOR, 0, 5) == 60, "5 degrees of a pentatonic");
        CHECK(scale_step(48, SC_CHROMATIC, 0, 3) == 51, "chromatic: semitones");
    }

    /* the clock: 120 BPM for 60 s, to a sample */
    {
        clk_t c;
        long b;
        double want, have;
        clk_init(&c, 120.0f);
        clk_start(&c);
        for (b = 0; b < 44118L * 60 / (long)BLK; b++) {
            clk_block_begin(&c, BLK);
            clk_block_end(&c, BLK);
        }
        want = (double)b * BLK * 120.0 * PPQN / 60.0 / (double)COAST_FS;
        have = (double)c.tick + (double)c.frac;
        CHECK(fabs(have - want) < (double)c.tps, "after 60 s: %.4f ticks, expected %.4f", have, want);
    }

    /* MIDI clock in: 126 BPM with arrivals 0.7 ms either way; the tempo within 0.5 % after two beats; it follows */
    {
        clk_t c;
        double per = 60.0 / 126.0 / 24.0 * (double)COAST_FS, next = 1000.0;
        long b, sent = 0, jit = 12345;
        clk_init(&c, 120.0f);
        c.source = CLK_MIDI;
        clk_midi(&c, 0xFA, 0, 0);
        for (b = 0; b < 2000; b++) {
            while (next < (double)c.sample) {
                jit = (jit * 1103515245 + 12345) & 0x7FFFFFFF;
                clk_midi(&c, 0xF8, 0, (uint32_t)(next + (double)(jit % 61 - 30)));
                sent++;
                next += per;
                if (sent == 48)
                    CHECK(fabs(clk_bpm_now(&c) / 126.0 - 1.0) < 0.005, "MIDI clock: %.2f BPM after two beats",
                          (double)clk_bpm_now(&c));
            }
            clk_block_begin(&c, BLK);
            clk_block_end(&c, BLK);
        }
        CHECK(labs((long)c.tick - sent * 4) <= 4, "MIDI clock: at tick %u after %ld MIDI ticks", c.tick, sent);
        clk_midi(&c, 0xFC, 0, c.sample);
        k = (long)c.tick;
        for (b = 0; b < 100; b++) {
            clk_block_begin(&c, BLK);
            clk_block_end(&c, BLK);
        }
        CHECK((long)c.tick == k && !c.running, "MIDI stop: the clock moved on");
        clk_midi(&c, 0xF2, 32, c.sample);       /* song position: bar 3 (32 16ths) */
        CHECK(c.tick == 32u * TICKS_16TH, "song position 32: tick %u", c.tick);
        clk_midi(&c, 0xFB, 0, c.sample);
        CHECK(c.running, "MIDI continue: still stopped");
    }

    /* forward from the first step, wrapping past 64; a gate a step, on time to the sample */
    lane_notes(&l, 4);
    l.first = 62;
    run_lane(&l, 120.0f, (long)(step * 9.5));
    k = rises((long)(step * 9.5), at, 16);
    CHECK(k == 10, "forward: %ld gates in 10 steps", k);
    for (i = 0; i < k; i++) {
        static const int WANT[4] = {62, 63, 0, 1};
        CHECK(step_of(at[i]) == WANT[i % 4], "forward step %ld: index %d, expected %d", i, step_of(at[i]), WANT[i % 4]);
        CHECK(labs(at[i] - (long)ceil((double)i * step)) <= 1, "step %ld at %ld, expected %.1f", i, at[i], (double)i * step);
    }
    CHECK(wraps == 3, "forward: %ld wraps in 10 steps of 4", wraps);
    /* reverse, ping-pong */
    l.first = 0;
    l.dir = DIR_REV;
    run_lane(&l, 120.0f, (long)(step * 7.5));
    k = rises((long)(step * 7.5), at, 16);
    for (i = 0; i < k; i++)
        CHECK(step_of(at[i]) == 3 - (int)(i % 4), "reverse step %ld: %d", i, step_of(at[i]));
    l.dir = DIR_PINGPONG;
    run_lane(&l, 120.0f, (long)(step * 12.5));
    k = rises((long)(step * 12.5), at, 16);
    for (i = 0; i < k; i++) {
        static const int WANT[6] = {0, 1, 2, 3, 2, 1};
        CHECK(step_of(at[i]) == WANT[i % 6], "ping-pong step %ld: %d, expected %d", i, step_of(at[i]), WANT[i % 6]);
    }
    /* random stays in the lane; drunk moves one step (or bounces) */
    l.dir = DIR_RANDOM;
    l.length = 5;
    run_lane(&l, 120.0f, N);
    k = rises(N, at, 4096);
    for (i = 0; i < k; i++)
        CHECK(step_of(at[i]) >= 0 && step_of(at[i]) < 5, "random: step %d outside the lane", step_of(at[i]));
    l.dir = DIR_DRUNK;
    run_lane(&l, 120.0f, N);
    k = rises(N, at, 4096);
    for (i = 1; i < k; i++)
        CHECK(abs(step_of(at[i]) - step_of(at[i - 1])) == 1, "drunk: %d then %d", step_of(at[i - 1]), step_of(at[i]));

    /* divisions: /2 takes exactly twice x1's time; 8T against x1 still meets at every bar after 1000 bars */
    lane_notes(&l, 16);
    l.div = DIV_D2;
    run_lane(&l, 120.0f, (long)(step * 2 * 8.5));
    k = rises((long)(step * 2 * 8.5), at, 16);
    CHECK(k == 9 && labs(at[8] - (long)ceil(16.0 * step)) <= 1, "/2: the 9th gate at %ld, expected %.1f", at[8], 16.0 * step);
    {
        clk_t c;
        lane_t a, b;
        lane_run_t ra, rb;
        lane_change_t ch[32];
        long blk, last_a = -1, last_b = -1, bar = (long)(4.0 * 4.0 * step);
        double end = 1000.0 * 4.0 * 4.0 * step;
        lane_notes(&a, 16);
        lane_notes(&b, 12);
        b.div = DIV_8T;                          /* 12 of 8T = a bar, as 16 of x1 */
        clk_init(&c, 120.0f);
        lane_run_init(&ra, 1u);
        lane_run_init(&rb, 2u);
        clk_start(&c);
        for (blk = 0; (double)(blk * (long)BLK) < end + (double)bar; blk++) {
            uint32_t n, j;
            clk_block_begin(&c, BLK);
            n = lane_block(&a, &ra, &c, BLK, 0, 0, ch, 32);
            for (j = 0; j < n; j++)
                if (ch[j].o.wrap)
                    last_a = blk * (long)BLK + ch[j].off;
            n = lane_block(&b, &rb, &c, BLK, 0, 0, ch, 32);
            for (j = 0; j < n; j++)
                if (ch[j].o.wrap)
                    last_b = blk * (long)BLK + ch[j].off;
            clk_block_end(&c, BLK);
        }
        CHECK(last_a == last_b && last_a > (long)end - bar, "after 1000 bars x1 starts its cycle at %ld, 8T at %ld",
              last_a, last_b);
    }

    /* gate length 30 %; a tie holds the gate into the next step (no drop); ratchet 3 */
    lane_notes(&l, 4);
    l.step[0].len = 30;
    l.step[1].flags = STEP_GATE | STEP_TIE;
    l.step[2].ratchet = 3;
    run_lane(&l, 120.0f, (long)(step * 4));
    {
        long hi = 0, drop = 0;
        for (i = 0; i < (long)step; i++)
            hi += gate_tl[i] > 1.0f;
        CHECK(fabs((double)hi / step - 0.3) < 0.01, "length 30 %%: high %.3f of the step", (double)hi / step);
        for (i = (long)(step * 1.1); i < (long)(step * 2.05); i++)
            drop += gate_tl[i] < 1.0f;
        CHECK(drop == 0, "a tie into step 3: the gate dropped for %ld samples", drop);
        k = rises((long)(step * 4), at, 16);
        CHECK(k == 5, "ratchet 3 in the third step: %ld gates in all (expected 1 + 1 + 3)", k);
        if (k == 5)
            CHECK(labs(at[3] - at[2] - (long)(step / 3.0)) <= 1 && labs(at[4] - at[3] - (long)(step / 3.0)) <= 1,
                  "ratchet parts %ld, %ld apart, expected %.1f", at[3] - at[2], at[4] - at[3], step / 3.0);
    }

    /* probability 0, 100, 50 (800 steps: 64ths at 300 BPM) */
    lane_notes(&l, 1);
    l.div = DIV_X4;
    for (k = 0; k <= 100; k += 50) {
        long n = (long)(60.0 / 300.0 / 16.0 * (double)COAST_FS * 800.0) - 100, g;
        l.step[0].prob = (uint8_t)k;
        CHECK(n <= N, "(the test's own arrays: %ld samples)", n);
        run_lane(&l, 300.0f, n);
        g = rises(n, at, 4096);
        if (k == 0)
            CHECK(g == 0, "probability 0: %ld gates", g);
        else if (k == 100)
            CHECK(g == 800, "probability 100: %ld gates of 800", g);
        else
            CHECK(g > 340 && g < 460, "probability 50: %ld gates of 800", g);
    }

    /* swing 75 %: every second step half a step late; MOD */
    lane_notes(&l, 4);
    l.swing = 75;
    l.step[1].mod = 50;
    run_lane(&l, 120.0f, (long)(step * 4));
    k = rises((long)(step * 4), at, 16);
    CHECK(k == 4 && labs(at[1] - (long)(1.5 * step)) <= 1 && labs(at[2] - (long)(2.0 * step)) <= 1,
          "swing 75: steps at %ld and %ld, expected %.0f and %.0f", at[1], at[2], 1.5 * step, 2.0 * step);
    CHECK(fabs((double)mod_tl[at[1] + 10] - 4.0) < 1e-4, "MOD 50 %%: %.3f V", (double)mod_tl[at[1] + 10]);
    /* OFFSET: every step later by its note value (at /2, a 1/8 step: 1/16 = 24 ticks = 125 ms at 120 BPM), its pitch
     * with it; nothing lost or doubled; DIVISION's shorter step shortens it */
    {
        static long base[64], late[64];
        static int base_step[64];
        long nb, nl, i2, d = lround(0.125 * COAST_FS);
        int same = 1, k;
        lane_t l;
        lane_notes(&l, 8);
        l.div = DIV_D2;
        run_lane(&l, 120.0f, 44118L * 4L);
        nb = rises(44118L * 4L, base, 64);
        for (i2 = 0; i2 < nb; i2++)             /* (the timeline is the next run's after it) */
            base_step[i2] = step_of(base[i2] + 10);
        l.offset = 5;                           /* 1/16 */
        CHECK(lane_offset_ticks(&l) == 24u && !strcmp(lane_offset_name(l.offset), "1/16"), "OFFSET 1/16: 24 ticks");
        run_lane(&l, 120.0f, 44118L * 4L);
        nl = rises(44118L * 4L, late, 64);
        for (i2 = 0; i2 < nl && i2 < nb; i2++)
            same &= labs(late[i2] - base[i2] - d) <= 1 && step_of(late[i2] + 10) == base_step[i2];
        CHECK(same && (nl == nb || nl == nb - 1), "every gate %ld samples later, its note with it (%ld and %ld gates)", d,
              nb, nl);
        CHECK(lane_offset_max(DIV_D2) == 7u && lane_offset_max(DIV_X1) == 4u && lane_offset_max(DIV_X4) == 0u,
              "shorter than a step: up to 1/16D at /2, 1/16T at x1, none at x4");
        l.div = DIV_X1;
        CHECK(lane_offset_ticks(&l) == 16u, "a shorter step: OFFSET shortened to 1/16T (%u)", lane_offset_ticks(&l));
        /* DUPLICATE: 8 steps from FIRST 60 copied after themselves (past 64, round to the start) */
        lane_notes(&l, 8);
        l.first = 60;
        for (k = 0; k < 8; k++)
            l.step[(60 + k) % LANE_STEPS].note = (uint8_t)(30 + k);
        CHECK(lane_duplicate(&l) && l.length == 16, "duplicated: 16 steps");
        same = 1;
        for (k = 0; k < 8; k++)
            same &= l.step[(60 + 8 + k) % LANE_STEPS].note == 30 + k;
        CHECK(same, "the copy follows the steps played, round past 64");
        l.length = 40;
        CHECK(!lane_duplicate(&l) && l.length == 40, "past 64 steps: refused, nothing changed");
    }

    /* a scene switch (lane_block_sw, decision 33): a 5-step lane in 16ths switching to an 8-step one (its notes 20
     * up). Restart at the bar (tick 384): its first step right there, where the old lane would be at its second;
     * STEP: from the next step after tick 50 (72), where it is (the old one's third becomes the new one's fourth);
     * at its wrap (lane 1A, SW_1AEND): when it would start its cycle again (tick 120); a restart off its grid with a
     * note held across it: the gate down there and up again a gap later, the new lane's note */
    {
        lane_t a, b;
        lane_sw_t sw;
        uint32_t t;
        long r0, s0;
        int k;
        lane_notes(&a, 5);
        lane_notes(&b, 8);
        for (k = 0; k < (int)LANE_STEPS; k++)
            b.step[k].note = (uint8_t)(68 + k);
        memset(&sw, 0, sizeof sw);
        sw.restart = 1;
        sw.at = 384;
        t = run_sw(&a, &b, sw, 44118L * 4L, 0);
        s0 = tick_at(384);
        r0 = rise_after(s0 - 2);
        CHECK(t == 384 && labs(r0 - s0) <= 1 && step_of(r0 + 10) == 20 && step_of(s0 - 300) == 0,
              "restart at the bar: the new lane's first step at tick 384 (rise %ld, the tick's sample %ld; step %d, "
              "before it %d)", r0, s0, step_of(r0 + 10), step_of(s0 - 300));
        CHECK(step_of(tick_at(384 + 24) + 10) == 21 && step_of(tick_at(384 + 24 * 8) + 10) == 20,
              "then its second step, and round its 8 (%d, %d)", step_of(tick_at(384 + 24) + 10),
              step_of(tick_at(384 + 24 * 8) + 10));
        sw.restart = 0;
        sw.at = 50;
        t = run_sw(&a, &b, sw, 44118L, 0);
        CHECK(t == 72 && step_of(tick_at(72) + 10) == 23 && step_of(tick_at(48) + 10) == 2,
              "STEP: at the next step (tick %u), where it is: the new lane's 4th (%d), after the old one's 3rd", t,
              step_of(tick_at(72) + 10));
        lane_notes(&a, 3);
        sw.restart = 1;
        sw.at = LANE_SW_WRAP;
        t = run_sw(&a, &b, sw, 44118L, tick_at(10));
        CHECK(t == 72 && step_of(tick_at(72) + 10) == 20 && step_of(tick_at(48) + 10) == 2,
              "at its wrap: the old lane's 3 steps, then the new one from its first at tick %u", t);
        lane_notes(&a, 5);
        a.div = DIV_D2;                         /* (48 ticks a step, its gates the whole step) */
        for (k = 0; k < 5; k++)
            a.step[k].len = 100;
        sw.at = 120;
        t = run_sw(&a, &b, sw, 44118L, 0);
        s0 = tick_at(120);
        r0 = rise_after(s0 - 2);
        CHECK(t == 120 && gate_tl[s0 + 2] < 1.0f && r0 > s0 && r0 - s0 < 200 && step_of(r0 + 10) == 20,
              "a restart off the grid, a note held across it: the gate down at tick 120, up again %ld samples later "
              "with the new lane's note", r0 - s0);

        /* a project asked for while playing (decision 39): its global scale from the switch on, the old one's before
         * it (C major: the new lane's G#4 to G or A; the old lane's C#3 chromatic, kept) */
        lane_notes(&a, 5);
        memset(&sw, 0, sizeof sw);
        sw.restart = 1;
        sw.at = 384;
        sw.gscale = SC_MAJOR;
        t = run_sw(&a, &b, sw, 44118L * 4L, 0);
        r0 = rise_after(tick_at(384) - 2);
        CHECK(t == 384 && (step_of(r0 + 10) == 19 || step_of(r0 + 10) == 21) && step_of(tick_at(408) + 10) == 21 &&
                  step_of(tick_at(24) + 10) == 1,
              "the switch's scale from the switch on: G#4 quantised to %d, A4 %d; before it, C#3 chromatic %d",
              step_of(r0 + 10), step_of(tick_at(408) + 10), step_of(tick_at(24) + 10));
    }

    /* an empty B lane is at C3 (empty_c3, decision 10: FOLLOW A's unison), whatever it played before: a lane ending on
     * F4 (MOD 50 %) switching at the bar into an empty one (no gate; or gates with no chance; or past its LENGTH):
     * CV and MOD 0 V from the switch; an A lane (no empty_c3) keeps F4; STEP: from the next step; a lane with a step
     * that can play keeps its last CV until it plays; stopped: at once */
    {
        lane_t a, b;
        lane_sw_t sw;
        long s0;
        int k;
        lane_notes(&a, 4);
        for (k = 0; k < 4; k++) {
            a.step[k].note = 65;
            a.step[k].mod = 50;
        }
        lane_default(&b);
        CHECK(lane_empty(&b), "a new lane is empty");
        memset(&sw, 0, sizeof sw);
        sw.restart = 1;
        sw.at = 384;
        sw_b = 1;
        run_sw(&a, &b, sw, 44118L * 3L, 0);
        s0 = tick_at(384);
        CHECK(fabsf(cv_tl[s0 - 300] - 17.0f / 12.0f) < 1e-4f && fabsf(mod_tl[s0 - 300] - 4.0f) < 1e-3f &&
              cv_tl[s0 + 1] == 0.0f && mod_tl[s0 + 1] == 0.0f && cv_tl[s0 + 20000] == 0.0f,
              "a B lane into an empty scene lane: F4 (%.3f V, MOD %.2f V), then C3 from the switch (%.3f V, MOD "
              "%.2f V)", (double)cv_tl[s0 - 300], (double)mod_tl[s0 - 300], (double)cv_tl[s0 + 1],
              (double)mod_tl[s0 + 1]);
        sw_b = 0;
        run_sw(&a, &b, sw, 44118L * 3L, 0);
        CHECK(fabsf(cv_tl[s0 + 20000] - 17.0f / 12.0f) < 1e-4f, "an A lane keeps its last note (%.3f V)",
              (double)cv_tl[s0 + 20000]);
        sw_b = 1;
        b.step[3].flags = STEP_GATE;
        b.step[3].prob = 0;
        b.step[20].flags = STEP_GATE;
        b.step[20].note = 72;
        CHECK(lane_empty(&b), "a gate with no chance, or past LENGTH, never plays: still empty");
        run_sw(&a, &b, sw, 44118L * 3L, 0);
        CHECK(cv_tl[s0 + 1] == 0.0f, "so at C3 too (%.3f V)", (double)cv_tl[s0 + 1]);
        sw.restart = 0;
        sw.at = 50;
        run_sw(&a, &b, sw, 44118L, 0);
        CHECK(fabsf(cv_tl[tick_at(48) + 10] - 17.0f / 12.0f) < 1e-4f && cv_tl[tick_at(72) + 1] == 0.0f,
              "STEP: F4 until the next step (tick 72), C3 from it (%.3f V)", (double)cv_tl[tick_at(72) + 1]);
        b.step[5].flags = STEP_GATE;
        b.step[5].note = 60;
        sw.restart = 1;
        sw.at = 384;
        run_sw(&a, &b, sw, 44118L * 3L, 0);
        CHECK(!lane_empty(&b) && fabsf(cv_tl[s0 + 1] - 17.0f / 12.0f) < 1e-4f &&
              fabsf(cv_tl[tick_at(384 + 5 * 24) + 10] - 1.0f) < 1e-4f,
              "a lane with a step that plays keeps F4 until it plays (C4 at its 6th step: %.3f V)",
              (double)cv_tl[tick_at(384 + 5 * 24) + 10]);
        {
            clk_t c;
            lane_run_t r;
            lane_change_t ch[8];
            uint32_t cnt;
            clk_init(&c, 120.0f);
            lane_run_init(&r, 7u);
            r.empty_c3 = 1;
            r.o.cv = 17.0f / 12.0f;
            r.o.mod = 4.0f;
            lane_default(&b);
            clk_block_begin(&c, BLK);
            cnt = lane_block(&b, &r, &c, BLK, SC_CHROMATIC, 0, ch, 8);
            CHECK(!c.running && cnt == 1 && ch[0].off == 0 && ch[0].o.cv == 0.0f && ch[0].o.mod == 0.0f &&
                  ch[0].o.gate == 0.0f, "stopped: an empty B lane to C3 at once (%u changes)", cnt);
            cnt = lane_block(&b, &r, &c, BLK, SC_CHROMATIC, 0, ch, 8);
            CHECK(cnt == 0, "and once (%u changes)", cnt);
        }
        sw_b = 0;
    }

    /* the voices' MIDI channels (decision 49): lane B on the next, none past 16 or OFF; the old defaults moved once */
    CHECK(midi_b_ch(0) == 1u && midi_b_ch(14) == 15u && midi_b_ch(15) == MIDI_OFF && midi_b_ch(MIDI_OFF) == MIDI_OFF,
          "lane B's channel");
    {
        uint8_t ch[4] = {0, 1, 2, 3}, flag = 0;
        CHECK(midi_ch_upgrade(ch, &flag) && ch[0] == 0u && ch[1] == 2u && ch[2] == 4u && ch[3] == 6u && flag == 1u,
              "the old defaults: 1, 3, 5, 7");
        ch[1] = 1u;
        ch[2] = 2u;
        ch[3] = 3u;
        CHECK(!midi_ch_upgrade(ch, &flag) && ch[1] == 1u && ch[3] == 3u, "set by hand since: kept");
        flag = 0;
        ch[0] = 9u;
        CHECK(!midi_ch_upgrade(ch, &flag) && ch[0] == 9u && ch[1] == 1u && flag == 1u, "other channels: kept");
    }
    return done("seq");
}
