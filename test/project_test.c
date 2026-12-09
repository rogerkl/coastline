/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets (app/proj; DESIGN.md section 10): INIT's content; a damaged project, scene or preset
 * object refused; names (the character set, stepping stops at the ends, the text without trailing spaces); a preset's
 * own sources follow it to another voice (its outputs, its lanes, its MIDI channel), the others stay; PATCH off leaves
 * the rows; voice copy; lane copy keeps the target's role, FOLLOW and mute; the formats before decision 31 (PJ03,
 * VP02), before the scenes (PJ04: decisions 33-34), before the EQ (PJ05, VP03: decision 41) and before the scenes kept
 * their own locks (PJ06, LN01 scenes: decision 46) upgraded as they load, the shipped DEMO among them; a preset's packed
 * EQ; the scenes' fields checked; a scene used or empty; the mutes made every scene's; a voice's B lane ROLE and FOLLOW
 * A carried by a preset and a voice copy into the scenes with anything in them and the live ones (decision 53). Built
 * by test/run.sh */
#include <stddef.h>
#include "test.h"
#include "project.h"
#include "scale.h"
#include "demo_data.h"

static proj_t p, q;
static scene_t ls;
static presets_store_t ps;
static proj_load_t L;                            /* a load's buffer (room for the older, larger formats) */
static slocks_t lk4[NSCENES_PJ06], lk4in[NSCENES_PJ06];
static int old;

#define ROW_PJ03 (NDST_PJ03 * sizeof(row_t))     /* a voice's rows before decision 31 */
static uint32_t up4(uint32_t n) { return (n + 3u) & ~3u; }

/* PJ05 and VP03 (before decision 41: no EQ in a panel), as project.c freezes them */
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
    matrix_t mx;
    macros_t mc;
    uint8_t scene, sw, rsv2[2];
    slocks_t lk[NSCENES_PJ06];
    float own[NLOCKS];
} proj05_t;
typedef struct {                                 /* PJ06: PJ07 with the four scenes' locks before own[] */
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
    row_t row[NDST];
} vpreset03_t;

/* a's content with the four scenes' locks k4 in PJ06's layout, into the buffer o (PROJ_LOAD_MAX: as a store load
 * leaves it, what was there before after it) */
static void make_pj06(const proj_t *a, const slocks_t *k4, uint8_t *o)
{
    memset(o, 0xA5, PROJ_LOAD_MAX);
    memcpy(o, a, offsetof(proj_t, own));
    memcpy(o + offsetof(proj06_t, lk), k4, NSCENES_PJ06 * sizeof *k4);
    memcpy(o + offsetof(proj06_t, own), a->own, sizeof a->own);
    ((proj06_t *)(void *)o)->magic = PROJ_MAGIC_PJ06;
}

/* the same in PJ05's layout (no EQ in a panel) */
static void make_pj05(const proj_t *a, const slocks_t *k4, uint8_t *o)
{
    uint32_t v;
    memset(o, 0xA5, PROJ_LOAD_MAX);
    memset(o, 0, sizeof(proj05_t));
    memcpy(o, a, offsetof(proj_t, panel));
    for (v = 0; v < MX_VOICES; v++) {
        panel05_t *n = (panel05_t *)(void *)(o + offsetof(proj05_t, panel) + v * sizeof(panel05_t));
        memcpy(n->f, a->panel[v].f, sizeof n->f);
        n->cycle = a->panel[v].cycle;
        n->track = a->panel[v].track;
    }
    memcpy(o + offsetof(proj05_t, bpm), &a->bpm, offsetof(proj_t, own) - offsetof(proj_t, bpm));
    memcpy(o + offsetof(proj05_t, lk), k4, NSCENES_PJ06 * sizeof *k4);
    memcpy(o + offsetof(proj05_t, own), a->own, sizeof a->own);
    ((proj05_t *)(void *)o)->magic = PROJ_MAGIC_PJ05;
}

/* a PJ03 project with a's content (its first 15 rows a voice), into the buffer o */
static void make_pj03(const proj_t *a, uint8_t *o)
{
    static uint8_t f[PROJ_LOAD_MAX];
    static const slocks_t none[NSCENES_PJ06];
    uint32_t v, mc_at = up4((uint32_t)offsetof(proj05_t, mx) + MX_VOICES * ROW_PJ03);
    make_pj05(a, none, f);
    memset(o, 0xA5, PROJ_LOAD_MAX);             /* (what was there before: the upgrade must not need it) */
    memcpy(o, f, offsetof(proj05_t, mx));
    for (v = 0; v < MX_VOICES; v++)
        memcpy(o + offsetof(proj05_t, mx) + v * ROW_PJ03, a->mx.r[v], ROW_PJ03);
    memset(o + offsetof(proj05_t, mx) + MX_VOICES * ROW_PJ03, 0, mc_at - offsetof(proj05_t, mx) - MX_VOICES * ROW_PJ03);
    memcpy(o + mc_at, &a->mc, sizeof a->mc);
    ((proj05_t *)(void *)o)->magic = PROJ_MAGIC_PJ03;
}

static int no_locks(const slocks_t *k4)          /* the four handed out are none */
{
    uint32_t i;
    for (i = 0; i < NSCENES_PJ06; i++)
        if (k4[i].n)
            return 0;
    return 1;
}

/* voice v of a as a VP03 preset */
static void make_vp03(const proj_t *a, uint32_t v, const char *name, vpreset03_t *o)
{
    memset(o, 0, sizeof *o);
    name_set(o->name, name);
    o->used = 1;
    o->from = (uint8_t)v;
    memcpy(o->panel.f, a->panel[v].f, sizeof o->panel.f);
    o->panel.cycle = a->panel[v].cycle;
    o->panel.track = a->panel[v].track;
    memcpy(o->row, a->mx.r[v], sizeof o->row);
}

static int new_rows_empty(const row_t *r)
{
    uint32_t d;
    for (d = NDST_PJ03; d < NDST; d++)
        if (r[d].n || r[d].c[0].src || r[d].c[1].src || r[d].c[0].on || r[d].c[1].on || r[d].c[0].amt || r[d].c[1].amt)
            return 0;
    return 1;
}

int main(void)
{
    char t[NAME_LEN + 1];
    vpreset_t pr;
    uint32_t v, d, i;
    int ok;

    /* INIT */
    proj_init(&p, &ls);
    CHECK(proj_ok(&p) && scene_ok(&ls) && !scene_used(&ls), "INIT makes sense, its scene empty");
    name_text(p.name, t);
    CHECK(!strcmp(t, "INIT"), "INIT's name: '%s'", t);
    ok = 1;
    for (v = 0; v < MX_VOICES; v++) {
        voice_panel_t def;
        voice_panel_default(&def);
        ok &= !memcmp(&p.panel[v], &def, sizeof def) && name_blank(p.vname[v]);
        for (d = 0; d < NDST; d++)
            ok &= p.mx.r[v][d].c[0].src == SRC_NONE && p.mx.r[v][d].c[1].src == SRC_NONE;
    }
    CHECK(ok, "INIT: default panels, no names, no cables");
    ok = 1;
    for (i = 0; i < MX_LANES; i++) {
        ok &= ls.lane[i].length == 16u;
        for (d = 0; d < LANE_STEPS; d++)
            ok &= !(ls.lane[i].step[d].flags & STEP_GATE);
    }
    CHECK(ok, "INIT: lanes of 16 empty steps");
    CHECK(p.bpm == 120.0f && p.gscale == SC_CHROMATIC && p.vmute == 0 && p.mc.p[0].s[0].n == 0, "INIT: 120 BPM, no macros");

    /* damage refused */
    q = p;
    q.bpm = 500.0f;
    CHECK(!proj_ok(&q), "a tempo out of range refused");
    q = p;
    q.vname[2][3] = 'a';
    CHECK(!proj_ok(&q), "a name with a character not in the set refused");
    q = p;
    q.panel[1].f[VP_BALANCE] = 0.0f / 0.0f;
    CHECK(!proj_ok(&q), "a NaN refused");
    q = p;
    q.mx.r[0][D_DYN].c[0].src = 200;
    CHECK(!proj_ok(&q), "a bad cable refused");
    q = p;
    q.magic = 0;
    CHECK(!proj_ok(&q), "another magic refused");
    q = p;
    q.lfo.mode = 7;
    CHECK(!proj_ok(&q), "a bad LFO mode refused");
    q = p;
    q.lfo.f[LFP_RATE + 2] = 1.5f;
    CHECK(!proj_ok(&q), "an LFO rate out of range refused");
    ls.lane[5].step[7].ratchet = 9;
    CHECK(!scene_ok(&ls), "a bad step refused");
    ls.lane[5].step[7].ratchet = 1;
    presets_init(&ps);
    CHECK(presets_ok(&ps), "empty presets make sense");
    ps.p[3].used = 1;
    ps.p[3].from = 7;
    CHECK(!presets_ok(&ps), "a preset from no voice refused");

    /* names */
    CHECK(name_char(0) == ' ' && name_char(1) == 'A' && name_char(27) == '0' && name_char(46) == 0, "the set");
    name_set(p.name, "AB");
    CHECK(name_step(p.name, 0, 1) && p.name[0] == 'B', "A + 1 = B");
    CHECK(name_step(p.name, 0, -5) && p.name[0] == ' ' && !name_step(p.name, 0, -1), "down to a space, then stops");
    CHECK(name_step(p.name, 11, 1000) && p.name[11] == '?' && !name_step(p.name, 11, 1), "up to the last, then stops");
    CHECK(!name_step(p.name, NAME_LEN, 1), "no character past the end");
    name_text(p.name, t);
    CHECK(!strcmp(t, " B         ?"), "the text: '%s'", t);
    name_set(p.name, "BASS");
    name_text(p.name, t);
    CHECK(!strcmp(t, "BASS") && !name_blank(p.name), "trailing spaces dropped: '%s'", t);
    name_set(p.name, "A NAME TOO LONG FOR IT");
    name_text(p.name, t);
    CHECK(!strcmp(t, "A NAME TOO L"), "cut at 12: '%s'", t);

    /* a preset from voice 1 (index 0): LIN FM from its own Triangle, MULT CV from its lane B's MOD, DYN CV from its
     * MIDI velocity, BAL CV from voice 3's Random: into voice 3 the first three become voice 3's own */
    proj_init(&p, &ls);
    name_set(p.vname[0], "BASS");
    p.panel[0].f[VP_MULTIPLY] = 0.9f;
    matrix_set_src(&p.mx, 0, D_LINFM, 0, SRC_V(0, VO_TRI));
    matrix_set_src(&p.mx, 0, D_MULT, 0, SRC_L(1, LO_MOD));
    matrix_set_src(&p.mx, 0, D_DYN, 1, SRC_M(0, MO_VEL));
    matrix_set_src(&p.mx, 0, D_BALCV, 0, SRC_V(2, VO_RND));
    preset_take(&pr, &p, 0);
    CHECK(pr.used && pr.from == 0 && pr.f[VP_MULTIPLY] == 0.9f, "taken");
    q = p;
    preset_give(&pr, &q, 2, 0);
    name_text(q.vname[2], t);
    CHECK(!strcmp(t, "BASS") && q.panel[2].f[VP_MULTIPLY] == 0.9f, "given: the name and the panel");
    CHECK(!memcmp(q.mx.r[2], p.mx.r[2], sizeof p.mx.r[2]), "PATCH off: voice 3's rows untouched");
    preset_give(&pr, &q, 2, 1);
    CHECK(q.mx.r[2][D_LINFM].c[0].src == SRC_V(2, VO_TRI), "its own Triangle follows: %d", q.mx.r[2][D_LINFM].c[0].src);
    CHECK(q.mx.r[2][D_MULT].c[0].src == SRC_L(5, LO_MOD), "its lane B follows (3B): %d", q.mx.r[2][D_MULT].c[0].src);
    CHECK(q.mx.r[2][D_DYN].c[1].src == SRC_M(2, MO_VEL), "its MIDI channel follows: %d", q.mx.r[2][D_DYN].c[1].src);
    CHECK(q.mx.r[2][D_BALCV].c[0].src == SRC_V(2, VO_RND), "another voice's source stays (3.RND)");
    CHECK(q.mx.r[2][D_MULT].n == p.mx.r[0][D_MULT].n, "the normals come too");
    CHECK(src_remap(SRC_CLK, 0, 2) == SRC_CLK && src_remap(SRC_OFS, 0, 2) == SRC_OFS &&
          src_remap(SRC_L(2, LO_CV), 0, 3) == SRC_L(2, LO_CV), "the clock, the offset, other lanes stay");
    CHECK(proj_ok(&q), "still makes sense");

    /* INIT voice; voice copy */
    preset_init(&pr);
    preset_give(&pr, &q, 2, 1);
    CHECK(q.panel[2].f[VP_MULTIPLY] == 0.35f && q.mx.r[2][D_LINFM].c[0].src == SRC_NONE &&
          q.mx.r[2][D_MULT].n == 1, "INIT voice with its patch: the default and the normals");
    voice_copy(&p, 0, 3);
    CHECK(p.panel[3].f[VP_MULTIPLY] == 0.9f && p.mx.r[3][D_LINFM].c[0].src == SRC_V(3, VO_TRI) &&
          !memcmp(p.vname[3], p.vname[0], NAME_LEN), "voice copy: panel, rows (its own Triangle), name");

    /* lane copy */
    ls.lane[0].length = 7;
    ls.lane[0].step[2].flags = STEP_GATE;
    ls.lane[0].step[2].note = 60;
    ls.lane[0].role = ROLE_TRIG;
    ls.lane[3].role = ROLE_OSC;
    ls.lane[3].follow = 0;
    ls.lane[3].mute = 1;
    lane_copy(&ls.lane[3], &ls.lane[0]);
    CHECK(ls.lane[3].length == 7 && ls.lane[3].step[2].note == 60 && (ls.lane[3].step[2].flags & STEP_GATE),
          "lane copy: the steps and length");
    CHECK(ls.lane[3].role == ROLE_OSC && ls.lane[3].follow == 0 && ls.lane[3].mute == 1,
          "lane copy: the target keeps its role, FOLLOW and mute");
    CHECK(scene_ok(&ls), "lanes make sense");

    /* a voice's B lane ROLE and FOLLOW A (decision 53): a preset and a voice copy carry them into the scenes with
     * anything in them and the live ones, not the other empty ones; a preset from before has none */
    {
        static scene_t sc[NSCENES];
        vpreset_t vp;
        CHECK(sizeof(vpreset_t) == 236u && sizeof(presets_store_t) == 3780u, "a preset's size kept (VP04): %u, %u",
              (unsigned)sizeof(vpreset_t), (unsigned)sizeof(presets_store_t));
        preset_init(&vp);
        CHECK(vp.brole == 1u + ROLE_TRIG && vp.bfollow == 1 && preset_ok1(&vp), "INIT: B in TRIG, FOLLOW A on");
        for (i = 0; i < NSCENES; i++)
            scene_init(&sc[i]);
        sc[0].lane[2].step[0].flags = STEP_GATE;   /* scene 1: anything in it (a step on 2A) */
        sc[3].lane[1].role = ROLE_OSC;            /* scene 4: 1B in OSC, FOLLOW A off */
        sc[3].lane[1].follow = 0;
        sc[0].lane[1].role = ROLE_OSC;            /* scene 1: 1B in OSC, FOLLOW A on */
        proj_init(&p, &ls);
        preset_take(&vp, &p, 0);
        CHECK(vp.brole == 0 && vp.bfollow == 0, "preset_take alone: none (as a preset saved before decision 53)");
        CHECK(preset_ok1(&vp), "and it makes sense");
        preset_lane_give(&vp, sc, 1u << 1, 1);
        CHECK(sc[1].lane[3].role == ROLE_TRIG && sc[0].lane[3].role == ROLE_TRIG, "none: nothing given");
        preset_lane_take(&vp, &sc[3].lane[1]);
        CHECK(vp.brole == 1u + ROLE_OSC && vp.bfollow == 0 && preset_ok1(&vp), "taken: OSC, FOLLOW A off");
        preset_lane_give(&vp, sc, 1u << 1, 1);    /* into voice 2, scene 2 live */
        CHECK(sc[0].lane[3].role == ROLE_OSC && sc[0].lane[3].follow == 0, "given: a scene with anything in it");
        CHECK(sc[1].lane[3].role == ROLE_OSC && sc[1].lane[3].follow == 0, "given: the live scene, empty");
        CHECK(sc[3].lane[3].role == ROLE_OSC && sc[3].lane[3].follow == 0, "given: a scene used by its B lanes alone");
        CHECK(sc[2].lane[3].role == ROLE_TRIG && sc[2].lane[3].follow == 1 && !scene_used(&sc[2]),
              "an empty scene not live: left as INIT has it, still empty");
        CHECK(sc[0].lane[1].role == ROLE_OSC && sc[0].lane[1].follow == 1, "the other voices' lanes untouched");
        vp.brole = ROLE_N + 1u;
        CHECK(!preset_ok1(&vp), "a role out of range refused");
        vp.brole = 1u + ROLE_FREE;
        vp.bfollow = 2;
        CHECK(!preset_ok1(&vp), "a FOLLOW A out of range refused");
        /* voice copy: voice 1's B lane, scene by scene, into voice 4 (scene 1: OSC FOLLOW, scene 4: OSC no FOLLOW;
         * scene 2 live: TRIG), not into the empty scenes */
        sc[5].lane[7].role = ROLE_FREE;           /* scene 6: used by 4B alone */
        voice_lanes_copy(sc, 1u << 1, 0, 3);
        CHECK(sc[0].lane[7].role == ROLE_OSC && sc[0].lane[7].follow == 1, "copy: scene 1's");
        CHECK(sc[3].lane[7].role == ROLE_OSC && sc[3].lane[7].follow == 0, "copy: scene 4's");
        CHECK(sc[1].lane[7].role == ROLE_TRIG && sc[1].lane[7].follow == 1, "copy: the live scene's (TRIG)");
        CHECK(sc[5].lane[7].role == ROLE_TRIG, "copy: a scene used by the target alone takes the source's there");
        CHECK(sc[2].lane[7].role == ROLE_TRIG && !scene_used(&sc[2]), "copy: an empty scene left empty");
    }
    /* PJ03 (before decision 31: 15 rows a voice) upgraded as it loads: every field, the rows where they were, the new
     * rows empty, the macros after them */
    {
        static uint8_t o[PROJ_LOAD_MAX];
        proj_init(&p, &ls);
        name_set(p.name, "OLD ONE");
        p.bpm = 97.0f;
        p.vmute = 5;
        p.panel[2].f[VP_PAN] = -0.4f;
        p.fx[FXP_DLEVEL] = 0.3f;
        p.lfo.f[LFP_RATE + 1] = 0.7f;
        for (v = 0; v < MX_VOICES; v++)
            for (d = 0; d < NDST_PJ03; d++) {
                p.mx.r[v][d].c[0].src = (uint8_t)(1u + (v * NDST_PJ03 + d) % (NSRC - 1u));
                p.mx.r[v][d].c[0].amt = (int8_t)(d * 6u) - 40;
                p.mx.r[v][d].c[0].on = (uint8_t)(d & 1u);
                p.mx.r[v][d].c[1].src = (uint8_t)(NSRC - 1u - d);
                p.mx.r[v][d].c[1].amt = (int8_t)v * 20 - 30;
                p.mx.r[v][d].c[1].on = 1;
                p.mx.r[v][d].n = (uint8_t)((v + d) & 1u);
            }
        p.mc.p[7].s[3].n = 1;
        p.mc.p[7].s[3].t[0].kind = MT_CABLE;
        p.mc.p[7].s[3].t[0].idx = D_CLOCK;
        p.mc.p[7].s[3].t[0].hi = 50.0f;
        p.mc.p[7].s[3].pos = 0.25f;
        CHECK(proj_ok(&p), "the pattern makes sense");
        CHECK(proj_size_pj03() == up4((uint32_t)offsetof(proj05_t, mx) + MX_VOICES * ROW_PJ03) + sizeof(macros_t) &&
              proj_size_pj03() == 2744u, "PJ03's layout: %u bytes", (unsigned)proj_size_pj03());
        make_pj03(&p, o);
        memcpy(L.raw, o, sizeof L.raw);
        CHECK(proj_upgrade(&L, (int)proj_size_pj03(), lk4, &old) && L.p.magic == PROJ_MAGIC && proj_ok(&L.p) && old,
              "PJ03 upgraded");
        q = L.p;
        p.magic = PROJ_MAGIC;
        CHECK(!memcmp(&q, &p, offsetof(proj_t, mx)), "PJ03: everything before the matrix as it was");
        ok = 1;
        for (v = 0; v < MX_VOICES; v++)
            ok &= !memcmp(q.mx.r[v], p.mx.r[v], ROW_PJ03) && new_rows_empty(q.mx.r[v]);
        CHECK(ok, "PJ03: each voice's 15 rows as they were, LEVEL, PAN and SEND empty");
        CHECK(!memcmp(&q.mc, &p.mc, sizeof q.mc), "PJ03: the macros as they were");
        CHECK(q.scene == 0 && q.sw == SW_BAR && no_locks(lk4), "PJ03: scene 1 playing, SWITCH at the bar, no locks");
        memcpy(L.raw, o, sizeof L.raw);
        CHECK(!proj_upgrade(&L, (int)proj_size_pj03() - 4, 0, 0) && !proj_upgrade(&L, (int)sizeof q, 0, 0) &&
              !proj_upgrade(&L, -1, 0, 0), "a PJ03 head with another length, or none: refused");
        /* PJ04 (before the scenes: proj_t up to the macros) */
        CHECK(proj_size_pj04() == 2828u && proj_size_pj04() == offsetof(proj05_t, scene), "PJ04's layout: %u bytes",
              (unsigned)proj_size_pj04());
        {
            static const slocks_t none[NSCENES_PJ06];
            make_pj05(&p, none, o);
        }
        memset(o + proj_size_pj04(), 0xA5, sizeof o - proj_size_pj04());
        ((proj05_t *)(void *)o)->magic = PROJ_MAGIC_PJ04;
        memcpy(L.raw, o, sizeof L.raw);
        ok = proj_upgrade(&L, (int)proj_size_pj04(), lk4, &old) && L.p.magic == PROJ_MAGIC && proj_ok(&L.p) &&
             !memcmp(&L.p, &p, offsetof(proj_t, scene)) && L.p.scene == 0 && L.p.sw == SW_BAR && no_locks(lk4);
        CHECK(ok, "PJ04 upgraded: everything as it was, scene 1 playing, SWITCH at the bar, no locks");
        memcpy(L.raw, o, sizeof L.raw);
        CHECK(!proj_upgrade(&L, (int)proj_size_pj04() + 4, 0, 0) && !proj_upgrade(&L, (int)proj_size_pj03(), 0, 0),
              "a PJ04 head with another length: refused");
        memcpy(L.raw, &p, sizeof p);
        CHECK(proj_upgrade(&L, (int)sizeof p, lk4, &old) && !memcmp(&L.p, &p, sizeof p) && !old && no_locks(lk4),
              "PJ07: as it is");
        CHECK(proj_head_ok(PROJ_MAGIC) && proj_head_ok(PROJ_MAGIC_PJ06) && proj_head_ok(PROJ_MAGIC_PJ05) &&
              proj_head_ok(PROJ_MAGIC_PJ04) && proj_head_ok(PROJ_MAGIC_PJ03) && !proj_head_ok(0x504A3032u),
              "a slot's head: PJ07, PJ06, PJ05, PJ04 or PJ03");
    }

    /* PJ05 (before decision 41: no EQ) and PJ06 (before decision 46: the four scenes' locks in the project) upgraded:
     * every value as it was (the panels', their modes, the tail: tempo, matrix, macros, the playing scene, SWITCH,
     * the own values), the locks handed out for their scenes, PJ05's EQ flat at its default frequencies */
    {
        static uint8_t o[PROJ_LOAD_MAX];
        voice_panel_t def;
        CHECK(proj_size_pj05() == 3424u && sizeof(proj05_t) == proj_size_pj05() && proj_size_pj06() == 3552u &&
                  sizeof(proj06_t) == proj_size_pj06() && sizeof(proj_t) == 3024u && PROJ_LOAD_MAX >= proj_size_pj06(),
              "the layouts: PJ05 %u bytes, PJ06 %u, PJ07 %u", (unsigned)proj_size_pj05(), (unsigned)proj_size_pj06(),
              (unsigned)sizeof(proj_t));
        proj_init(&p, &ls);
        name_set(p.name, "FIVE");
        name_set(p.vname[3], "LAST VOICE");
        for (v = 0; v < MX_VOICES; v++)
            for (i = 0; i < VP_N_PJ05; i++)
                p.panel[v].f[i] = 0.01f * (float)(v * 30u + i) - 0.3f;
        p.panel[0].track = TRACK_LOCK;
        p.panel[2].cycle = 0;
        p.panel[3].track = TRACK_CAL;
        p.bpm = 133.0f;
        p.mx.r[3][D_SEND].c[1].src = SRC_V(1, VO_RND);
        p.mc.p[2].s[1].n = 1;
        p.mc.p[2].s[1].t[0].kind = MT_PARAM;
        p.mc.p[2].s[1].t[0].idx = VP_DECAY;
        p.scene = 3;
        p.sw = SW_STEP;
        memset(lk4in, 0, sizeof lk4in);
        lk4in[3].n = 1;
        lk4in[3].l[0].kind = MT_PARAM;
        lk4in[3].l[0].voice = 2;
        lk4in[3].l[0].idx = VP_RISE;
        lk4in[3].l[0].val = 0.4f;
        lk4in[1].n = 1;
        lk4in[1].l[0].kind = MT_FX;
        lk4in[1].l[0].idx = FXP_DFB;
        lk4in[1].l[0].val = 0.8f;
        p.own[0] = 0.15f;
        CHECK(proj_ok(&p), "the PJ05 pattern makes sense");
        make_pj05(&p, lk4in, o);
        memcpy(L.raw, o, sizeof L.raw);
        CHECK(proj_upgrade(&L, (int)proj_size_pj05(), lk4, &old) && L.p.magic == PROJ_MAGIC && proj_ok(&L.p) && old,
              "PJ05 upgraded");
        q = L.p;
        p.magic = PROJ_MAGIC;
        CHECK(!memcmp(&q, &p, sizeof q), "PJ05: everything as it was, the EQ flat at its default frequencies");
        voice_panel_default(&def);
        ok = 1;
        for (v = 0; v < MX_VOICES; v++)
            for (i = VP_EQ_G1; i < VP_N; i++)
                ok &= q.panel[v].f[i] == def.f[i];
        CHECK(ok && q.panel[1].f[VP_EQ_F4] == EQ_SEMI_DEF[EQ_HIGH] && q.panel[0].track == TRACK_LOCK &&
                  q.panel[2].cycle == 0 && !memcmp(lk4, lk4in, sizeof lk4) && q.own[0] == 0.15f && q.scene == 3,
              "PJ05: the EQ's defaults; the modes and own values kept, the four scenes' locks handed out");
        memcpy(L.raw, o, sizeof L.raw);
        CHECK(!proj_upgrade(&L, (int)proj_size_pj05() - 4, 0, 0) && !proj_upgrade(&L, (int)proj_size_pj04(), 0, 0),
              "a PJ05 head with another length: refused");
        /* PJ06, an EQ on */
        p.panel[2].f[VP_EQ_G3] = -4.5f;
        p.panel[1].f[VP_EQ_F1] = 40.0f;
        make_pj06(&p, lk4in, o);
        memcpy(L.raw, o, sizeof L.raw);
        CHECK(proj_upgrade(&L, (int)proj_size_pj06(), lk4, &old) && L.p.magic == PROJ_MAGIC && proj_ok(&L.p) && old &&
                  !memcmp(&L.p, &p, sizeof p) && !memcmp(lk4, lk4in, sizeof lk4),
              "PJ06 upgraded: everything as it was, its four scenes' locks handed out");
        memcpy(L.raw, o, sizeof L.raw);
        CHECK(!proj_upgrade(&L, (int)proj_size_pj06() - 4, 0, 0) && !proj_upgrade(&L, (int)proj_size_pj05(), 0, 0),
              "a PJ06 head with another length: refused");
    }

    /* the scenes (decision 46: twelve, each its lanes and its locks): the playing scene, SWITCH and the own values make
     * sense or the project is refused, a scene's locks or the scene; used or empty; every scene's lane mutes as the
     * playing one's; a copy; an LN01 scene (before decision 46) made one with its old project's locks */
    {
        static scene_t sc[NSCENES];
        static lanes_store_t ln;
        static scene_t t2;
        proj_init(&p, &sc[0]);
        for (i = 1; i < NSCENES; i++)
            scene_init(&sc[i]);
        p.scene = 2;
        p.sw = SW_1AEND;
        sc[2].lk.n = 1;
        sc[2].lk.l[0].kind = MT_PARAM;
        sc[2].lk.l[0].voice = 1;
        sc[2].lk.l[0].idx = VP_MULTIPLY;
        sc[2].lk.l[0].val = 0.6f;
        p.own[0] = 0.2f;
        CHECK(proj_ok(&p) && scene_ok(&sc[2]), "a scene playing, its lock and own value: sound");
        q = p;
        q.scene = NSCENES;
        ok = !proj_ok(&q);
        q.scene = NSCENES - 1u;
        ok &= proj_ok(&q);
        q = p;
        q.sw = SW_N;
        ok &= !proj_ok(&q);
        q = p;
        q.own[0] = 1e30f;
        ok &= !proj_ok(&q);
        q = p;
        q.own[NLOCKS - 1u] = 1e30f;
        ok &= !proj_ok(&q);
        t2 = sc[2];
        t2.lk.n = NLOCKS + 1u;
        ok &= !scene_ok(&t2);
        t2 = sc[2];
        t2.lk.l[0].voice = MX_VOICES;
        ok &= !scene_ok(&t2);
        t2 = sc[2];
        t2.lk.l[0].idx = VP_N;
        ok &= !scene_ok(&t2);
        t2 = sc[2];
        t2.magic = LANES_MAGIC;
        ok &= !scene_ok(&t2);
        CHECK(ok, "scene 12 plays, past it no; SWITCH past 1A END, an own value out of range, too many locks, a lock's "
                  "target out of range, another magic: refused");
        sc[2].lane[5].mute = 1;
        sc[0].lane[1].mute = 1;
        scenes_mutes(sc, 2);
        ok = 1;
        for (i = 0; i < NSCENES; i++)
            ok &= sc[i].lane[5].mute == 1 && sc[i].lane[1].mute == 0 && scene_ok(&sc[i]);
        CHECK(ok, "scenes_mutes: every scene's mutes as the playing one's (all twelve)");
        CHECK(!scene_used(&sc[7]) && scene_used(&sc[2]), "used: a scene with a lock; empty: a fresh one, its mutes set");
        sc[7].lane[3].step[9].flags = STEP_GATE;
        ok = scene_used(&sc[7]);
        sc[7].lane[3].step[9].flags = 0;
        ok &= !scene_used(&sc[7]);
        sc[7].lane[6].length = 12;
        ok &= scene_used(&sc[7]);
        CHECK(ok, "used: a gate, a lane's length; empty again once back");
        sc[1].lane[0].length = 5;
        sc[1].lk.n = 2;
        sc[1].lk.l[0].kind = MT_PARAM;
        sc[1].lk.l[1].kind = MT_FX;
        scene_copy(sc, 1, 11);
        CHECK(sc[11].lane[0].length == 5 && sc[11].lk.n == 2 && sc[11].lk.l[1].kind == MT_FX &&
                  sc[1].lane[0].length == 5,
              "scene_copy: the lanes and the locks, into scene 12");
        scene_copy(sc, 11, 11);
        scene_copy(sc, 0, NSCENES);
        CHECK(sc[11].lane[0].length == 5 && proj_ok(&p), "scene_copy onto itself, or past 12: nothing");
        /* LN01 */
        memset(&ln, 0, sizeof ln);
        ln.magic = LANES_MAGIC;
        for (i = 0; i < MX_LANES; i++)
            ln.lane[i] = sc[1].lane[i];
        memset(&t2, 0xA5, sizeof t2);
        memcpy(&t2, &ln, sizeof ln);
        CHECK(scene_upgrade(&t2, (int)sizeof ln, &lk4in[3]) && scene_ok(&t2) &&
                  !memcmp(t2.lane, ln.lane, sizeof ln.lane) && !memcmp(&t2.lk, &lk4in[3], sizeof t2.lk),
              "an LN01 scene upgraded: its lanes as they were, the locks its old project had");
        memset(&t2, 0xA5, sizeof t2);
        memcpy(&t2, &ln, sizeof ln);
        CHECK(scene_upgrade(&t2, (int)sizeof ln, 0) && t2.lk.n == 0 && scene_ok(&t2), "... or none");
        memcpy(&t2, &ln, sizeof ln);
        CHECK(!scene_upgrade(&t2, (int)sizeof ln - 4, 0) && scene_upgrade(&sc[1], (int)sizeof sc[1], 0) &&
                  sc[1].lk.n == 2,
              "another length refused; this format as it is");
        CHECK(proj_crc("123456789", 9) == 0xCBF43926u, "proj_crc is zlib's CRC-32");
    }

    /* VP03 and VP02 presets upgraded: each preset to its place, packed, its panel and rows as they were (VP02: the
     * new rows empty), the EQ flat */
    {
        static uint8_t o[sizeof(presets_store_t)];
        static vpreset03_t v3[PRESETS_PER_OBJ];
        uint32_t osz = (presets_size_vp02() - 4u) / PRESETS_PER_OBJ;
        CHECK(osz == up4((uint32_t)offsetof(vpreset03_t, row) + ROW_PJ03) && presets_size_vp02() == 4u + PRESETS_PER_OBJ * osz,
              "VP02's layout: %u bytes a preset", (unsigned)osz);
        CHECK(presets_size_vp03() == 4u + PRESETS_PER_OBJ * sizeof(vpreset03_t) && sizeof(vpreset03_t) == 232u &&
                  sizeof(vpreset_t) == 236u && sizeof(presets_store_t) == 3780u,
              "VP03's layout: %u bytes a preset; VP04's %u, %u an object", (unsigned)sizeof(vpreset03_t),
              (unsigned)sizeof(vpreset_t), (unsigned)sizeof(presets_store_t));
        proj_init(&p, &ls);
        for (v = 0; v < MX_VOICES; v++)
            for (i = 0; i < VP_N_PJ05; i++)
                p.panel[v].f[i] = 0.02f * (float)(v * 25u + i) - 0.2f;
        p.panel[3].track = TRACK_LOCK;
        p.mx.r[2][D_LINFM].c[0].src = SRC_V(2, VO_TRI);
        p.mx.r[2][D_LEVEL].c[1].src = SRC_LFO(1, 0);
        memset(v3, 0, sizeof v3);
        for (i = 0; i < PRESETS_PER_OBJ; i++)
            name_set(v3[i].name, 0);
        make_vp03(&p, 1, "FIRST", &v3[0]);
        make_vp03(&p, 3, "NINE", &v3[9]);
        make_vp03(&p, 2, "LAST", &v3[15]);
        for (d = 0; d < 2u; d++) {              /* VP03, then VP02 */
            memset(o, 0xA5, sizeof o);
            ((presets_store_t *)(void *)o)->magic = d ? PRESETS_MAGIC_VP02 : PRESETS_MAGIC_VP03;
            for (i = 0; i < PRESETS_PER_OBJ; i++)
                if (d)
                    memcpy(o + 4 + i * osz, &v3[i], offsetof(vpreset03_t, row) + ROW_PJ03);
                else
                    memcpy(o + 4 + i * sizeof(vpreset03_t), &v3[i], sizeof v3[i]);
            memcpy(&ps, o, sizeof ps);
            CHECK(presets_upgrade(&ps, (int)(d ? presets_size_vp02() : presets_size_vp03())) &&
                      ps.magic == PRESETS_MAGIC && presets_ok(&ps),
                  "%s upgraded", d ? "VP02" : "VP03");
            ok = 1;
            for (i = 0; i < PRESETS_PER_OBJ; i++) {
                voice_panel_t pn, def;
                ok &= !memcmp(ps.p[i].name, v3[i].name, NAME_LEN) && ps.p[i].used == v3[i].used &&
                      ps.p[i].from == v3[i].from;
                if (!v3[i].used)
                    continue;
                preset_panel(&ps.p[i], &pn);
                voice_panel_default(&def);
                ok &= !memcmp(pn.f, v3[i].panel.f, sizeof v3[i].panel.f) && pn.track == v3[i].panel.track &&
                      pn.cycle == v3[i].panel.cycle && !memcmp(pn.f + VP_EQ_G1, def.f + VP_EQ_G1,
                                                                (VP_N - VP_EQ_G1) * sizeof(float));
                ok &= d ? !memcmp(ps.p[i].row, v3[i].row, ROW_PJ03) && new_rows_empty(ps.p[i].row)
                        : !memcmp(ps.p[i].row, v3[i].row, sizeof v3[i].row);
            }
            name_text(ps.p[15].name, t);
            CHECK(ok && ps.p[9].used && ps.p[9].from == 3 && !strcmp(t, "LAST"),
                  "%s: each preset where it was, its panel, its rows%s, the EQ flat", d ? "VP02" : "VP03",
                  d ? " (the new ones empty)" : "");
        }
        memcpy(&ps, o, sizeof ps);
        CHECK(!presets_upgrade(&ps, (int)presets_size_vp02() + 4) && !presets_upgrade(&ps, -1), "VP02: other lengths refused");
    }

    /* a preset's EQ (decision 41): on its knobs' grids it comes back exactly; off them, to the nearest */
    {
        voice_panel_t pn;
        static const float G[EQ_BANDS] = {-15.0f, 3.5f, 0.0f, 12.0f}, F[EQ_BANDS] = {0.0f, 52.0f, 116.0f, 119.0f};
        proj_init(&p, &ls);
        for (i = 0; i < EQ_BANDS; i++) {
            p.panel[0].f[VP_EQ_G1 + i] = G[i];
            p.panel[0].f[VP_EQ_F1 + i] = F[i];
        }
        preset_take(&pr, &p, 0);
        q = p;
        preset_give(&pr, &q, 1, 1);
        presets_init(&ps);
        ps.p[4] = pr;
        CHECK(!memcmp(&q.panel[1], &p.panel[0], sizeof p.panel[0]) && presets_ok(&ps),
              "the EQ on its grids: back as it was (the preset makes sense)");
        ps.p[4].eq_g[1] = 31;
        CHECK(!presets_ok(&ps), "a gain past 15 dB refused");
        p.panel[0].f[VP_EQ_G2] = 3.3f;
        p.panel[0].f[VP_EQ_F3] = 80.4f;
        preset_take(&pr, &p, 0);
        preset_panel(&pr, &pn);
        CHECK(pn.f[VP_EQ_G2] == 3.5f && pn.f[VP_EQ_F3] == 80.0f, "off them: the nearest (%.2f dB, %.1f)",
              (double)pn.f[VP_EQ_G2], (double)pn.f[VP_EQ_F3]);
        voice_copy(&p, 0, 2);
        CHECK(p.panel[2].f[VP_EQ_G2] == 3.3f && p.panel[2].f[VP_EQ_F3] == 80.4f, "a voice copy: the panel exactly");
    }

    /* the DEMO (demo_data.h, from a backup): this format or an older one, upgraded; sound, named DEMO, its patch kept,
     * its scene 1 as saved (an LN01 one: made a scene with the project's locks) */
    CHECK((sizeof DEMO_PROJ == sizeof(proj_t) || sizeof DEMO_PROJ == proj_size_pj06() ||
           sizeof DEMO_PROJ == proj_size_pj05() || sizeof DEMO_PROJ == proj_size_pj04() ||
           sizeof DEMO_PROJ == proj_size_pj03()) &&
              (sizeof DEMO_LANES == sizeof(scene_t) || sizeof DEMO_LANES == sizeof(lanes_store_t)),
          "the DEMO data is PJ07 or an older format (%u; scene 1 %u): else run tools/demo_from_backup.py again",
          (unsigned)sizeof DEMO_PROJ, (unsigned)sizeof DEMO_LANES);
    if (sizeof DEMO_PROJ <= PROJ_LOAD_MAX && sizeof DEMO_LANES <= sizeof(scene_t)) {
        memset(&L, 0, sizeof L);
        memcpy(L.raw, DEMO_PROJ, sizeof DEMO_PROJ);
        memcpy(&ls, DEMO_LANES, sizeof DEMO_LANES);
        name_text(L.p.name, t);
        CHECK(proj_upgrade(&L, (int)sizeof DEMO_PROJ, lk4, &old) && proj_ok(&L.p) &&
                  scene_upgrade(&ls, (int)sizeof DEMO_LANES, old ? &lk4[0] : 0) && scene_ok(&ls) && !strcmp(t, "DEMO") &&
                  scene_used(&ls),
              "the DEMO makes sense: '%s', its scene 1 used", t);
        q = L.p;
        CHECK(q.mx.r[0][D_BALIN].c[0].src == SRC_V(0, VO_SLP) && q.mx.r[0][D_BALIN].c[0].amt == 100 &&
              !q.mx.r[0][D_BALIN].n, "the DEMO's patch: BASS's Slope into its Balance input");
        CHECK(q.mx.r[1][D_PAN].c[0].src == SRC_LFO(3, 2) && q.mx.r[3][D_SEND].c[0].src == SRC_LFO(2, 2) &&
              q.mx.r[3][D_SEND].c[0].amt == -50, "the DEMO's mix rows: LFO 4 pans LOCK OCTAVE, LFO 3 into PLUCK's send");
    }
    CHECK(sizeof(proj_t) <= 3840u && sizeof(scene_t) <= 3840u && sizeof(presets_store_t) <= 3840u &&
              PROJ_LOAD_MAX <= 3840u && sizeof(scene_t) == 3336u,
          "store objects fit: %u %u %u", (unsigned)sizeof(proj_t), (unsigned)sizeof(scene_t),
          (unsigned)sizeof(presets_store_t));
    return done("project");
}
