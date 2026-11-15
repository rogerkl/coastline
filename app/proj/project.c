/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets (project.h) */
#include "project.h"
#include "../seq/scale.h"

static const char CHARS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+/&.#'!?";
#define NCHARS (sizeof CHARS - 1u)

static void zero(void *d, uint32_t n)
{
    uint8_t *b = (uint8_t *)d;
    while (n--)
        *b++ = 0;
}

/* ------------------------------------------------------------------- names --- */
static int char_index(char c)
{
    uint32_t i;
    for (i = 0; i < NCHARS; i++)
        if (CHARS[i] == c)
            return (int)i;
    return -1;
}

char name_char(uint32_t i) { return i < NCHARS ? CHARS[i] : 0; }

void name_set(char *n, const char *s)
{
    uint32_t i;
    for (i = 0; i < NAME_LEN; i++)
        n[i] = s && *s ? *s++ : ' ';
}

void name_text(const char *n, char *out)
{
    uint32_t i, end = 0;
    for (i = 0; i < NAME_LEN; i++) {
        out[i] = n[i];
        if (n[i] != ' ')
            end = i + 1u;
    }
    out[end] = 0;
}

int name_blank(const char *n)
{
    uint32_t i;
    for (i = 0; i < NAME_LEN; i++)
        if (n[i] != ' ')
            return 0;
    return 1;
}

int name_ok(const char *n)
{
    uint32_t i;
    for (i = 0; i < NAME_LEN; i++)
        if (char_index(n[i]) < 0)
            return 0;
    return 1;
}

int name_step(char *n, uint32_t cur, int32_t e)
{
    int32_t k;
    char c;
    if (cur >= NAME_LEN)
        return 0;
    k = char_index(n[cur]);
    k = (k < 0 ? 0 : k) + e;
    k = k < 0 ? 0 : k > (int32_t)NCHARS - 1 ? (int32_t)NCHARS - 1 : k;
    c = CHARS[k];
    if (c == n[cur])
        return 0;
    n[cur] = c;
    return 1;
}

/* ---------------------------------------------------------------- projects --- */
void proj_init(proj_t *p, lanes_store_t *l)
{
    uint32_t v, i;
    zero(p, sizeof *p);
    p->magic = PROJ_MAGIC;
    name_set(p->name, "INIT");
    for (v = 0; v < MX_VOICES; v++) {
        name_set(p->vname[v], 0);
        voice_panel_default(&p->panel[v]);
    }
    p->bpm = 120.0f;
    p->gscale = SC_CHROMATIC;
    p->groot = 0;
    p->overdrive = 1;
    p->drift = p->wood = 0;
    p->vmute = 0;
    p->dsync = 1;
    fx_defaults(p->fx);
    lfo_defaults(&p->lfo);
    matrix_init(&p->mx);
    macros_init(&p->mc);
    zero(l, sizeof *l);
    l->magic = LANES_MAGIC;
    for (i = 0; i < MX_LANES; i++)
        lane_default(&l->lane[i]);
}

static int panel_ok(const voice_panel_t *p)
{
    uint32_t i;
    if (p->track >= TRACK_N || p->cycle > 1u)
        return 0;
    for (i = 0; i < VP_N; i++)
        if (!(p->f[i] >= -100.0f && p->f[i] <= 100.0f))   /* (NaN fails too) */
            return 0;
    return 1;
}

int proj_ok(const proj_t *p)
{
    uint32_t v;
    if (p->magic != PROJ_MAGIC || !name_ok(p->name) || !(p->bpm >= 20.0f && p->bpm <= 300.0f) ||
        p->gscale >= SC_N || p->groot > 11u || p->overdrive > 1u || p->drift > 100u || p->wood > 100u ||
        p->vmute > 0x0Fu || p->dsync > 1u || !fx_par_ok(p->fx) || !lfo_par_ok(&p->lfo) || !matrix_ok(&p->mx) || !macros_ok(&p->mc))
        return 0;
    for (v = 0; v < MX_VOICES; v++)
        if (!name_ok(p->vname[v]) || !panel_ok(&p->panel[v]))
            return 0;
    return 1;
}

int lanes_ok(const lanes_store_t *s)
{
    uint32_t i, k;
    if (s->magic != LANES_MAGIC)
        return 0;
    for (i = 0; i < MX_LANES; i++) {
        const lane_t *l = &s->lane[i];
        if (l->length < 1u || l->length > LANE_STEPS || l->first >= LANE_STEPS || l->div >= DIV_N ||
            l->dir >= DIR_N || l->swing < 50u || l->swing > 75u || l->scale > SC_N || l->root > 11u ||
            l->role >= ROLE_N || l->follow > 1u || l->mute > 1u || l->offset >= NOFFSET || l->transpose < -24 ||
            l->transpose > 24 ||
            l->octave < -3 || l->octave > 3)
            return 0;
        for (k = 0; k < LANE_STEPS; k++) {
            const step_t *st = &l->step[k];
            if (st->note > 127u || st->len > 100u || st->prob > 100u || st->mod > 100u || st->ratchet < 1u ||
                st->ratchet > 4u)
                return 0;
        }
    }
    return 1;
}

/* ----------------------------------------------------------------- presets --- */
void presets_init(presets_store_t *s)
{
    uint32_t i;
    zero(s, sizeof *s);
    s->magic = PRESETS_MAGIC;
    for (i = 0; i < PRESETS_PER_OBJ; i++)
        name_set(s->p[i].name, 0);
}

static int row_ok(const row_t *r)
{
    uint32_t c;
    if (r->n > 1u)
        return 0;
    for (c = 0; c < 2u; c++)
        if (r->c[c].src >= NSRC || r->c[c].amt < -100 || r->c[c].amt > 100 || r->c[c].on > 1u)
            return 0;
    return 1;
}

int presets_ok(const presets_store_t *s)
{
    uint32_t i, d;
    if (s->magic != PRESETS_MAGIC)
        return 0;
    for (i = 0; i < PRESETS_PER_OBJ; i++) {
        const vpreset_t *p = &s->p[i];
        if (p->used > 1u || !name_ok(p->name))
            return 0;
        if (!p->used)
            continue;
        if (p->from >= MX_VOICES || !panel_ok(&p->panel))
            return 0;
        for (d = 0; d < NDST; d++)
            if (!row_ok(&p->row[d]))
                return 0;
    }
    return 1;
}

uint32_t src_remap(uint32_t src, uint32_t from, uint32_t to)
{
    if (from == to || src == SRC_NONE)
        return src;
    if (src >= SRC_V(from, 0) && src < SRC_V(from, NVO))                      /* its outputs */
        return src - SRC_V(from, 0) + SRC_V(to, 0);
    if (src >= SRC_L(2u * from, 0) && src < SRC_L(2u * from + 2u, 0))          /* its lanes, A and B */
        return src - SRC_L(2u * from, 0) + SRC_L(2u * to, 0);
    if (src >= SRC_M(from, 0) && src < SRC_M(from, NMO))                       /* its MIDI channel */
        return src - SRC_M(from, 0) + SRC_M(to, 0);
    return src;
}

void row_remap(row_t *r, uint32_t from, uint32_t to)
{
    uint32_t c;
    for (c = 0; c < 2u; c++)
        r->c[c].src = (uint8_t)src_remap(r->c[c].src, from, to);
}

void preset_take(vpreset_t *pr, const proj_t *p, uint32_t v)
{
    uint32_t d;
    zero(pr, sizeof *pr);
    for (d = 0; d < NAME_LEN; d++)
        pr->name[d] = p->vname[v][d];
    pr->used = 1;
    pr->from = (uint8_t)v;
    pr->panel = p->panel[v];
    for (d = 0; d < NDST; d++)
        pr->row[d] = p->mx.r[v][d];
}

void preset_give(const vpreset_t *pr, proj_t *p, uint32_t v, int with_patch)
{
    uint32_t d;
    if (!pr->used || v >= MX_VOICES)
        return;
    for (d = 0; d < NAME_LEN; d++)
        p->vname[v][d] = pr->name[d];
    p->panel[v] = pr->panel;
    if (with_patch)
        for (d = 0; d < NDST; d++) {
            p->mx.r[v][d] = pr->row[d];
            row_remap(&p->mx.r[v][d], pr->from, v);
        }
}

void preset_init(vpreset_t *pr)
{
    static matrix_t m;                          /* (the normals: matrix_init's voice 1) */
    uint32_t d;
    zero(pr, sizeof *pr);
    name_set(pr->name, "INIT");
    pr->used = 1;
    pr->from = 0;
    voice_panel_default(&pr->panel);
    matrix_init(&m);
    for (d = 0; d < NDST; d++)
        pr->row[d] = m.r[0][d];
}

void voice_copy(proj_t *p, uint32_t from, uint32_t to)
{
    vpreset_t t;
    if (from >= MX_VOICES || to >= MX_VOICES || from == to)
        return;
    preset_take(&t, p, from);
    preset_give(&t, p, to, 1);
}

void lane_copy(lane_t *dst, const lane_t *src)
{
    uint8_t role = dst->role, follow = dst->follow, mute = dst->mute;
    if (dst == src)
        return;
    *dst = *src;
    dst->role = role;
    dst->follow = follow;
    dst->mute = mute;
}
