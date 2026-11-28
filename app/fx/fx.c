/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The shared send effect (fx.h) */
#include "fx.h"

#define Q 1500.0f                               /* volts into the lines' int16 (21.8 V of headroom) */
#define IQ (1.0f / Q)
#define GLIDE 0.000566f                         /* the delay time's glide: 80 ms (1 - exp(-1 / (0.08 s x FX_FS))), at
                                                 * most half a sample a sample (never backwards) */
#define HP60 0.0170f                            /* the delay lines' 60 Hz high-pass */

/* the plate: Dattorro's lengths at 29761 Hz scaled to FX_FS (x 0.741199) */
static const uint16_t IN_LEN[4] = {105, 79, 281, 205};
static const float IN_G[4] = {0.75f, 0.75f, 0.625f, 0.625f};
#define AP1L 498u
#define AP1R 673u
#define EXC 12.0f                               /* the tank's modulated allpasses, +- samples */
#define DL1 3301u
#define AP2L 1334u
#define DL2 2757u
#define DR1 3126u
#define AP2R 1969u
#define DR2 2344u
#define T_LOOP (16002.0f / FX_FS)               /* the tank once round, s (DECAY four times) */
#define LFO_W 0.000228f                         /* 0.8 Hz at FX_FS, radians a sample */

static const float DIVQ[FX_NDIV] = {0.125f, 0.16666667f, 0.25f, 0.33333333f, 0.375f, 0.5f, 0.66666667f, 0.75f, 1.0f,
                                    1.33333333f, 1.5f, 2.0f};
static const char *const DIVN[FX_NDIV] = {"1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4",
                                          "1/2T", "1/4D", "1/2"};

static inline float clampf_(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

static inline int16_t q16(float x)
{
    float v = clampf_(x * Q, -32767.0f, 32767.0f);
    return (int16_t)v;                          /* (towards zero: a tail always dies) */
}

/* ------------------------------------------------------------------- lines --- */
static void line_at(fx_line_t *l, int16_t **mem, uint32_t n)
{
    l->b = *mem;
    l->n = n;
    l->w = 0;
    *mem += n;
}

static inline float tap(const fx_line_t *l, uint32_t d)   /* written d samples ago (1..n) */
{
    int32_t i = (int32_t)l->w - (int32_t)d;
    if (i < 0)
        i += (int32_t)l->n;
    return (float)l->b[i] * IQ;
}

static inline void put(fx_line_t *l, float x)
{
    l->b[l->w] = q16(x);
    l->w = l->w + 1u == l->n ? 0u : l->w + 1u;
}

static inline float ap(fx_line_t *l, uint32_t d, float g, float x)   /* (g + z^-d) / (1 + g z^-d) */
{
    float t = tap(l, d), w = x - g * t;
    put(l, w);
    return t + g * w;
}

static inline float ap_mod(fx_line_t *l, float d, float g, float x)  /* the same, its length moving */
{
    uint32_t i = (uint32_t)d;
    float a = tap(l, i), t = a + (tap(l, i + 1u) - a) * (d - (float)i), w = x - g * t;
    put(l, w);
    return t + g * w;
}

static inline float dtap(const int16_t *b, uint32_t w, float d)    /* a delay line, d (1..FX_DLEN-2) ago */
{
    uint32_t i = (uint32_t)d;
    int32_t a = (int32_t)w - (int32_t)i, c;
    float fa;
    if (a < 0)
        a += (int32_t)FX_DLEN;
    c = a - 1 < 0 ? a - 1 + (int32_t)FX_DLEN : a - 1;
    fa = (float)b[a];
    return (fa + ((float)b[c] - fa) * (d - (float)i)) * IQ;
}

static inline float sat(float x) { return 12.0f * fm_tanhf(x * (1.0f / 12.0f)); }   /* the delay's soft saturation */

static inline void up2(float *xs, uint32_t *w, float x, float *y0, float *y1)   /* HB39 as a 1 -> 2 interpolator */
{
    const float *p;
    float y = 0.0f;
    uint32_t i;
    *w = *w + 1u >= 2u * HB39_M ? 0u : *w + 1u;
    xs[*w] = xs[*w + 2u * HB39_M] = x;
    p = xs + *w + 1u;                           /* the last 2M, oldest first */
    for (i = 1; i <= HB39_M; i++)
        y += HB39[i - 1u] * (p[HB39_M - 1u + i] + p[HB39_M - i]);
    *y0 = 2.0f * y;                             /* between two inputs */
    *y1 = p[HB39_M];                            /* on one */
}

/* ------------------------------------------------------------- parameters --- */
void fx_defaults(float *par)
{
    par[FXP_DTIME] = 7.0f / (float)(FX_NDIV - 1u);   /* 1/8 dotted */
    par[FXP_DFB] = 0.35f;
    par[FXP_DTONE] = 0.5f;
    par[FXP_DLEVEL] = 0.7f;
    par[FXP_RDECAY] = 0.6f;
    par[FXP_RTONE] = 0.5f;
    par[FXP_RFROMD] = 0.3f;
    par[FXP_RLEVEL] = 0.7f;
}

int fx_par_ok(const float *par)
{
    uint32_t i;
    for (i = 0; i < FXP_N; i++)
        if (!(par[i] >= 0.0f && par[i] <= 1.0f))   /* (NaN fails too) */
            return 0;
    return 1;
}

uint32_t fx_div(float t)
{
    int32_t i = (int32_t)(clampf_(t, 0.0f, 1.0f) * (float)(FX_NDIV - 1u) + 0.5f);
    return (uint32_t)i;
}

const char *fx_div_name(uint32_t d) { return DIVN[d < FX_NDIV ? d : 0u]; }

float fx_delay_s(float t, int sync, float bpm, int *maxed)
{
    float s = sync ? DIVQ[fx_div(t)] * 60.0f / (bpm > 1.0f ? bpm : 1.0f)
                   : 0.01f * fm_exp2f(clampf_(t, 0.0f, 1.0f) * 6.64385619f);   /* 10 ms .. 1 s */
    if (maxed)
        *maxed = s > FX_DMAX;
    return clampf_(s, 0.005f, FX_DMAX);
}

float fx_rt60(float decay) { return 0.3f * fm_exp2f(clampf_(decay, 0.0f, 1.0f) * 5.64385619f); }   /* 0.3 .. 15 s */

void fx_set(fx_t *f, const float *par, float delay_s)
{
    uint32_t i;
    for (i = 0; i < FXP_N; i++)
        f->tgt[i] = clampf_(par[i], 0.0f, 1.0f);
    f->dlen_tgt = clampf_(delay_s * FX_FS, 1.0f, (float)FX_DLEN - 2.0f);   /* (the repeats exactly that far apart; the
                                                                            * halfbands make every one 0.9 ms late) */
}

void fx_late(fx_t *f, uint32_t n) { f->late = (float)(n / 2u); }

void fx_init(fx_t *f, int16_t *dline, int16_t *rline)
{
    uint8_t *b = (uint8_t *)f;
    uint32_t i;
    for (i = 0; i < sizeof *f; i++)
        b[i] = 0;
    for (i = 0; i < 2u * FX_DLEN; i++)
        dline[i] = 0;
    for (i = 0; i < FX_RLEN; i++)
        rline[i] = 0;
    f->dl = dline;
    f->dr = dline + FX_DLEN;
    for (i = 0; i < 4u; i++)
        line_at(&f->in[i], &rline, IN_LEN[i]);
    line_at(&f->apl1, &rline, AP1L + (uint32_t)EXC + 2u);
    line_at(&f->dl1, &rline, DL1);
    line_at(&f->apl2, &rline, AP2L);
    line_at(&f->dl2, &rline, DL2);
    line_at(&f->apr1, &rline, AP1R + (uint32_t)EXC + 2u);
    line_at(&f->dr1, &rline, DR1);
    line_at(&f->apr2, &rline, AP2R);
    line_at(&f->dr2, &rline, DR2);
    f->lfo.x = 1.0f;
    fx_defaults(f->tgt);
    fx_defaults(f->par);
    f->dlen = f->dlen_tgt = 0.25f * FX_FS;
    f->quiet = (uint32_t)(1.1f * COAST_FS) + 1u;   /* (idle from the start) */
}

static void derive(fx_t *f)                     /* a block's glide of the parameters, and what they make */
{
    uint32_t i;
    float rt;
    for (i = 0; i < FXP_N; i++)
        if (i != FXP_DLEVEL && i != FXP_RLEVEL)  /* (the levels ramp a sample at a time) */
            f->par[i] += (f->tgt[i] - f->par[i]) * 0.3f;
    f->k_tone = 1.0f - fm_expf(-6.28318531f * 1500.0f * fm_exp2f(f->par[FXP_DTONE] * 2.5849625f) * (1.0f / FX_FS));
    f->k_damp = 0.05f + 0.65f * (1.0f - f->par[FXP_RTONE]);
    rt = fx_rt60(f->par[FXP_RDECAY]);
    f->k_decay = fm_exp2f(-3.0f * 3.32192809f * T_LOOP / (4.0f * rt));
}

/* ------------------------------------------------------------------ render --- */
static inline void plate(fx_t *f, float x, float *yl, float *yr)
{
    float d, a, endl, endr, s, c;
    uint32_t k;
    f->bw += 0.6f * (x - f->bw);                /* the input's band limit */
    d = f->bw;
    for (k = 0; k < 4u; k++)                    /* the input's diffusion */
        d = ap(&f->in[k], IN_LEN[k], IN_G[k], d);
    endl = tap(&f->dl2, DL2);                   /* the halves' ends, each into the other */
    endr = tap(&f->dr2, DR2);
    c = f->lfo.x;                               /* the modulation: a slow rotation */
    s = f->lfo.y;
    f->lfo.x = c - LFO_W * s;
    f->lfo.y = s + LFO_W * c;
    a = ap_mod(&f->apl1, (float)AP1L + EXC * c, -0.7f, d + f->k_decay * endr);   /* the left half */
    s = tap(&f->dl1, DL1);
    put(&f->dl1, a);
    f->dampl += (1.0f - f->k_damp) * (s - f->dampl);
    put(&f->dl2, ap(&f->apl2, AP2L, 0.5f, f->dampl * f->k_decay));
    a = ap_mod(&f->apr1, (float)AP1R + EXC * f->lfo.y, -0.7f, d + f->k_decay * endl);   /* the right */
    s = tap(&f->dr1, DR1);
    put(&f->dr1, a);
    f->dampr += (1.0f - f->k_damp) * (s - f->dampr);
    put(&f->dr2, ap(&f->apr2, AP2R, 0.5f, f->dampr * f->k_decay));
    *yl = 0.6f * (tap(&f->dr1, 197) + tap(&f->dr1, 2204) - tap(&f->apr2, 1418) + tap(&f->dr2, 1479) -
                  tap(&f->dl1, 1475) - tap(&f->apl2, 139) - tap(&f->dl2, 790));
    *yr = 0.6f * (tap(&f->dl1, 262) + tap(&f->dl1, 2688) - tap(&f->apl2, 910) + tap(&f->dl2, 1981) -
                  tap(&f->dr1, 1565) - tap(&f->apr2, 248) - tap(&f->dr2, 90));
}

void fx_render(fx_t *f, const float *send, float *l, float *r, uint32_t n)
{
    float fb, peak_in = 0.0f, peak_out = 0.0f, dstep, rstep, m;
    uint32_t i;
    derive(f);
    fb = 0.95f * f->par[FXP_DFB];
    dstep = (f->tgt[FXP_DLEVEL] - f->dlev) * (2.0f / (float)(n + 1u));
    rstep = (f->tgt[FXP_RLEVEL] - f->rlev) * (2.0f / (float)(n + 1u));
    for (i = 0; i < n; i++) {
        float x = send[i], lo, ro, ho, hr, a, b, rl, rr, yl, yr, l0, l1, r0, r1;
        peak_in = fm_maxf(peak_in, fm_fabsf(x));
        if (!f->half) {                         /* the even half of a pair: an output made last time */
            f->xe = x;
            f->half = 1u;
            l[i] += f->pend_l;
            r[i] += f->pend_r;
            continue;
        }
        f->half = 0;
        x = hb39(&f->down, f->xe, x);           /* down to FX_FS */
        f->dlen += clampf_((f->dlen_tgt - f->dlen) * GLIDE, -0.5f, 0.5f);   /* the delay (its time glides, the pitch
                                                                             * 0.5 .. 1.5 x meanwhile): ping-pong,
                                                                             * TONE, the high-pass, saturation */
        lo = dtap(f->dl, f->dw, f->dlen);       /* the repeats, round the loop and into the plate */
        ro = dtap(f->dr, f->dw, f->dlen);
        if (f->late > 0.0f) {                   /* and as heard: fx_late's nearer (10 ms at the least: never < 1) */
            float d = f->dlen - f->late;
            d = d < 1.0f ? 1.0f : d;
            ho = dtap(f->dl, f->dw, d);
            hr = dtap(f->dr, f->dw, d);
        } else {
            ho = lo;
            hr = ro;
        }
        a = x + fb * ro;
        b = fb * lo;
        f->tone_l += f->k_tone * (a - f->tone_l);
        f->tone_r += f->k_tone * (b - f->tone_r);
        f->hp_l += HP60 * (f->tone_l - f->hp_l);
        f->hp_r += HP60 * (f->tone_r - f->hp_r);
        f->dl[f->dw] = q16(sat(f->tone_l - f->hp_l));
        f->dr[f->dw] = q16(sat(f->tone_r - f->hp_r));
        f->dw = f->dw + 1u == FX_DLEN ? 0u : f->dw + 1u;
        plate(f, (x + f->par[FXP_RFROMD] * 0.5f * (lo + ro)) * 0.6f, &rl, &rr);   /* the plate */
        f->dlev += dstep;
        f->rlev += rstep;
        yl = f->dlev * ho + f->rlev * rl;
        yr = f->dlev * hr + f->rlev * rr;
        peak_out = fm_maxf(peak_out, fm_maxf(fm_fabsf(yl), fm_fabsf(yr)));
        up2(f->up[0].x, &f->up[0].w, yl, &l0, &l1);   /* back up to the FM-1's rate */
        up2(f->up[1].x, &f->up[1].w, yr, &r0, &r1);
        l[i] += l0;
        r[i] += r0;
        f->pend_l = l1;
        f->pend_r = r1;
    }
    f->dlev = f->tgt[FXP_DLEVEL];
    f->rlev = f->tgt[FXP_RLEVEL];
    m = 1.5f - 0.5f * (f->lfo.x * f->lfo.x + f->lfo.y * f->lfo.y);   /* (the rotation kept on its circle) */
    f->lfo.x *= m;
    f->lfo.y *= m;
    f->tone_l = fm_flush(f->tone_l);
    f->tone_r = fm_flush(f->tone_r);
    f->hp_l = fm_flush(f->hp_l);
    f->hp_r = fm_flush(f->hp_r);
    f->bw = fm_flush(f->bw);
    f->dampl = fm_flush(f->dampl);
    f->dampr = fm_flush(f->dampr);
    if (peak_in < FX_QUIET_V && peak_out < FX_QUIET_V)   /* quiet long enough that the lines hold nothing: idle */
        f->quiet += n;
    else
        f->quiet = 0;
}

int fx_idle(const fx_t *f) { return f->quiet > (uint32_t)(1.1f * COAST_FS); }   /* (longer than the delay) */
