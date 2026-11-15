/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* What the pages share: the UI's state, text, the voices' colours, encoder acceleration, the top bar with its tabs, and
 * a knob's arc. Part of app.c (the unity build). */

static void keys_octave(uint32_t b);             /* (ui/keys.c) */
static void learn_param(uint32_t v, int vp, float before, float after);   /* (ui/macro.c: a macro learning) */
static void learn_cable(uint32_t v, int row, int slot, float before, float after);
static void learn_fx(int idx, float before, float after);   /* (ui/macro.c: an FX knob, ui/fx.c) */
static int presets_close(void);                  /* (ui/project.c: EDIT closes the VOICE PRESETS sheet) */
static int save_black(int b);                    /* (ui/project.c: SAVE held + a black key, a lane copy) */

/* a macro slot learning (ui/macro.c): every page's top bar says so */
static struct {
    uint8_t on, page, slot;              /* page 0..7 (MACRO 1..8), slot 0..3 */
} learn;

static struct {
    uint32_t btn, keys;                  /* held at the last input */
    char msg[2][24];                     /* a short message over the top bar */
    uint32_t msg_until, drawn_at;
    uint32_t enc_at[NE];                 /* each encoder's last detent (ms) */
    int32_t enc_mult;                    /* the turn being handled: how fast (accel) */
    uint8_t redraw;
} ui;

static const uint16_t VOICE_RGB[NVOICES] = {RGB(242, 140, 60), RGB(60, 180, 235), RGB(110, 210, 110),
                                            RGB(220, 100, 200)};

/* ------------------------------------------------------------------- text --- */
static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

/* v / 10^dec in decimals ("12.3"), a '+' before a positive one if plus */
static void fixed_text(int32_t v, int dec, int plus, char *b)
{
    char t[16];
    int n = 0, digits = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
        if (++digits == dec)
            t[n++] = '.';
    } while (u || digits <= dec);
    if (v < 0)
        *b++ = '-';
    else if (plus && v > 0)
        *b++ = '+';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static int32_t roundi(float x) { return (int32_t)fm_floorf(x + 0.5f); }

static void time_text(float s, char *t)  /* 0.20MS, 12.3MS, 456MS, 1.23S, 12.3S */
{
    t[0] = 0;
    if (s < 0.001f) {
        fixed_text(roundi(s * 100000.0f), 2, 0, t);
        text_cat(t, "MS");
    } else if (s < 0.1f) {
        fixed_text(roundi(s * 10000.0f), 1, 0, t);
        text_cat(t, "MS");
    } else if (s < 1.0f) {
        fixed_text(roundi(s * 1000.0f), 0, 0, t);
        text_cat(t, "MS");
    } else {
        fixed_text(s < 10.0f ? roundi(s * 100.0f) : roundi(s * 10.0f), s < 10.0f ? 2 : 1, 0, t);
        text_cat(t, "S");
    }
}

static void note_text(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[8];
    b[0] = 0;
    if (note < 0) {
        text_cat(b, "--");
        return;
    }
    text_cat(b, N[note % 12]);
    fixed_text(note / 12 - 1, 0, 0, o);
    text_cat(b, o);
}

/* how fast encoder k turns, from the time since its last detent (input calls it for each turn): under 15 ms apart x8,
 * under 40 ms x3 (several detents at once count as fast too) */
static void enc_speed(uint32_t k, int32_t e)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_at[k];
    int32_t a = e < 0 ? -e : e;
    ui.enc_at[k] = now;
    ui.enc_mult = a >= 3 || dt < 15u ? 8 : a == 2 || dt < 40u ? 3 : 1;
}
/* a turn's detents, multiplied as fast as it went (for the controls with a wide range) */
static int32_t accel(int32_t e) { return e * ui.enc_mult; }

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) {                              /* and to a screen reader (announce.c, fm1-reader) */
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

/* ------------------------------------------------------------------- draw --- */
/* the top bar (22 px): a tag in its colour (the voice, or GLO), the tabs with the current one lit, or a message */
static void draw_top(const char *tag, uint16_t c, const char *const *tabs, uint32_t ntabs, uint32_t cur)
{
    uint32_t i;
    int32_t x;
    cv_begin(240, 22, C_BLACK);
    if (plat_ms() < ui.msg_until) {
        x = cv_text(6, 3, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 3, &FONT_B, ui.msg[1], C_HI);
    } else {
        cv_rect(0, 0, 30, 20, c);
        cv_text((30 - text_w(&FONT_B, tag)) / 2, 2, &FONT_B, tag, C_BLACK);
        for (i = 0, x = 36; i < ntabs; i++) {
            int32_t w = text_w(&FONT_T, tabs[i]);
            cv_text(x, 5, &FONT_T, tabs[i], i == cur ? C_WHITE : C_DIM);
            if (i == cur)
                cv_rect(x, 17, w, 2, c);
            x += w + 7;
        }
    }
    if (solo && plat_ms() >= ui.msg_until) {    /* a voice soloed (ui/keys.c), on every page */
        char t[8] = "SOLO V1";
        t[6] = (char)('0' + solo);
        cv_rect(236 - text_w(&FONT_T, t) - 4, 2, text_w(&FONT_T, t) + 6, 17, C_AMB);
        cv_text(236 - text_w(&FONT_T, t) - 1, 5, &FONT_T, t, C_BLACK);
    }
    if (learn.on && plat_ms() >= ui.msg_until && (plat_ms() / 300u) % 2u == 0u) {   /* flashing */
        char t[16] = "LEARN M1 K1";
        t[7] = (char)('1' + learn.page);
        t[10] = (char)('1' + learn.slot);
        cv_rect(236 - text_w(&FONT_T, t) - 4, 2, text_w(&FONT_T, t) + 6, 17, C_WHITE);
        cv_text(236 - text_w(&FONT_T, t) - 1, 5, &FONT_T, t, C_BLACK);
    }
    cv_rect(0, 21, 240, 1, C_LINE);
    cv_blit(0, 0);
}

/* a knob: an arc of 270 degrees from 7:30 to 4:30, lit to f (0..1; bipolar: from 12:00), its name and value under it */
static void draw_knob_r(int32_t cx, int32_t cy, int32_t r, float f, int bipolar, uint16_t c, const char *name,
                        const char *value)
{
    const float a0 = -0.75f * FM_PI, span = 1.5f * FM_PI;
    float av = a0 + span * clampf(f, 0.0f, 1.0f), from = bipolar ? 0.0f : a0;
    int32_t s, d;
    for (s = 0; s < 27; s++) {                   /* the track, then the value over it */
        float t0 = a0 + span * (float)s / 27.0f, t1 = a0 + span * (float)(s + 1) / 27.0f;
        float lo = fm_minf(from, av), hi = fm_maxf(from, av);
        uint16_t col = (t1 > lo + 0.01f && t0 < hi - 0.01f) ? c : C_LINE;
        for (d = 0; d < 3; d++) {
            float rr = (float)(r - d);
            cv_line(cx + roundi(rr * fm_sinf(t0)), cy - roundi(rr * fm_cosf(t0)), cx + roundi(rr * fm_sinf(t1)),
                    cy - roundi(rr * fm_cosf(t1)), col);
        }
    }
    cv_rect(cx + roundi((float)(r - 6) * fm_sinf(av)) - 1, cy - roundi((float)(r - 6) * fm_cosf(av)) - 1, 3, 3, C_WHITE);
    cv_text(cx - text_w(&FONT_T, name) / 2, cy + r + 4, &FONT_T, name, C_GRAY);
    cv_text(cx - text_w(&FONT_XS, value) / 2, cy + r + 16, &FONT_XS, value, C_WHITE);
}
static void draw_knob(int32_t cx, int32_t cy, float f, int bipolar, uint16_t c, const char *name, const char *value)
{
    draw_knob_r(cx, cy, 19, f, bipolar, c, name, value);
}
