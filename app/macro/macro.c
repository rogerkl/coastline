/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Macros (macro.h) */
#include "macro.h"

static const float PLO[VP_N] = {[VP_PITCH] = -PITCH_RANGE, [VP_FINE] = -FINE_RANGE, [VP_MULT_ATT] = -1.0f,
                                [VP_SLOPE_RESP] = -1.0f, [VP_MATH_ATT] = -1.0f, [VP_PAN] = -1.0f,
                                [VP_EQ_G1] = -EQ_DB, [VP_EQ_G2] = -EQ_DB, [VP_EQ_G3] = -EQ_DB, [VP_EQ_G4] = -EQ_DB,
                                [VP_EQ_F1] = 0.0f, [VP_EQ_F2] = 16.0f, [VP_EQ_F3] = 40.0f, [VP_EQ_F4] = 68.0f};
static const float PHI[VP_N] = {[VP_PITCH] = PITCH_RANGE, [VP_FINE] = FINE_RANGE, [VP_LINFM] = 1.0f,
                                [VP_OVERTONE] = 1.0f, [VP_OVT_ATT] = 1.0f, [VP_MULTIPLY] = 1.0f, [VP_MULT_ATT] = 1.0f,
                                [VP_RISE] = 1.0f, [VP_FALL] = 1.0f, [VP_SLOPE_RESP] = 1.0f, [VP_ONSET] = 1.0f,
                                [VP_SUSTAIN] = 1.0f, [VP_DECAY] = 1.0f, [VP_CONTOUR_RESP] = 1.0f, [VP_BALANCE] = 1.0f,
                                [VP_DYNAMICS] = 1.0f, [VP_MATH_ATT] = 1.0f, [VP_LEVEL] = 1.0f, [VP_PAN] = 1.0f,
                                [VP_GLIDE] = 1.0f, [VP_SEND] = 1.0f,
                                [VP_EQ_G1] = EQ_DB, [VP_EQ_G2] = EQ_DB, [VP_EQ_G3] = EQ_DB, [VP_EQ_G4] = EQ_DB,
                                [VP_EQ_F1] = 68.0f, [VP_EQ_F2] = 96.0f, [VP_EQ_F3] = 116.0f, [VP_EQ_F4] = 119.0f};
                                /* (the EQ's frequencies: eq.h EQ_SEMI_LO, EQ_SEMI_HI) */
static const char *const PNAME[VP_N] = {"PITCH", "FINE", "LIN FM", "OVERTONE", "OVT CV", "MULTIPLY", "MULT CV", "RISE",
                                        "FALL", "SLOPE RESP", "ONSET", "SUSTAIN", "DECAY", "CONT RESP", "BALANCE",
                                        "DYNAMICS", "MATH CH2", "LEVEL", "PAN", "GLIDE", "SEND", "EQ LOW", "EQ LO MID",
                                        "EQ HI MID", "EQ HIGH", "LOW HZ", "LO MID HZ", "HI MID HZ", "HIGH HZ"};
static const char *const PSHORT[VP_N] = {"PIT", "FINE", "LFM", "OVT", "OVTC", "MULT", "MLTC", "RISE", "FALL", "SRSP",
                                         "ONS", "SUS", "DEC", "CRSP", "BAL", "DYN", "MATH", "LEV", "PAN", "GLID",
                                         "SND", "LO", "LMID", "HMID", "HI", "LOF", "LMF", "HMF", "HIF"};
static const char *const FXNAME[FXP_N] = {"DLY TIME", "DLY FB", "DLY TONE", "DLY LEV", "REV DEC", "REV TONE",
                                          "REV<DLY", "REV LEV"};

float macro_param_lo(int vp) { return PLO[(unsigned)vp < VP_N ? vp : 0]; }
float macro_param_hi(int vp) { return PHI[(unsigned)vp < VP_N ? vp : 0]; }
const char *macro_param_name(int vp) { return PNAME[(unsigned)vp < VP_N ? vp : 0]; }
const char *macro_fx_name(int i) { return FXNAME[(unsigned)i < FXP_N ? i : 0]; }
const char *macro_lfo_name(int i)
{
    static const char *const N[LFP_N] = {"LF1 RATE", "LF2 RATE", "LF3 RATE", "LF4 RATE", "LF1 LEV", "LF2 LEV", "LF3 LEV",
                                         "LF4 LEV", "LF1 PH", "LF2 PH", "LF3 PH", "LF4 PH"};
    return N[(unsigned)i < LFP_N ? i : 0];
}

void macros_init(macros_t *m)
{
    uint8_t *b = (uint8_t *)m;
    uint32_t i;
    for (i = 0; i < sizeof *m; i++)
        b[i] = 0;
}

int macros_ok(const macros_t *m)
{
    uint32_t p, s, t;
    for (p = 0; p < NMPAGES; p++)
        for (s = 0; s < NMSLOTS; s++) {
            const mslot_t *sl = &m->p[p].s[s];
            if (sl->n > NMTARGETS || sl->mode > MM_ABS || !(sl->pos >= 0.0f && sl->pos <= 1.0f))
                return 0;
            for (t = 0; t < sl->n; t++) {
                const mtarget_t *g = &sl->t[t];
                if (g->kind < MT_PARAM || g->kind > MT_LFO || g->voice > MV_ALL || g->slot > 1u ||
                    g->idx >= (g->kind == MT_PARAM ? VP_N : g->kind == MT_CABLE ? NDST : g->kind == MT_FX ? FXP_N : LFP_N) ||
                    !(g->lo == g->lo) ||
                    !(g->hi == g->hi))
                    return 0;
            }
        }
    return 1;
}

static int global(const mtarget_t *t) { return t->kind == MT_FX || t->kind == MT_LFO; }   /* (0..1, no voice) */
static float lo_of(const mtarget_t *t) { return t->kind == MT_CABLE ? -100.0f : global(t) ? 0.0f : PLO[t->idx]; }
static float hi_of(const mtarget_t *t) { return t->kind == MT_CABLE ? 100.0f : global(t) ? 1.0f : PHI[t->idx]; }
static float clampx(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

float mt_get(const macro_ctx_t *c, const mtarget_t *t, uint32_t v)
{
    if (t->kind == MT_CABLE)
        return (float)cable_milli(&c->mx->r[v][t->idx].c[t->slot & 1u]) * 0.1f;   /* (in %, to a tenth) */
    if (t->kind == MT_FX)
        return c->fx[t->idx];
    if (t->kind == MT_LFO)
        return c->lfo[t->idx];
    return c->panel[v].f[t->idx];
}

void mt_set(const macro_ctx_t *c, const mtarget_t *t, uint32_t v, float x)
{
    x = clampx(x, lo_of(t), hi_of(t));
    if (t->kind == MT_CABLE)
        cable_set_milli(&c->mx->r[v][t->idx].c[t->slot & 1u], (int32_t)(x < 0.0f ? x * 10.0f - 0.5f : x * 10.0f + 0.5f));
    else if (t->kind == MT_FX)
        c->fx[t->idx] = x;
    else if (t->kind == MT_LFO)
        c->lfo[t->idx] = x;
    else
        c->panel[v].f[t->idx] = x;
}

/* the voices a target reaches */
static uint32_t first_v(const mtarget_t *t) { return global(t) ? 0u : t->voice == MV_ALL ? 0u : t->voice; }
static uint32_t last_v(const mtarget_t *t)
{
    return global(t) ? 0u : t->voice == MV_ALL ? MX_VOICES - 1u : t->voice;
}

void macro_turn(mslot_t *s, const macro_ctx_t *c, int32_t d)
{
    uint32_t i, v;
    float step = (float)d * 0.01f;
    s->pos = clampx(s->pos + step, 0.0f, 1.0f);
    for (i = 0; i < s->n; i++) {
        const mtarget_t *t = &s->t[i];
        float a = t->lo < t->hi ? t->lo : t->hi, b = t->lo < t->hi ? t->hi : t->lo;
        for (v = first_v(t); v <= last_v(t); v++) {
            if (s->mode == MM_ABS) {
                mt_set(c, t, v, t->lo + s->pos * (t->hi - t->lo));
            } else {                            /* REL: by the range's share; inside, stay in it; outside, walk in */
                float cur = mt_get(c, t, v), dx = step * (t->hi - t->lo), x;
                if (t->kind == MT_CABLE && dx != 0.0f) {   /* amounts are in tenths of a %: whole tenths, one at least */
                    int32_t n = (int32_t)(dx < 0.0f ? dx * 10.0f - 0.5f : dx * 10.0f + 0.5f);
                    dx = n ? (float)n * 0.1f : dx < 0.0f ? -0.1f : 0.1f;
                }
                x = cur + dx;
                if (cur >= a && cur <= b)
                    x = clampx(x, a, b);
                else if (cur < a)
                    x = x > b ? b : x;
                else
                    x = x < a ? a : x;
                mt_set(c, t, v, x);
            }
        }
    }
}

float macro_shown(const mslot_t *s, const macro_ctx_t *c)
{
    float sum = 0.0f;
    uint32_t i, v, k = 0;
    if (s->mode == MM_ABS || s->n == 0)
        return s->pos;
    for (i = 0; i < s->n; i++) {
        const mtarget_t *t = &s->t[i];
        if (t->hi == t->lo)
            continue;
        for (v = first_v(t); v <= last_v(t); v++) {
            sum += clampx((mt_get(c, t, v) - t->lo) / (t->hi - t->lo), 0.0f, 1.0f);
            k++;
        }
    }
    return k ? sum / (float)k : s->pos;
}

int macro_learn(mslot_t *s, uint8_t kind, uint8_t voice, uint8_t idx, uint8_t slot, float before, float after)
{
    uint32_t i;
    for (i = 0; i < s->n; i++) {
        mtarget_t *t = &s->t[i];
        if (t->kind == kind && t->voice == voice && t->idx == idx && (kind != MT_CABLE || t->slot == slot)) {
            t->hi = after;                      /* the same one again: its MAX moves */
            return 1;
        }
    }
    if (s->n >= NMTARGETS)
        return 0;
    s->t[s->n].kind = kind;
    s->t[s->n].voice = voice;
    s->t[s->n].idx = idx;
    s->t[s->n].slot = slot;
    s->t[s->n].lo = before;
    s->t[s->n].hi = after;
    s->n++;
    return 1;
}

void macro_remove(mslot_t *s, uint32_t i)
{
    if (i >= s->n)
        return;
    for (; i + 1u < s->n; i++)
        s->t[i] = s->t[i + 1u];
    s->n--;
}

static void cat(char *t, const char *s)
{
    while (*t)
        t++;
    while (*s)
        *t++ = *s++;
    *t = 0;
}

void macro_label(const mslot_t *s, char *t)
{
    const mtarget_t *f = &s->t[0];
    char v[3] = {0, 0, 0};
    uint32_t i, others = 0, voices = 0;
    t[0] = 0;
    if (s->n == 0) {
        cat(t, "-");
        return;
    }
    if (f->kind == MT_FX || f->kind == MT_LFO) {
        cat(t, f->kind == MT_FX ? FXNAME[f->idx] : macro_lfo_name(f->idx));
        others = s->n > 1u;
    } else if (f->kind == MT_CABLE) {
        v[0] = 'C';
        v[1] = f->voice == MV_ALL ? 'A' : (char)('1' + f->voice);
        cat(t, v);
        cat(t, " ");
        cat(t, dst_name(f->idx));
    } else {
        cat(t, PSHORT[f->idx]);
        for (i = 0; i < s->n; i++) {            /* the voices of the same parameter: "BAL 1+2", "MULT ALL" */
            const mtarget_t *g = &s->t[i];
            if (g->kind != f->kind || g->idx != f->idx)
                others = 1;
            else
                voices |= g->voice == MV_ALL ? 0x0Fu : 1u << g->voice;
        }
        if (voices == 0x0Fu) {
            cat(t, " ALL");
        } else {
            uint32_t k, first = 1;
            cat(t, " ");
            for (k = 0; k < MX_VOICES; k++)
                if (voices >> k & 1u) {
                    v[0] = first ? (char)('1' + k) : '+';
                    v[1] = first ? 0 : (char)('1' + k);
                    cat(t, v);
                    first = 0;
                }
        }
    }
    if (others || (f->kind == MT_CABLE && s->n > 1u))
        cat(t, " +");
}
