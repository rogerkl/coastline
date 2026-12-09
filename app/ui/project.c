/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Saving (DESIGN.md section 10, decisions 20-23): SAVE's gestures, the PROJECT page and the VOICE PRESETS sheet.
 *   SAVE tapped: PROJECT (the working project's name, the 8 slots, INIT, DEMO): K1 (SELECT, PRESETS) the entry, K2 the
 *   name's cursor, K3 its character; SAVE again saves into the slot (another used one: once more), OCT+ loads the entry
 *   (unsaved changes: once more), OCT- goes back.
 *   SAVE held: on release after 0.6 s, a quick save into the current slot (changed over USB since: PROJECT, asking
 *   first; decision 48); turned ALGORITHM on EDIT meanwhile: a voice
 *   copy to the voice turned to (its B lane's ROLE and FOLLOW A too, scene by scene: decision 53); a black key
 *   meanwhile: the selected lane copied into that lane.
 *   PRESETS turned on EDIT: the VOICE PRESETS sheet (INIT, the 32 presets): K1 (PRESETS) the preset, K2 / K3 the voice's
 *   name, K4 PATCH (loading brings its rows, and its B lane's ROLE and FOLLOW A into the scenes with anything in them
 *   and the playing one: decision 53), OCT+ loads, SAVE stores (a used one: once more), OCT- or EDIT closes.
 * A save waits one frame for "SAVING" to be drawn (the flash stops the sound for a moment). Part of app.c (the unity
 * build). */

#define E_INIT NPROJ                             /* PROJECT's entries: the slots, then INIT and DEMO */
#define E_DEMO (NPROJ + 1u)
#define NENTRY (NPROJ + 2u)
#define QUICK_MS 600u                            /* SAVE held this long: a quick save */
enum { ASK_NONE, ASK_SAVE, ASK_LOAD, ASK_PRESET };
enum { PEND_NONE, PEND_SLOT, PEND_PRESET };

static struct {
    uint8_t sel, cur;                            /* the entry; the name's cursor */
    uint8_t back;                                /* the group before */
    uint8_t ask, ask_sel;                        /* a question asked (SAVE / OCT+ once more) about this entry */
    uint32_t ask_until;
} pj;
static struct {
    uint8_t held, used, hinted;                  /* SAVE held; for a copy (no tap, no quick save); the hint shown */
    int8_t copy_to;                              /* the voice copy's target, -1 none */
    uint32_t at;
} sv = {0, 0, 0, -1, 0};
static struct {
    uint8_t what, n, drawn;                      /* a save to do (PEND_*), its slot or preset, "SAVING" drawn */
} pend;
static struct {
    uint8_t on, sel, cur, patch;                 /* the sheet; its entry (0 INIT, 1..32); the name's cursor; PATCH (on
                                                  * at start, decision 32) */
    uint8_t ask;
    uint32_t ask_until;
} vp = {0, 0, 0, 1, 0, 0};

static int asked(uint8_t what, uint8_t sel, uint8_t ask, uint8_t ask_sel, uint32_t until)
{
    return ask == what && ask_sel == sel && plat_ms() < until;
}

static void slot_text(uint32_t s, char *t)       /* "3 DEMO" */
{
    char n[NAME_LEN + 1];
    t[0] = (char)('1' + s);
    t[1] = ' ';
    name_text(s < NPROJ && (slot_used >> s & 1u) ? slot_name[s] : prj.name, n);
    t[2] = 0;
    text_cat(t, n);
}

static void pend_save(uint8_t what, uint32_t n)
{
    pend.what = what;
    pend.n = (uint8_t)n;
    pend.drawn = 0;
    app_say("SAVING", "");
}

static void save_poll(void)                      /* app_frame: the save, once "SAVING" is on the screen; the hint */
{
    char t[24];
    uint8_t what = pend.what;
    if (sv.held && !sv.used && !sv.hinted && plat_ms() - sv.at >= QUICK_MS) {
        sv.hinted = 1;
        if (set.proj < NPROJ) {
            slot_text(set.proj, t);
            app_say("QUICK SAVE", t);
        } else {
            app_say("QUICK SAVE", "PICK A SLOT");
        }
    }
    if (!what || !pend.drawn)
        return;
    pend.what = PEND_NONE;
    if (what == PEND_SLOT) {
        int r = proj_write(pend.n);
        if (r > 0) {
            slot_text(pend.n, t);
            app_say("SAVED", t);
            if (set.group == GRP_PROJ)
                set.group = pj.back;
        } else if (r < 0) {                      /* (decision 46: nothing written; fewer scenes, or a smaller project
                                                  * saved over a slot, make room) */
            app_say("STORE FULL", "NOTHING SAVED");
        } else {
            app_say("SAVE", "FAILED");
        }
    } else {
        if (presets_write(pend.n)) {
            t[0] = 0;
            fixed_text(pend.n + 1, 0, 0, t);
            app_say("PRESET SAVED", t);
        } else {
            app_say("SAVE", "FAILED");
        }
    }
    ui.redraw = 1;
}

static void project_open(void)
{
    uint32_t s;
    if (set.group != GRP_PROJ)
        pj.back = set.group;
    set.group = GRP_PROJ;
    vp.on = 0;
    pj.ask = ASK_NONE;
    if (set.proj < NPROJ) {
        pj.sel = set.proj;
    } else {                                     /* the first free slot */
        for (s = 0; s < NPROJ && (slot_used >> s & 1u); s++)
            ;
        pj.sel = (uint8_t)(s < NPROJ ? s : 0u);
    }
}

/* ------------------------------------------------------------------- SAVE --- */
static void save_press(void)
{
    sv.held = 1;
    sv.used = 0;
    sv.hinted = 0;
    sv.copy_to = -1;
    sv.at = plat_ms();
}

static void save_tap(void)
{
    char t[24];
    if (vp.on && voice_group()) {        /* the voice into the preset */
        uint32_t i;
        if (vp.sel == 0u) {
            app_say("PICK A PRESET", "1-32");
            return;
        }
        i = vp.sel - 1u;
        if (preset(i)->used && !asked(ASK_PRESET, vp.sel, vp.ask, vp.sel, vp.ask_until)) {
            vp.ask = ASK_PRESET;
            vp.ask_until = plat_ms() + 4000u;
            app_say("REPLACE?", "SAVE AGAIN");
            return;
        }
        vp.ask = ASK_NONE;
        preset_take(preset(i), &prj, set.voice);
        preset_lane_take(preset(i), &lanes[2u * set.voice + 1u]);   /* (its B lane's ROLE and FOLLOW A: decision 53) */
        pend_save(PEND_PRESET, i);
        return;
    }
    if (set.group != GRP_PROJ) {
        project_open();
        return;
    }
    if (pj.sel >= NPROJ) {
        app_say("PICK A SLOT", "1-8");
        return;
    }
    if ((slot_used >> pj.sel & 1u) && (pj.sel != set.proj || proj_usb) &&   /* (its own slot changed over USB:
                                                                            * decision 48) */
        !asked(ASK_SAVE, pj.sel, pj.ask, pj.ask_sel, pj.ask_until)) {
        pj.ask = ASK_SAVE;
        pj.ask_sel = pj.sel;
        pj.ask_until = plat_ms() + 4000u;
        slot_text(pj.sel, t);
        app_say("OVERWRITE?", "SAVE AGAIN");
        return;
    }
    pj.ask = ASK_NONE;
    pend_save(PEND_SLOT, pj.sel);
}

static void save_release(void)
{
    static const char *const V[NVOICES] = {"V1", "V2", "V3", "V4"};
    char t[24];
    sv.held = 0;
    if (sv.copy_to >= 0) {                       /* the voice copy */
        if ((uint32_t)sv.copy_to != set.voice) {
            locks_lift();                       /* (the scene's locks stay on over the copy) */
            voice_copy(&prj, set.voice, (uint32_t)sv.copy_to);
            voice_lanes_copy(scn, scenes_live(), set.voice, (uint32_t)sv.copy_to);   /* (decision 53) */
            locks_put();
            set_dirty = 1;
            t[0] = 0;
            text_cat(t, "TO ");
            text_cat(t, V[sv.copy_to]);
            app_say(set.voice == 0 ? "COPIED V1" : set.voice == 1 ? "COPIED V2" : set.voice == 2 ? "COPIED V3" :
                    "COPIED V4", t);
        }
        sv.copy_to = -1;
        return;
    }
    if (sv.used)
        return;
    if (plat_ms() - sv.at < QUICK_MS) {
        save_tap();
    } else if (set.proj < NPROJ && proj_usb && (slot_used >> set.proj & 1u)) {   /* its slot changed over USB: asked
                                                                                  * first, on PROJECT (decision 48) */
        project_open();
        pj.ask = ASK_SAVE;
        pj.ask_sel = pj.sel;
        pj.ask_until = plat_ms() + 4000u;
        app_say("OVERWRITE?", "SAVE AGAIN");
    } else if (set.proj < NPROJ) {               /* quick save */
        pend_save(PEND_SLOT, set.proj);
    } else {
        project_open();
        app_say("PICK A SLOT", "THEN SAVE");
    }
}

static int save_algo(int32_t e)                  /* ALGORITHM while SAVE is held on EDIT or ENV: the voice copy's
                                                  * target */
{
    static const char *const V[NVOICES] = {"TO V1", "TO V2", "TO V3", "TO V4"};
    if (!sv.held || !voice_group())
        return 0;
    sv.used = 1;
    if (sv.copy_to < 0)
        sv.copy_to = (int8_t)set.voice;
    sv.copy_to = (int8_t)clamp(sv.copy_to + e, 0, NVOICES - 1);
    app_say((uint32_t)sv.copy_to == set.voice ? "COPY: SAME VOICE" : "RELEASE: COPY", V[sv.copy_to]);
    return 1;
}

static int save_black(int b)                     /* a black key while SAVE is held: the selected lane into lane b */
{
    char t[24], u[24];
    if (!sv.held || b < 0 || b >= (int)NLANES)
        return 0;
    sv.used = 1;
    if ((uint32_t)b == set.lane) {
        app_say("COPY", "SAME LANE");
        return 1;
    }
    lane_copy(&lanes[b], &lanes[set.lane]);
    set_dirty = 1;
    t[0] = u[0] = 0;
    text_cat(t, "COPIED ");
    text_cat(t, LANE_TAG[set.lane]);
    text_cat(u, "TO ");
    text_cat(u, LANE_TAG[b]);
    app_say(t, u);
    return 1;
}

static int save_white(int w)                     /* a scene's white key (5..16) while SAVE is held on a HOME page: the
                                                  * playing scene (its lanes and locks) into that scene (decision 46) */
{
    char t[24] = "COPIED SCENE ", u[24] = "TO SCENE ", d[4];
    uint32_t to = (uint32_t)(w - (int)SCENE_KEY0), f;
    if (!sv.held || w < (int)SCENE_KEY0 || to >= NSCENES)
        return 0;
    sv.used = 1;
    if (to == scene_play) {
        app_say("COPY", "SAME SCENE");
        return 1;
    }
    f = plat_lock();
    scene_copy(scn, scene_play, to);
    plat_unlock(f);
    set_dirty = 1;
    scene_text(scene_play, d);
    text_cat(t, d);
    scene_text(to, d);
    text_cat(u, d);
    app_say(t, u);
    return 1;
}

/* ---------------------------------------------------------------- PROJECT --- */
static void project_land(void)                   /* the project opened (pbuf; pjsw.sel, .from) takes over */
{
    char n[NAME_LEN + 1];
    uint32_t sel = pjsw.sel;
    proj_take(pjsw.from == FROM_FLASH ? sel : PROJ_NONE);   /* (an example: the slot's, nothing saved yet, so its
                                                             * first save writes it whole) */
    set.proj = (uint8_t)(sel < NPROJ ? sel : PROJ_NONE);
    if (clk.running)                             /* (the next start loads it: saved once the clock stops, so loading
                                                  * while playing never writes the flash meanwhile, decision 21) */
        land_save = 1;
    else
        settings_save();
    name_text(prj.name, n);
    app_say("LOADED", n);
    ui.redraw = 1;
}

static void project_poll(void)                   /* each frame: a project asked for while playing, every lane switched
                                                  * to it (or the clock stopped): it takes over (decision 40); one that
                                                  * did while playing: the settings saved once stopped */
{
    if (pjsw.on && (pjsw.lmask == PJSW_ALL || !clk.running))
        project_land();
    if (land_save && !clk.running) {
        land_save = 0;
        settings_save();
    }
}

static void project_load(void)                   /* OCT+: the selected entry, at once, or asked for while playing as
                                                  * SWITCH says (decision 40) */
{
    char n[NAME_LEN + 1];
    int from = 0;
    if (pj.sel < NPROJ && !(slot_used >> pj.sel & 1u)) {
        app_say("EMPTY SLOT", "");
        return;
    }
    if (set_dirty && !asked(ASK_LOAD, pj.sel, pj.ask, pj.ask_sel, pj.ask_until)) {
        pj.ask = ASK_LOAD;
        pj.ask_sel = pj.sel;
        pj.ask_until = plat_ms() + 4000u;
        app_say("UNSAVED CHANGES", "OCT+ AGAIN");
        return;
    }
    pj.ask = ASK_NONE;
    if (proj_unask())                            /* (another asked for: this one instead; one switching to already, a
                                                  * lane with OFFSET behind: it lands first) */
        project_land();
    if (pj.sel < NPROJ) {
        if (!(from = open_slot(pj.sel))) {
            app_say("SLOT", "DAMAGED");
            return;
        }
    } else if (pj.sel == E_INIT) {
        open_init();
    } else {
        open_demo();
    }
    scene_fetch(pbuf.scene, &sbuf);              /* (the scene it starts on: asked for while playing, the lanes switch
                                                  * to it there) */
    pjsw.sel = (uint8_t)pj.sel;
    pjsw.from = (uint8_t)from;
    if (!proj_ask()) {
        project_land();
        return;
    }
    name_text(pbuf.name, n);
    app_say(n, SW_WHEN[pjsw.mode]);
    ui.redraw = 1;
}

static int project_oct(uint32_t k)               /* OCT+ / OCT- on PROJECT or the presets sheet: 1 taken */
{
    if (set.group == GRP_PROJ) {
        if (k == B_OCTUP)
            project_load();
        else
            set.group = pj.back == GRP_PROJ ? GRP_EDIT : pj.back;
        return 1;
    }
    if (vp.on && voice_group()) {
        if (k == B_OCTDN) {
            vp.on = 0;
        } else {
            vpreset_t init;
            const vpreset_t *p = vp.sel ? preset(vp.sel - 1u) : &init;
            char n[NAME_LEN + 1];
            if (!vp.sel)
                preset_init(&init);
            if (!p->used) {
                app_say("EMPTY PRESET", "");
                return 1;
            }
            locks_lift();                        /* (the scene's locks stay on over the voice's new sound) */
            preset_give(p, &prj, set.voice, vp.patch);
            if (vp.patch)                        /* (its B lane's ROLE and FOLLOW A with the rows: decision 53) */
                preset_lane_give(p, scn, scenes_live(), set.voice);
            locks_put();
            set_dirty = 1;
            name_text(p->name, n);
            app_say(vp.patch ? "LOADED + PATCH" : "LOADED", n[0] ? n : "-");
        }
        return 1;
    }
    return 0;
}

static void project_turn(uint32_t enc, int32_t e)
{
    if (enc == EN_SELECT || enc == EN_PRESET || enc == EN_K1) {
        pj.sel = (uint8_t)clamp((int32_t)pj.sel + e, 0, NENTRY - 1);
        pj.ask = ASK_NONE;
    } else if (enc == EN_K2) {
        pj.cur = (uint8_t)clamp((int32_t)pj.cur + e, 0, NAME_LEN - 1);
    } else if (enc == EN_K3) {
        if (name_step(prj.name, pj.cur, e))
            set_dirty = 1;
    }
}

/* ---------------------------------------------------------- VOICE PRESETS --- */
static int presets_close(void)                   /* EDIT or ENV while the sheet is open: 1 closed */
{
    if (!vp.on)
        return 0;
    vp.on = 0;
    return 1;
}

static int presets_turn(uint32_t enc, int32_t e) /* on EDIT or ENV: PRESETS opens the sheet; while it is open, its
                                                  * knobs */
{
    if (!voice_group()) {
        vp.on = 0;
        return 0;
    }
    if (!vp.on) {
        if (enc != EN_PRESET)
            return 0;
        vp.on = 1;
        vp.ask = ASK_NONE;
        return 1;
    }
    if (enc == EN_SELECT) {                      /* the pages: the sheet closes */
        vp.on = 0;
        return 0;
    }
    if (enc == EN_PRESET || enc == EN_K1) {
        vp.sel = (uint8_t)clamp((int32_t)vp.sel + e, 0, NPRESETS);
        vp.ask = ASK_NONE;
    } else if (enc == EN_K2) {
        vp.cur = (uint8_t)clamp((int32_t)vp.cur + e, 0, NAME_LEN - 1);
    } else if (enc == EN_K3) {
        if (name_step(prj.vname[set.voice], vp.cur, e))
            set_dirty = 1;
    } else if (enc == EN_K4) {
        vp.patch = e > 0;
    }
    return 1;
}

/* ------------------------------------------------------------------- draw --- */
static void draw_name(int32_t x, int32_t y, const char *name, uint32_t cur, uint16_t c)   /* with its cursor */
{
    char t[NAME_LEN + 1];
    uint32_t i;
    int32_t cx, w;
    for (i = 0; i < NAME_LEN; i++)
        t[i] = name[i];
    t[NAME_LEN] = 0;
    cv_text(x, y, &FONT_B, t, c);
    t[cur] = 0;
    cx = x + text_w(&FONT_B, t);
    t[0] = name[cur] == ' ' ? 'M' : name[cur];
    t[1] = 0;
    w = text_w(&FONT_B, t);
    if ((plat_ms() / 400u) % 2u == 0u)
        cv_rect(cx, y + 19, w, 2, C_WHITE);
}

static void entry_line(uint32_t e, int32_t y, int lit)
{
    char t[24], n[NAME_LEN + 1];
    if (lit)
        cv_rect(0, y - 1, 240, 16, C_LINE);
    if (e < NPROJ) {
        t[0] = (char)('1' + e);
        t[1] = 0;
        cv_text(8, y, &FONT_XS, t, C_GRAY);
        if (slot_used >> e & 1u) {
            name_text(slot_name[e], n);
            cv_text(28, y, &FONT_XS, n[0] ? n : "-", lit ? C_WHITE : C_GRAY);
        } else {
            cv_text(28, y, &FONT_XS, "(EMPTY)", C_DIM);
        }
        if (e == set.proj)
            cv_text(200, y, &FONT_XS, "<", C_HI);
    } else {
        cv_text(28, y, &FONT_XS, e == E_INIT ? "INIT: A NEW PROJECT" : "DEMO", lit ? C_WHITE : C_GRAY);
    }
}

static void draw_project(void)
{
    static const char *const TAB[1] = {"PROJECT"};
    char t[8];
    uint32_t i;
    t[0] = set.proj < NPROJ ? (char)('1' + set.proj) : '-';
    t[1] = 0;
    draw_top(t, C_HI, TAB, 1, 0);
    cv_begin(240, 116, C_BLACK);
    draw_name(8, 6, prj.name, pj.cur, C_WHITE);
    if (set_dirty)
        cv_text(200, 8, &FONT_XS, "*", C_HI);
    {                                            /* the store's room (decision 46): the new objects it takes, a
                                                  * rewrite's spare sector aside (none counted, the simulator: none) */
        int r = store_room();
        char rt[24] = "ROOM: ", n[12];
        if (r >= 0) {
            fixed_text(r - 1, 0, 0, n);
            text_cat(rt, n);
            text_cat(rt, r == 2 ? " SCENE" : " SCENES");
            if (r <= 1)
                rt[0] = 0, text_cat(rt, "STORE FULL");
            cv_text(236 - text_w(&FONT_T, rt), 26, &FONT_T, rt, r <= 1 ? C_HI : C_DIM);
        }
    }
    for (i = 0; i < 5u; i++)                    /* (16 px a row, across the two canvases) */
        entry_line(i, 36 + (int32_t)i * 16, i == pj.sel);
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    for (i = 5; i < NENTRY; i++)
        entry_line(i, (int32_t)(i - 5u) * 16, i == pj.sel);
    cv_text(6, 86, &FONT_T, "SAVE: SAVE HERE  OCT+: LOAD  OCT-: BACK", C_DIM);
    cv_blit(0, 138);
}

static void draw_presets(void)
{
    static const char *const TAG[NVOICES] = {"V1", "V2", "V3", "V4"};
    static const char *const TAB[1] = {"VOICE PRESETS"};
    uint16_t c = VOICE_RGB[set.voice];
    char t[24], n[NAME_LEN + 1];
    int32_t first = clamp((int32_t)vp.sel - 3, 0, (int32_t)NPRESETS + 1 - 9), i;
    draw_top(TAG[set.voice], c, TAB, 1, 0);
    cv_begin(240, 116, C_BLACK);
    draw_name(8, 6, prj.vname[set.voice], vp.cur, c);
    cv_text(170, 10, &FONT_T, vp.patch ? "PATCH ON" : "PATCH OFF", vp.patch ? C_HI : C_DIM);
    for (i = first; i < first + 9; i++) {
        int32_t y = 36 + (i - first) * 16;
        if (i - first == 5) {                    /* (the second canvas) */
            cv_blit(0, 22);
            cv_begin(240, 102, C_BLACK);
        }
        if (i - first >= 5)
            y = (i - first - 5) * 16;
        if (i == (int32_t)vp.sel)
            cv_rect(0, y - 1, 240, 16, C_LINE);
        if (i == 0) {
            cv_text(28, y, &FONT_XS, "INIT", i == (int32_t)vp.sel ? C_WHITE : C_GRAY);
            continue;
        }
        t[0] = 0;
        fixed_text(i, 0, 0, t);
        cv_text(8, y, &FONT_XS, t, C_GRAY);
        if (preset((uint32_t)i - 1u)->used) {
            name_text(preset((uint32_t)i - 1u)->name, n);
            cv_text(36, y, &FONT_XS, n[0] ? n : "-", i == (int32_t)vp.sel ? C_WHITE : C_GRAY);
        } else {
            cv_text(36, y, &FONT_XS, "(EMPTY)", C_DIM);
        }
    }
    cv_text(6, 70, &FONT_T, "OCT+: LOAD  SAVE: STORE  K4: PATCH", C_DIM);
    cv_text(6, 86, &FONT_T, "K2/K3: THE VOICE'S NAME  OCT-: CLOSE", C_DIM);
    cv_blit(0, 138);
}
