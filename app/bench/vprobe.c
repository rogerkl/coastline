/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* BENCH's VOICE view (vprobe.h). Inputs from tables filled at run time and results into a volatile, so nothing is
 * worked out at compile time or dropped; its buffers in the spare RAM (PLAT_SPARE: it runs on demand only) */
#include "vprobe.h"
#include "plat.h"
#include "../dsp/voice.h"
#include "../dsp/eq.h"

const char *const VPROBE_NAME[VPR_N] = {"SLOPE", "CONTOUR", "LIN FM", "MULT", "OSC BL", "BLTRI", "OVT", "FOLD",
                                        "SINE", "HB39", "LPG", "EQ 4", "VOICE 2X"};

#ifdef PLAT_HOST
void vprobe_run(uint16_t *c10)                   /* (the host's numbers would say nothing of the FM-1's) */
{
    uint32_t k;
    for (k = 0; k < VPR_N; k++)
        c10[k] = 0;
}
#else

#define N 256u
#define RUNS 8u

static float xs[N] PLAT_SPARE, ys[N] PLAT_SPARE;   /* a triangle (-1..1), a ramp (0..1) */
static float vo[7][N] PLAT_SPARE;               /* the whole voice's outputs (Random's not kept) */
static voice_t tv PLAT_SPARE;
static eq_t teq PLAT_SPARE;
static volatile float sink;

static uint16_t c10_of(uint32_t t, uint32_t n)   /* cycles x 10 a call (a tick: 15 cycles at 360 MHz, 16.5 at 396) */
{
    uint32_t c = t * (plat_cpu_396() ? 165u : 150u) / n;
    return (uint16_t)(c > 65535u ? 65535u : c);
}

/* the body's N calls, best of RUNS */
#define TIME(k, init, body)                                                                                            \
    do {                                                                                                               \
        uint32_t r_, b_ = 0xFFFFFFFFu;                                                                                 \
        for (r_ = 0; r_ < RUNS; r_++) {                                                                                \
            uint32_t t_;                                                                                               \
            float a = 0.0f;                                                                                            \
            init;                                                                                                      \
            t_ = plat_ticks24();                                                                                       \
            body;                                                                                                      \
            t_ = plat_ticks24() - t_;                                                                                  \
            sink = a;                                                                                                  \
            b_ = t_ < b_ ? t_ : b_;                                                                                    \
        }                                                                                                              \
        c10[k] = c10_of(b_, N);                                                                                        \
    } while (0)

static void zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

void vprobe_run(uint16_t *c10)
{
    uint32_t i;
    for (i = 0; i < N; i++) {
        float ph = (float)(i % 64u) * (1.0f / 64.0f);
        xs[i] = 1.0f - 4.0f * fm_fabsf(ph - 0.5f);
        ys[i] = (float)i * (1.0f / (float)N);
    }
    {                                            /* Slope in LOCK, cycling */
        slope_t s;
        TIME(VPR_SLOPE,
             (zero(&s, sizeof s), shape_set(&s.sh, 0.0f), slope_control(&s, 0.3f, 0.3f, 0.0f, TRACK_LOCK, 2.0f),
              slope_gate(&s, 0.0f, 1)),
             for (i = 0; i < N; i++) {
                 float e;
                 a += slope_tick(&s, &e);
             });
    }
    {                                            /* Contour, a gate on: Onset then Decay */
        contour_t c;
        TIME(VPR_CONTOUR,
             (zero(&c, sizeof c), shape_set(&c.sh, 0.0f), c.pend = 1.0f,
              contour_control(&c, 0.05f, 0.39f, 0.02f, 0.5f, 0.0f), contour_gate(&c, 8.0f)),
             for (i = 0; i < N; i++) {
                 float e;
                 a += contour_tick(&c, &e);
             });
    }
    {
        osc_t o;
        TIME(VPR_LINFM, zero(&o, sizeof o),
             for (i = 0; i < N; i++) a += linfm_bus(linfm_ac(&o, 5.0f * xs[i]), 0.6f, 0););
        TIME(VPR_OSC, zero(&o, sizeof o),
             for (i = 0; i < N; i++) {
                 float t;
                 float q;                        /* (no commas outside brackets: TIME is a macro) */
                 osc_tick_bl(&o, 0.0102f + 0.001f * ys[i], &t, &q);
                 a += t + q;
             });
    }
    TIME(VPR_MULT, (void)0, for (i = 0; i < N; i++) a += mult_norm(mult_gain(ys[i])););
    {
        float prev = 0.0f, ph = 0.0f;
        TIME(VPR_BLTRI, (prev = 0.0f, ph = 0.0f),
             for (i = 0; i < N; i++) {
                 a += bltri_tick(&prev, ph, 0.0051f);
                 ph += 0.0051f;
                 ph = ph >= 1.0f ? ph - 1.0f : ph;
             });
    }
    {
        ovt_t ov;
        ovt_rate_t rt;
        ovt_lev_t lv;
        ovt_rate(&rt, 2.0f * COAST_FS);
        ovt_levels(&lv, 0.5f);
        TIME(VPR_OVT, zero(&ov, sizeof ov), for (i = 0; i < N; i++) a += ovt_tick(&ov, &rt, &lv, xs[i], 49.0f, 0.1f););
    }
    {
        adaa_t ad;
        TIME(VPR_FOLD, (ad.v1 = MULT_BIAS, ad.F1 = folder_F(MULT_BIAS)),
             for (i = 0; i < N; i++) a += folder_adaa(&ad, 3.0f * xs[i] + MULT_BIAS););
    }
    TIME(VPR_SINE, (void)0, for (i = 0; i < N; i++) a += sin_half_pi(xs[i]););
    {
        hb_t h;
        TIME(VPR_HB39, zero(&h, sizeof h), for (i = 0; i < N; i++) a += hb39(&h, xs[i], ys[i]););
    }
    {
        lpg_t l;
        TIME(VPR_LPG, lpg_reset(&l, 0.5f),
             for (i = 0; i < N; i++) {
                 if ((i & (LPG_STEP - 1u)) == 0u)
                     lpg_target(&l, 0.5f + 0.1f * xs[i], LPG_STEP);
                 a += lpg_tick(&l, xs[i]);
             });
    }
    {                                            /* every band on, their glides over */
        static const float g[EQ_BANDS] = {6.0f, -6.0f, 6.0f, -6.0f};
        eq_init(&teq);
        for (i = 0; i < 40u; i++)
            eq_render(&teq, g, EQ_SEMI_DEF, xs, ys, N);
        TIME(VPR_EQ, (void)0, a += eq_render(&teq, g, EQ_SEMI_DEF, xs, ys, N)[N - 1u];);
    }
    {                                            /* a whole voice at 2X, BENCH's worst case: its gate open */
        voice_panel_t p;
        voice_in_t in;
        voice_out_t out = {vo[0], vo[1], vo[2], vo[3], vo[4], vo[5], vo[6], 0};
        voice_panel_default(&p);
        p.track = TRACK_LOCK;
        p.f[VP_FALL] = 0.5f;
        p.f[VP_OVERTONE] = 0.4f;
        p.f[VP_MULTIPLY] = 1.0f;
        p.f[VP_MULT_ATT] = 1.0f;
        p.f[VP_LINFM] = 0.6f;
        p.f[VP_DYNAMICS] = 1.0f;
        voice_init(&tv, &p, 7u);
        tv.quality = QUALITY_2X;
        zero(&in, sizeof in);
        in.patched = IN_DYN_CV;
        in.dynamics_cv = CV_FULL;
        in.linfm_audio = xs;
        for (i = 0; i < 4u; i++)
            voice_render(&tv, &p, &in, &out, 0, N);
        TIME(VPR_VOICE, (void)0, (voice_render(&tv, &p, &in, &out, 0, N), a += vo[6][N - 1u]));
    }
}
#endif
