/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* MACRO 1..8 (HOME, then SELECT; DESIGN.md section 8, decisions 16-19): four knob slots, each driving up to four
 * targets (macro/macro.h). K1..K4 turn the slots (ABS or REL); the targets of the slot turned last are listed.
 *   On every HOME page the white keys mute (1..8 lanes, in every scene; 9..12 voices) and pick the scenes (13..16:
 *   decision 33); HOME + white key 13..16 is a scene's locks (ui/scene.c).
 *   HOME + white key 1..4, tapped: LEARN on or off for that slot: every parameter then turned (an EDIT knob, a Perform
 *   knob, PATCH's K4 on a cable) becomes a target; HOME comes back here and ends it.
 *   Held: the MACRO EDIT sheet: K1 the target, K2 its MIN, K3 its MAX, K4 its VOICE (1..4, ALL), PRESETS ABS or REL,
 *   OCT- removes the target.
 * Part of app.c (the unity build). */

static struct {
    int8_t slot;                                 /* the slot key held (the sheet), -1 none */
    uint8_t used;                                /* a knob or OCT- while held: not a tap (no learn toggle) */
    uint8_t sel;                                 /* the target the sheet edits */
    uint8_t key;                                 /* the key held */
    uint32_t at;                                 /* since when: released within TAP_MS, a tap */
} sheet = {-1, 0, 0, 0, 0};
#define TAP_MS 400u
static uint8_t last_slot;                        /* the slot turned last: its targets listed */

static mslot_t *page_slot(uint32_t s) { return &mc.p[(set.home_page ? set.home_page - 1u : 0u) % NMPAGES].s[s & 3u]; }

static void learn_param(uint32_t v, int vp, float before, float after)
{
    lock_learn(MT_PARAM, v, vp, 0, before, after);   /* (a scene's LOCK learn, ui/scene.c) */
    if (!learn.on || before == after)
        return;
    if (!macro_learn(&mc.p[learn.page].s[learn.slot], MT_PARAM, (uint8_t)v, (uint8_t)vp, 0, before, after))
        app_say("LEARN", "FULL");
    set_dirty = 1;
}

static void learn_global(uint8_t kind, int idx, float before, float after)   /* an FX or LFO parameter (no voice) */
{
    lock_learn(kind, 0, idx, 0, before, after);
    if (!learn.on || before == after)
        return;
    if (!macro_learn(&mc.p[learn.page].s[learn.slot], kind, 0, (uint8_t)idx, 0, before, after))
        app_say("LEARN", "FULL");
    set_dirty = 1;
}
static void learn_fx(int idx, float before, float after) { learn_global(MT_FX, idx, before, after); }
static void learn_lfo(int idx, float before, float after) { learn_global(MT_LFO, idx, before, after); }
static int is_global(const mtarget_t *t) { return t->kind == MT_FX || t->kind == MT_LFO; }   /* (0..1, no voice) */

static void learn_cable(uint32_t v, int row, int slot, float before, float after)
{
    lock_learn(MT_CABLE, v, row, slot, before, after);
    if (!learn.on || before == after)
        return;
    if (!macro_learn(&mc.p[learn.page].s[learn.slot], MT_CABLE, (uint8_t)v, (uint8_t)row, (uint8_t)slot, before, after))
        app_say("LEARN", "FULL");
    set_dirty = 1;
}

/* ------------------------------------------------------------------- input --- */
static int home_key_down(uint32_t k, int w, uint32_t btn)
{
    if (lock_key_down(k, w, btn))                /* HOME + a scene key: its locks (ui/scene.c) */
        return 1;
    if (((btn >> B_HOME) & 1u) && set.home_page >= 1u && w >= 0 && w < (int)NMSLOTS) {   /* a slot key */
        home_used = 1;
        sheet.slot = (int8_t)w;
        sheet.used = 0;
        sheet.sel = 0;
        sheet.key = (uint8_t)k;
        sheet.at = plat_ms();
        return 1;
    }
    if (w >= 0 && w < (int)NLANES) {             /* mutes: lanes (in every scene), voices */
        lane_mute((uint32_t)w, !lanes[w].mute);
        return 1;
    }
    if (w >= (int)NLANES && w < (int)(NLANES + NVOICES)) {
        prj.vmute ^= (uint8_t)(1u << (w - (int)NLANES));
        set_dirty = 1;
        return 1;
    }
    if (w >= (int)(NLANES + NVOICES) && w < (int)(NLANES + NVOICES + NSCENES)) {   /* the scenes */
        scene_pick((uint32_t)w - NLANES - NVOICES);
        return 1;
    }
    return 0;
}

static void home_key_up(uint32_t k)
{
    if (lock_key_up(k) || sheet.slot < 0 || k != sheet.key)
        return;
    if (!sheet.used && plat_ms() - sheet.at < TAP_MS) {   /* a tap: LEARN on or off (held longer: the sheet only) */
        uint8_t p = (uint8_t)(set.home_page - 1u);
        if (learn.on && learn.page == p && learn.slot == (uint8_t)sheet.slot) {
            learn.on = 0;
            app_say("LEARN", "OFF");
        } else {
            learn.on = 1;
            learn.page = p;
            learn.slot = (uint8_t)sheet.slot;
            lock.on = 0;                         /* (one learn at a time) */
            app_say("LEARN", "TURN KNOBS");
        }
    }
    sheet.slot = -1;
    ui.redraw = 1;
}

static float range_lo(const mtarget_t *t)
{
    return t->kind == MT_CABLE ? -100.0f : is_global(t) ? 0.0f : macro_param_lo(t->idx);
}
static float range_hi(const mtarget_t *t)
{
    return t->kind == MT_CABLE ? 100.0f : is_global(t) ? 1.0f : macro_param_hi(t->idx);
}
static float target_frac(const mtarget_t *t, float x)   /* where in the parameter's whole range (the arcs) */
{
    float a = range_lo(t), b = range_hi(t);
    return b > a ? (x - a) / (b - a) : 0.0f;
}

static int sheet_turn(uint32_t enc, int32_t e)
{
    mslot_t *s;
    mtarget_t *t;
    if (sheet.slot < 0)
        return 0;
    s = page_slot((uint32_t)sheet.slot);
    sheet.used = 1;
    set_dirty = 1;
    if (enc == EN_PRESET) {
        if (e > 0 && s->mode == MM_REL) {        /* ABS starts where the targets are (their mean place) */
            macro_ctx_t c = {prj.panel, &prj.mx, prj.fx, prj.lfo.f};
            s->pos = macro_shown(s, &c);
        }
        s->mode = e > 0 ? MM_ABS : MM_REL;
        return 1;
    }
    if (s->n == 0)
        return 1;
    if (enc == EN_K1) {
        sheet.sel = (uint8_t)clamp((int32_t)sheet.sel + e, 0, (int32_t)s->n - 1);
        return 1;
    }
    t = &s->t[sheet.sel < s->n ? sheet.sel : s->n - 1u];
    if (enc == EN_K2 || enc == EN_K3) {
        float *x = enc == EN_K2 ? &t->lo : &t->hi;
        float step = is_global(t) ? 0.01f : knob_of(t->idx)->step;
        *x = clampf(t->kind == MT_CABLE ? pct_step(*x, accel(e)) : *x + (float)accel(e) * step, range_lo(t), range_hi(t));
    } else if (enc == EN_K4 && !is_global(t)) {   /* (an FX or LFO parameter has no voice) */
        t->voice = (uint8_t)clamp((int32_t)t->voice + e, 0, MV_ALL);
    }
    return 1;
}

static int sheet_remove(void)                    /* OCT- while a slot key is held */
{
    mslot_t *s;
    if (sheet.slot < 0)
        return 0;
    s = page_slot((uint32_t)sheet.slot);
    macro_remove(s, sheet.sel);
    if (sheet.sel > 0 && sheet.sel >= s->n)
        sheet.sel--;
    sheet.used = 1;
    set_dirty = 1;
    return 1;
}

static void home_turn(uint32_t enc, int32_t e)
{
    if (enc == EN_SELECT) {
        set.home_page = (uint8_t)clamp((int32_t)set.home_page + e, 0, HOME_PAGES - 1);
        return;
    }
    if (enc < EN_K1)
        return;
    if (set.home_page == 0u) {
        perform_turn(enc - EN_K1, e);
    } else {
        macro_ctx_t c = {prj.panel, &prj.mx, prj.fx, prj.lfo.f};
        last_slot = (uint8_t)(enc - EN_K1);
        macro_turn(page_slot(last_slot), &c, accel(e));
        set_dirty = 1;
    }
}

/* ------------------------------------------------------------------- draw --- */
static void target_value(const mtarget_t *t, float x, char *out)
{
    if (t->kind == MT_CABLE) {
        amt_text(roundi(x * 10.0f), out);
    } else if (is_global(t)) {
        fixed_text(roundi(x * 100.0f), 0, 0, out);
        text_cat(out, "%");
    } else {
        voice_panel_t tmp = prj.panel[t->voice == MV_ALL ? 0u : t->voice];
        tmp.f[t->idx] = x;
        knob_value(&tmp, knob_of(t->idx), out);
    }
}

static void target_line(const mtarget_t *t, char *out)   /* "V1 BALANCE 20%..70%", "ALL C DYN CV +0.00..+1.00" */
{
    char u[20];
    out[0] = 0;
    if (t->kind == MT_FX) {
        text_cat(out, "FX ");
        text_cat(out, macro_fx_name(t->idx));
        text_cat(out, " ");
    } else if (t->kind == MT_LFO) {
        text_cat(out, macro_lfo_name(t->idx));
        text_cat(out, " ");
    } else if (t->voice == MV_ALL) {
        text_cat(out, "ALL ");
    } else {
        u[0] = 'V';
        u[1] = (char)('1' + t->voice);
        u[2] = ' ';
        u[3] = 0;
        text_cat(out, u);
    }
    if (t->kind == MT_CABLE) {
        text_cat(out, dst_name(t->idx));
        text_cat(out, t->slot ? " B " : " A ");
    } else if (t->kind == MT_PARAM) {
        text_cat(out, macro_param_name(t->idx));
        text_cat(out, " ");
    }
    target_value(t, t->lo, u);
    text_cat(out, u);
    text_cat(out, "..");
    target_value(t, t->hi, u);
    text_cat(out, u);
}

static uint16_t slot_colour(const mslot_t *s)
{
    return s->n && !is_global(&s->t[0]) && s->t[0].voice < MV_ALL ? VOICE_RGB[s->t[0].voice] : C_HI;
}

static void draw_macro(void)
{
    static const char *const MODE[2] = {"REL", "ABS"};
    macro_ctx_t c = {prj.panel, &prj.mx, prj.fx, prj.lfo.f};
    const mslot_t *ls = page_slot(last_slot);
    char t[40], u[24];
    uint32_t i;
    draw_top("M", C_HI, HOME_TABS, HOME_PAGES, set.home_page);
    cv_begin(240, 116, C_BLACK);
    t[0] = 0;
    text_cat(t, "MACRO ");
    fixed_text(set.home_page, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  K");
    fixed_text(last_slot + 1, 0, 0, u);
    text_cat(t, u);
    text_cat(t, " ");
    macro_label(ls, u);
    text_cat(t, u);
    cv_text(6, 2, &FONT_XS, t, C_WHITE);
    for (i = 0; i < ls->n; i++) {
        target_line(&ls->t[i], t);
        cv_text(6, 22 + (int32_t)i * 16, &FONT_XS, t, C_GRAY);
    }
    if (!ls->n) {
        cv_text(6, 26, &FONT_T, "HOME + WHITE KEY 1-4, TAPPED: LEARN", C_GRAY);
        cv_text(6, 40, &FONT_T, "(THEN TURN KNOBS ON EDIT OR PATCH, HOME BACK)", C_DIM);
        cv_text(6, 54, &FONT_T, "HELD: THE SLOT'S TARGETS, RANGES, VOICES", C_GRAY);
    }
    cv_text(6, 84, &FONT_T, "WHITE KEYS 13-16: SCENES", C_DIM);
    draw_scenes(180, 85);
    cv_text(6, 100, &FONT_T, "WHITE KEYS 1-8 LANES, 9-12 VOICES: MUTE", C_DIM);
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    for (i = 0; i < NMSLOTS; i++) {
        const mslot_t *s = page_slot(i);
        int fl = learn.on && learn.page == set.home_page - 1u && learn.slot == i && (plat_ms() / 300u) % 2u == 0u;
        macro_label(s, t);
        u[0] = 0;
        if (s->n) {
            text_cat(u, MODE[s->mode]);
            text_cat(u, " ");
            fixed_text(roundi(macro_shown(s, &c) * 100.0f), 0, 0, u + 4);
            text_cat(u, "%");
        }
        draw_knob(30 + 60 * (int32_t)i, 28, macro_shown(s, &c), 0, fl ? C_WHITE : slot_colour(s), t, u);
    }
    cv_blit(0, 138);
}

static void draw_sheet(void)
{
    static const char *const MODE[2] = {"REL", "ABS"};
    const mslot_t *s = page_slot((uint32_t)sheet.slot);
    const mtarget_t *t = s->n ? &s->t[sheet.sel < s->n ? sheet.sel : 0u] : 0;
    char l[40], u[24];
    uint32_t i;
    draw_top("M", C_HI, HOME_TABS, HOME_PAGES, set.home_page);
    cv_begin(240, 116, C_BLACK);
    l[0] = 0;
    text_cat(l, "MACRO EDIT  K");
    fixed_text(sheet.slot + 1, 0, 0, u);
    text_cat(l, u);
    text_cat(l, "  ");
    text_cat(l, MODE[s->mode]);
    cv_text(6, 2, &FONT_XS, l, C_WHITE);
    for (i = 0; i < s->n; i++) {
        int32_t y = 22 + (int32_t)i * 16;
        if (i == sheet.sel)
            cv_rect(0, y - 1, 240, 16, C_LINE);
        target_line(&s->t[i], l);
        cv_text(6, y, &FONT_XS, l, i == sheet.sel ? C_WHITE : C_GRAY);
    }
    if (!s->n)
        cv_text(6, 26, &FONT_T, "NO TARGETS: RELEASE (A TAP) TO LEARN", C_GRAY);
    cv_text(6, 88, &FONT_T, "PRESETS ABS/REL   OCT- REMOVES THE TARGET", C_DIM);
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    if (t) {
        fixed_text(sheet.sel + 1, 0, 0, l);
        text_cat(l, "/");
        fixed_text(s->n, 0, 0, u);
        text_cat(l, u);
        draw_knob(30, 28, s->n > 1u ? (float)sheet.sel / (float)(s->n - 1u) : 1.0f, 0, C_HI, "TARGET", l);
        target_value(t, t->lo, l);
        draw_knob(90, 28, target_frac(t, t->lo), range_lo(t) < 0.0f, C_HI, "MIN", l);
        target_value(t, t->hi, l);
        draw_knob(150, 28, target_frac(t, t->hi), range_lo(t) < 0.0f, C_HI, "MAX", l);
        l[0] = 0;
        if (is_global(t)) {
            text_cat(l, t->kind == MT_FX ? "FX" : "LFO");
        } else if (t->voice == MV_ALL) {
            text_cat(l, "ALL");
        } else {
            fixed_text(t->voice + 1, 0, 0, l);
        }
        draw_knob(210, 28, (float)t->voice / (float)MV_ALL, 0, t->voice < MV_ALL ? VOICE_RGB[t->voice] : C_HI, "VOICE", l);
    }
    cv_blit(0, 138);
}

static void draw_home(void)
{
    if (lks_held())
        draw_lks();                              /* (the SCENE sheet, ui/scene.c) */
    else if (set.home_page == 0u)
        draw_perform();
    else if (sheet.slot >= 0)
        draw_sheet();
    else
        draw_macro();
}
