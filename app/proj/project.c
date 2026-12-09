/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets (project.h) */
#include <stddef.h>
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
void proj_init(proj_t *p, scene_t *sc)
{
    uint32_t v;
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
    if (sc)                                     /* (scene 1 playing, SWITCH at the bar: zero) */
        scene_init(sc);
}

void scenes_mutes(scene_t *sc, uint32_t from)
{
    uint32_t k, i;
    for (k = 0; k < NSCENES; k++)
        for (i = 0; i < MX_LANES; i++)
            sc[k].lane[i].mute = sc[from % NSCENES].lane[i].mute;
}

void scene_init(scene_t *sc)
{
    uint32_t i;
    zero(sc, sizeof *sc);
    sc->magic = SCENE_MAGIC;
    for (i = 0; i < MX_LANES; i++)
        lane_default(&sc->lane[i]);
}

int scene_used(const scene_t *sc)
{
    lane_t d, l;
    uint32_t i, b;
    if (sc->lk.n)
        return 1;
    zero(&d, sizeof d);
    lane_default(&d);
    for (i = 0; i < MX_LANES; i++) {
        const uint8_t *x = (const uint8_t *)&l, *y = (const uint8_t *)&d;
        l = sc->lane[i];
        l.mute = d.mute;                         /* (a mute is every scene's: not this one's content) */
        for (b = 0; b < sizeof l; b++)
            if (x[b] != y[b])
                return 1;
    }
    return 0;
}

static int panel_ok(const voice_panel_t *p)
{
    uint32_t i;
    if (p->track >= TRACK_N || p->cycle > 1u)
        return 0;
    for (i = 0; i < VP_N_PJ05; i++)
        if (!(p->f[i] >= -100.0f && p->f[i] <= 100.0f))   /* (NaN fails too) */
            return 0;
    for (i = 0; i < EQ_BANDS; i++)               /* the EQ: its gains, its frequencies (semitones) */
        if (!(p->f[VP_EQ_G1 + i] >= -EQ_DB && p->f[VP_EQ_G1 + i] <= EQ_DB) ||
            !(p->f[VP_EQ_F1 + i] >= 0.0f && p->f[VP_EQ_F1 + i] <= 127.0f))
            return 0;
    return 1;
}

int proj_ok(const proj_t *p)
{
    uint32_t v;
    if (p->magic != PROJ_MAGIC || !name_ok(p->name) || !(p->bpm >= 20.0f && p->bpm <= 300.0f) ||
        p->gscale >= SC_N || p->groot > 11u || p->overdrive > 1u || p->drift > 100u || p->wood > 100u ||
        p->vmute > 0x0Fu || p->dsync > 1u || !fx_par_ok(p->fx) || !lfo_par_ok(&p->lfo) || !matrix_ok(&p->mx) ||
        !macros_ok(&p->mc) || p->scene >= NSCENES || p->sw >= SW_N)
        return 0;
    for (v = 0; v < MX_VOICES; v++)
        if (!name_ok(p->vname[v]) || !panel_ok(&p->panel[v]))
            return 0;
    for (v = 0; v < NLOCKS; v++)                 /* (those the playing scene's locks keep: the rest 0) */
        if (!(p->own[v] >= -200.0f && p->own[v] <= 200.0f))   /* (an EQ frequency reaches 119) */
            return 0;
    return 1;
}

int scene_ok(const scene_t *s)
{
    uint32_t i, k;
    if (s->magic != SCENE_MAGIC || !slocks_ok(&s->lk))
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

/* ---------------------------------------------------------- older formats --- */
/* PJ03 and VP02: before decision 31 the matrix had 15 rows a voice; PJ04: before decisions 33-34 a project had no
 * scenes (proj_t up to its macros); PJ05 and VP03: before decision 41 a panel had no EQ; PJ06: before decision 46 the
 * project kept its four scenes' locks. Frozen here for their offsets
 * only (a later change to voice_panel_t, fx, lfo_par_t, matrix_t, macros_t or the locks is a new format with its own
 * upgrade) */
typedef struct {
    float f[VP_N_PJ05];
    uint8_t cycle, track;
} panel05_t;
typedef struct {
    uint32_t magic;
    char name[NAME_LEN];
    char vname[MX_VOICES][NAME_LEN];
    panel05_t panel[MX_VOICES];
    float bpm;
    uint8_t gscale, groot, overdrive, drift, wood, vmute, dsync, rsv;
    float fx[FXP_N];
    lfo_par_t lfo;
    row_t r[MX_VOICES][NDST_PJ03];
    macros_t mc;
} proj03_t;
typedef struct {
    uint32_t magic;
    char name[NAME_LEN];
    char vname[MX_VOICES][NAME_LEN];
    panel05_t panel[MX_VOICES];
    float bpm;
    uint8_t gscale, groot, overdrive, drift, wood, vmute, dsync, rsv;
    float fx[FXP_N];
    lfo_par_t lfo;
    matrix_t mx;
    macros_t mc;
} proj04_t;
typedef struct {
    uint32_t magic;
    char name[NAME_LEN];
    char vname[MX_VOICES][NAME_LEN];
    panel05_t panel[MX_VOICES];
    float bpm;
    uint8_t gscale, groot, overdrive, drift, wood, vmute, dsync, rsv;
    float fx[FXP_N];
    lfo_par_t lfo;
    matrix_t mx;
    macros_t mc;
    uint8_t scene, sw, rsv2[2];
    slocks_t lk[NSCENES_PJ06];
    float own[NLOCKS];
} proj05_t;
typedef struct {                                /* PJ06: as PJ07 (proj_t) with the four scenes' locks before own[] */
    uint32_t magic;
    char name[NAME_LEN];
    char vname[MX_VOICES][NAME_LEN];
    voice_panel_t panel[MX_VOICES];
    float bpm;
    uint8_t gscale, groot, overdrive, drift, wood, vmute, dsync, rsv;
    float fx[FXP_N];
    lfo_par_t lfo;
    matrix_t mx;
    macros_t mc;
    uint8_t scene, sw, rsv2[2];
    slocks_t lk[NSCENES_PJ06];
    float own[NLOCKS];
} proj06_t;
typedef struct {
    char name[NAME_LEN];
    uint8_t used, from, rsv[2];
    panel05_t panel;
    row_t row[NDST_PJ03];
} vpreset02_t;
typedef struct {
    uint32_t magic;
    vpreset02_t p[PRESETS_PER_OBJ];
} presets02_t;
typedef struct {
    char name[NAME_LEN];
    uint8_t used, from, rsv[2];
    panel05_t panel;
    row_t row[NDST];
} vpreset03_t;
typedef struct {
    uint32_t magic;
    vpreset03_t p[PRESETS_PER_OBJ];
} presets03_t;

uint32_t proj_size_pj03(void) { return (uint32_t)sizeof(proj03_t); }
uint32_t proj_size_pj04(void) { return (uint32_t)sizeof(proj04_t); }
uint32_t proj_size_pj05(void) { return (uint32_t)sizeof(proj05_t); }
uint32_t proj_size_pj06(void) { return (uint32_t)sizeof(proj06_t); }
uint32_t presets_size_vp02(void) { return (uint32_t)sizeof(presets02_t); }
uint32_t presets_size_vp03(void) { return (uint32_t)sizeof(presets03_t); }

static void move(void *dst, const void *src, uint32_t n)   /* (overlapping: up or down) */
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d > s)
        while (n--)
            d[n] = s[n];
    else
        while (n--)
            *d++ = *s++;
}

static void rows_new(row_t *r)                  /* the rows after NDST_PJ03: empty, their normals as matrix_init */
{
    uint32_t d;
    for (d = NDST_PJ03; d < NDST; d++) {
        zero(&r[d], sizeof r[d]);
        r[d].n = (uint8_t)dst_normal((int)d);
    }
}

int proj_head_ok(uint32_t magic)
{
    return magic == PROJ_MAGIC || magic == PROJ_MAGIC_PJ06 || magic == PROJ_MAGIC_PJ05 || magic == PROJ_MAGIC_PJ04 ||
           magic == PROJ_MAGIC_PJ03;
}

static void eq_defaults(float *f)               /* a panel's EQ: flat, at its default frequencies */
{
    uint32_t b;
    for (b = 0; b < EQ_BANDS; b++) {
        f[VP_EQ_G1 + b] = 0.0f;
        f[VP_EQ_F1 + b] = EQ_SEMI_DEF[b];
    }
}

int proj_upgrade(proj_load_t *pl, int len, slocks_t *lk4, int *old)
{
    uint8_t *b = pl->raw;
    proj06_t *p = (proj06_t *)(void *)b;
    int v;
    if (lk4)
        zero(lk4, NSCENES_PJ06 * (uint32_t)sizeof *lk4);
    if (old)
        *old = 0;
    if (len == (int)sizeof(proj_t))
        return pl->p.magic == PROJ_MAGIC;
    if (old)
        *old = 1;
    if (offsetof(proj04_t, mc) != offsetof(proj05_t, mc) || sizeof(proj04_t) > offsetof(proj05_t, scene) ||
        sizeof(proj05_t) - offsetof(proj05_t, bpm) != sizeof *p - offsetof(proj06_t, bpm) ||
        offsetof(proj05_t, panel) != offsetof(proj06_t, panel) || sizeof(proj06_t) > PROJ_LOAD_MAX ||
        offsetof(proj06_t, scene) != offsetof(proj_t, scene) || offsetof(proj06_t, mc) != offsetof(proj_t, mc) ||
        sizeof(proj_t) == sizeof(proj06_t) || sizeof(proj_t) == sizeof(proj05_t) || sizeof(proj_t) == sizeof(proj04_t) ||
        sizeof(proj_t) == sizeof(proj03_t))      /* (a format told by its size too: none may share one) */
        return 0;
    if (len == (int)sizeof(proj03_t) && p->magic == PROJ_MAGIC_PJ03 && offsetof(proj03_t, r) == offsetof(proj05_t, mx)) {
        move(b + offsetof(proj05_t, mc), b + offsetof(proj03_t, mc), (uint32_t)sizeof(macros_t));   /* PJ03 to PJ04:
                                                                             * the tail first, then the rows from the
                                                                             * last voice: each moves up, past what is
                                                                             * left */
        for (v = (int)MX_VOICES - 1; v >= 0; v--) {
            row_t *r = (row_t *)(void *)(b + offsetof(proj05_t, mx) + (uint32_t)v * NDST * sizeof(row_t));
            move(r, b + offsetof(proj03_t, r) + (uint32_t)v * NDST_PJ03 * sizeof(row_t), NDST_PJ03 * (uint32_t)sizeof(row_t));
            rows_new(r);
        }
        zero(b + offsetof(proj05_t, mx) + sizeof(matrix_t),
             (uint32_t)(offsetof(proj05_t, mc) - offsetof(proj05_t, mx) - sizeof(matrix_t)));
        p->magic = PROJ_MAGIC_PJ04;
        len = (int)sizeof(proj04_t);
    }
    if (len == (int)sizeof(proj04_t) && p->magic == PROJ_MAGIC_PJ04) {
        zero(b + sizeof(proj04_t), (uint32_t)(sizeof(proj05_t) - sizeof(proj04_t)));   /* PJ04 to PJ05: scene 1
                                                                                         * playing, SWITCH at the bar,
                                                                                         * no locks */
        p->magic = PROJ_MAGIC_PJ05;
        len = (int)sizeof(proj05_t);
    }
    if (len == (int)sizeof(proj05_t) && p->magic == PROJ_MAGIC_PJ05) {
        move(b + offsetof(proj06_t, bpm), b + offsetof(proj05_t, bpm),   /* PJ05 to PJ06: the tail up past the */
             (uint32_t)(sizeof(proj05_t) - offsetof(proj05_t, bpm)));    /* wider panels, then each from the last */
        for (v = (int)MX_VOICES - 1; v >= 0; v--) {
            const uint8_t *o = b + offsetof(proj05_t, panel) + (uint32_t)v * sizeof(panel05_t);
            uint8_t cycle = o[offsetof(panel05_t, cycle)], track = o[offsetof(panel05_t, track)];
            voice_panel_t *n = &p->panel[v];
            move(n->f, o, VP_N_PJ05 * (uint32_t)sizeof(float));
            zero((uint8_t *)n + VP_N_PJ05 * sizeof(float), (uint32_t)(sizeof *n - VP_N_PJ05 * sizeof(float)));
            eq_defaults(n->f);
            n->cycle = cycle;
            n->track = track;
        }
        p->magic = PROJ_MAGIC_PJ06;
        len = (int)sizeof(proj06_t);
    }
    if (len != (int)sizeof(proj06_t) || p->magic != PROJ_MAGIC_PJ06)
        return 0;
    if (lk4)                                     /* PJ06 to PJ07: the scenes' locks out (into their scenes), own[] */
        for (v = 0; v < (int)NSCENES_PJ06; v++)  /* down where they were */
            lk4[v] = p->lk[v];
    move(b + offsetof(proj_t, own), b + offsetof(proj06_t, own), (uint32_t)sizeof p->own);
    pl->p.magic = PROJ_MAGIC;
    return 1;
}

int scene_upgrade(scene_t *s, int len, const slocks_t *lk)
{
    if (len == (int)sizeof *s)
        return s->magic == SCENE_MAGIC;
    if (len != (int)sizeof(lanes_store_t) || s->magic != LANES_MAGIC ||
        offsetof(lanes_store_t, lane) != offsetof(scene_t, lane))
        return 0;
    if (lk)                                      /* (the lanes where they were; the locks an old project had) */
        s->lk = *lk;
    else
        zero(&s->lk, sizeof s->lk);
    s->magic = SCENE_MAGIC;
    return 1;
}

static void preset_pack(vpreset_t *pr, const voice_panel_t *pn)   /* a panel into a preset (the EQ to its grids) */
{
    uint32_t i;
    pr->cycle = pn->cycle;
    pr->track = pn->track;
    for (i = 0; i < VP_N_PJ05; i++)
        pr->f[i] = pn->f[i];
    for (i = 0; i < EQ_BANDS; i++) {
        float g = fm_clampf(pn->f[VP_EQ_G1 + i], -EQ_DB, EQ_DB) * 2.0f, f = fm_clampf(pn->f[VP_EQ_F1 + i], 0.0f, 127.0f);
        pr->eq_g[i] = (int8_t)(g < 0.0f ? -(int32_t)(0.5f - g) : (int32_t)(g + 0.5f));
        pr->eq_f[i] = (uint8_t)(int32_t)(f + 0.5f);
    }
}

void preset_panel(const vpreset_t *pr, voice_panel_t *out)
{
    uint32_t i;
    voice_panel_default(out);
    out->cycle = pr->cycle;
    out->track = pr->track;
    for (i = 0; i < VP_N_PJ05; i++)
        out->f[i] = pr->f[i];
    for (i = 0; i < EQ_BANDS; i++) {
        out->f[VP_EQ_G1 + i] = (float)pr->eq_g[i] * 0.5f;
        out->f[VP_EQ_F1 + i] = (float)pr->eq_f[i];
    }
}

int presets_upgrade(presets_store_t *s, int len)
{
    uint8_t *b = (uint8_t *)s;
    int i;
    if (len == (int)sizeof *s)
        return s->magic == PRESETS_MAGIC;
    if (offsetof(presets02_t, p) != offsetof(presets03_t, p) || offsetof(presets03_t, p) != offsetof(presets_store_t, p) ||
        offsetof(vpreset02_t, row) != offsetof(vpreset03_t, row))
        return 0;
    if (len == (int)sizeof(presets02_t) && s->magic == PRESETS_MAGIC_VP02) {
        for (i = (int)PRESETS_PER_OBJ - 1; i >= 0; i--) {   /* VP02 to VP03: each preset up to its place, its new rows
                                                             * empty */
            uint8_t *n = b + offsetof(presets03_t, p) + (uint32_t)i * sizeof(vpreset03_t);
            move(n, b + offsetof(presets02_t, p) + (uint32_t)i * sizeof(vpreset02_t), (uint32_t)sizeof(vpreset02_t));
            rows_new((row_t *)(void *)(n + offsetof(vpreset03_t, row)));
            zero(n + offsetof(vpreset03_t, row) + NDST * sizeof(row_t),
                 (uint32_t)(sizeof(vpreset03_t) - offsetof(vpreset03_t, row) - NDST * sizeof(row_t)));   /* (padding) */
        }
        s->magic = PRESETS_MAGIC_VP03;
        len = (int)sizeof(presets03_t);
    }
    if (len != (int)sizeof(presets03_t) || s->magic != PRESETS_MAGIC_VP03)
        return 0;
    for (i = (int)PRESETS_PER_OBJ - 1; i >= 0; i--) {   /* VP03 to VP04: each preset (copied out first) packed at its
                                                         * place, the EQ flat */
        vpreset03_t o;
        voice_panel_t pn;
        vpreset_t *n = &s->p[i];
        uint32_t k;
        move(&o, b + offsetof(presets03_t, p) + (uint32_t)i * sizeof(vpreset03_t), (uint32_t)sizeof o);
        zero(n, sizeof *n);
        for (k = 0; k < NAME_LEN; k++)
            n->name[k] = o.name[k];
        n->used = o.used;
        n->from = o.from;
        voice_panel_default(&pn);
        for (k = 0; k < VP_N_PJ05; k++)
            pn.f[k] = o.panel.f[k];
        pn.cycle = o.panel.cycle;
        pn.track = o.panel.track;
        preset_pack(n, &pn);
        for (k = 0; k < NDST; k++)
            n->row[k] = o.row[k];
    }
    s->magic = PRESETS_MAGIC;
    return 1;
}

/* ----------------------------------------------------------------- presets --- */
void preset_clear(vpreset_t *pr)
{
    zero(pr, sizeof *pr);
    name_set(pr->name, 0);
}

void presets_init(presets_store_t *s)
{
    uint32_t i;
    zero(s, sizeof *s);
    s->magic = PRESETS_MAGIC;
    for (i = 0; i < PRESETS_PER_OBJ; i++)
        preset_clear(&s->p[i]);
}

static int row_ok(const row_t *r)
{
    uint32_t c;
    if (r->n > 1u)
        return 0;
    for (c = 0; c < 2u; c++)
        if (!cable_ok(&r->c[c]))
            return 0;
    return 1;
}

int preset_ok1(const vpreset_t *p)
{
    uint32_t d;
    if (p->used > 1u || !name_ok(p->name))
        return 0;
    if (!p->used)
        return 1;
    if (p->from >= MX_VOICES || p->cycle > 1u || p->track >= TRACK_N || p->brole > ROLE_N || p->bfollow > 1u)
        return 0;
    for (d = 0; d < VP_N_PJ05; d++)
        if (!(p->f[d] >= -100.0f && p->f[d] <= 100.0f))
            return 0;
    for (d = 0; d < EQ_BANDS; d++)
        if (p->eq_g[d] < -30 || p->eq_g[d] > 30 || p->eq_f[d] > 127u)
            return 0;
    for (d = 0; d < NDST; d++)
        if (!row_ok(&p->row[d]))
            return 0;
    return 1;
}

int presets_ok(const presets_store_t *s)
{
    uint32_t i;
    if (s->magic != PRESETS_MAGIC)
        return 0;
    for (i = 0; i < PRESETS_PER_OBJ; i++)
        if (!preset_ok1(&s->p[i]))
            return 0;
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
    preset_pack(pr, &p->panel[v]);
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
    preset_panel(pr, &p->panel[v]);
    if (with_patch)
        for (d = 0; d < NDST; d++) {
            p->mx.r[v][d] = pr->row[d];
            row_remap(&p->mx.r[v][d], pr->from, v);
        }
}

void preset_init(vpreset_t *pr)
{
    static matrix_t m;                          /* (the normals: matrix_init's voice 1) */
    voice_panel_t pn;
    uint32_t d;
    zero(pr, sizeof *pr);
    name_set(pr->name, "INIT");
    pr->used = 1;
    pr->from = 0;
    voice_panel_default(&pn);
    preset_pack(pr, &pn);
    matrix_init(&m);
    for (d = 0; d < NDST; d++)
        pr->row[d] = m.r[0][d];
    pr->brole = 1u + ROLE_TRIG;                  /* (the INIT project's B lane) */
    pr->bfollow = 1;
}

void voice_copy(proj_t *p, uint32_t from, uint32_t to)
{
    vpreset_t t;
    if (from >= MX_VOICES || to >= MX_VOICES || from == to)
        return;
    preset_take(&t, p, from);
    preset_give(&t, p, to, 1);
    p->panel[to] = p->panel[from];               /* (the panel exactly: a preset rounds the EQ to its grids) */
}

void preset_lane_take(vpreset_t *pr, const lane_t *b)
{
    pr->brole = (uint8_t)(1u + b->role);
    pr->bfollow = b->follow;
}

static uint32_t scenes_given(const scene_t *s, uint32_t live)   /* the scenes a voice's B lane setting goes into: those
                                                                 * with anything in them, and the live ones */
{
    uint32_t k, m = live;
    for (k = 0; k < NSCENES; k++)
        if (scene_used(&s[k]))
            m |= 1u << k;
    return m;
}

void preset_lane_give(const vpreset_t *pr, scene_t *s, uint32_t live, uint32_t v)
{
    uint32_t k, m;
    if (!pr->used || !pr->brole || pr->brole > ROLE_N || v >= MX_VOICES)
        return;
    m = scenes_given(s, live);
    for (k = 0; k < NSCENES; k++)
        if (m >> k & 1u) {
            s[k].lane[2u * v + 1u].role = (uint8_t)(pr->brole - 1u);
            s[k].lane[2u * v + 1u].follow = pr->bfollow;
        }
}

void voice_lanes_copy(scene_t *s, uint32_t live, uint32_t from, uint32_t to)
{
    uint32_t k, m;
    if (from >= MX_VOICES || to >= MX_VOICES || from == to)
        return;
    m = scenes_given(s, live);
    for (k = 0; k < NSCENES; k++)
        if (m >> k & 1u) {
            s[k].lane[2u * to + 1u].role = s[k].lane[2u * from + 1u].role;
            s[k].lane[2u * to + 1u].follow = s[k].lane[2u * from + 1u].follow;
        }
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

void scene_copy(scene_t *sc, uint32_t from, uint32_t to)
{
    if (from >= NSCENES || to >= NSCENES || from == to)
        return;
    sc[to] = sc[from];
}

uint32_t proj_crc(const void *d, uint32_t n)
{
    const uint8_t *b = (const uint8_t *)d;
    uint32_t c = 0xFFFFFFFFu, k;
    while (n--)
        for (c ^= *b++, k = 0; k < 8u; k++)
            c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    return ~c;
}
