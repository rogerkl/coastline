/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The matrix into the voices (eval.h) */
#include "eval.h"
#include "../seq/route.h"

lane_out_t ctx_lane(const srcctx_t *c, uint32_t l, uint32_t off)
{
    lane_out_t o = c->lstart[l];
    uint32_t i;
    for (i = 0; i < c->nlch[l] && c->lch[l][i].off <= off; i++)
        o = c->lch[l][i].o;
    if (c->ov[l] >= 0) {
        o.cv = (float)(c->ov[l] - 48) * (1.0f / 12.0f);
        o.gate = GATE_V;
        return o;
    }
    if (off < c->hold_end[l])                   /* a released note's pitch, until the lane's own next note */
        o.cv = c->hold_cv[l];
    if (c->ovg[l])
        o.gate = GATE_V;
    else if (c->mute[l])
        o.gate = 0.0f;
    return o;
}

static float wrap_at(const srcctx_t *c, uint32_t l, uint32_t off)
{
    uint32_t i, ago = c->wrap_ago[l] + off;
    for (i = 0; i < c->nlch[l] && c->lch[l][i].off <= off; i++)
        if (c->lch[l][i].o.wrap)
            ago = off - c->lch[l][i].off;
    return ago < WRAP_PULSE ? GATE_V : 0.0f;
}

static float clock_at(const srcctx_t *c, uint32_t off)
{
    uint8_t lv = c->cl_start;
    uint32_t i;
    for (i = 0; i < c->ncl && c->cl_off[i] <= off; i++)
        lv = c->cl_lv[i];
    return lv ? GATE_V : 0.0f;
}

float src_at(const srcctx_t *c, uint32_t src, uint32_t off)
{
    int v = src_voice(src), l = src_lane(src);
    if (v >= 0) {
        uint32_t o = (src - SRC_V(0, 0)) % NVO;
        if (o == VO_MTH)
            return c->vmath[v];
        return c->vout[v][o][off];              /* (TRI SQR SLP EOC CON EON DYN RND: voice_out_t's order) */
    }
    if (l >= 0) {
        uint32_t o = (src - SRC_L(0, 0)) % NLO;
        lane_out_t lo;
        if (o == LO_WRP)
            return wrap_at(c, (uint32_t)l, off);
        lo = ctx_lane(c, (uint32_t)l, off);
        return o == LO_CV ? lo.cv : o == LO_GT ? lo.gate : lo.mod;
    }
    if (src == SRC_CLK)
        return clock_at(c, off);
    if (src == SRC_OFS)
        return OFFSET_V;
    if (src >= SRC_M(0, 0) && src < SRC_OFS)
        return c->midi[(src - SRC_M(0, 0)) / NMO][(src - SRC_M(0, 0)) % NMO];
    if (src_lfo(src) >= 0)
        return lfo_wave(&c->lfo.l[src_lfo(src)], (src - SRC_LFO(0, 0)) % NLFO_W, (float)off);
    return 0.0f;
}

float row_cables(const matrix_t *m, uint32_t v, uint32_t d, const srcctx_t *c, uint32_t off)
{
    const row_t *r = &m->r[v][d];
    float s = 0.0f;
    uint32_t k;
    for (k = 0; k < 2u; k++)
        if (cable_live(&r->c[k]))
            s += cable_gain(&r->c[k]) * src_at(c, r->c[k].src, off);
    return s;
}

void eval_inputs(const matrix_t *m, uint32_t v, const lane_t *lb, const srcctx_t *c, uint32_t off, voice_in_t *in)
{
    const row_t *r = m->r[v];
    lane_out_t a = ctx_lane(c, 2u * v, off), b = ctx_lane(c, 2u * v + 1u, off);
    voice_in_t nrm;
    uint8_t *z = (uint8_t *)&nrm;
    uint32_t i;
    for (i = 0; i < sizeof nrm; i++)
        z[i] = 0;
    lanes_to_voice(&a, &b, lb, &nrm);           /* the normals from the lanes */
    in->voct = nrm.voct + row_cables(m, v, D_VOCT, c, off);             /* (always on: decision 1) */
    in->gate = (r[D_GATE].n ? nrm.gate : 0.0f) + row_cables(m, v, D_GATE, c, off);
    in->trig = (r[D_TRIG].n ? nrm.trig : 0.0f) + row_cables(m, v, D_TRIG, c, off);
    in->slope_time = (r[D_TIME].n ? nrm.slope_time : 0.0f) + row_cables(m, v, D_TIME, c, off);
    in->sync = r[D_TIME].n ? nrm.sync : 0.0f;
    in->cycle = row_cables(m, v, D_CYCLE, c, off);
    in->decay_cv = row_cables(m, v, D_DECAY, c, off);
    in->overtone_cv = row_cables(m, v, D_OVT, c, off);
    in->multiply_cv = row_cables(m, v, D_MULT, c, off);
    in->balance_cv = row_cables(m, v, D_BALCV, c, off);
    in->dynamics_cv = row_cables(m, v, D_DYN, c, off);
    in->math1 = row_cables(m, v, D_MATH1, c, off);
    in->math2 = row_cables(m, v, D_MATH2, c, off);
    in->clock = r[D_CLOCK].n ? clock_at(c, off) : 0.0f;   /* (its cables a sample each: the caller's clock_audio) */
    in->linfm = 0.0f;
    in->patched = (r[D_MULT].n ? 0u : IN_MULT_CV) | (r[D_BALIN].n ? 0u : IN_BAL_IN) |
                  (r[D_BALCV].n ? 0u : IN_BAL_CV) | (r[D_DYN].n ? 0u : IN_DYN_CV) | (r[D_MATH2].n ? 0u : IN_MATH2);
}

int eval_audio(const matrix_t *m, uint32_t v, uint32_t d, const srcctx_t *c, float *buf, uint32_t n)
{
    const row_t *r = &m->r[v][d];
    uint32_t k, i, any = 0;
    for (k = 0; k < 2u; k++) {
        const cable_t *cb = &r->c[k];
        float a;
        int sv;
        if (!cable_live(cb))
            continue;
        a = cable_gain(cb);
        sv = src_voice(cb->src);
        if (!any)
            for (i = 0; i < n; i++)
                buf[i] = 0.0f;
        any = 1;
        if (sv >= 0 && (cb->src - SRC_V(0, 0)) % NVO < 8u) {   /* a voice's output: its buffer, a sample each */
            const float *x = c->vout[sv][(cb->src - SRC_V(0, 0)) % NVO];
            for (i = 0; i < n; i++)
                buf[i] += a * x[i];
        } else {                                /* the rest change only now and then */
            for (i = 0; i < n; i++)
                buf[i] += a * src_at(c, cb->src, i);
        }
    }
    return (int)any;
}

/* the next change after pos of a lane, of the clock */
static uint32_t lane_next(const srcctx_t *c, uint32_t l, uint32_t pos, uint32_t best)
{
    uint32_t i;
    for (i = 0; i < c->nlch[l]; i++)
        if (c->lch[l][i].off > pos) {
            if (c->lch[l][i].off < best)
                best = c->lch[l][i].off;
            break;
        }
    return best;
}

void eval_cut_plan(const matrix_t *m, uint32_t v, cutplan_t *p)
{
    const row_t *r = m->r[v];
    uint32_t d, k;
    int tick = 0, clk = r[D_CLOCK].n != 0;
    p->lanes = 3u << (2u * v);                   /* its own lanes (the normals) */
    for (d = 0; d < NDST; d++) {
        if (dst_kind((int)d) == DK_AUDIO || dst_kind((int)d) == DK_MIX || d == D_CLOCK)
            continue;                            /* (a sample each, RANDOM CLOCK's cables too; the mix's) */
        for (k = 0; k < 2u; k++) {
            const cable_t *cb = &r[d].c[k];
            int l;
            if (!cable_live(cb))
                continue;
            l = src_lane(cb->src);
            if (l >= 0) {
                p->lanes |= 1u << l;
                if ((cb->src - SRC_L(0, 0)) % NLO == LO_WRP)
                    tick = 1;                    /* (its pulse's end too) */
            } else if (cb->src == SRC_CLK) {
                clk = 1;
            } else if (src_voice(cb->src) >= 0 || src_lfo(cb->src) >= 0) {
                tick = 1;                        /* (a voice's output, an LFO: every 32 samples) */
            }
        }
    }
    p->clk = (uint8_t)clk;
    p->tick = (uint8_t)tick;
}

uint32_t eval_next_cut_p(const cutplan_t *p, const srcctx_t *c, uint32_t pos, uint32_t n)
{
    uint32_t best = n, i, l;
    for (l = 0; l < MX_LANES; l++)
        if (p->lanes >> l & 1u)
            best = lane_next(c, l, pos, best);
    if (p->clk)
        for (i = 0; i < c->ncl; i++)
            if (c->cl_off[i] > pos) {
                if (c->cl_off[i] < best)
                    best = c->cl_off[i];
                break;
            }
    if (p->tick && (pos / TICK + 1u) * TICK < best)
        best = (pos / TICK + 1u) * TICK;
    return best;
}

uint32_t eval_next_cut(const matrix_t *m, uint32_t v, const srcctx_t *c, uint32_t pos, uint32_t n)
{
    cutplan_t p;
    eval_cut_plan(m, v, &p);
    return eval_next_cut_p(&p, c, pos, n);
}
