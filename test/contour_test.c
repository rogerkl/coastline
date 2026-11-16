/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Contour (app/dsp/contour.h, contour.c; manual p. 27-28, 33; a 0-Coast measured: tune.h): the Onset reaches 8 V in
 * its time; Decay falls to Sustain, which holds while the gate is high; the gate gone, it falls on to 0 V at the same
 * rate; Sustain 0 is an AD whatever the gate's length; Sustain at full holds 9.1 V, above the top, climbing on after the
 * Onset; EON high from the end of the Onset until back at 0 V; the Decay input +1 V halves the time; the measured laws
 * (times, Sustain's levels); Vari-Response at full: the time x(1 - e^-B)/B and the fall's curve (t50/t90 about 0.05);
 * a new gate restarts the Onset from where it is, past 8 V from high up. Built and run by test/run.sh */
#include "test.h"
#include "contour.h"

#define N (4L * 44118L)
static float y[N], e[N];
static long gate_on, gate_off;               /* the gate's high samples: [gate_on, gate_off) */
static long gate2_on = -1, gate2_off = -1;

static void run(float onset, float sus, float decay, float resp, float dcv)
{
    contour_t c;
    long i;
    memset(&c, 0, sizeof c);
    shape_set(&c.sh, 0.0f);
    c.pend = 1.0f;
    for (i = 0; i < N; i++) {
        int g = (i >= gate_on && i < gate_off) || (i >= gate2_on && i < gate2_off);
        float eon;
        contour_control(&c, onset, sus, decay, resp, dcv);
        contour_gate(&c, g ? 8.0f : 0.0f);
        y[i] = contour_tick(&c, &eon);
        e[i] = eon;
    }
}

static long first_at(const float *x, long from, float level, int up)   /* first sample at/over (up) or under level */
{
    long i;
    for (i = from; i < N; i++)
        if (up ? x[i] >= level : x[i] <= level)
            return i;
    return -1;
}

static double secs(long a, long b) { return (double)(b - a) / (double)COAST_FS; }

int main(void)
{
    double to = (double)contour_onset_time(0.3f), td = (double)contour_decay_time(0.4f);
    double sv = (double)contour_sustain(0.5f);
    long top, sus_at, zero;

    /* the measured laws, at their points (tune.h) */
    CHECK(fabs((double)contour_onset_time(0.5f) - 0.3175) < 1e-4 && fabs((double)contour_decay_time(1.0f) - 44.0) < 1e-3 &&
          fabs((double)contour_decay_time(0.5f) - 2.17) < 1e-3, "the Onset and Decay tables");
    CHECK(fabs(sv - 3.30) < 1e-3 && fabs((double)contour_sustain(1.0f) - 9.1) < 1e-3 && contour_sustain(0.0f) == 0.0f,
          "Sustain's levels: %.3f V at 0.5", sv);

    /* ADSR, linear: Onset, Decay to Sustain (3.3 V: (8 - 3.3) / 8 of the Decay time), hold, release */
    gate_on = 100;
    gate_off = 100 + (long)(1.5 * COAST_FS);
    run(0.3f, 0.5f, 0.4f, 0.0f, 0.0f);
    top = first_at(e, gate_on, 4.0f, 1);
    CHECK(fabs(secs(gate_on, top) / to - 1.0) < 0.02, "onset %.4f s, expected %.4f", secs(gate_on, top), to);
    CHECK(fabs((double)y[top - 1] - 8.0) < 0.05, "at EON the Contour is %.3f V, expected 8", (double)y[top - 1]);
    sus_at = first_at(y, top, (float)sv + 0.001f, 0);
    CHECK(fabs(secs(top, sus_at) / (td * (8.0 - sv) / 8.0) - 1.0) < 0.02, "decay to Sustain %.4f s, expected %.4f",
          secs(top, sus_at), td * (8.0 - sv) / 8.0);
    CHECK(fabs((double)y[gate_off - 1] - sv) < 0.01, "Sustain holds %.3f V, expected %.3f", (double)y[gate_off - 1], sv);
    zero = first_at(y, gate_off, 0.0f, 0);
    CHECK(fabs(secs(gate_off, zero) / (td * sv / 8.0) - 1.0) < 0.02, "release from Sustain %.4f s, expected %.4f",
          secs(gate_off, zero), td * sv / 8.0);
    CHECK(e[zero - 2] > 1.0f && e[zero + 1] < 1.0f, "EON should fall when the Contour reaches 0 V");
    CHECK(e[top - 2] < 1.0f, "EON high before the Onset ended");

    /* AD (Sustain 0): a 1 ms gate still gets the whole Onset to 8 V, then straight down */
    gate_off = gate_on + 44;
    run(0.5f, 0.0f, 0.4f, 0.0f, 0.0f);
    top = first_at(e, gate_on, 4.0f, 1);
    CHECK(top > 0 && fabs(secs(gate_on, top) / (double)contour_onset_time(0.5f) - 1.0) < 0.02,
          "AD: the Onset stopped with the gate (%.4f s)", secs(gate_on, top));
    zero = first_at(y, top, 0.0f, 0);
    CHECK(fabs(secs(top, zero) / td - 1.0) < 0.02, "AD: decay %.4f s, expected %.4f", secs(top, zero), td);

    /* Sustain at full: after the Onset's 8 V it climbs on to 9.1 V at the Decay's rate there, holds, EON high; the
     * release from 9.1 V takes 9.1 / 8 of the Decay time (linear) */
    gate_off = 100 + (long)(1.0 * COAST_FS);
    run(0.3f, 1.0f, 0.4f, 0.0f, 0.0f);
    top = first_at(e, gate_on, 4.0f, 1);
    sus_at = first_at(y, top, 9.099f, 1);
    CHECK(sus_at > 0 && fabs(secs(top, sus_at) / (td * 1.1 / 8.0) - 1.0) < 0.03, "the climb to 9.1 V: %.4f s, expected %.4f",
          secs(top, sus_at), td * 1.1 / 8.0);
    CHECK(fabs((double)y[gate_off - 1] - 9.1) < 0.01 && e[gate_off - 1] > 1.0f, "Sustain at full: %.3f V at the gate's end",
          (double)y[gate_off - 1]);
    zero = first_at(y, gate_off, 0.0f, 0);
    CHECK(fabs(secs(gate_off, zero) / (td * 9.1 / 8.0) - 1.0) < 0.02, "release from 9.1 V %.4f s, expected %.4f",
          secs(gate_off, zero), td * 9.1 / 8.0);

    /* the Decay input: +1 V halves the time */
    gate_off = gate_on + 44;
    run(0.3f, 0.0f, 0.4f, 0.0f, 1.0f);
    top = first_at(e, gate_on, 4.0f, 1);
    zero = first_at(y, top, 0.0f, 0);
    CHECK(fabs(secs(top, zero) / (td * 0.5) - 1.0) < 0.02, "Decay CV +1 V: %.4f s, expected %.4f", secs(top, zero),
          td * 0.5);

    /* Vari-Response at full (B 7.43): the AD decay takes (1 - e^-B) / B of the linear one's, and its curve drops fast
     * and crawls (the measured fall: half way in a twentieth of the time to 10 %) */
    {
        double f = (1.0 - exp(-7.43)) / 7.43;
        long t50, t90;
        gate_off = gate_on + 44;
        run(0.3f, 0.0f, 0.6f, 1.0f, 0.0f);
        top = first_at(e, gate_on, 4.0f, 1);
        zero = first_at(y, top, 0.0f, 0);
        CHECK(fabs(secs(top, zero) / ((double)contour_decay_time(0.6f) * f) - 1.0) < 0.02, "expo AD decay %.4f s, expected %.4f",
              secs(top, zero), (double)contour_decay_time(0.6f) * f);
        t50 = first_at(y, top, 4.0f, 0);
        t90 = first_at(y, top, 0.8f, 0);
        CHECK(fabs(secs(top, t50) / secs(top, t90) - 0.05) < 0.015, "expo fall's t50/t90 %.3f, measured 0.05",
              secs(top, t50) / secs(top, t90));
    }

    /* a new gate while decaying: the Onset again from where it is, no jump */
    gate_off = gate_on + 44;
    gate2_on = gate_on + (long)((to + td * 0.5) * COAST_FS);
    gate2_off = gate2_on + 44;
    run(0.3f, 0.0f, 0.4f, 0.0f, 0.0f);
    {
        long i, jumps = 0;
        for (i = gate2_on - 5; i < gate2_on + 5; i++)
            if (fabs((double)(y[i + 1] - y[i])) > 0.05)
                jumps++;
        CHECK(jumps == 0 && y[gate2_on] > 3.0f && y[gate2_on] < 5.0f, "retrigger at %.2f V: %ld jumps",
              (double)y[gate2_on], jumps);
        CHECK(first_at(e, gate2_on, 4.0f, 1) - gate2_on < (long)(to * COAST_FS * 0.6), "retrigger: the Onset from half way");
    }
    /* from 6 V the Onset runs past 8 V, by half the excess over 4.2 V (as measured: from 5.1 V to 8.7, 7.3 V to 9.8) */
    gate2_on = gate_on + (long)((to + td * 0.25) * COAST_FS);
    gate2_off = gate2_on + 44;
    run(0.3f, 0.0f, 0.4f, 0.0f, 0.0f);
    {
        long i;
        float pk = 0.0f;
        for (i = gate2_on; i < N; i++)
            pk = fm_maxf(pk, y[i]);
        CHECK(y[gate2_on] > 5.9f && y[gate2_on] < 6.1f && fabs((double)pk - (8.0 + 0.5 * ((double)y[gate2_on] - 4.2))) < 0.02,
              "retrigger from %.2f V: the peak %.3f V", (double)y[gate2_on], (double)pk);
    }
    return done("contour");
}
