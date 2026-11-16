/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets (app/proj; DESIGN.md section 10): INIT's content; a damaged project, lane or preset object
 * refused; names (the character set, stepping stops at the ends, the text without trailing spaces); a preset's own
 * sources follow it to another voice (its outputs, its lanes, its MIDI channel), the others stay; PATCH off leaves
 * the rows; voice copy; lane copy keeps the target's role, FOLLOW and mute. Built by test/run.sh */
#include "test.h"
#include "project.h"
#include "scale.h"
#include "demo_data.h"

static proj_t p, q;
static lanes_store_t ls;
static presets_store_t ps;

int main(void)
{
    char t[NAME_LEN + 1];
    vpreset_t pr;
    uint32_t v, d, i;
    int ok;

    /* INIT */
    proj_init(&p, &ls);
    CHECK(proj_ok(&p) && lanes_ok(&ls), "INIT makes sense");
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
    CHECK(!lanes_ok(&ls), "a bad step refused");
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
    CHECK(pr.used && pr.from == 0 && pr.panel.f[VP_MULTIPLY] == 0.9f, "taken");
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
    CHECK(lanes_ok(&ls), "lanes make sense");
    /* the DEMO (demo_data.h, from a backup): the structs' size now, sound, named DEMO */
    CHECK(sizeof DEMO_PROJ == sizeof(proj_t) && sizeof DEMO_LANES == sizeof(lanes_store_t),
          "the DEMO data fits the structs (%u %u, %u %u): else run tools/demo_from_backup.py again",
          (unsigned)sizeof DEMO_PROJ, (unsigned)sizeof(proj_t), (unsigned)sizeof DEMO_LANES, (unsigned)sizeof(lanes_store_t));
    if (sizeof DEMO_PROJ == sizeof(proj_t) && sizeof DEMO_LANES == sizeof(lanes_store_t)) {
        memcpy(&q, DEMO_PROJ, sizeof q);
        memcpy(&ls, DEMO_LANES, sizeof ls);
        name_text(q.name, t);
        CHECK(proj_ok(&q) && lanes_ok(&ls) && !strcmp(t, "DEMO"), "the DEMO makes sense: '%s'", t);
    }
    CHECK(sizeof(proj_t) <= 3840u && sizeof(lanes_store_t) <= 3840u && sizeof(presets_store_t) <= 3840u,
          "store objects fit: %u %u %u", (unsigned)sizeof(proj_t), (unsigned)sizeof(lanes_store_t),
          (unsigned)sizeof(presets_store_t));
    return done("project");
}
