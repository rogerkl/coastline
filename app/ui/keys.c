/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The keys, SCL and REC (DESIGN.md section 6, decision 12).
 *   On SEQ the white keys are steps, on LANES mutes; black keys 1..8 pick the lane there (and with SEQ, ARP or SCL held
 *   anywhere); ARP held + a white key ends the lane at that step. SEQ and ARP turn their pages on release, unless a key
 *   was used while they were held. On the HOME pages white keys 1..4 turn the voices on and off and 5..16 pick the
 *   scenes (SAVE held: a scene copy, ui/project.c; ui/macro.c; decision 46), unless keyboard mode is on. Everywhere
 *   else, and on SEQ and LANES with keyboard mode on, the keys play the selected lane: a held key takes over its CV
 *   and gate. The voice's other lane follows the key unless it plays its own steps (ov_follow: its note and gate; with
 *   B in OSC FOLLOW A the key's note is A's and B takes only its gate; the render decides, decisions 49, 52).
 *   OCT-/OCT+ shift them.
 *   SCL: a tap turns keyboard mode on or off; held, K1 sets the global scale and K2 its root, and on SLOPE in LOCK the
 *   keys set the interval (ui/edit.c slope_key: C4 0, C5 +12; decision 38), black keys 1..8 then no lane.
 *   REC: armed (lit), notes played (keys into the selected lane, or MIDI on a lane's channel: the voice's for its A
 *   lane, the next for its B lane) are written into the lane:
 *   while playing on the nearest step with the gate as long as held (to 5 %); stopped, at the cursor, which then moves
 *   on (PRESETS moves it: a rest).
 * Part of app.c (the unity build). */

static const uint8_t WHITE_K[16] = PLAT_WHITE_KEYS, BLACK_K[11] = PLAT_BLACK_KEYS;

static struct {
    int32_t note[NKEYS];                 /* the note each held key plays (-1: none) */
    uint8_t lane_of[NKEYS];              /* the lane it plays */
    uint32_t at[NKEYS];                  /* when it went down (ms) */
    uint8_t rec;                         /* REC armed */
    uint8_t scl_turned;                  /* SCL held and a knob turned: no keyboard toggle on release */
    uint8_t mod_used;                    /* bit 0 SEQ, bit 1 ARP held and a key used with it: no page on release */
    int16_t rec_step[NLANES];            /* live record: the step a held note went into (-1 none) */
    uint32_t rec_at[NLANES];             /* and when (ms) */
} kb = {.note = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                 -1, -1},
        .rec_step = {-1, -1, -1, -1, -1, -1, -1, -1}};

static int white_of(uint32_t k)
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        if (WHITE_K[i] == k)
            return (int)i;
    return -1;
}
static int black_of(uint32_t k)
{
    uint32_t i;
    for (i = 0; i < 11u; i++)
        if (BLACK_K[i] == k)
            return (int)i;
    return -1;
}

static int rec_on(void) { return kb.rec; }
static int home_key_down(uint32_t k, int w, uint32_t btn);   /* (ui/macro.c: the HOME pages' keys) */
static void home_key_up(uint32_t k);

/* ------------------------------------------------------------------ record --- */
static int rec_nearest(uint32_t l)               /* live: the step playing, or the next one past its middle */
{
    const lane_t *ln = &lanes[l];
    const lane_run_t *r = &lrun[l];
    int idx = lane_now(ln, r);
    float within;
    if (idx < 0 || !r->st)
        return ln->first;
    within = ((float)(int32_t)(clk.tick - r->step_tick - lane_offset_ticks(ln)) + clk.frac) / (float)r->st;   /* (the
                                                                                         * step began OFFSET later) */
    if (within > 0.5f && ln->dir == DIR_FWD)
        idx = (int)((ln->first + (uint32_t)((r->k + 1) % ln->length)) % LANE_STEPS);
    return idx;
}

static void rec_down(uint32_t l, int32_t note)
{
    lane_t *ln = &lanes[l];
    step_t *s;
    int idx;
    if (!kb.rec)
        return;
    if (clk.running) {
        idx = rec_nearest(l);
        kb.rec_step[l] = (int16_t)idx;
        kb.rec_at[l] = plat_ms();
    } else {                                     /* step record: at the cursor, then on */
        if (l != set.lane)
            return;
        idx = (int)((ln->first + (uint32_t)sq.cursor) % LANE_STEPS);
        sq.cursor = (sq.cursor + 1) % ln->length;
    }
    s = &ln->step[idx];
    s->note = (uint8_t)clamp(note, 0, 127);
    s->flags = STEP_GATE;
    s->prob = 100;
    s->ratchet = 1;
    set_dirty = 1;
}

static void rec_up(uint32_t l)                   /* live: the gate as long as the note was held */
{
    int idx = kb.rec_step[l];
    if (!kb.rec || idx < 0)
        return;
    if (clk.running) {
        const lane_t *ln = &lanes[l];
        float step_ms = (float)lane_step_ticks(ln->div) * 60000.0f / ((float)PPQN * clk_bpm_now(&clk));
        int32_t len = roundi((float)(plat_ms() - kb.rec_at[l]) / step_ms * 20.0f) * 5;
        lanes[l].step[idx].len = (uint8_t)clamp(len, 5, 100);
    }
    kb.rec_step[l] = -1;
}

static void rec_poll(void)                       /* MIDI notes the render played, to record */
{
    while (mrec_r != mrec_w) {
        midi_rec_t m = mrec[mrec_r % 16u];
        mrec_r++;
        if (m.on)
            rec_down(m.lane, m.note);
        else
            rec_up(m.lane);
    }
}

static void rec_button(void)
{
    kb.rec = (uint8_t)!kb.rec;
    sq.cursor = 0;
    app_say("REC", !kb.rec ? "OFF" : clk.running ? "LIVE" : "STEP");
}

/* --------------------------------------------------------------------- SCL --- */
static void scl_press(void) { kb.scl_turned = 0; }

static void scl_release(void)
{
    if (kb.scl_turned)
        return;
    set.keyboard = (uint8_t)!set.keyboard;
    unit_dirty = 1;
    app_say("KEYBOARD", set.keyboard ? "ON" : "OFF");
}

static void scl_turn(uint32_t enc, int32_t e)    /* SCL held: the global scale and root */
{
    char t[24];
    if (enc == EN_K1)
        prj.gscale = (uint8_t)clamp((int32_t)prj.gscale + e, 0, SC_N - 1);
    else if (enc == EN_K2)
        prj.groot = (uint8_t)(((int32_t)prj.groot + e % 12 + 12) % 12);
    else
        return;
    kb.scl_turned = 1;
    set_dirty = 1;
    t[0] = 0;
    text_cat(t, note_name(prj.groot));
    text_cat(t, " ");
    text_cat(t, scale_name(prj.gscale));
    app_say("SCALE", t);
}

/* -------------------------------------------------------------------- keys --- */
static void release_keys(void)                   /* every held key's note off (the lane or the octave changed) */
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        if (kb.note[k] >= 0) {
            if (ov_note[kb.lane_of[k]] == kb.note[k])
                ov_note[kb.lane_of[k]] = -1;
            if (ov_follow[kb.lane_of[k] ^ 1u] == kb.note[k])
                ov_follow[kb.lane_of[k] ^ 1u] = -1;
            kb.note[k] = -1;
        }
}

static void keys_octave(uint32_t b)              /* OCT-/OCT+ (on release): the keys' octave */
{
    if (b == B_OCTDN || b == B_OCTUP) {
        int32_t o = clamp(set.octave + (b == B_OCTUP ? 1 : -1), -2, 2);
        char t[8];
        release_keys();
        set.octave = (int8_t)o;
        unit_dirty = 1;
        fixed_text(o, 0, 1, t);
        app_say("OCTAVE", t);
    }
}


static void keys_input(uint32_t btn, uint32_t keys)
{
    uint32_t k, mods = (1u << B_SEQ) | (1u << B_ARP) | (1u << B_SEL);
    int steps = set.group == GRP_SEQ && set.seq_page == 0u && !set.keyboard;
    int mutes = set.group == GRP_SEQ && set.seq_page == 1u && !set.keyboard;
    int home = set.group == GRP_HOME && !set.keyboard;
    int direct = (set.group == GRP_SEQ || set.group == GRP_LANE) && !set.keyboard;   /* SEQ, LANES, LANE: a black key
                                                                                      * picks a lane by itself */
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        int w = white_of(k), b = black_of(k);
        if ((keys & bit) && !(ui.keys & bit)) {  /* down */
            ui.redraw = 1;
            kb.mod_used |= (uint8_t)(((btn >> B_SEQ) & 1u) | ((btn >> B_ARP) & 1u) << 1);
            if (b >= 0 && ((btn >> B_SAVE) & 1u) && save_black(b)) {   /* SAVE held: a lane copy (ui/project.c) */
                ;
            } else if (slope_keys(btn)) {        /* SCL held on SLOPE in LOCK: the interval (ui/edit.c) */
                slope_key(53 + (int32_t)k + 12 * set.octave);
                kb.scl_turned = 1;               /* (no keyboard toggle on SCL's release) */
            } else if (home && w >= 0 && ((btn >> B_SAVE) & 1u) && save_white(w)) {   /* a scene copy */
                ;
            } else if (home) {                   /* HOME pages: mutes, and the macro slots (ui/macro.c) */
                home_key_down(k, w, btn);
            } else if (((btn >> B_ARP) & 1u) && w >= 0) {   /* ARP + white key: the lane ends there */
                char t[8];
                lanes[set.lane].length = (uint8_t)(set.step_page * 16u + (uint32_t)w + 1u);
                set_dirty = 1;
                fixed_text(lanes[set.lane].length, 0, 0, t);
                app_say("LENGTH", t);
            } else if (b >= 0 && b < (int)NLANES && direct && !(btn & mods) &&
                       (uint32_t)b == set.lane) {   /* the selected lane's key again: solo its voice */
                static const char *const V[NVOICES] = {"V1", "V2", "V3", "V4"};
                uint8_t v = (uint8_t)(b / 2 + 1);
                solo = solo == v ? 0u : v;
                app_say("SOLO", solo ? V[v - 1u] : "OFF");
            } else if (b >= 0 && b < (int)NLANES && ((btn & mods) || direct)) {
                select_lane((uint32_t)b);
            } else if (steps && w >= 0) {
                seq_step_down((uint32_t)w);
            } else if (mutes && w >= 0 && w < (int)NLANES) {
                lane_mute((uint32_t)w, !lanes[w].mute);
            } else if (!steps && !mutes && !home) {   /* a note on the selected lane */
                int32_t note = 53 + (int32_t)k + 12 * set.octave;
                kb.note[k] = note;
                kb.lane_of[k] = set.lane;
                kb.at[k] = plat_ms();
                ov_follow[set.lane ^ 1u] = note;   /* (the voice's other lane, decision 49; first, so the render
                                                    * never sees a key on a FOLLOW A lane B without it: decision 52) */
                ov_note[set.lane] = note;
                rec_down(set.lane, note);
            }
        } else if (!(keys & bit) && (ui.keys & bit)) {   /* up */
            ui.redraw = 1;
            home_key_up(k);
            if (w >= 0 && (sq.held >> w & 1u))
                seq_step_up((uint32_t)w);
            if (kb.note[k] >= 0) {
                uint32_t l = kb.lane_of[k];
                if (ov_note[l] == kb.note[k])
                    ov_note[l] = -1;
                if (ov_follow[l ^ 1u] == kb.note[k])
                    ov_follow[l ^ 1u] = -1;
                rec_up(l);
                kb.note[k] = -1;
            }
        }
    }
}

/* the lights: the page's button, PLAY, REC, SCL (keyboard), SAVE when changed; on SEQ the gated steps (the playhead's
 * lit), on LANES the lanes that play; the selected lane's black key */
static uint32_t lights_lit, lights_dim;           /* the keys' lights as last set */

static void keys_lights(uint32_t btn)
{
    uint32_t lit = btn, dim_keys = 0, lit_keys = ui.keys, i;
    lit |= set_dirty || unit_dirty || set.group == GRP_PROJ ? 1u << B_SAVE : 0u;
    lit |= clk.running ? 1u << B_PLAY : 0u;
    lit |= kb.rec ? 1u << B_REC : 0u;
    lit |= set.keyboard ? 1u << B_SEL : 0u;
    lit |= set.group == GRP_GLO ? 1u << B_GLO : set.group == GRP_SEQ ? 1u << B_SEQ : set.group == GRP_LANE ?
           1u << B_ARP : set.group == GRP_PATCH ? 1u << B_LFO : set.group == GRP_HOME ? 1u << B_HOME : set.group == GRP_FX ? 1u << B_FX :
           set.group == GRP_ENV ? 1u << B_ENV : 1u << B_EDIT;
    if (set.group == GRP_SEQ && !set.keyboard) {
        if (set.seq_page == 0u) {
            int now = lane_now(&lanes[set.lane], &lrun[set.lane]);
            for (i = 0; i < 16u; i++) {
                uint32_t idx = (set.step_page * 16u + i) % LANE_STEPS;
                if (lanes[set.lane].step[idx].flags & STEP_GATE)
                    dim_keys |= 1u << WHITE_K[i];
                if ((int)idx == now && clk.running)
                    lit_keys |= 1u << WHITE_K[i];
            }
        } else {
            for (i = 0; i < NLANES; i++)
                if (!lanes[i].mute)
                    dim_keys |= 1u << WHITE_K[i];
        }
    }
    if ((set.group == GRP_SEQ || set.group == GRP_LANE) && !set.keyboard) {   /* the lane picked; the soloed voice's
                                                                              * two lanes blink */
        lit_keys |= 1u << BLACK_K[set.lane];
        if (solo && (plat_ms() / 250u) % 2u == 0u)
            lit_keys ^= (1u << BLACK_K[2u * (solo - 1u)]) | (1u << BLACK_K[2u * (solo - 1u) + 1u]);
    }
    if (slope_keys(btn)) {                       /* SCL held on SLOPE in LOCK: the interval's key */
        int k = slope_key_of(slope_lock_interval(prj.panel[set.voice].f[VP_FALL]));
        if (k >= 0)
            lit_keys |= 1u << k;
    }
    if (set.group == GRP_HOME && !set.keyboard) {   /* the voices playing (1..4); the scenes (5..16, decision 46): the
                                                     * playing one blinks, one asked for lit, the used ones dim */
        for (i = 0; i < NVOICES; i++)
            if (!(prj.vmute >> i & 1u))
                dim_keys |= 1u << WHITE_K[i];
        for (i = 0; i < NSCENES; i++) {
            uint32_t b = 1u << WHITE_K[SCENE_KEY0 + i];
            if (i == scene_play) {
                if ((plat_ms() / 250u) % 2u == 0u)
                    lit_keys |= b;
            } else if (i == scene_q) {
                lit_keys |= b;
            } else if (scenes_used >> i & 1u) {
                dim_keys |= b;
            }
        }
    }
    lights_lit = lit_keys;                       /* (the scripts' expect klit, kdim) */
    lights_dim = dim_keys;
    plat_lights(lit, lit_keys, ~lit & ((1u << NB) - 1u), dim_keys, 1);
}
