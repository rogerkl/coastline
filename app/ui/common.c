/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* What the pages share: the UI's state, text, the voices' colours, encoder acceleration, the top bar with its tabs, and
 * a knob's arc. Part of app.c (the unity build). */

static void keys_octave(uint32_t b);             /* (ui/keys.c) */
static void learn_param(uint32_t v, int vp, float before, float after);   /* (ui/macro.c: a macro learning) */
static void learn_cable(uint32_t v, int row, int slot, float before, float after);
static void learn_fx(int idx, float before, float after);   /* (ui/macro.c: an FX knob, ui/fx.c) */
static void learn_lfo(int idx, float before, float after);  /* (ui/macro.c: an LFO knob, ui/glo.c) */
static int presets_close(void);                  /* (ui/project.c: EDIT closes the VOICE PRESETS sheet) */
static int save_black(int b);                    /* (ui/project.c: SAVE held + a black key, a lane copy) */
static int save_white(int w);                    /* (ui/project.c: SAVE held + a white key 13..16 on HOME, a scene
                                                  * copy) */

/* a macro slot learning (ui/macro.c): every page's top bar says so */
static struct {
    uint8_t on, page, slot;              /* page 0..7 (MACRO 1..8), slot 0..3 */
} learn;
/* a scene's LOCK learn (ui/scene.c): every page's top bar says so too */
static struct {
    uint8_t on, scene;
} lock;
static void lock_learn(uint8_t kind, uint32_t v, int idx, int slot, float before, float after);   /* (ui/scene.c) */
static int lock_key_down(uint32_t k, int w, uint32_t btn);
static int lock_key_up(uint32_t k);
static int lks_held(void);                       /* (ui/scene.c: the SCENE sheet while its key is held) */
static void draw_lks(void);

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

#define SCENE_KEY0 NVOICES                       /* the HOME pages' white keys: the voices, then the scenes
                                                  * (decision 46) */
static void scene_text(uint32_t k, char *t) { fixed_text((int32_t)k + 1, 0, 0, t); }   /* scene k's number: "1".."12" */

static void amt_text(int32_t m, char *b)         /* a cable's amount (thousandths): "+0.62", "+0.045" (decision 35) */
{
    if (m % 10)
        fixed_text(m, 3, 1, b);
    else
        fixed_text(m / 10, 2, 1, b);
}

/* an amount in % (a macro's or lock's, to a tenth) turned d detents as K4 turns a cable's (finer near 0: amt_step) */
static float pct_step(float x, int32_t d) { return (float)amt_step(roundi(x * 10.0f), d) * 0.1f; }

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
    uint32_t i, sq = scene_q, sp = scene_play;
    int32_t x;
    cv_begin(240, 22, C_BLACK);
    if (plat_ms() < ui.msg_until) {
        x = cv_text(6, 3, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 3, &FONT_B, ui.msg[1], C_HI);
    } else {
        char t[4] = "S";
        cv_rect(0, 0, 30, 20, c);
        cv_text((30 - text_w(&FONT_B, tag)) / 2, 2, &FONT_B, tag, C_BLACK);
        for (i = 0, x = 36; i < ntabs; i++) {
            int32_t w = text_w(&FONT_T, tabs[i]);
            cv_text(x, 5, &FONT_T, tabs[i], i == cur ? C_WHITE : C_DIM);
            if (i == cur)
                cv_rect(x, 17, w, 2, c);
            x += w + 7;
        }
        scene_text(sp, t + 1);                   /* the scene playing, where there is room (decision 33) */
        if (x + text_w(&FONT_T, t) <= 236)
            cv_text(236 - text_w(&FONT_T, t), 5, &FONT_T, t, C_GRAY);
    }
    if (sq != sp && sq < NSCENES && plat_ms() >= ui.msg_until && (plat_ms() / 300u) % 2u == 0u) {   /* asked for:
                                                                                                  * flashing */
        char t[8] = "S", u[4];
        scene_text(sp, u);
        text_cat(t, u);
        text_cat(t, ">");
        scene_text(sq, u);
        text_cat(t, u);
        cv_rect(236 - text_w(&FONT_T, t) - 4, 2, text_w(&FONT_T, t) + 6, 17, C_HI);
        cv_text(236 - text_w(&FONT_T, t) - 1, 5, &FONT_T, t, C_BLACK);
    }
    if (pjsw.on && plat_ms() >= ui.msg_until && (plat_ms() / 300u) % 2u == 0u) {   /* a project asked for
                                                                                 * (decision 40): flashing */
        char t[12] = "LOAD 1";
        if (pjsw.sel < NPROJ)
            t[5] = (char)('1' + pjsw.sel);
        else
            memcpy(t + 5, pjsw.sel == NPROJ ? "INIT" : "DEMO", 5);
        cv_rect(236 - text_w(&FONT_T, t) - 4, 2, text_w(&FONT_T, t) + 6, 17, C_HI);
        cv_text(236 - text_w(&FONT_T, t) - 1, 5, &FONT_T, t, C_BLACK);
    }
    if (solo && plat_ms() >= ui.msg_until) {    /* a voice soloed (ui/keys.c), on every page */
        char t[8] = "SOLO V1";
        t[6] = (char)('0' + solo);
        cv_rect(236 - text_w(&FONT_T, t) - 4, 2, text_w(&FONT_T, t) + 6, 17, C_AMB);
        cv_text(236 - text_w(&FONT_T, t) - 1, 5, &FONT_T, t, C_BLACK);
    }
    if (lock.on && !learn.on && plat_ms() >= ui.msg_until && (plat_ms() / 300u) % 2u == 0u) {   /* flashing (dim
                                                                                                 * till it plays) */
        char t[12] = "LOCK S", u[4];
        scene_text(lock.scene, u);
        text_cat(t, u);
        cv_rect(236 - text_w(&FONT_T, t) - 4, 2, text_w(&FONT_T, t) + 6, 17, lock.scene == prj.scene ? C_WHITE : C_GRAY);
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

/* the twelve scenes as white keys 5..16 (HOME pages, decision 46): a box each from x (108 px), the playing one white,
 * one asked for flashing, the used ones grey, the empty ones dark (the playing one's number: the top bar) */
static void draw_scenes(int32_t x, int32_t y)
{
    uint32_t i, sq = scene_q, sp = scene_play;
    for (i = 0; i < NSCENES; i++) {
        int fl = i == sq && sq != sp && (plat_ms() / 300u) % 2u == 0u;
        cv_rect(x + (int32_t)i * 9, y, 8, 9,
                i == sp ? C_WHITE : fl ? C_HI : (scenes_used >> i & 1u) ? C_GRAY : C_LINE);
    }
}

static int locked(uint8_t kind, uint32_t v, int idx, int slot)   /* locked in the scene playing (its knob's mark) */
{
    return slock_find(&scn[prj.scene % NSCENES].lk, kind, (uint8_t)v, (uint8_t)idx, (uint8_t)slot) >= 0;
}

static void lock_mark(int32_t cx, int32_t cy, int32_t r)   /* a locked knob: the scene's number by its arc */
{
    char d[4];
    int32_t x = cx + r - 3, y = cy - r - 3, w;
    scene_text(prj.scene % NSCENES, d);
    w = text_w(&FONT_T, d) + 4 > 10 ? text_w(&FONT_T, d) + 4 : 10;   /* (two digits: wider) */
    cv_rect(x, y, w, 10, C_WHITE);
    cv_text(x + (w + 1 - text_w(&FONT_T, d)) / 2, y - 2, &FONT_T, d, C_BLACK);
}

/* a pixel of colour c blended over the canvas at coverage a (0..1), as gfx.c's text does (its canvas, unity build) */
static inline void px_blend(int32_t x, int32_t y, uint16_t c, float a)
{
    uint32_t i, bg, k;
    y += cv_oy;
    if (a <= 0.004f || (uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1)
        return;
    i = (uint32_t)y * cv_w + (uint32_t)x;
    if (a >= 0.996f) {
        cv_px[i] = swap16(c);
        return;
    }
    bg = swap16(cv_px[i]);
    k = (uint32_t)(a * 256.0f);
    cv_px[i] = swap16(((((uint32_t)c >> 11) * k + (bg >> 11) * (256u - k)) >> 8) << 11 |
                      (((((uint32_t)c >> 5) & 63u) * k + ((bg >> 5) & 63u) * (256u - k)) >> 8) << 5 |
                      ((((uint32_t)c & 31u) * k + (bg & 31u) * (256u - k)) >> 8));
}

static float atan2_(float y, float x)            /* -pi..pi (a minimax polynomial: under 1e-5 rad off) */
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a, s, r;
    if (ax == 0.0f && ay == 0.0f)
        return 0.0f;
    a = ax < ay ? ax / ay : ay / ax;
    s = a * a;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = 3.14159274f - r;
    return y < 0.0f ? -r : r;
}

static inline float cov(float x) { return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x; }

/* a knob: an arc of 270 degrees from 7:30 to 4:30, 3 px wide, lit to f (0..1; bipolar: from 12:00), its name and value
 * under it. Drawn a pixel at a time, each by how much of it the ring and the arc cover (smooth edges and ends) */
static void draw_knob_r(int32_t cx, int32_t cy, int32_t r, float f, int bipolar, uint16_t c, const char *name,
                        const char *value)
{
    const float a0 = -0.75f * FM_PI, a1 = 0.75f * FM_PI, ro = (float)r + 0.5f, ri = (float)r - 2.5f;
    float av = a0 + (a1 - a0) * clampf(f, 0.0f, 1.0f), from = bipolar ? 0.0f : a0;
    float lo = fm_minf(from, av), hi = fm_maxf(from, av), dx0, dy0;
    int32_t x, y, o2 = (r + 2) * (r + 2), i2 = (r - 4) * (r - 4);
    for (y = -r - 1; y <= r + 1; y++)
        for (x = -r - 1; x <= r + 1; x++) {
            int32_t d2 = x * x + y * y;
            float d, cr, t;
            if (d2 > o2 || d2 < i2)
                continue;
            d = fm_sqrtf((float)d2);
            cr = cov(ro - d + 0.5f) * cov(d - ri + 0.5f);   /* across the ring */
            if (cr <= 0.0f)
                continue;
            t = atan2_((float)x, (float)-y);     /* clockwise from 12:00 */
            px_blend(cx + x, cy + y, C_LINE, cr * cov((t - a0) * d + 0.5f) * cov((a1 - t) * d + 0.5f));   /* the track */
            if (hi - lo > 0.001f)                /* the value, over it */
                px_blend(cx + x, cy + y, c, cr * cov((t - lo) * d + 0.5f) * cov((hi - t) * d + 0.5f));
        }
    dx0 = (float)(r - 6) * fm_sinf(av);          /* the pointer: a small round dot */
    dy0 = -(float)(r - 6) * fm_cosf(av);
    for (y = -3; y <= 3; y++)
        for (x = -3; x <= 3; x++) {
            int32_t px = (int32_t)fm_floorf(dx0 + 0.5f) + x, py = (int32_t)fm_floorf(dy0 + 0.5f) + y;
            float ex = (float)px - dx0, ey = (float)py - dy0;
            px_blend(cx + px, cy + py, C_WHITE, cov(1.9f - fm_sqrtf(ex * ex + ey * ey) + 0.5f));
        }
    cv_text(cx - text_w(&FONT_T, name) / 2, cy + r + 4, &FONT_T, name, C_GRAY);
    cv_text(cx - text_w(&FONT_XS, value) / 2, cy + r + 16, &FONT_XS, value, C_WHITE);
}
static void draw_knob(int32_t cx, int32_t cy, float f, int bipolar, uint16_t c, const char *name, const char *value)
{
    draw_knob_r(cx, cy, 19, f, bipolar, c, name, value);
}
