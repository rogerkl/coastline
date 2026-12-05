/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* SEQ and LANES (DESIGN.md section 6; SEQ again toggles them).
 *   SEQ: the selected lane's steps, 16 at a time (SELECT: pages of 16, up to 4), as a small piano roll: each gated step
 *        a bar at its note's height (dimmer when it may not play), a tie joining it to the next, ratchets as ticks, MOD
 *        a bar underneath, the playhead's column lit. White keys: a tap toggles a step's gate; held, K1 NOTE (in the
 *        lane's scale), K2 LENGTH (5..100 %, then TIE), K3 PROBABILITY, K4 RATCHET, PRESETS MOD; two held: both.
 *   LANES: eight rows, each lane's cycle a bar (as long as its length in time, so polymeter shows) with its playhead;
 *          white keys 1..8 mute and unmute.
 * Black keys 1..8 pick the lane on both (and with SEQ, ARP or SCL held anywhere). Part of app.c (the unity build). */

static const char *const SEQ_TABS[2] = {"SEQ", "LANES"};
static const char *const LANE_TAG[NLANES] = {"1A", "1B", "2A", "2B", "3A", "3B", "4A", "4B"};

static int lane_is_b(uint32_t l) { return (l & 1u) != 0u; }

static uint16_t lane_rgb(uint32_t l)             /* the voice's colour; its B lane darker */
{
    uint16_t c = VOICE_RGB[l / 2u];
    return (l & 1u) ? (uint16_t)((c >> 1) & 0x7BEFu) : c;
}

static struct {
    uint16_t held;                       /* the visible page's steps held (bit = white key) */
    uint8_t edited;                      /* a knob turned while they were held: no gate toggle on release */
    int32_t cursor;                      /* step record: where in the lane (0..length-1) */
} sq;

static void select_lane(uint32_t l)
{
    if (l == set.lane)
        return;
    ov_note[set.lane] = -1;                      /* (a key held on the old lane would not find its note off) */
    ov_follow[set.lane ^ 1u] = -1;
    set.lane = (uint8_t)l;
    set.voice = (uint8_t)(l / 2u);               /* (the voice is always the selected lane's) */
    sq.held = 0;
    sq.cursor = 0;
}

static void select_voice(uint32_t v)             /* another voice: its lane on the same side (A or B) */
{
    select_lane(2u * v + (set.lane & 1u));
}

static void algo_lane(int32_t e)                 /* ALGORITHM: the lanes 1A, 1B, 2A .. 4B; the voice follows (decision 27) */
{
    static const char *const V[NVOICES] = {"VOICE 1", "VOICE 2", "VOICE 3", "VOICE 4"};
    int32_t l = clamp((int32_t)set.lane + e, 0, NLANES - 1);
    char t[16];
    if ((uint32_t)l == set.lane)
        return;
    select_lane((uint32_t)l);
    if (set.group != GRP_SEQ && set.group != GRP_LANE) {   /* (those show the lane in their top bar) */
        t[0] = 0;
        text_cat(t, "LANE ");
        text_cat(t, LANE_TAG[l]);
        app_say(t, V[l / 2]);
    }
}

static void seq_button(void)                     /* SEQ: the steps; again, LANES; again, the steps */
{
    if (set.group != GRP_SEQ)
        set.group = GRP_SEQ;
    else
        set.seq_page ^= 1u;
    sq.held = 0;
}

static step_t *step_at(uint32_t w) { return &lanes[set.lane].step[(set.step_page * 16u + w) % LANE_STEPS]; }

static void seq_step_down(uint32_t w)
{
    if (!sq.held)
        sq.edited = 0;
    sq.held |= (uint16_t)(1u << w);
}

static void seq_step_up(uint32_t w)
{
    if (!(sq.held >> w & 1u))
        return;
    sq.held &= (uint16_t)~(1u << w);
    if (!sq.edited) {                            /* a tap: the gate on or off */
        step_at(w)->flags ^= STEP_GATE;
        set_dirty = 1;
    }
}

static void step_turn(step_t *s, uint32_t enc, int32_t e)
{
    const lane_t *l = &lanes[set.lane];
    int sc = l->scale == SCALE_GLOBAL ? prj.gscale : (int)l->scale - 1, root = l->scale == SCALE_GLOBAL ? prj.groot : l->root;
    if (enc == EN_K1) {
        s->note = (uint8_t)clamp(scale_step(s->note, sc, root, e), 0, 127);
    } else if (enc == EN_K2) {                   /* 5..100 %, then TIE */
        int32_t v = (s->flags & STEP_TIE) ? 105 : s->len;
        v = clamp((v / 5 + e) * 5, 5, 105);
        if (v > 100) {
            s->flags |= STEP_TIE;
            s->len = 100;
        } else {
            s->flags &= (uint8_t)~STEP_TIE;
            s->len = (uint8_t)v;
        }
    } else if (enc == EN_K3) {
        s->prob = (uint8_t)clamp((s->prob / 5 + e) * 5, 0, 100);
    } else if (enc == EN_K4) {
        s->ratchet = (uint8_t)clamp(s->ratchet + e, 1, 4);
    } else if (enc == EN_PRESET) {
        s->mod = (uint8_t)clamp((s->mod / 5 + e) * 5, 0, 100);
    }
}

static int rec_on(void);

/* the encoders on SEQ: the held steps' values; the record cursor while step recording; SELECT the page of 16 */
static int seq_turn(uint32_t enc, int32_t e)
{
    uint32_t w;
    if (set.group != GRP_SEQ || set.seq_page != 0u)
        return 0;
    if (sq.held) {
        if (enc == EN_SELECT)
            return 1;
        for (w = 0; w < 16u; w++)
            if (sq.held >> w & 1u)
                step_turn(step_at(w), enc, e);
        sq.edited = 1;
        set_dirty = 1;
        return 1;
    }
    if (enc == EN_PRESET && rec_on() && !clk.running) {   /* step record: a rest (or back) */
        int32_t len = lanes[set.lane].length;
        sq.cursor = ((sq.cursor + e) % len + len) % len;
        return 1;
    }
    if (enc == EN_SELECT) {
        int32_t pages = (lanes[set.lane].first + lanes[set.lane].length + 15) / 16;
        set.step_page = (uint8_t)clamp((int32_t)set.step_page + e, 0, (pages > 4 ? 4 : pages) - 1);
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------- draw --- */
static void step_values(const step_t *s, char *t)   /* the held step: NOTE LENGTH PROB RATCHET MOD */
{
    char u[12];
    t[0] = 0;
    text_cat(t, note_name(s->note));
    fixed_text(s->note / 12 - 1, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  ");
    if (s->flags & STEP_TIE) {
        text_cat(t, "TIE");
    } else {
        fixed_text(s->len, 0, 0, u);
        text_cat(t, u);
        text_cat(t, "%");
    }
    text_cat(t, "  P");
    fixed_text(s->prob, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  X");
    fixed_text(s->ratchet, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  MOD ");
    fixed_text(s->mod, 0, 0, u);
    text_cat(t, u);
}

static void draw_steps(void)
{
    const lane_t *l = &lanes[set.lane];
    uint16_t c = lane_rgb(set.lane), dim = (uint16_t)((c >> 1) & 0x7BEFu);
    int32_t lo = 127, hi = 0, span, base, i, now = lane_now(l, &lrun[set.lane]);
    char t[48], u[16];
    for (i = 0; i < 16; i++) {                   /* the notes' range on this page */
        const step_t *s = step_at((uint32_t)i);
        if (s->flags & STEP_GATE) {
            lo = s->note < lo ? s->note : lo;
            hi = s->note > hi ? s->note : hi;
        }
    }
    if (lo > hi)
        lo = hi = 48;
    span = hi - lo < 12 ? 12 : hi - lo;
    base = lo - (span - (hi - lo)) / 2;
    cv_begin(240, 144, C_BLACK);
    t[0] = 0;                                    /* the lane in a line */
    text_cat(t, "P");
    fixed_text(set.step_page + 1, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  LEN ");
    fixed_text(l->length, 0, 0, u);
    text_cat(t, u);
    text_cat(t, "  ");
    text_cat(t, lane_div_name(l->div));
    text_cat(t, "  ");
    text_cat(t, lane_dir_name(l->dir));
    if (l->mute)
        text_cat(t, "  MUTED");
    cv_text(6, 2, &FONT_XS, t, C_GRAY);
    if (rec_on())
        cv_text(198, 2, &FONT_XS, clk.running ? "REC" : "STEP", C_WHITE);
    for (i = 0; i < 16; i++) {
        uint32_t idx = (set.step_page * 16u + (uint32_t)i) % LANE_STEPS;
        int32_t x = 8 + i * 14, in_lane = ((idx + LANE_STEPS - l->first) % LANE_STEPS) < l->length;
        const step_t *s = &lanes[set.lane].step[idx];
        if ((int32_t)idx == now)
            cv_rect(x, 20, 13, 106, C_LINE);
        if (!in_lane)
            cv_rect(x + 5, 120, 3, 3, C_LINE);  /* past the lane's end */
        if (s->flags & STEP_GATE) {
            int32_t y = 112 - (s->note - base) * 88 / span, r;
            uint16_t col = s->prob < 100u ? dim : c;
            cv_rect(x, y, (s->flags & STEP_TIE) ? 14 : 12, 6, in_lane ? col : C_DIM);
            for (r = 1; r < s->ratchet; r++)     /* ratchets: ticks over the bar */
                cv_rect(x + r * 12 / s->ratchet, y - 3, 1, 3, C_WHITE);
        }
        if (s->mod)
            cv_rect(x, 140 - s->mod * 12 / 100, 12, s->mod * 12 / 100, C_AMB);
        if (sq.held >> i & 1u)
            cv_rect(x - 1, 18, 15, 2, C_WHITE);
        if (rec_on() && !clk.running && idx == (l->first + (uint32_t)sq.cursor) % LANE_STEPS)
            cv_rect(x, 128, 12, 2, C_WHITE);
    }
    cv_blit(0, 22);
    cv_begin(240, 74, C_BLACK);
    if (sq.held) {
        uint32_t w = 0;
        while (!(sq.held >> w & 1u))
            w++;
        step_values(step_at(w), t);
        cv_text(6, 4, &FONT_XS, t, C_WHITE);
        cv_text(6, 24, &FONT_T, "K1 NOTE  K2 LENGTH  K3 PROB  K4 RATCHET  PRESETS MOD", C_GRAY);
    } else {
        t[0] = 0;
        if (lane_is_b(set.lane)) {
            text_cat(t, "ROLE ");
            text_cat(t, lane_role_name(l->role));
            if (l->role == ROLE_OSC)
                text_cat(t, l->follow ? "  FOLLOW A" : "  OWN NOTES");
            cv_text(6, 4, &FONT_XS, t, C_GRAY);
        }
        cv_text(6, 24, &FONT_T, "TAP A KEY: GATE. HOLD ONE: K1-K4, PRESETS", C_GRAY);
        cv_text(6, 38, &FONT_T, "BLACK KEYS: LANES.  SELECT: PAGE", C_DIM);
    }
    if (set.keyboard)
        cv_text(6, 54, &FONT_T, "KEYBOARD ON (SCL): THE KEYS PLAY", C_AMB);
    cv_blit(0, 166);
}

static void draw_lanes(void)
{
    uint32_t i, longest = 1;
    for (i = 0; i < NLANES; i++) {               /* the longest cycle sets the scale */
        uint32_t cyc = (uint32_t)lanes[i].length * (uint32_t)lane_step_ticks(lanes[i].div);
        longest = cyc > longest ? cyc : longest;
    }
    for (i = 0; i < NLANES; i++) {
        const lane_t *l = &lanes[i];
        const lane_run_t *r = &lrun[i];
        uint32_t cyc = (uint32_t)l->length * (uint32_t)lane_step_ticks(l->div);
        int32_t row = (int32_t)(i % 6u), y = row * 24, w = (int32_t)(160u * cyc / longest), px;
        uint16_t c = l->mute ? C_DIM : lane_rgb(i);
        if (i == 0)
            cv_begin(240, 144, C_BLACK);
        else if (i == 6)
            cv_begin(240, 74, C_BLACK);
        if (i == set.lane)
            cv_rect(0, y, 240, 23, C_LINE);
        cv_rect(4, y + 2, 26, 19, c);
        cv_text(17 - text_w(&FONT_XS, LANE_TAG[i]) / 2, y + 4, &FONT_XS, LANE_TAG[i], C_BLACK);
        cv_rect(36, y + 9, w < 2 ? 2 : w, 5, l->mute ? C_LINE : (uint16_t)((c >> 1) & 0x7BEFu));
        if (r->k >= 0 && clk.running) {          /* the playhead: where in its cycle */
            float within = r->st ? ((float)(int32_t)(clk.tick - r->step_tick - lane_offset_ticks(&lanes[i])) + clk.frac) /
                                   (float)r->st : 0.0f;
            px = (int32_t)((float)w * ((float)r->k + clampf(within, 0.0f, 1.0f)) / (float)l->length);
            cv_rect(36 + clamp(px, 0, w - 1), y + 5, 2, 13, l->mute ? C_GRAY : C_WHITE);
        }
        cv_text(202, y + 5, &FONT_T, lane_div_name(l->div), C_GRAY);
        if (l->mute)
            cv_text(226, y + 5, &FONT_T, "M", C_WHITE);
        if (i == 5)
            cv_blit(0, 22);
        else if (i == 7) {
            cv_text(6, 52, &FONT_T, "WHITE KEYS 1-8: MUTE.  BLACK KEYS: LANE", C_DIM);
            cv_blit(0, 166);
        }
    }
}

static void draw_seq(void)
{
    draw_top(LANE_TAG[set.lane], lane_rgb(set.lane), SEQ_TABS, 2, set.seq_page);
    if (set.seq_page == 0u)
        draw_steps();
    else
        draw_lanes();
}
