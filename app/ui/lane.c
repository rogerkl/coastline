/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* LANE (ARP; ARP again or SELECT: the next page), the selected lane's settings (DESIGN.md section 6):
 *   TIME:  K1 LENGTH (1..64), K2 FIRST step, K3 DIVISION (x4 .. /16), K4 DIRECTION.
 *   PITCH: K1 SCALE (GLOBAL follows SCL's), K2 ROOT, K3 TRANSPOSE (+-24), K4 OCTAVE (+-3).
 *   MORE:  K1 SWING (50..75 %); B lanes: K2 ROLE (TRIG, OSC, FREE), K3 FOLLOW A (OSC role); K4 OFFSET (every step
 *          later by a note value shorter than a step: DIVISION shortens it when the step gets shorter).
 * ARP held + a white key: the lane ends at that step; + a black key: the lane; + OCT+: DUPLICATE (the steps played
 * copied after themselves, the length doubled). Part of app.c (the unity build). */

#define LANE_PAGES 3u
enum { LP_TIME, LP_PITCH, LP_MORE };
static const char *const LANE_TABS[LANE_PAGES] = {"TIME", "PITCH", "MORE"};

static int lane_dup(void)                        /* ARP held + OCT+: DUPLICATE the selected lane */
{
    char t[24], u[8];
    t[0] = 0;
    text_cat(t, LANE_TAG[set.lane]);
    if (!lane_duplicate(&lanes[set.lane])) {
        text_cat(t, ": 64 STEPS AT MOST");
        app_say("TOO LONG", t);
        return 1;
    }
    text_cat(t, ": ");
    fixed_text(lanes[set.lane].length, 0, 0, u);
    text_cat(t, u);
    text_cat(t, " STEPS");
    app_say("DUPLICATED", t);
    set_dirty = 1;
    return 1;
}

static void lane_button(void)                    /* ARP: the lane's settings; again, the next page */
{
    if (set.group != GRP_LANE)
        set.group = GRP_LANE;
    else
        set.lane_page = (uint8_t)((set.lane_page + 1u) % LANE_PAGES);
}

static void lane_turn(uint32_t enc, int32_t e)
{
    lane_t *l = &lanes[set.lane];
    uint32_t k = enc - EN_K1;
    if (enc == EN_SELECT) {
        set.lane_page = (uint8_t)clamp((int32_t)set.lane_page + e, 0, LANE_PAGES - 1);
        return;
    }
    if (enc < EN_K1)
        return;
    switch (set.lane_page) {
    case LP_TIME:
        if (k == 0)
            l->length = (uint8_t)clamp(l->length + accel(e), 1, LANE_STEPS);
        else if (k == 1)
            l->first = (uint8_t)clamp(l->first + accel(e), 0, LANE_STEPS - 1);
        else if (k == 2) {
            l->div = (uint8_t)clamp(l->div + e, 0, DIV_N - 1);
            if (l->offset > lane_offset_max(l->div))   /* (a shorter step: OFFSET shorter too) */
                l->offset = (uint8_t)lane_offset_max(l->div);
        }
        else
            l->dir = (uint8_t)clamp(l->dir + e, 0, DIR_N - 1);
        break;
    case LP_PITCH:
        if (k == 0)
            l->scale = (uint8_t)clamp(l->scale + e, 0, SC_N);
        else if (k == 1)
            l->root = (uint8_t)(((int32_t)l->root + e % 12 + 12) % 12);
        else if (k == 2)
            l->transpose = (int8_t)clamp(l->transpose + e, -24, 24);
        else
            l->octave = (int8_t)clamp(l->octave + e, -3, 3);
        break;
    default:
        if (k == 0)
            l->swing = (uint8_t)clamp(l->swing + e, 50, 75);
        else if (k == 1 && lane_is_b(set.lane))
            l->role = (uint8_t)clamp(l->role + e, 0, ROLE_N - 1);
        else if (k == 2 && lane_is_b(set.lane) && l->role == ROLE_OSC)
            l->follow = e > 0;
        else if (k == 3)
            l->offset = (uint8_t)clamp(l->offset + e, 0, (int32_t)lane_offset_max(l->div));
        else
            return;
        break;
    }
    set_dirty = 1;
}

/* ------------------------------------------------------------------- draw --- */
static void lane_knob(uint32_t i, const char *name, const char *value, float f, int bipolar)
{
    draw_knob(30 + 60 * (int32_t)i, 28, f, bipolar, lane_rgb(set.lane), name, value);
}

static void draw_lane(void)
{
    const lane_t *l = &lanes[set.lane];
    char t[48];                                  /* (t: "GLOBAL SCALE: C# HARMONIC MINOR") */
    int32_t i, w;
    draw_top(LANE_TAG[set.lane], lane_rgb(set.lane), LANE_TABS, LANE_PAGES, set.lane_page);
    cv_begin(240, 116, C_BLACK);                 /* the lane's steps in a strip, its range lit */
    w = 3;
    for (i = 0; i < (int32_t)LANE_STEPS; i++) {
        int32_t in = (((uint32_t)i + LANE_STEPS - l->first) % LANE_STEPS) < l->length;
        int32_t x = 8 + i * w + (i / 16) * 4, g = (l->step[i].flags & STEP_GATE) != 0;
        cv_rect(x, 30, w - 1, 20, in ? (g ? lane_rgb(set.lane) : C_LINE) : (g ? C_DIM : C_BLACK));
        if (lane_now(l, &lrun[set.lane]) == i)
            cv_rect(x, 52, w - 1, 3, C_WHITE);
    }
    t[0] = 0;
    text_cat(t, "STEPS ");
    fixed_text(l->first + 1, 0, 0, t + 6);
    text_cat(t, "-");
    {
        char u[8];
        fixed_text((l->first + l->length - 1) % (int32_t)LANE_STEPS + 1, 0, 0, u);
        text_cat(t, u);
    }
    cv_text(6, 4, &FONT_XS, t, C_GRAY);
    if (set.lane_page == LP_PITCH) {             /* the global scale (SCL held: K1, K2), lit when this lane follows it */
        t[0] = 0;
        text_cat(t, "GLOBAL SCALE: ");
        text_cat(t, note_name(prj.groot));
        text_cat(t, " ");
        text_cat(t, scale_name(prj.gscale));
        cv_text(6, 68, &FONT_XS, t, l->scale == SCALE_GLOBAL ? C_WHITE : C_GRAY);
        cv_text(6, 86, &FONT_T, "SCL HELD + K1 / K2: THE GLOBAL SCALE / ROOT", C_DIM);
    } else {
        cv_text(6, 70, &FONT_T, "BLACK KEYS: LANE   ARP + WHITE KEY: LAST STEP", C_DIM);
        cv_text(6, 84, &FONT_T, "ARP + OCT+: DUPLICATE THE STEPS PLAYED", C_DIM);
    }
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    switch (set.lane_page) {
    case LP_TIME:
        fixed_text(l->length, 0, 0, t);
        lane_knob(0, "LENGTH", t, (float)(l->length - 1) / 63.0f, 0);
        fixed_text(l->first + 1, 0, 0, t);
        lane_knob(1, "FIRST", t, (float)l->first / 63.0f, 0);
        lane_knob(2, "DIVISION", lane_div_name(l->div), (float)l->div / (float)(DIV_N - 1), 0);
        lane_knob(3, "DIRECTION", lane_dir_name(l->dir), (float)l->dir / (float)(DIR_N - 1), 0);
        break;
    case LP_PITCH:
        lane_knob(0, "SCALE", l->scale == SCALE_GLOBAL ? "GLOBAL" : scale_name(l->scale - 1), (float)l->scale / (float)SC_N, 0);
        lane_knob(1, "ROOT", l->scale == SCALE_GLOBAL ? note_name(prj.groot) : note_name(l->root), (float)l->root / 11.0f, 0);
        fixed_text(l->transpose, 0, 1, t);
        lane_knob(2, "TRANSPOSE", t, ((float)l->transpose + 24.0f) / 48.0f, 1);
        fixed_text(l->octave, 0, 1, t);
        lane_knob(3, "OCTAVE", t, ((float)l->octave + 3.0f) / 6.0f, 1);
        break;
    default:
        fixed_text(l->swing, 0, 0, t);
        text_cat(t, "%");
        lane_knob(0, "SWING", t, (float)(l->swing - 50) / 25.0f, 0);
        if (lane_is_b(set.lane)) {
            lane_knob(1, "ROLE", lane_role_name(l->role), (float)l->role / (float)(ROLE_N - 1), 0);
            if (l->role == ROLE_OSC)
                lane_knob(2, "FOLLOW A", l->follow ? "ON" : "OFF", l->follow ? 1.0f : 0.0f, 0);
        }
        lane_knob(3, "OFFSET", lane_offset_name(l->offset),
                  lane_offset_max(l->div) ? (float)l->offset / (float)lane_offset_max(l->div) : 0.0f, 0);
        break;
    }
    cv_blit(0, 138);
}
