/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A voice's EQ (eq.h) */
#include "eq.h"

const float EQ_SEMI_LO[EQ_BANDS] = {0.0f, 16.0f, 40.0f, 68.0f};
const float EQ_SEMI_HI[EQ_BANDS] = {68.0f, 96.0f, 116.0f, 119.0f};
const float EQ_SEMI_DEF[EQ_BANDS] = {28.0f, 52.0f, 80.0f, 104.0f};

#define GLIDE_K 0.0867f                  /* a tick's share of the way: 1 - exp(-EQ_TICK / (8 ms x FS)) */
#define SNAP_DB 0.05f                    /* this near the target: there (inaudible) */
#define SNAP_SEMI 0.05f

float eq_band_hz(float semi) { return EQ_HZ0 * fm_exp2f(semi * (1.0f / 12.0f)); }

void eq_coef(uint32_t band, float g_db, float semi, eq_coef_t *c)
{
    float w = FM_TWO_PI * fm_minf(eq_band_hz(semi), 0.45f * COAST_FS) * INV_FS, sh = fm_sinf(0.5f * w);
    float cw = 1.0f - 2.0f * sh * sh, sw = fm_sinf(w);   /* (cos from the half angle: exact near 0 Hz) */
    float A = fm_exp2f(g_db * (0.166096405f * 0.5f)), a0, b0, b1, b2, a1, a2;   /* 10^(dB / 40) */
    if (band == EQ_LOW || band == EQ_HIGH) {     /* shelves, slope 1: alpha = sin(w) / sqrt(2) */
        float k = 2.0f * fm_sqrtf(A) * sw * 0.707106781f, ap = A + 1.0f, am = A - 1.0f, s = band == EQ_LOW ? 1.0f : -1.0f;
        b0 = A * (ap - s * am * cw + k);
        b1 = s * 2.0f * A * (am - s * ap * cw);
        b2 = A * (ap - s * am * cw - k);
        a0 = ap + s * am * cw + k;
        a1 = -s * 2.0f * (am + s * ap * cw);
        a2 = ap + s * am * cw - k;
    } else {                                     /* a bell */
        float al = sw * (0.5f / EQ_Q);
        b0 = 1.0f + al * A;
        b1 = -2.0f * cw;
        b2 = 1.0f - al * A;
        a0 = 1.0f + al / A;
        a1 = b1;
        a2 = 1.0f - al / A;
    }
    a0 = 1.0f / a0;
    c->b0 = b0 * a0;
    c->b1 = b1 * a0;
    c->b2 = b2 * a0;
    c->a1 = a1 * a0;
    c->a2 = a2 * a0;
}

float eq_mag_db(const eq_coef_t *c, float hz)
{
    float w = FM_TWO_PI * hz * INV_FS, c1 = fm_cosf(w), s1 = fm_sinf(w), c2 = c1 * c1 - s1 * s1, s2 = 2.0f * s1 * c1;
    float nr = c->b0 + c->b1 * c1 + c->b2 * c2, ni = c->b1 * s1 + c->b2 * s2;
    float dr = 1.0f + c->a1 * c1 + c->a2 * c2, di = c->a1 * s1 + c->a2 * s2;
    float n2 = nr * nr + ni * ni, d2 = dr * dr + di * di;
    return 3.01029996f * fm_log2f(fm_maxf(n2, 1e-20f) / fm_maxf(d2, 1e-20f));   /* 10 log10 of the power ratio */
}

void eq_init(eq_t *e)
{
    uint8_t *p = (uint8_t *)e;
    uint32_t b, i;
    for (i = 0; i < sizeof *e; i++)
        p[i] = 0;
    for (b = 0; b < EQ_BANDS; b++)
        e->s[b] = EQ_SEMI_DEF[b];
}

static void eq_step(eq_t *e, const float *g_db, const float *semi)   /* a tick: towards the targets */
{
    uint32_t b;
    for (b = 0; b < EQ_BANDS; b++) {
        float tg = fm_clampf(g_db[b], -EQ_DB, EQ_DB), ts = fm_clampf(semi[b], EQ_SEMI_LO[b], EQ_SEMI_HI[b]);
        float g = e->g[b], s = e->s[b];
        if (g == tg && s == ts)
            continue;
        if (g == 0.0f && tg == 0.0f) {           /* (off, staying off: the frequency at once) */
            e->s[b] = ts;
            continue;
        }
        g += (tg - g) * GLIDE_K;
        s += (ts - s) * GLIDE_K;
        if (fm_fabsf(tg - g) < SNAP_DB)
            g = tg;
        if (fm_fabsf(ts - s) < SNAP_SEMI)
            s = ts;
        e->g[b] = g;
        e->s[b] = s;
        if (g == 0.0f) {                         /* flat: out of the path (an exact 0 dB band passes the input as it is) */
            e->on &= (uint8_t)~(1u << b);
            e->z1[b] = e->z2[b] = 0.0f;
        } else {
            e->on |= (uint8_t)(1u << b);
            eq_coef(b, g, s, &e->c[b]);
        }
    }
}

static void biquad(const eq_coef_t *c, float *z1, float *z2, const float *x, float *y, uint32_t n)
{
    float b0 = c->b0, b1 = c->b1, b2 = c->b2, a1 = c->a1, a2 = c->a2, s1 = *z1, s2 = *z2;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float in = x[i], out = b0 * in + s1;
        s1 = b1 * in - a1 * out + s2;
        s2 = b2 * in - a2 * out;
        y[i] = out;
    }
    *z1 = s1;
    *z2 = s2;
}

const float *eq_render(eq_t *e, const float *g_db, const float *semi, const float *in, float *out, uint32_t n)
{
    uint32_t i0 = 0, b;
    if (!e->on) {                                /* flat: nothing to do unless a gain is asked for */
        for (b = 0; b < EQ_BANDS && g_db[b] == 0.0f; b++)
            ;
        if (b == EQ_BANDS) {
            for (b = 0; b < EQ_BANDS; b++)
                e->s[b] = fm_clampf(semi[b], EQ_SEMI_LO[b], EQ_SEMI_HI[b]);
            return in;
        }
    }
    while (i0 < n) {
        uint32_t m;
        const float *x = in + i0;
        if (!e->left) {
            eq_step(e, g_db, semi);
            e->left = EQ_TICK;
        }
        m = e->left < n - i0 ? e->left : n - i0;
        if (!e->on) {                            /* (flat again, mid-call) */
            uint32_t i;
            for (i = 0; i < m; i++)
                out[i0 + i] = x[i];
        } else {
            for (b = 0; b < EQ_BANDS; b++)
                if (e->on >> b & 1u) {
                    biquad(&e->c[b], &e->z1[b], &e->z2[b], x, out + i0, m);
                    x = out + i0;                /* (the next band from here, in place) */
                }
        }
        e->left -= m;
        i0 += m;
    }
    for (b = 0; b < EQ_BANDS; b++) {             /* no denormals in a long silence */
        e->z1[b] = fm_flush(e->z1[b]);
        e->z2[b] = fm_flush(e->z2[b]);
    }
    return out;
}
