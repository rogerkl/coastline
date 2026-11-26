/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Scenes: the locks (scene.h) */
#include "scene.h"

static mtarget_t target(const slock_t *l)       /* (mt_get / mt_set's addressing) */
{
    mtarget_t t;
    t.kind = l->kind;
    t.voice = l->voice;
    t.idx = l->idx;
    t.slot = l->slot;
    t.lo = t.hi = 0.0f;
    return t;
}

int slocks_ok(const slocks_t *s)
{
    uint32_t i;
    if (s->n > NLOCKS)
        return 0;
    for (i = 0; i < s->n; i++) {
        const slock_t *l = &s->l[i];
        uint32_t lim = l->kind == MT_PARAM ? VP_N : l->kind == MT_CABLE ? NDST : l->kind == MT_FX ? FXP_N : LFP_N;
        if (l->kind < MT_PARAM || l->kind > MT_LFO || l->voice >= MX_VOICES || l->slot > 1u || l->idx >= lim ||
            !(l->val >= -200.0f && l->val <= 200.0f))   /* (an EQ frequency reaches 119: decision 41) */
            return 0;
    }
    return 1;
}

int slock_find(const slocks_t *s, uint8_t kind, uint8_t voice, uint8_t idx, uint8_t slot)
{
    uint32_t i;
    if (kind == MT_FX || kind == MT_LFO)
        voice = 0;
    if (kind != MT_CABLE)
        slot = 0;
    for (i = 0; i < s->n; i++) {
        const slock_t *l = &s->l[i];
        if (l->kind == kind && l->voice == voice && l->idx == idx && l->slot == slot)
            return (int)i;
    }
    return -1;
}

float slock_live(const macro_ctx_t *c, const slock_t *l)
{
    mtarget_t t = target(l);
    return mt_get(c, &t, l->voice);
}

void slock_put(const macro_ctx_t *c, const slock_t *l, float x)
{
    mtarget_t t = target(l);
    mt_set(c, &t, l->voice, x);
}

static void cat(char *t, const char *s)
{
    while (*t)
        t++;
    while (*s)
        *t++ = *s++;
    *t = 0;
}

const char *slock_name(const slock_t *l, char *t)
{
    char v[4] = {0, ' ', 0, 0};
    t[0] = 0;
    if (l->kind == MT_FX || l->kind == MT_LFO) {
        cat(t, l->kind == MT_FX ? macro_fx_name(l->idx) : macro_lfo_name(l->idx));
        return t;
    }
    if (l->kind == MT_CABLE) {
        v[0] = 'C';
        v[1] = (char)('1' + l->voice);
        v[2] = ' ';
        cat(t, v);
        cat(t, dst_name(l->idx));
        cat(t, l->slot ? " B" : " A");
        return t;
    }
    v[0] = (char)('1' + l->voice);
    cat(t, v);
    cat(t, macro_param_name(l->idx));
    return t;
}

void scene_enter(const macro_ctx_t *c, const slocks_t *s, float *own)
{
    uint32_t i;
    for (i = 0; i < s->n; i++) {
        own[i] = slock_live(c, &s->l[i]);
        slock_put(c, &s->l[i], s->l[i].val);
    }
}

void scene_leave(const macro_ctx_t *c, const slocks_t *s, const float *own)
{
    uint32_t i;
    for (i = s->n; i-- > 0;)                    /* (the last first: the order they went in, undone) */
        slock_put(c, &s->l[i], own[i]);
}

void scene_sync(const macro_ctx_t *c, slocks_t *s)
{
    uint32_t i;
    for (i = 0; i < s->n; i++)
        s->l[i].val = slock_live(c, &s->l[i]);
}

int scene_learn(slocks_t *s, float *own, uint8_t kind, uint8_t voice, uint8_t idx, uint8_t slot, float before,
                float after)
{
    int i = slock_find(s, kind, voice, idx, slot);
    slock_t *l;
    if (i >= 0) {
        s->l[i].val = after;
        return i;
    }
    if (s->n >= NLOCKS)
        return -1;
    i = s->n++;
    l = &s->l[i];
    l->kind = kind;
    l->voice = kind == MT_FX || kind == MT_LFO ? 0u : voice;
    l->idx = idx;
    l->slot = kind == MT_CABLE ? slot : 0u;
    l->val = after;
    own[i] = before;
    return i;
}

void scene_unlock(const macro_ctx_t *c, slocks_t *s, float *own, uint32_t i)
{
    uint32_t k;
    if (i >= s->n)
        return;
    if (c && own)
        slock_put(c, &s->l[i], own[i]);
    for (k = i; k + 1u < s->n; k++) {
        s->l[k] = s->l[k + 1u];
        if (own)
            own[k] = own[k + 1u];
    }
    s->n--;
}
