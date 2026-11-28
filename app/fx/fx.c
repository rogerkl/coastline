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
/* the plate's twelve lines, one after another in rb: each one's length and place are constants, so a tap or a put
 * reads one value of the line's (its next write), not three (BENCH's CPU view: a load costs two float operations) */
enum { L_IN0, L_IN1, L_IN2, L_IN3, L_APL1, L_DL1, L_APL2, L_DL2, L_APR1, L_DR1, L_APR2, L_DR2, NLINES };
static const uint32_t LLEN[NLINES] = {105u, 79u, 281u, 205u, AP1L + (uint32_t)EXC + 2u, DL1, AP2L, DL2,
                                      AP1R + (uint32_t)EXC + 2u, DR1, AP2R, DR2};
static const uint32_t LOFF[NLINES] = {0u, 105u, 184u, 465u, 670u, 1182u, 4483u, 5817u, 8574u, 9261u, 12387u,
                                      14356u};   /* (the running sums of LLEN: FX_RLEN in all) */
typedef char fx_lines_fit[14356u + DR2 == FX_RLEN && 670u + AP1L + (uint32_t)EXC + 2u == 1182u ? 1 : -1];

static inline float tap(const fx_t *f, uint32_t l, uint32_t d)   /* line l, written d samples ago (1..its length) */
{
    int32_t i = (int32_t)f->lw[l] - (int32_t)d;
    if (i < 0)
        i += (int32_t)LLEN[l];
    return (float)f->rb[LOFF[l] + (uint32_t)i] * IQ;
}

static inline void put(fx_t *f, uint32_t l, float x)
{
    uint32_t w = f->lw[l];
    f->rb[LOFF[l] + w] = q16(x);
    f->lw[l] = w + 1u == LLEN[l] ? 0u : w + 1u;
}

static inline float ap(fx_t *f, uint32_t l, uint32_t d, float g, float x)   /* (g + z^-d) / (1 + g z^-d) */
{
    float t = tap(f, l, d), w = x - g * t;
    put(f, l, w);
    return t + g * w;
}

static inline float ap_mod(fx_t *f, uint32_t l, float d, float g, float x)  /* the same, its length moving */
{
    uint32_t i = (uint32_t)d;
    float a = tap(f, l, i), t = a + (tap(f, l, i + 1u) - a) * (d - (float)i), w = x - g * t;
    put(f, l, w);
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

/* HB39 as a 1 -> 2 interpolator, the left and the right return together (each coefficient read once) */
static inline void up2(fx_t *f, float xl, float xr, float *l0, float *l1, float *r0, float *r1)
{
    const float *p, *q;
    float yl = 0.0f, yr = 0.0f;
    uint32_t i, w = f->upw + 1u >= 2u * HB39_M ? 0u : f->upw + 1u;
    f->upw = w;
    f->upx[0][w] = f->upx[0][w + 2u * HB39_M] = xl;
    f->upx[1][w] = f->upx[1][w + 2u * HB39_M] = xr;
    p = f->upx[0] + w + 1u;                     /* the last 2M, oldest first */
    q = f->upx[1] + w + 1u;
    for (i = 1; i <= HB39_M; i++) {
        float h = HB39[i - 1u];
        yl += h * (p[HB39_M - 1u + i] + p[HB39_M - i]);
        yr += h * (q[HB39_M - 1u + i] + q[HB39_M - i]);
    }
    *l0 = 2.0f * yl;                            /* between two inputs */
    *l1 = p[HB39_M];                            /* on one */
    *r0 = 2.0f * yr;
    *r1 = q[HB39_M];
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
    f->rb = rline;                              /* (the lines' write indices: 0, as the rest) */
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
    f->bw += 0.6f * (x - f->bw);                /* the input's band limit */
    d = f->bw;
    d = ap(f, L_IN0, IN_LEN[0], IN_G[0], d);    /* the input's diffusion */
    d = ap(f, L_IN1, IN_LEN[1], IN_G[1], d);
    d = ap(f, L_IN2, IN_LEN[2], IN_G[2], d);
    d = ap(f, L_IN3, IN_LEN[3], IN_G[3], d);
    endl = tap(f, L_DL2, DL2);                  /* the halves' ends, each into the other */
    endr = tap(f, L_DR2, DR2);
    c = f->lfo.x;                               /* the modulation: a slow rotation */
    s = f->lfo.y;
    f->lfo.x = c - LFO_W * s;
    f->lfo.y = s + LFO_W * c;
    a = ap_mod(f, L_APL1, (float)AP1L + EXC * c, -0.7f, d + f->k_decay * endr);   /* the left half */
    s = tap(f, L_DL1, DL1);
    put(f, L_DL1, a);
    f->dampl += (1.0f - f->k_damp) * (s - f->dampl);
    put(f, L_DL2, ap(f, L_APL2, AP2L, 0.5f, f->dampl * f->k_decay));
    a = ap_mod(f, L_APR1, (float)AP1R + EXC * f->lfo.y, -0.7f, d + f->k_decay * endl);   /* the right */
    s = tap(f, L_DR1, DR1);
    put(f, L_DR1, a);
    f->dampr += (1.0f - f->k_damp) * (s - f->dampr);
    put(f, L_DR2, ap(f, L_APR2, AP2R, 0.5f, f->dampr * f->k_decay));
    *yl = 0.6f * (tap(f, L_DR1, 197) + tap(f, L_DR1, 2204) - tap(f, L_APR2, 1418) + tap(f, L_DR2, 1479) -
                  tap(f, L_DL1, 1475) - tap(f, L_APL2, 139) - tap(f, L_DL2, 790));
    *yr = 0.6f * (tap(f, L_DL1, 262) + tap(f, L_DL1, 2688) - tap(f, L_APL2, 910) + tap(f, L_DL2, 1981) -
                  tap(f, L_DR1, 1565) - tap(f, L_APR2, 248) - tap(f, L_DR2, 90));
}

/* the delay pass: the block's send down to FX_FS and through the delay, a pair of samples at a time (their parity
 * carried from block to block); for the plate pass, each low-rate sample's plate input and the repeats as heard */
void fx_render_delay(fx_t *f, const float *send, uint32_t n)
{
    float fb, peak_in = 0.0f;
    uint32_t i, k = 0;
    derive(f);
    fb = 0.95f * f->par[FXP_DFB];
    f->half0 = f->half;
    for (i = 0; i < n && i < FX_MAXN; i++) {
        float x = send[i], lo, ro, ho, hr, a, b;
        peak_in = fm_maxf(peak_in, fm_fabsf(x));
        if (!f->half) {                         /* the even half of a pair: kept for the odd */
            f->xe = x;
            f->half = 1u;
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
        f->px[k] = (x + f->par[FXP_RFROMD] * 0.5f * (lo + ro)) * 0.6f;   /* (the plate's input) */
        f->pho[k] = ho;
        f->phr[k] = hr;
        k++;
    }
    f->tone_l = fm_flush(f->tone_l);
    f->tone_r = fm_flush(f->tone_r);
    f->hp_l = fm_flush(f->hp_l);
    f->hp_r = fm_flush(f->hp_r);
    f->peak_in = peak_in;
}

/* the plate pass: the plate on what the delay pass left, the returns' levels, back up to the FM-1's rate, added into
 * l and r (the same parity as the delay pass's); idle once both are quiet */
void fx_render_plate(fx_t *f, float *l, float *r, uint32_t n)
{
    float peak_out = 0.0f, dstep, rstep, m;
    uint32_t i, k = 0, half = f->half0;
    n = n < FX_MAXN ? n : FX_MAXN;
    dstep = (f->tgt[FXP_DLEVEL] - f->dlev) * (2.0f / (float)(n + 1u));
    rstep = (f->tgt[FXP_RLEVEL] - f->rlev) * (2.0f / (float)(n + 1u));
    for (i = 0; i < n; i++) {
        float rl, rr, yl, yr, l0, l1, r0, r1;
        if (!half) {                            /* the even half of a pair: an output made last time */
            half = 1u;
            l[i] += f->pend_l;
            r[i] += f->pend_r;
            continue;
        }
        half = 0;
        plate(f, f->px[k], &rl, &rr);           /* the plate */
        f->dlev += dstep;
        f->rlev += rstep;
        yl = f->dlev * f->pho[k] + f->rlev * rl;
        yr = f->dlev * f->phr[k] + f->rlev * rr;
        k++;
        peak_out = fm_maxf(peak_out, fm_maxf(fm_fabsf(yl), fm_fabsf(yr)));
        up2(f, yl, yr, &l0, &l1, &r0, &r1);     /* back up to the FM-1's rate */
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
    f->bw = fm_flush(f->bw);
    f->dampl = fm_flush(f->dampl);
    f->dampr = fm_flush(f->dampr);
    if (f->peak_in < FX_QUIET_V && peak_out < FX_QUIET_V)   /* quiet long enough that the lines hold nothing: idle */
        f->quiet += n;
    else
        f->quiet = 0;
}

void fx_render(fx_t *f, const float *send, float *l, float *r, uint32_t n)
{
    while (n) {                                  /* (FX_MAXN at a time: the passes' room) */
        uint32_t m = n < FX_MAXN ? n : FX_MAXN;
        fx_render_delay(f, send, m);
        fx_render_plate(f, l, r, m);
        send += m;
        l += m;
        r += m;
        n -= m;
    }
}

int fx_idle(const fx_t *f) { return f->quiet > (uint32_t)(1.1f * COAST_FS); }   /* (longer than the delay) */
