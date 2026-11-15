/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Four global LFOs (lfo.h) */
#include "lfo.h"
#include "../dsp/coast.h"

static const uint16_t SYNC_TICKS[LFO_NSYNC] = {3072, 1536, 768, 384, 288, 192, 144, 128, 96, 72, 64, 48, 36, 32, 24,
                                               16, 12};
static const char *const SYNC_NAME[LFO_NSYNC] = {"8 BAR", "4 BAR", "2 BAR", "1 BAR", "1/2D", "1/2", "1/4D", "1/2T",
                                                 "1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32"};
static const uint8_t DIVS[LFO_NDIV] = {2, 3, 4, 5, 6, 8, 12, 16, 24, 32};
static const char *const SHAPE_NAME[LSH_N] = {"RMP", "SAW", "TRI", "TRP"};

static inline float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
static inline float frac1(float x) { return x - fm_floorf(x); }

void lfo_defaults(lfo_par_t *p)
{
    uint32_t i;
    uint8_t *b = (uint8_t *)p;
    for (i = 0; i < sizeof *p; i++)
        b[i] = 0;
    for (i = 0; i < NLFO; i++) {
        p->f[LFP_RATE + i] = 0.45f + 0.075f * (float)i;   /* FREE: about 0.6, 1.3, 2.5 and 5 Hz */
        p->f[LFP_LEVEL + i] = 1.0f;
        p->f[LFP_PHASE + i] = 0.25f * (float)i;
        p->div[i] = (uint8_t)i;                 /* /2, /3, /4 for 2..4 */
        p->shape[i] = LSH_TRI;
    }
    p->mode = LFO_FREE;
}

int lfo_par_ok(const lfo_par_t *p)
{
    uint32_t i;
    if (p->mode >= LFO_MODES)
        return 0;
    for (i = 0; i < LFP_N; i++)
        if (!(p->f[i] >= 0.0f && p->f[i] <= 1.0f))
            return 0;
    for (i = 0; i < NLFO; i++)
        if (p->div[i] >= LFO_NDIV || p->shape[i] >= LSH_N || p->sync[i] > 1u || p->uni[i] > 1u)
            return 0;
    return 1;
}

void lfo_init(lfo_t *s)
{
    uint32_t i;
    for (i = 0; i < NLFO; i++)
        s->ph[i] = 0.0f;
    s->cyc = 0;
}

float lfo_hz(float rate) { return 0.01f * fm_exp2f(clamp01(rate) * 13.2877124f); }   /* 0.01 x 10^(4 rate) */

static uint32_t sync_index(float rate)
{
    uint32_t i = (uint32_t)(clamp01(rate) * (float)(LFO_NSYNC - 1u) + 0.5f);
    return i < LFO_NSYNC ? i : LFO_NSYNC - 1u;
}

uint32_t lfo_sync_ticks(float rate) { return SYNC_TICKS[sync_index(rate)]; }
const char *lfo_sync_name(float rate) { return SYNC_NAME[sync_index(rate)]; }
uint32_t lfo_div(uint32_t i) { return DIVS[i < LFO_NDIV ? i : 0u]; }
const char *lfo_shape_name(uint32_t s) { return SHAPE_NAME[s < LSH_N ? s : 0u]; }

void lfo_block(lfo_t *s, const lfo_par_t *p, const clk_t *c, uint32_t n, lfo_out_t *o)
{
    uint32_t i, own = p->mode == LFO_FREE ? NLFO : 1u, cyc0 = s->cyc;
    for (i = 0; i < own; i++) {                 /* the LFOs with their own rate: all four in FREE, else LFO 1 */
        lfo_one_t *l = &o->l[i];
        float nxt;
        if (p->sync[i]) {                       /* on the clock: its phase the clock's position */
            uint32_t per = lfo_sync_ticks(p->f[LFP_RATE + i]);
            l->inc = c->tps / (float)per;
            if (c->running) {
                s->ph[i] = ((float)(c->tick % per) + c->frac) / (float)per;
                if (i == 0u)
                    s->cyc = cyc0 = c->tick / per;
            }
        } else {
            l->inc = lfo_hz(p->f[LFP_RATE + i]) * INV_FS;
        }
        l->ph0 = s->ph[i];
        l->amp = 1.0f;
        nxt = s->ph[i] + l->inc * (float)n;     /* (on to the next block: at most a cycle) */
        while (nxt >= 1.0f) {
            nxt -= 1.0f;
            if (i == 0u)
                s->cyc++;
        }
        s->ph[i] = nxt;
    }
    for (i = own; i < NLFO; i++) {              /* QUAD, PHASE, DIVIDE: 2..4 from the master */
        lfo_one_t *l = &o->l[i];
        const lfo_one_t *m = &o->l[0];
        l->inc = m->inc;
        l->amp = 1.0f;
        if (p->mode == LFO_QUAD) {
            l->ph0 = frac1(m->ph0 + 0.25f * (float)i);
            l->amp = p->f[LFP_LEVEL + i];
        } else if (p->mode == LFO_PHASE) {
            l->ph0 = frac1(m->ph0 + p->f[LFP_PHASE + i]);
        } else {                                /* DIVIDE: its cycle starts on one of the master's */
            uint32_t d = lfo_div(p->div[i]);
            l->ph0 = ((float)(cyc0 % d) + m->ph0) / (float)d;
            l->inc = m->inc / (float)d;
        }
    }
    for (i = 0; i < NLFO; i++) {
        o->l[i].shape = p->shape[i];
        o->l[i].uni = p->uni[i];
    }
}

float lfo_wave(const lfo_one_t *l, uint32_t wave, float off)
{
    float ph = frac1(l->ph0 + l->inc * off), y;
    if (wave == LW_SIN) {
        y = fm_sin_turns(ph);
    } else if (wave == LW_SQR) {
        y = ph < 0.5f ? 1.0f : -1.0f;
    } else {
        float tri = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
        switch (l->shape) {
        case LSH_RAMP: y = 2.0f * ph - 1.0f; break;
        case LSH_SAW: y = 1.0f - 2.0f * ph; break;
        case LSH_TRAP: y = tri * 2.0f > 1.0f ? 1.0f : tri * 2.0f < -1.0f ? -1.0f : tri * 2.0f; break;
        default: y = tri; break;
        }
    }
    return l->uni ? (y + 1.0f) * 2.5f * l->amp : y * 5.0f * l->amp;
}
