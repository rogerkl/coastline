/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Scene locks (DESIGN.md section 8, decision 34; seq/scene.h). On a HOME page:
 *   HOME + a scene's white key (5..16: decision 46), tapped: LOCK learn on or off for that scene (asked for, if it is
 *   not the one playing: the learn acts once it plays): every parameter then turned (what a macro's learn takes: an
 *   EDIT or Perform knob, a cable's amount in PATCH, an FX or LFO knob) is locked in the scene at the turned-to value,
 *   sixteen at most; HOME ends it. Held: the SCENE sheet while held: K1 the lock, K4 its value, OCT- removes it (in
 *   the scene playing, its target back to its own value).
 * The frame (app.c scene_frame) applies a scene's locks when it starts playing and puts the own values back when it
 * stops, and takes a turned locked target into its lock.
 * Part of app.c (the unity build): after ui/macro.c. */

static struct {
    int8_t scene;                                /* the scene key held (the sheet), -1 none */
    uint8_t used;                                /* a knob or OCT- while held: not a tap (no learn toggle) */
    uint8_t sel;                                 /* the lock the sheet edits */
    uint8_t key;                                 /* the key held */
    uint32_t at;                                 /* since when: released within TAP_MS, a tap */
} lks = {-1, 0, 0, 0, 0};

static int lks_held(void) { return lks.scene >= 0; }

static macro_ctx_t live_ctx(void)                /* the live values (the project's) */
{
    macro_ctx_t c = {prj.panel, &prj.mx, prj.fx, prj.lfo.f};
    return c;
}

static mtarget_t lock_target(const slock_t *l)   /* (the macros' formatting and ranges) */
{
    mtarget_t t;
    t.kind = l->kind;
    t.voice = l->voice;
    t.idx = l->idx;
    t.slot = l->slot;
    t.lo = t.hi = l->val;
    return t;
}

static void lock_learn(uint8_t kind, uint32_t v, int idx, int slot, float before, float after)   /* (the learn hooks,
                                                                                                * ui/macro.c) */
{
    if (!lock.on || lock.scene != prj.scene || before == after)
        return;
    if (scene_learn(&scn[lock.scene].lk, prj.own, kind, (uint8_t)v, (uint8_t)idx, (uint8_t)slot, before, after) < 0)
        app_say("LOCK", "FULL");
    set_dirty = 1;
}

static int lock_key_down(uint32_t k, int w, uint32_t btn)   /* HOME + a scene key: its sheet (a tap: its learn) */
{
    if (!((btn >> B_HOME) & 1u) || w < (int)SCENE_KEY0 || w >= (int)(SCENE_KEY0 + NSCENES))
        return 0;
    home_used = 1;
    lks.scene = (int8_t)(w - (int)SCENE_KEY0);
    lks.used = 0;
    lks.sel = 0;
    lks.key = (uint8_t)k;
    lks.at = plat_ms();
    return 1;
}

static int lock_key_up(uint32_t k)
{
    char t[12] = "LOCK S", u[4];
    uint32_t s = (uint32_t)lks.scene;
    if (lks.scene < 0 || k != lks.key)
        return 0;
    if (!lks.used && plat_ms() - lks.at < TAP_MS) {   /* a tap: LOCK learn on or off (held longer: the sheet only) */
        scene_text(s, u);
        text_cat(t, u);
        if (lock.on && lock.scene == s) {
            lock.on = 0;
            app_say(t, "OFF");
        } else {
            lock.on = 1;
            lock.scene = (uint8_t)s;
            learn.on = 0;                        /* (one learn at a time) */
            if (s != scene_play && !pjsw.on)   /* (a project asked for: no scene meanwhile) */
                scene_q = (uint8_t)s;
            app_say(t, s == scene_play || !clk.running ? "TURN KNOBS" : "WHEN IT PLAYS");
        }
    }
    lks.scene = -1;
    ui.redraw = 1;
    return 1;
}

static float lock_lo(const slock_t *l)
{
    return l->kind == MT_CABLE ? -100.0f : l->kind == MT_PARAM ? macro_param_lo(l->idx) : 0.0f;
}
static float lock_hi(const slock_t *l)
{
    return l->kind == MT_CABLE ? 100.0f : l->kind == MT_PARAM ? macro_param_hi(l->idx) : 1.0f;
}

static int lks_turn(uint32_t enc, int32_t e)     /* the SCENE sheet's knobs, while a scene key is held with HOME */
{
    slocks_t *s;
    slock_t *l;
    macro_ctx_t c = live_ctx();
    float step, x;
    if (lks.scene < 0)
        return 0;
    lks.used = 1;
    s = &scn[lks.scene].lk;
    if (enc == EN_K1 && s->n) {
        lks.sel = (uint8_t)clamp((int32_t)lks.sel + e, 0, (int32_t)s->n - 1);
        return 1;
    }
    if (enc != EN_K4 || !s->n)
        return 1;
    l = &s->l[lks.sel < s->n ? lks.sel : s->n - 1u];
    step = l->kind == MT_PARAM ? knob_of(l->idx)->step : 0.01f;
    if ((uint32_t)lks.scene == prj.scene) {      /* playing: the live value (the frame keeps the lock with it) */
        x = slock_live(&c, l);
        slock_put(&c, l, l->kind == MT_CABLE ? pct_step(x, accel(e)) : x + (float)accel(e) * step);
        l->val = slock_live(&c, l);
    } else {                                     /* (a cable's: finer near 0, as K4 in PATCH) */
        x = l->kind == MT_CABLE ? pct_step(l->val, accel(e)) : l->val + (float)accel(e) * step;
        l->val = clampf(x, lock_lo(l), lock_hi(l));
    }
    set_dirty = 1;
    return 1;
}

static int lks_remove(void)                      /* OCT- while a scene key is held with HOME */
{
    slocks_t *s;
    macro_ctx_t c = live_ctx();
    int playing;
    if (lks.scene < 0)
        return 0;
    s = &scn[lks.scene].lk;
    playing = (uint32_t)lks.scene == prj.scene;
    scene_unlock(playing ? &c : 0, s, playing ? prj.own : 0, lks.sel);
    if (lks.sel > 0 && lks.sel >= s->n)
        lks.sel--;
    lks.used = 1;
    set_dirty = 1;
    return 1;
}

/* ------------------------------------------------------------------- draw --- */
static void lock_line(const slock_t *l, float x, char *out)   /* "2 MULTIPLY 60%" */
{
    char u[24];
    mtarget_t t = lock_target(l);
    slock_name(l, out);
    text_cat(out, " ");
    target_value(&t, x, u);
    text_cat(out, u);
}

static void draw_lks(void)                       /* the SCENE sheet */
{
    const slocks_t *s = &scn[lks.scene].lk;
    macro_ctx_t c = live_ctx();
    int playing = (uint32_t)lks.scene == prj.scene;
    char l[48], u[16];
    int32_t first, i;
    draw_top("S", C_HI, HOME_TABS, HOME_PAGES, set.home_page);
    cv_begin(240, 116, C_BLACK);
    l[0] = 0;
    text_cat(l, "SCENE ");
    fixed_text(lks.scene + 1, 0, 0, u);
    text_cat(l, u);
    text_cat(l, "  LOCKS ");
    fixed_text(s->n, 0, 0, u);
    text_cat(l, u);
    text_cat(l, "/16");
    text_cat(l, playing ? "  PLAYING" : "");
    cv_text(6, 2, &FONT_XS, l, C_WHITE);
    first = clamp((int32_t)lks.sel - 2, 0, s->n > 4u ? (int32_t)s->n - 4 : 0);
    for (i = first; i < (int32_t)s->n && i < first + 4; i++) {
        int32_t y = 22 + (i - first) * 16;
        if (i == (int32_t)lks.sel)
            cv_rect(0, y - 1, 240, 16, C_LINE);
        lock_line(&s->l[i], playing ? slock_live(&c, &s->l[i]) : s->l[i].val, l);
        cv_text(6, y, &FONT_XS, l, i == (int32_t)lks.sel ? C_WHITE : C_GRAY);
    }
    if (!s->n)
        cv_text(6, 26, &FONT_T, "NO LOCKS: RELEASE (A TAP) TO LEARN", C_GRAY);
    cv_text(6, 88, &FONT_T, "K1 THE LOCK  K4 ITS VALUE  OCT- REMOVES", C_DIM);
    cv_blit(0, 22);
    cv_begin(240, 102, C_BLACK);
    if (s->n) {
        const slock_t *k = &s->l[lks.sel < s->n ? lks.sel : 0u];
        mtarget_t t = lock_target(k);
        float x = playing ? slock_live(&c, k) : k->val;
        fixed_text(lks.sel + 1, 0, 0, l);
        text_cat(l, "/");
        fixed_text(s->n, 0, 0, u);
        text_cat(l, u);
        draw_knob(30, 28, s->n > 1u ? (float)lks.sel / (float)(s->n - 1u) : 1.0f, 0, C_HI, "LOCK", l);
        target_value(&t, x, l);
        draw_knob(210, 28, target_frac(&t, x), lock_lo(k) < 0.0f, k->kind == MT_PARAM || k->kind == MT_CABLE ?
                  VOICE_RGB[k->voice % NVOICES] : C_HI, "VALUE", l);
    }
    cv_blit(0, 138);
}
