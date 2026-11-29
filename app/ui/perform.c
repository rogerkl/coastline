/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* HOME (DESIGN.md section 8): the Perform page, then MACRO 1..8 (ui/macro.c); HOME again or SELECT: the next. HOME acts
 * when released, unless it was held for a key (a macro slot). A learning macro: HOME returns to its page and ends it.
 *   Perform: the selected voice (ALGORITHM), its colour framing the page: K1 BALANCE, K2 DYNAMICS, K3 SLOPE RESPONSE,
 *   K4 CONTOUR RESPONSE as large arcs over its output's scope, and a strip with the eight lanes' playheads. White keys
 *   1..4 turn the voices on and off, 5..16 pick the scenes (on every HOME page; decision 46).
 * Part of app.c (the unity build). */

#define HOME_PAGES (1u + NMPAGES)
static const char *const HOME_TABS[HOME_PAGES] = {"PERFORM", "M1", "M2", "M3", "M4", "M5", "M6", "M7", "M8"};
static uint8_t home_used;                        /* HOME held for a key: no page on release */

static void home_button(void)
{
    if (lock.on) {                               /* a scene's LOCK learn done */
        char t[12] = "LOCK S1";
        t[6] = (char)('1' + lock.scene);
        lock.on = 0;
        set.group = GRP_HOME;
        app_say(t, "DONE");
        return;
    }
    if (learn.on) {                              /* back to the learning slot's page: the learn is done */
        set.group = GRP_HOME;
        set.home_page = (uint8_t)(learn.page + 1u);
        learn.on = 0;
        app_say("LEARN", "DONE");
        return;
    }
    if (set.group != GRP_HOME)
        set.group = GRP_HOME;
    else
        set.home_page = (uint8_t)((set.home_page + 1u) % HOME_PAGES);
}

static const knob_t *perform_knob(uint32_t i)    /* as the EDIT pages have them */
{
    return i == 0 ? &KNOBS[PG_OUT][0] : i == 1 ? &KNOBS[PG_OUT][1] : i == 2 ? &KNOBS[PG_SLOPE][2] : &KNOBS[PG_CONTOUR][3];
}

static void perform_turn(uint32_t i, int32_t e)
{
    const knob_t *k = perform_knob(i);
    float before = prj.panel[set.voice].f[k->idx];
    knob_turn(&prj.panel[set.voice], k, e);
    set_dirty = 1;
    learn_param(set.voice, k->idx, before, prj.panel[set.voice].f[k->idx]);
}

static void draw_perform(void)
{
    static const char *const TAG[NVOICES] = {"V1", "V2", "V3", "V4"};
    const voice_panel_t *p = &prj.panel[set.voice];
    uint16_t c = VOICE_RGB[set.voice], dim = (uint16_t)((c >> 2) & 0x39E7u);
    char t[24];
    uint32_t i;
    draw_top(TAG[set.voice], c, HOME_TABS, HOME_PAGES, 0);
    cv_begin(240, 116, C_BLACK);
    plot_scope(scope_dyn, 10.0f, dim);           /* the output, behind */
    cv_rect(0, 0, 2, 116, c);                    /* the voice's colour frames the page */
    cv_rect(238, 0, 2, 116, c);
    for (i = 0; i < NVOICES; i++) {              /* the voices' mutes */
        int m = prj.vmute >> i & 1u;
        cv_rect(8 + (int32_t)i * 12, 4, 9, 9, m ? C_LINE : VOICE_RGB[i]);
        if (m)
            cv_text(10 + (int32_t)i * 12, 2, &FONT_T, "M", C_WHITE);
    }
    draw_scenes(128, 4);
    for (i = 0; i < 2u; i++) {
        const knob_t *k = perform_knob(i);
        knob_value(p, k, t);
        draw_knob_r(60 + 120 * (int32_t)i, 50, 28, knob_frac(p, k), k->lo < 0.0f, c, k->name, t);
        if (locked(MT_PARAM, set.voice, k->idx, 0))
            lock_mark(60 + 120 * (int32_t)i, 50, 28);
    }
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    cv_rect(0, 0, 2, 102, c);
    cv_rect(238, 0, 2, 102, c);
    cv_rect(0, 100, 240, 2, c);
    for (i = 2; i < 4u; i++) {
        const knob_t *k = perform_knob(i);
        knob_value(p, k, t);
        draw_knob_r(60 + 120 * (int32_t)(i - 2u), 30, 28, knob_frac(p, k), k->lo < 0.0f, c, i == 2 ? "SLOPE RESP" :
                    "CONT RESP", t);
        if (locked(MT_PARAM, set.voice, k->idx, 0))
            lock_mark(60 + 120 * (int32_t)(i - 2u), 30, 28);
    }
    for (i = 0; i < NLANES; i++) {               /* the lanes' playheads: where in their cycles */
        const lane_run_t *r = &lrun[i];
        int32_t x = 6 + (int32_t)i * 29, w = 26, px;
        cv_rect(x, 91, w, 6, lanes[i].mute ? C_LINE : (uint16_t)((lane_rgb(i) >> 1) & 0x7BEFu));
        if (r->k >= 0 && clk.running && !lanes[i].mute) {
            float within = r->st ? ((float)(int32_t)(clk.tick - r->step_tick - lane_offset_ticks(&lanes[i])) + clk.frac) /
                                   (float)r->st : 0.0f;
            px = (int32_t)((float)w * ((float)r->k + clampf(within, 0.0f, 1.0f)) / (float)lanes[i].length);
            cv_rect(x + clamp(px, 0, w - 2), 89, 2, 10, C_WHITE);
        }
    }
    cv_blit(0, 138);
}
