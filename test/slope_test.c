/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Slope (app/dsp/slope.h, slope.c; manual p. 24, 33; slope-calibration.md):
 *   Off: rise and fall times follow the knobs; EOC is low exactly while falling; a trigger's rising edge starts the rise,
 *        is ignored while rising, and restarts the rise from where it is while falling; a held trigger fires once;
 *        Cycle loops; expo is faster than linear and bends the rise the other way from log.
 *   Lock: the period follows 1V/Oct within +-1 cent over C1..C6 at any skew and response; Fall's interval adds.
 *   Cal: within +-1 cent at the calibration point; with Fall moved, a constant offset across octaves that is what the
 *        screen shows (slope_cal_cents).
 * Built and run by test/run.sh */
#include "test.h"
#include "slope.h"

#define N (3L * 44118L)
static float y[N], e[N];

typedef struct {
    float rise, fall, resp, vtime;
    int track, cycle;
} set_t;

/* n samples; trig(i) the trigger input at sample i (a call a sample, as the voice's calls may be that short) */
static void run(slope_t *s, const set_t *p, long n, float (*trig)(long))
{
    long i;
    for (i = 0; i < n; i++) {
        float eoc;
        slope_control(s, p->rise, p->fall, p->resp, p->track, p->vtime);
        slope_gate(s, trig ? trig(i) : 0.0f, p->cycle || p->track != TRACK_OFF);
        y[i] = slope_tick(s, &eoc);
        e[i] = eoc;
    }
}

static float trig_once(long i) { return i >= 10 && i < 20 ? 8.0f : 0.0f; }
static float trig_held(long i) { return i >= 10 ? 8.0f : 0.0f; }
static long trig2_at;
static float trig_twice(long i) { return (i >= 10 && i < 20) || (i >= trig2_at && i < trig2_at + 10) ? 8.0f : 0.0f; }

static long first(const float *x, long from, long n, int (*pred)(float))
{
    long i;
    for (i = from; i < n; i++)
        if (pred(x[i]))
            return i;
    return -1;
}
static int is_low(float v) { return v < 1.0f; }
static int is_high(float v) { return v > 1.0f; }
static int is_zero(float v) { return v == 0.0f; }

static void fresh(slope_t *s)
{
    memset(s, 0, sizeof *s);
    shape_set(&s->sh, 0.0f);
}

int main(void)
{
    slope_t s;
    set_t p;
    float knob;
    int oct;

    /* Off: one shot, times against the knobs */
    for (knob = 0.3f; knob <= 0.71f; knob += 0.2f) {
        double tr = (double)slope_stage_time(knob), tf = (double)slope_stage_time(knob + 0.05f);
        long top, end;
        fresh(&s);
        p = (set_t){knob, knob + 0.05f, 0.0f, 0.0f, TRACK_OFF, 0};
        run(&s, &p, N, trig_once);
        top = first(e, 11, N, is_low);            /* EOC low: the fall begins */
        end = first(y, top, N, is_zero);
        CHECK(top > 0 && fabs((double)(top - 11) / (double)COAST_FS / tr - 1.0) < 0.01, "rise %.4f s, expected %.4f",
              (double)(top - 11) / (double)COAST_FS, tr);
        CHECK(end > 0 && fabs((double)(end - top) / (double)COAST_FS / tf - 1.0) < 0.01, "fall %.4f s, expected %.4f",
              (double)(end - top) / (double)COAST_FS, tf);
        CHECK(first(e, end, N, is_low) < 0, "EOC low after the fall ended");
        CHECK(peak_abs(y, N) > 7.9 && peak_abs(y, N) < 8.05, "peak %.3f V, expected 8", peak_abs(y, N));
    }

    /* a held trigger fires once; a trigger while rising is ignored */
    fresh(&s);
    p = (set_t){0.3f, 0.3f, 0.0f, 0.0f, TRACK_OFF, 0};
    run(&s, &p, N, trig_held);
    {
        long top = first(e, 11, N, is_low), end = first(y, top, N, is_zero);
        CHECK(end > 0 && first(y, end + 10, N, is_high) < 0, "a held trigger fired again");
    }
    fresh(&s);
    trig2_at = 100;                               /* (the rise takes 0.0044 s = 194 samples) */
    run(&s, &p, N, trig_twice);
    CHECK(fabs((double)(first(e, 11, N, is_low) - 11) / (double)COAST_FS / (double)slope_stage_time(0.3f) - 1.0) < 0.01,
          "a trigger during the rise changed it");
    /* a trigger while falling: the rise again from where it is, no jump */
    fresh(&s);
    trig2_at = 11 + (long)(slope_stage_time(0.3f) * COAST_FS * 1.5f);    /* half way down */
    run(&s, &p, N, trig_twice);
    {
        long i, jumps = 0;
        double before = y[trig2_at];
        for (i = trig2_at - 5; i < trig2_at + 5; i++)
            if (fabs((double)(y[i + 1] - y[i])) > 0.05)
                jumps++;
        CHECK(jumps == 0 && before > 3.0 && before < 5.0, "retrigger while falling: %ld jumps at %.2f V", jumps, before);
        CHECK(first(e, trig2_at + 2, N, is_low) - trig2_at < 200, "retrigger: the rise from half way is shorter");
    }

    /* Cycle: periodic, period = rise + fall; expo faster than linear; expo and log bend the rise opposite ways */
    {
        double lin, ex, want = (double)(slope_stage_time(0.2f) + slope_stage_time(0.25f));
        fresh(&s);
        p = (set_t){0.2f, 0.25f, 0.0f, 0.0f, TRACK_OFF, 1};
        run(&s, &p, N, 0);
        lin = freq_zc(y, N, 4.0);
        CHECK(fabs(1.0 / lin / want - 1.0) < 0.001, "cycling: period %.5f s, expected %.5f", 1.0 / lin, want);
        fresh(&s);
        p.resp = 1.0f;
        run(&s, &p, N, 0);
        ex = freq_zc(y, N, 4.0);
        CHECK(ex > lin * 1.2, "expo (%.2f Hz) should be faster than linear (%.2f Hz)", ex, lin);
    }
    {
        long tr = (long)(slope_stage_time(0.5f) * COAST_FS), mid = 11 + tr / 2;
        fresh(&s);
        p = (set_t){0.5f, 0.5f, 1.0f, 0.0f, TRACK_OFF, 0};
        p.rise = 0.5f;
        run(&s, &p, N, trig_once);
        mid = 11 + (first(e, 11, N, is_low) - 11) / 2;
        CHECK(y[mid] < 3.0f, "expo rise at half time %.2f V: should be below the middle", (double)y[mid]);
        fresh(&s);
        p.resp = -1.0f;
        run(&s, &p, N, trig_once);
        mid = 11 + (first(e, 11, N, is_low) - 11) / 2;
        CHECK(y[mid] > 5.0f, "log rise at half time %.2f V: should be above the middle", (double)y[mid]);
    }

    /* Lock: the period follows the note at any skew and response */
    double lock_worst = 0.0, cal_worst = 0.0;
    for (oct = -2; oct <= 3; oct++) {
        static const float SKEW[] = {0.02f, 0.5f, 0.97f}, RESP[] = {-1.0f, 0.0f, 1.0f};
        int a, b;
        for (a = 0; a < 3; a++)
            for (b = 0; b < 3; b++) {
                double c;
                fresh(&s);
                p = (set_t){SKEW[a], 0.5f, RESP[b], (float)oct, TRACK_LOCK, 1};
                run(&s, &p, N, 0);
                c = cents(freq_zc(y, N, 4.0), note_hz((double)oct));
                if (fabs(c) > lock_worst)
                    lock_worst = fabs(c);
                CHECK(fabs(c) < 1.0, "Lock C%d skew %.2f resp %+.0f: %.3f cents off", oct + 3, (double)SKEW[a],
                      (double)RESP[b], c);
                CHECK(peak_abs(y, N) < 8.6, "Lock C%d skew %.2f: peak %.2f V", oct + 3, (double)SKEW[a], peak_abs(y, N));
            }
    }
    {
        double c;
        fresh(&s);
        p = (set_t){0.5f, (7.0f + 24.0f) / 48.0f, 0.0f, 0.0f, TRACK_LOCK, 1};
        CHECK(slope_lock_interval(p.fall) == 7, "Fall %.3f gives interval %d", (double)p.fall, slope_lock_interval(p.fall));
        run(&s, &p, N, 0);
        c = cents(freq_zc(y, N, 4.0), note_hz(0.0));
        CHECK(fabs(c - 700.0) < 1.0, "Lock interval +7: %.3f cents", c);
    }

    /* Cal: exact at the calibration point; away from it a constant offset, as shown */
    for (oct = -2; oct <= 3; oct++) {
        double c, shown, off[2];
        int k;
        fresh(&s);
        p = (set_t){0.0f, SLOPE_CAL_FALL, 0.0f, (float)oct, TRACK_CAL, 1};
        run(&s, &p, N, 0);
        c = cents(freq_zc(y, N, 4.0), note_hz((double)oct));
        if (fabs(c) > cal_worst)
            cal_worst = fabs(c);
        CHECK(fabs(c) < 1.0, "Cal C%d at the calibration point: %.3f cents off", oct + 3, c);
        for (k = 0; k < 2; k++) {
            fresh(&s);
            p.fall = k ? 0.6f : 0.45f;
            run(&s, &p, N, 0);
            off[k] = cents(freq_zc(y, N, 4.0), note_hz((double)oct));
            shown = (double)slope_cal_cents(0.0f, p.fall, 0.0f);
            CHECK(fabs(off[k] - shown) < 1.0, "Cal C%d Fall %.2f: %.2f cents, the screen says %.2f", oct + 3,
                  (double)p.fall, off[k], shown);
        }
        p.fall = SLOPE_CAL_FALL;
    }
    printf("slope: worst tracking C1..C6: Lock %.4f cents, Cal %.4f cents; Cal at Fall 0.6 shows %+.1f cents\n",
           lock_worst, cal_worst, (double)slope_cal_cents(0.0f, 0.6f, 0.0f));
    return done("slope");
}
