/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The whole voice (app/dsp/voice.c): a pattern renders finite and bounded at every quality; a jump of the Balance knob
 * moves no sample further than the signal itself does (the panel glides); Slope in Lock tracks the note through the
 * voice; the worst case (an audio-rate Slope into Lin FM and Overtone, Multiply at the top) stays bounded. Then, per
 * quality, how much of the output is aliasing and what it costs on this host (relative only: the FM-1's number comes
 * from its BENCH page). Built and run by test/run.sh */
#include "test.h"
#include "voice.h"
#include "route.h"

#define N 131072L
static float tri[N], sq[N], sl[N], eoc[N], con[N], eon[N], dyn[N];
static const voice_out_t OUT = {tri, sq, sl, eoc, con, eon, dyn, 0};

/* n samples from `from`, in calls of 256 (in may change between calls through `step`) */
static void render(voice_t *v, const voice_panel_t *p, voice_in_t *in, long from, long n,
                   void (*step)(voice_in_t *, long))
{
    long pos;
    for (pos = from; pos < from + n; pos += 256) {
        uint32_t k = (uint32_t)(from + n - pos < 256 ? from + n - pos : 256);
        if (step)
            step(in, pos);
        voice_render(v, p, in, &OUT, (uint32_t)pos, k);
    }
}

static void pattern(voice_in_t *in, long pos)  /* C2 D#2 G2 C3, an eighth each at 120 BPM, half-length gates */
{
    static const float NOTE[4] = {-1.0f, -0.75f, -0.4167f, 0.0f};
    long step = pos / 11029, in_step = pos % 11029;
    in->voct = NOTE[step % 4];
    in->gate = in_step < 5514 ? 8.0f : 0.0f;
}

static double max_step(const float *x, long a, long b)
{
    double m = 0.0;
    long i;
    for (i = a + 1; i < b; i++)
        if (fabs((double)(x[i] - x[i - 1])) > m)
            m = fabs((double)(x[i] - x[i - 1]));
    return m;
}

int main(void)
{
    voice_t v;
    voice_panel_t p;
    voice_in_t in;
    int q;

    /* the pattern at each quality */
    for (q = 0; q < QUALITY_N; q++) {
        voice_panel_default(&p);
        voice_init(&v, &p, 1u);
        v.quality = (uint8_t)q;
        memset(&in, 0, sizeof in);
        render(&v, &p, &in, 0, 88236, pattern);
        CHECK(all_finite(dyn, 88236), "quality %d: not finite", q);
        CHECK(peak_abs(dyn, 88236) < 5.5 && peak_abs(dyn, 88236) > 0.5, "quality %d: peak %.2f V", q,
              peak_abs(dyn, 88236));
    }

    /* the Balance knob jumps 0 -> 1 on a held note: the glide keeps every step within the signal's own */
    {
        double before, after, during;
        voice_panel_default(&p);
        p.f[VP_BALANCE] = 0.0f;
        p.f[VP_MULT_ATT] = 0.0f;
        voice_init(&v, &p, 1u);
        memset(&in, 0, sizeof in);
        in.patched = IN_DYN_CV;
        in.dynamics_cv = 8.0f;
        in.voct = 0.75f;
        render(&v, &p, &in, 0, 22050, 0);
        before = max_step(dyn, 11025, 22050);
        p.f[VP_BALANCE] = 1.0f;
        render(&v, &p, &in, 22050, 22050, 0);
        during = max_step(dyn, 22050, 22050 + 4410);
        after = max_step(dyn, 33075, 44100);
        CHECK(during <= 1.2 * (before > after ? before : after), "Balance jump: a step of %.3f V (signal's %.3f / %.3f)",
              during, before, after);
    }

    /* Slope in Lock through the voice: the note on Time sounds */
    {
        int oct;
        for (oct = -2; oct <= 3; oct += 5) {
            double c;
            voice_panel_default(&p);
            p.track = TRACK_LOCK;
            p.f[VP_RISE] = 0.3f;
            p.f[VP_FALL] = 0.5f;                  /* Lock: Fall is the interval, 0.5 = unison */
            voice_init(&v, &p, 1u);
            memset(&in, 0, sizeof in);
            in.slope_time = (float)oct;
            render(&v, &p, &in, 0, 88236, 0);
            c = cents(freq_zc(sl + 4410, 88236 - 4410, 4.0), note_hz((double)oct));
            CHECK(fabs(c) < 1.0, "voice, Slope Lock C%d: %.3f cents off", oct + 3, c);
        }
    }

    /* Glide: 63 % of a jump in its time constant; off, the new pitch from the call's first sample */
    {
        double tau, t63 = -1.0, prev_t = 0.0, prev_v = 0.0;
        long pos;
        voice_panel_default(&p);
        p.f[VP_GLIDE] = 0.6f;
        tau = (double)voice_glide_time(0.6f);
        voice_init(&v, &p, 1u);
        memset(&in, 0, sizeof in);
        render(&v, &p, &in, 0, 2560, 0);
        in.voct = 1.0f;
        for (pos = 0; pos < N - 256 && t63 < 0.0; pos += 256) {
            voice_render(&v, &p, &in, &OUT, (uint32_t)pos, 256);
            if (v.glide_v >= 0.632f)
                t63 = prev_t + (0.632 - prev_v) / ((double)v.glide_v - prev_v) * 256.0 / (double)COAST_FS;
            prev_t = (double)(pos + 256) / (double)COAST_FS;
            prev_v = (double)v.glide_v;
        }
        CHECK(fabs(t63 / tau - 1.0) < 0.05, "Glide: 63 %% at %.4f s, time constant %.4f s", t63, tau);
        p.f[VP_GLIDE] = 0.0f;
        voice_init(&v, &p, 1u);
        in.voct = 2.0f;
        render(&v, &p, &in, 0, 2560, 0);
        in.voct = 3.0f;                           /* C5 -> C6: the next call is at C6 from its start */
        render(&v, &p, &in, 0, 256, 0);
        {
            double c = cents(freq_zc(tri, 256, 0.0), note_hz(3.0));
            CHECK(fabs(c) < 5.0, "Glide off: the first call after a jump is %.1f cents off the new note", c);
        }
    }

    /* drift: none leaves the pitch exact; at 100 % it wanders within +-DRIFT_CENTS, slowly */
    {
        double c, worst = 0.0, step = 0.0, last = 0.0;
        long pos;
        voice_panel_default(&p);
        voice_init(&v, &p, 1u);
        memset(&in, 0, sizeof in);
        render(&v, &p, &in, 0, 88236, 0);
        c = cents(freq_zc(tri, 88236, 0.0), note_hz(0.0));
        CHECK(fabs(c) < 0.05, "no drift: %.4f cents off", c);
        voice_init(&v, &p, 1u);
        v.drift_amt = 1.0f;
        for (pos = 0; pos < 44118L * 30; pos += 256) {   /* 30 s, the outputs written over and over */
            double d;
            voice_render(&v, &p, &in, &OUT, 0, 256);
            d = (double)(v.drift_2 * DRIFT_CENTS);
            if (fabs(d) > worst)
                worst = fabs(d);
            if (pos % 4352 == 0) {                /* every 0.1 s */
                if (pos && fabs(d - last) > step)
                    step = fabs(d - last);
                last = d;
            }
        }
        printf("voice: drift at 100 %%: within %.2f cents, at most %.2f cents in 0.1 s\n", worst, step);
        CHECK(worst <= (double)DRIFT_CENTS && worst > 1.0, "drift: %.2f cents at most", worst);
        CHECK(step < 3.0, "drift moves %.2f cents in 0.1 s: too fast", step);
    }

    /* woodiness: none, the sound stops with the Contour; at 100 %, a tail */
    {
        int w;
        for (w = 0; w <= 1; w++) {
            long i, end = -1, quiet = -1;
            voice_panel_default(&p);
            p.f[VP_SUSTAIN] = 0.0f;
            p.f[VP_DECAY] = 0.2f;
            p.f[VP_DYNAMICS] = 1.0f;
            p.f[VP_BALANCE] = 0.0f;
            voice_init(&v, &p, 1u);
            v.no_skip = 1;
            v.wood_amt = (float)w;
            memset(&in, 0, sizeof in);
            in.gate = 8.0f;
            render(&v, &p, &in, 0, 256, 0);
            in.gate = 0.0f;
            render(&v, &p, &in, 256, 44118L - 256, 0);
            for (i = 0; i < 44118L; i++)
                if (end < 0 && i > 300 && con[i] == 0.0f)
                    end = i;                      /* the Contour back at 0 V */
            for (i = 44117L; i > end && quiet < 0; i--)
                if (fabs((double)dyn[i]) > 0.005)
                    quiet = i;                    /* the last sample above -60 dB (of 5 V) */
            printf("voice: woodiness %d%%: sound %.1f ms after the Contour ends\n", w * 100,
                   1000.0 * (double)(quiet - end) / (double)COAST_FS);
            if (w == 0)
                CHECK(quiet - end < 220, "woodiness off: %.1f ms of tail", 1000.0 * (double)(quiet - end) / (double)COAST_FS);
            else
                CHECK(quiet - end > 4400, "woodiness 100 %%: only %.1f ms of tail", 1000.0 * (double)(quiet - end) / (double)COAST_FS);
        }
    }

    /* a silent voice skips its audio path: the oscillator, Slope and Contour as one that never skips, it did skip, and
     * waking makes no click (no step bigger than the other voice's own) */
    {
        static float t2[N], s2[N], sl2[N], e2[N], c2[N], n2[N], d2[N];
        const voice_out_t out2 = {t2, s2, sl2, e2, c2, n2, d2, 0};
        voice_t w;
        long pos, skipped = 0, diff = 0;
        double worst = 0.0, worst2 = 0.0;
        int q2;
        for (q2 = 0; q2 < QUALITY_N; q2++) {
            voice_panel_default(&p);
            p.f[VP_SUSTAIN] = 0.0f;
            p.f[VP_DECAY] = 0.1f;
            voice_init(&v, &p, 1u);
            voice_init(&w, &p, 1u);
            v.quality = w.quality = (uint8_t)q2;
            w.no_skip = 1;
            memset(&in, 0, sizeof in);
            for (pos = 0; pos < N; pos += 256) {
                pattern(&in, pos);
                voice_render(&v, &p, &in, &OUT, (uint32_t)pos, 256);
                voice_render(&w, &p, &in, &out2, (uint32_t)pos, 256);
                skipped += v.skipping;
            }
            for (pos = 0; pos < N; pos++) {
                if (tri[pos] != t2[pos] || sq[pos] != s2[pos] || sl[pos] != sl2[pos] || con[pos] != c2[pos] ||
                    eoc[pos] != e2[pos] || eon[pos] != n2[pos])
                    diff++;
                if (pos && fabs((double)(dyn[pos] - dyn[pos - 1])) > worst)
                    worst = fabs((double)(dyn[pos] - dyn[pos - 1]));
                if (pos && fabs((double)(d2[pos] - d2[pos - 1])) > worst2)
                    worst2 = fabs((double)(d2[pos] - d2[pos - 1]));
            }
        }
        CHECK(skipped > 100, "the silent voice skipped only %ld calls", skipped);
        CHECK(diff == 0, "skipping changed the oscillator, Slope or Contour at %ld samples", diff);
        CHECK(worst <= worst2 * 1.1, "waking: a step of %.3f V (never skipping: %.3f V)", worst, worst2);
    }

    /* Slope's sync (lane B's gate in OSC role): the rise again from 0 V, as a Slope started then would be */
    {
        static float vs[64L * 500];
        voice_t w;
        double worst = 0.0;
        long pos, at = 64L * 300;
        voice_panel_default(&p);
        p.track = TRACK_LOCK;
        p.f[VP_RISE] = 0.5f;
        p.f[VP_FALL] = 0.5f;
        voice_init(&v, &p, 1u);
        memset(&in, 0, sizeof in);
        for (pos = 0; pos < at + 64L * 200; pos += 64) {
            in.sync = pos == at ? 8.0f : 0.0f;
            voice_render(&v, &p, &in, &OUT, (uint32_t)pos, 64);
        }
        memcpy(vs, sl, sizeof(float) * (size_t)(at + 64L * 200));    /* v's Slope */
        voice_init(&w, &p, 1u);
        in.sync = 0.0f;
        for (pos = at; pos < at + 64L * 200; pos += 64)
            voice_render(&w, &p, &in, &OUT, (uint32_t)pos, 64);
        for (pos = at + 2; pos < at + 64L * 200; pos++)
            if (fabs((double)(vs[pos] - sl[pos])) > worst)
                worst = fabs((double)(vs[pos] - sl[pos]));
        CHECK(worst < 1e-3, "after a sync, Slope strays %.2e V from one started then", worst);
        CHECK(vs[at + 1] < 0.5f, "sync: %.2f V just after it", (double)vs[at + 1]);
    }

    /* lanes into the voice: lane B in OSC role with FOLLOW A, Slope in Lock sounds A's note plus B's interval; without
     * FOLLOW A, B's own note */
    {
        lane_out_t a = {0.5f, 8.0f, 0.0f, 0}, b = {7.0f / 12.0f, 0.0f, 0.0f, 0};
        lane_t lb;
        int f;
        lane_default(&lb);
        lb.role = ROLE_OSC;
        for (f = 1; f >= 0; f--) {
            double c, want = f ? 0.5 + 7.0 / 12.0 : 7.0 / 12.0;
            lb.follow = (uint8_t)f;
            voice_panel_default(&p);
            p.track = TRACK_LOCK;
            p.f[VP_FALL] = 0.5f;
            voice_init(&v, &p, 1u);
            memset(&in, 0, sizeof in);
            lanes_to_voice(&a, &b, &lb, &in);
            render(&v, &p, &in, 0, 88236, 0);
            c = cents(freq_zc(sl + 4410, 88236 - 4410, 4.0), note_hz(want));
            CHECK(fabs(c) < 1.0, "OSC role, FOLLOW A %s: %.3f cents off", f ? "on" : "off", c);
        }
        lb.role = ROLE_TRIG;
        lanes_to_voice(&a, &b, &lb, &in);
        CHECK(in.slope_time == 0.0f && in.sync == 0.0f && in.voct == 0.5f && in.gate == 8.0f, "TRIG role's normals");
    }

    /* aliasing and cost per quality: a 2.5 kHz drone through Multiply (all Overtone path), and the worst case */
    {
        static const char *QN[QUALITY_N] = {"none", "ADAA", "2x", "4x"};
        double al[QUALITY_N], al2[QUALITY_N], cost[QUALITY_N];
        float voct = (float)log2(2500.0 / (double)C3_HZ);
        for (q = 0; q < QUALITY_N; q++) {
            static float prev[256];
            double t0;
            long pos;
            voice_panel_default(&p);
            p.f[VP_BALANCE] = 1.0f;
            p.f[VP_MULTIPLY] = 1.0f;
            p.f[VP_MULT_ATT] = 0.0f;
            p.cycle = 0;
            voice_init(&v, &p, 1u);
            v.quality = (uint8_t)q;
            memset(&in, 0, sizeof in);
            in.patched = IN_DYN_CV;
            in.dynamics_cv = 8.0f;
            in.voct = voct;
            render(&v, &p, &in, 0, 65536 + 8192, 0);
            al[q] = alias_db(dyn + 8192, 65536, 2500.0);
            p.f[VP_MULTIPLY] = 0.5f;
            voice_init(&v, &p, 1u);
            v.quality = (uint8_t)q;
            render(&v, &p, &in, 0, 65536 + 8192, 0);
            al2[q] = alias_db(dyn + 8192, 65536, 2500.0);

            /* the worst case: Slope in Lock at the note -> Lin FM (one block late) and Overtone; Multiply at the top */
            voice_panel_default(&p);
            p.track = TRACK_LOCK;
            p.f[VP_OVERTONE] = 1.0f;
            p.f[VP_MULTIPLY] = 1.0f;
            p.f[VP_MULT_ATT] = 1.0f;
            p.f[VP_LINFM] = 0.6f;
            p.f[VP_BALANCE] = 0.6f;
            voice_init(&v, &p, 1u);
            v.quality = (uint8_t)q;
            v.overdrive = 1;
            memset(&in, 0, sizeof in);
            in.voct = -1.0f;
            in.slope_time = -1.0f;
            in.gate = 8.0f;
            in.linfm_audio = prev;
            t0 = now_s();
            for (pos = 0; pos < N; pos += 256) {
                voice_render(&v, &p, &in, &OUT, (uint32_t)pos, 256);
                memcpy(prev, sl + pos, sizeof prev);
            }
            cost[q] = (now_s() - t0) / ((double)N / (double)COAST_FS);
            CHECK(all_finite(dyn, N) && peak_abs(dyn, N) < 5.5, "worst case, quality %d: peak %.2f V", q, peak_abs(dyn, N));
        }
        printf("voice: quality  aliasing (2.5 kHz, Multiply 1.0 / 0.5)  host time per second of sound\n");
        for (q = 0; q < QUALITY_N; q++)
            printf("voice: %-5s    %6.1f dB / %6.1f dB                    %6.2f ms (x%.2f of none)\n", QN[q], al[q], al2[q],
                   cost[q] * 1000.0, cost[q] / cost[0]);
        /* (measured 2026-11-16 with the voice as a 0-Coast measured: -2.1, -15.0, -32.9, -39.5 dB at Multiply 1.0;
         * these leave ~4 dB. The model before was cleaner here, -53.8 dB at 2x: it folded less (gain 7, not 10.7) and
         * had no spikes. At 2.5 kHz the real fold's strong 9th harmonic sits at 22.5 kHz, in the last decimator's
         * transition, so 4x helps little; at 220 Hz 2x is about -52 dB.) */
        CHECK(al[QUALITY_ADAA] < -11.0 && al2[QUALITY_ADAA] < -21.0, "ADAA: %.1f / %.1f dB", al[QUALITY_ADAA],
              al2[QUALITY_ADAA]);
        CHECK(al[QUALITY_2X] < -29.0 && al2[QUALITY_2X] < -29.0, "2x: %.1f / %.1f dB", al[QUALITY_2X], al2[QUALITY_2X]);
        CHECK(al[QUALITY_4X] < -35.0 && al2[QUALITY_4X] < -37.0, "4x: %.1f / %.1f dB", al[QUALITY_4X], al2[QUALITY_4X]);
        CHECK(al[QUALITY_NONE] > al[QUALITY_ADAA] && al[QUALITY_ADAA] > al[QUALITY_2X] && al[QUALITY_2X] > al[QUALITY_4X],
              "each quality cleaner than the one below");
    }

    /* Random a sample each (decision 37): clocked by a 4 kHz square in clock_audio, a new value on the sample of each
     * rising edge, held between; out->rnd 0 still runs it; a steady clock gives one value for the call, at its start */
    {
        static float clk[256], rnd[256];
        voice_out_t o = OUT;
        int edges = 0, changes = 0, at_edges = 1, i;
        float was;
        voice_panel_default(&p);
        voice_init(&v, &p, 7u);
        memset(&in, 0, sizeof in);
        for (i = 0; i < 256; i++)                /* (period 11 samples: high for 5) */
            clk[i] = i % 11 < 5 ? 5.0f : 0.0f;
        in.clock_audio = clk;
        o.rnd = rnd;
        voice_render(&v, &p, &in, &o, 0, 256);
        for (i = 1; i < 256; i++) {
            int edge = clk[i] >= GATE_ON && clk[i - 1] < GATE_ON, changed = rnd[i] != rnd[i - 1];
            edges += edge;
            changes += changed;
            if (edge != changed)
                at_edges = 0;
        }
        CHECK(edges == 23 && changes == edges && at_edges, "an audio-rate clock: %d edges, %d changes, at them %d",
              edges, changes, at_edges);
        CHECK(v.random == rnd[255] && rnd[0] >= 0.0f && rnd[0] <= RANDOM_V, "its last value kept (%.3f)",
              (double)v.random);
        was = v.random;
        o.rnd = 0;
        voice_render(&v, &p, &in, &o, 0, 256);
        CHECK(v.random != was, "run with no buffer");
        in.clock_audio = 0;
        in.clock = 0.0f;
        o.rnd = rnd;
        voice_render(&v, &p, &in, &o, 0, 64);
        was = v.random;
        in.clock = 5.0f;
        voice_render(&v, &p, &in, &o, 0, 64);
        for (i = 1; i < 64 && rnd[i] == rnd[0]; i++)
            ;
        CHECK(rnd[0] != was && i == 64 && v.random == rnd[0], "a steady clock: one new value, from the call's start");
        voice_render(&v, &p, &in, &o, 0, 64);
        CHECK(rnd[0] == rnd[63] && v.random == rnd[0] && rnd[0] == rnd[63], "held while the clock stays high");
    }

    /* Lock's Fall is an interval: a new one at once (decision 38), while the other knobs glide */
    {
        voice_panel_t t;
        voice_panel_default(&p);
        p.track = TRACK_LOCK;
        p.f[VP_FALL] = 0.5f;
        voice_init(&v, &p, 1u);
        memset(&in, 0, sizeof in);
        t = p;
        t.f[VP_FALL] = 0.75f;
        t.f[VP_RISE] = p.f[VP_RISE] + 0.5f;
        voice_render(&v, &t, &in, &OUT, 0, 1);
        CHECK(v.sm.f[VP_FALL] == 0.75f && v.sm.f[VP_RISE] < t.f[VP_RISE] - 0.4f, "Lock: Fall %.3f at once, Rise %.3f "
              "gliding", (double)v.sm.f[VP_FALL], (double)v.sm.f[VP_RISE]);
        t.track = TRACK_CAL;
        t.f[VP_FALL] = 0.25f;
        voice_render(&v, &t, &in, &OUT, 0, 1);
        CHECK(v.sm.f[VP_FALL] > 0.7f, "Cal: Fall glides (%.3f)", (double)v.sm.f[VP_FALL]);
    }
    return done("voice");
}
