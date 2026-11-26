/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A lane (lane.h) */
#include "lane.h"
#include "scale.h"
#include "../dsp/coast.h"

#define GAP_SAMPLES 22.0f               /* a gate ends at least this long (0.5 ms) before the next one begins */

static const uint16_t TICKS[DIV_N] = {6, 8, 12, 16, 24, 32, 48, 64, 96, 192, 384};
static const char *const DIV_NAME[DIV_N] = {"X4", "X3", "X2", "16T", "X1", "8T", "/2", "4T", "/4", "/8", "/16"};
/* OFFSET: note values in ticks (96 a quarter) */
static const uint16_t OFS_TICKS[NOFFSET] = {0, 6, 8, 12, 16, 24, 32, 36, 48, 64, 72, 96, 128, 144, 192, 288, 384};
static const char *const OFS_NAME[NOFFSET] = {"0", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8",
                                              "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1/1"};

uint32_t lane_offset_max(uint32_t div)
{
    uint32_t i = NOFFSET - 1u, st = TICKS[div < DIV_N ? div : 0u];
    while (i && OFS_TICKS[i] >= st)
        i--;
    return i;
}

uint32_t lane_offset_ticks(const lane_t *l)
{
    uint32_t m = lane_offset_max(l->div);
    return OFS_TICKS[l->offset < m ? l->offset : m];
}

const char *lane_offset_name(uint32_t i) { return OFS_NAME[i < NOFFSET ? i : 0u]; }

int lane_duplicate(lane_t *l)
{
    uint32_t n = l->length, i;
    if (n < 1u || 2u * n > LANE_STEPS)
        return 0;
    for (i = 0; i < n; i++)
        l->step[(l->first + n + i) % LANE_STEPS] = l->step[(l->first + i) % LANE_STEPS];
    l->length = (uint8_t)(2u * n);
    return 1;
}
static const char *const DIR_NAME[DIR_N] = {"FWD", "REV", "PING-PONG", "RANDOM", "DRUNK"};
static const char *const ROLE_NAME[ROLE_N] = {"TRIG", "OSC", "FREE"};

int lane_step_ticks(int div) { return TICKS[(unsigned)div < DIV_N ? div : DIV_X1]; }
const char *lane_div_name(int div) { return DIV_NAME[(unsigned)div < DIV_N ? div : DIV_X1]; }
const char *lane_dir_name(int dir) { return DIR_NAME[(unsigned)dir < DIR_N ? dir : 0]; }
const char *lane_role_name(int role) { return ROLE_NAME[(unsigned)role < ROLE_N ? role : 0]; }

void lane_default(lane_t *l)
{
    uint8_t *b = (uint8_t *)l;
    uint32_t i;
    for (i = 0; i < sizeof *l; i++)
        b[i] = 0;
    for (i = 0; i < LANE_STEPS; i++) {
        l->step[i].note = 48;
        l->step[i].len = 50;
        l->step[i].prob = 100;
        l->step[i].ratchet = 1;
    }
    l->length = 16;
    l->div = DIV_X1;
    l->dir = DIR_FWD;
    l->swing = 50;
    l->scale = SCALE_GLOBAL;
    l->role = ROLE_TRIG;
    l->follow = 1;
}

void lane_run_init(lane_run_t *r, uint32_t seed)
{
    uint8_t *b = (uint8_t *)r;
    uint32_t i;
    for (i = 0; i < sizeof *r; i++)
        b[i] = 0;
    r->k = -1;
    r->way = 1;
    r->rng = seed | 1u;
    r->epoch = 0xFFFFFFFFu;             /* (the first block starts it) */
}

static uint32_t rnd(lane_run_t *r)
{
    uint32_t x = r->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return r->rng = x;
}

float lane_note_volts(const lane_t *l, int note, int gscale, int groot)
{
    int sc = l->scale == SCALE_GLOBAL ? gscale : (int)l->scale - 1, root = l->scale == SCALE_GLOBAL ? groot : l->root;
    int n = scale_quantize(note + l->transpose, sc, root) + 12 * l->octave;
    return (float)(n - 48) * (1.0f / 12.0f);
}

int lane_now(const lane_t *l, const lane_run_t *r)
{
    return r->k < 0 ? -1 : (int)((l->first + (uint32_t)r->k) % LANE_STEPS);
}

int lane_empty(const lane_t *l)
{
    uint32_t k, n = l->length ? l->length : 1u;
    for (k = 0; k < n; k++) {
        const step_t *s = &l->step[(l->first + k) % LANE_STEPS];
        if ((s->flags & STEP_GATE) && s->prob > 0u)
            return 0;
    }
    return 1;
}

/* the gate down; an empty B lane's CV and MOD to C3 with it (empty_c3) */
static void gate_down(const lane_t *l, lane_run_t *r)
{
    r->o.gate = 0.0f;
    if (r->empty_c3 && (r->o.cv != 0.0f || r->o.mod != 0.0f) && lane_empty(l))
        r->o.cv = r->o.mod = r->step_cv = r->step_mod = 0.0f;
}

/* the next position in the lane, by its direction; *wrap: its cycle begins there */
static void advance(const lane_t *l, lane_run_t *r, uint8_t *wrap)
{
    int L = l->length ? l->length : 1;
    switch (l->dir) {
    case DIR_REV:
        r->k = (int16_t)(r->k <= 0 || r->k >= L ? L - 1 : r->k - 1);
        *wrap = r->k == L - 1;
        break;
    case DIR_PINGPONG: {                        /* 0 .. L-1 .. 1, the ends once */
        int p = L > 1 ? 2 * L - 2 : 1, pos = (int)(r->count % (uint32_t)p);
        r->k = (int16_t)(pos < L ? pos : p - pos);
        *wrap = pos == 0;
        break;
    }
    case DIR_RANDOM:
        r->k = (int16_t)(rnd(r) % (uint32_t)L);
        *wrap = r->count % (uint32_t)L == 0;
        break;
    case DIR_DRUNK:                             /* one step either way, bouncing at the ends */
        if (r->k < 0 || L == 1) {
            r->k = 0;
        } else {
            r->k = (int16_t)(r->k + ((rnd(r) & 1u) ? 1 : -1));
            if (r->k < 0)
                r->k = 1;
            if (r->k >= L)
                r->k = (int16_t)(L - 2);
        }
        *wrap = r->count % (uint32_t)L == 0;
        break;
    default:
        r->k = (int16_t)(r->k + 1 >= L ? 0 : r->k + 1);
        *wrap = r->k == 0;
        break;
    }
}

/* a step begins: where it is, whether it plays, and its events (ticks after its start) */
static void start_step(const lane_t *l, lane_run_t *r, float st, float gap, int gscale, int groot)
{
    const step_t *s;
    uint8_t wrap = 0;
    int play;
    float d;
    advance(l, r, &wrap);
    s = &l->step[(l->first + (uint32_t)r->k) % LANE_STEPS];
    play = (s->flags & STEP_GATE) && (s->prob >= 100u || rnd(r) % 100u < s->prob);
    d = (r->count & 1u) && l->swing > 50u ? (float)(l->swing > 75u ? 25 : l->swing - 50u) * (1.0f / 50.0f) * st : 0.0f;
    r->nev = r->iev = 0;
    r->o.wrap = wrap;
    if (!play) {                                /* a rest: the gate down (a tie into it ends) */
        r->ev_t[0] = 0.0f;
        r->ev_g[0] = 0;
        r->nev = 1;
    } else {
        uint32_t rat = s->ratchet < 1u ? 1u : s->ratchet > 4u ? 4u : s->ratchet, j;
        float part = (st - d) / (float)rat;
        int tie = rat == 1u && (s->flags & STEP_TIE);
        r->step_cv = lane_note_volts(l, s->note, gscale, groot);
        r->step_mod = (float)(s->mod > 100u ? 100u : s->mod) * (SLOPE_V / 100.0f);
        for (j = 0; j < rat; j++) {
            float on = d + (float)j * part, len = (float)(s->len < 5u ? 5u : s->len > 100u ? 100u : s->len) * 0.01f * part;
            if (len > part - gap)
                len = part - gap;
            if (len < gap)
                len = gap;
            r->ev_t[r->nev] = on;
            r->ev_g[r->nev++] = 1;
            if (!tie) {
                r->ev_t[r->nev] = on + len;
                r->ev_g[r->nev++] = 0;
            }
        }
    }
    r->count++;
}

static int sw_now(const lane_t *l, const lane_run_t *r, const lane_sw_t *sw, uint32_t nt)   /* the step at nt is the
                                                                                         * switch's */
{
    if (!sw || sw->done)
        return 0;
    if (!sw->restart)
        return nt >= sw->at;
    if (sw->at == LANE_SW_WRAP) {               /* (where it would go: a copy advanced) */
        lane_run_t q = *r;
        uint8_t w = 0;
        advance(l, &q, &w);
        return w;
    }
    return nt == sw->at;
}

uint32_t lane_block(const lane_t *l, lane_run_t *r, const clk_t *c, uint32_t n, int gscale, int groot,
                    lane_change_t *ch, uint32_t max)
{
    return lane_block_sw(l, r, c, n, gscale, groot, ch, max, 0);
}

uint32_t lane_block_sw(const lane_t *l, lane_run_t *r, const clk_t *c, uint32_t n, int gscale, int groot,
                       lane_change_t *ch, uint32_t max, lane_sw_t *sw)
{
    uint32_t cnt = 0, st = (uint32_t)lane_step_ticks(l->div);
    float gap = GAP_SAMPLES * c->tps, of = (float)lane_offset_ticks(l);   /* (OFFSET: the steps and their events later) */
    if (r->epoch != c->epoch) {                 /* the transport started (or moved): from the step it is at */
        uint32_t steps = (c->tick + st - 1u) / st;
        r->epoch = c->epoch;
        r->count = steps;
        r->k = (int16_t)(steps && l->dir == DIR_FWD ? (int)((steps - 1u) % (l->length ? l->length : 1u)) : -1);
        r->way = 1;
        r->nev = r->iev = 0;
        r->next_tick = steps * st;
        r->step_tick = r->next_tick - st;
        r->st = st;
        if (r->o.gate > 0.0f && cnt < max) {
            gate_down(l, r);
            ch[cnt].off = 0;
            ch[cnt++].o = r->o;
        }
    }
    if (r->o.gate <= 0.0f && (r->o.cv != 0.0f || r->o.mod != 0.0f) && cnt < max) {   /* (stopped, or between steps:
                                                                                     * a B lane emptied) */
        gate_down(l, r);
        if (r->o.cv == 0.0f && r->o.mod == 0.0f) {
            ch[cnt].off = 0;
            ch[cnt].o = r->o;
            ch[cnt++].o.wrap = 0;               /* (a wrap still to come stays its step's) */
        }
    }
    if (!c->running)
        return cnt;
    if (r->st != st) {                          /* the division changed: on its grid from the next step */
        r->next_tick = (c->tick / st + 1u) * st;
        r->st = st;
    }
    while (cnt < max) {
        uint32_t nt = r->next_tick, off;        /* the next step's tick: a restart before it ends this one there */
        float te, ts, t;
        if (sw && !sw->done && sw->restart && sw->at != LANE_SW_WRAP && sw->at < nt)
            nt = sw->at;
        te = r->iev < r->nev ? clk_samples_to(c, r->step_tick, r->ev_t[r->iev] + of) : 1e30f;
        ts = clk_samples_to(c, nt, of);
        t = te <= ts ? te : ts;
        if (t >= (float)n)
            break;
        off = t <= 0.0f ? 0u : (uint32_t)t;
        if (t > 0.0f && (float)off < t)
            off++;                              /* the first sample at or after it */
        if (off >= n)
            break;
        if (te <= ts) {                         /* the step's next event */
            if (r->ev_g[r->iev]) {
                r->o.gate = GATE_V;
                r->o.cv = r->step_cv;
                r->o.mod = r->step_mod;
            } else {
                gate_down(l, r);
            }
            r->iev++;
            ch[cnt].off = (uint16_t)off;
            ch[cnt++].o = r->o;
            r->o.wrap = 0;
        } else {                                /* the next step */
            int held = 0;
            if (sw_now(l, r, sw, nt)) {         /* the scene's lane from here (or the project's asked for) */
                l = sw->next;
                gscale = sw->gscale;
                groot = sw->groot;
                st = (uint32_t)lane_step_ticks(l->div);
                of = (float)lane_offset_ticks(l);
                if (sw->restart) {
                    r->k = -1;
                    r->count = 0;
                    r->way = 1;
                    held = r->o.gate > 0.0f;    /* (a note held across it: cut off the step) */
                } else if (r->k >= 0) {
                    r->k = (int16_t)(r->k % (l->length ? l->length : 1));
                }
                r->st = st;
                sw->done = 1;
                sw->tick = nt;
            }
            r->step_tick = nt;
            r->next_tick = nt + st;
            start_step(l, r, (float)st, gap, gscale, groot);
            if (held) {                         /* its gate down here, the new step's a gap later: a fresh gate */
                uint32_t j;
                gate_down(l, r);
                ch[cnt].off = (uint16_t)off;
                ch[cnt++].o = r->o;
                r->o.wrap = 0;
                for (j = 0; j < r->nev; j++)
                    r->ev_t[j] += gap;
            }
        }
    }
    return cnt;
}
