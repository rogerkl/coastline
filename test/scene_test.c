/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Scene locks (app/seq/scene; DESIGN.md decision 34): learn adds a lock at the turned-to value with the value before
 * as its own, the same target again moves the lock, sixteen at most; entering a scene keeps the live values as own and
 * applies the locks, leaving puts the own values back exactly; sync takes a turned locked target into its lock and
 * leaves the others; a lock removed in the playing scene goes back to its own value; every kind of target (a voice's
 * parameter, a cable's amount, an FX and an LFO parameter); the names; the checks. Built by test/run.sh */
#include "test.h"
#include "scene.h"

static voice_panel_t pan[MX_VOICES];
static matrix_t mx;
static float fxp[FXP_N], lfp[LFP_N];
static const macro_ctx_t C = {pan, &mx, fxp, lfp};

static void fresh(void)
{
    uint32_t v;
    for (v = 0; v < MX_VOICES; v++)
        voice_panel_default(&pan[v]);
    matrix_init(&mx);
    fx_defaults(fxp);
    for (v = 0; v < LFP_N; v++)
        lfp[v] = 0.5f;
}

int main(void)
{
    static voice_panel_t pan0[MX_VOICES];
    static matrix_t mx0;
    static float fx0[FXP_N], lf0[LFP_N];
    slocks_t s;
    float own[NLOCKS];
    char t[24];
    int i, ok;

    /* learn in the playing scene: voice 2's MULTIPLY 0.2 -> 0.6 (heard: the live value is the turned one), then a
     * cable's amount, an FX and an LFO parameter; MULTIPLY again moves its lock, its own value stays */
    fresh();
    memset(&s, 0, sizeof s);
    pan[1].f[VP_MULTIPLY] = 0.2f;
    mx.r[2][D_DYN].c[1].amt = 30;
    pan[1].f[VP_MULTIPLY] = 0.6f;               /* (the knob turned) */
    i = scene_learn(&s, own, MT_PARAM, 1, VP_MULTIPLY, 0, 0.2f, 0.6f);
    CHECK(i == 0 && s.n == 1 && s.l[0].val == 0.6f && own[0] == 0.2f, "learn: a lock at 0.6, its own value 0.2");
    mx.r[2][D_DYN].c[1].amt = -40;
    i = scene_learn(&s, own, MT_CABLE, 2, D_DYN, 1, 30.0f, -40.0f);
    fxp[FXP_DLEVEL] = 0.9f;
    scene_learn(&s, own, MT_FX, 3, FXP_DLEVEL, 1, 0.4f, 0.9f);
    lfp[LFP_RATE + 2] = 0.8f;
    scene_learn(&s, own, MT_LFO, 2, LFP_RATE + 2, 0, 0.5f, 0.8f);
    CHECK(i == 1 && s.n == 4 && s.l[2].voice == 0 && s.l[2].slot == 0 && s.l[3].voice == 0,
          "learn: a cable, an FX and an LFO parameter (no voice, no slot for FX and LFO)");
    pan[1].f[VP_MULTIPLY] = 0.7f;
    i = scene_learn(&s, own, MT_PARAM, 1, VP_MULTIPLY, 0, 0.6f, 0.7f);
    CHECK(i == 0 && s.n == 4 && s.l[0].val == 0.7f && own[0] == 0.2f, "learn again: the lock moves, its own value stays");
    CHECK(slock_find(&s, MT_CABLE, 2, D_DYN, 1) == 1 && slock_find(&s, MT_CABLE, 2, D_DYN, 0) < 0 &&
          slock_find(&s, MT_FX, 0, FXP_DLEVEL, 0) == 2 && slock_find(&s, MT_LFO, 3, LFP_RATE + 2, 1) == 3 &&
          slock_find(&s, MT_PARAM, 0, VP_MULTIPLY, 0) < 0, "find: by kind, voice, index and slot (FX, LFO: any voice)");
    CHECK(slocks_ok(&s), "the locks make sense");

    /* leave: every target back to its own value; enter again: own values taken, the locks applied */
    scene_leave(&C, &s, own);
    CHECK(pan[1].f[VP_MULTIPLY] == 0.2f && mx.r[2][D_DYN].c[1].amt == 30 && fxp[FXP_DLEVEL] == 0.4f &&
          lfp[LFP_RATE + 2] == 0.5f, "leave: the own values back");
    pan[1].f[VP_MULTIPLY] = 0.25f;              /* (turned in another scene: the voice's own sound changed) */
    scene_enter(&C, &s, own);
    CHECK(pan[1].f[VP_MULTIPLY] == 0.7f && mx.r[2][D_DYN].c[1].amt == -40 && fxp[FXP_DLEVEL] == 0.9f &&
          lfp[LFP_RATE + 2] == 0.8f && own[0] == 0.25f && own[1] == 30.0f,
          "enter: the locks applied, the own values as they are now");

    /* round trip: enter then leave gives every value back bit for bit */
    memcpy(pan0, pan, sizeof pan);
    mx0 = mx;
    memcpy(fx0, fxp, sizeof fxp);
    memcpy(lf0, lfp, sizeof lfp);
    scene_leave(&C, &s, own);
    scene_enter(&C, &s, own);
    CHECK(!memcmp(pan0, pan, sizeof pan) && !memcmp(&mx0, &mx, sizeof mx) && !memcmp(fx0, fxp, sizeof fxp) &&
          !memcmp(lf0, lfp, sizeof lfp), "leave and enter: the same values exactly");

    /* sync: a locked target turned moves its lock; an unlocked one is the project's */
    pan[1].f[VP_MULTIPLY] = 0.9f;
    pan[1].f[VP_BALANCE] = 0.1f;
    scene_sync(&C, &s);
    CHECK(s.l[0].val == 0.9f && s.n == 4, "sync: the turned lock follows, nothing added");
    scene_leave(&C, &s, own);
    CHECK(pan[1].f[VP_MULTIPLY] == 0.25f && pan[1].f[VP_BALANCE] == 0.1f,
          "leave after sync: MULTIPLY back to its own value, BALANCE (unlocked) stays");
    scene_enter(&C, &s, own);
    CHECK(pan[1].f[VP_MULTIPLY] == 0.9f, "enter: the synced value");

    /* unlock in the playing scene: back to its own value, the rest shifted down with their own values */
    scene_unlock(&C, &s, own, 1);
    CHECK(mx.r[2][D_DYN].c[1].amt == 30 && s.n == 3 && s.l[1].kind == MT_FX && own[1] == 0.4f && own[0] == 0.25f,
          "unlock: the cable back to 30, the others moved down");
    scene_unlock(0, &s, 0, 2);
    CHECK(s.n == 2 && lfp[LFP_RATE + 2] == 0.8f, "unlock in another scene: nothing live changes");
    scene_unlock(&C, &s, own, 7);
    CHECK(s.n == 2, "unlock past the end: nothing");

    /* sixteen at most */
    memset(&s, 0, sizeof s);
    ok = 1;
    for (i = 0; i < (int)NLOCKS; i++)
        ok &= scene_learn(&s, own, MT_PARAM, (uint8_t)(i & 3), (uint8_t)(i / 4), 0, 0.0f, 0.5f) == i;
    CHECK(ok && s.n == NLOCKS && scene_learn(&s, own, MT_PARAM, 0, VP_SEND, 0, 0.0f, 0.5f) < 0 &&
          scene_learn(&s, own, MT_PARAM, 0, 0, 0, 0.0f, 0.3f) == 0 && s.l[0].val == 0.3f,
          "sixteen locks: a new one refused, an existing one still moves");

    /* the names */
    memset(&s, 0, sizeof s);
    scene_learn(&s, own, MT_PARAM, 1, VP_MULTIPLY, 0, 0.0f, 0.5f);
    scene_learn(&s, own, MT_CABLE, 2, D_DYN, 1, 0.0f, 50.0f);
    scene_learn(&s, own, MT_FX, 0, FXP_DLEVEL, 0, 0.0f, 0.5f);
    slock_name(&s.l[0], t);
    CHECK(!strcmp(t, "2 MULTIPLY"), "name: '%s'", t);
    slock_name(&s.l[1], t);
    CHECK(!strcmp(t, "C3 DYN CV B"), "name: '%s'", t);
    slock_name(&s.l[2], t);
    CHECK(!strcmp(t, macro_fx_name(FXP_DLEVEL)), "name: '%s'", t);

    /* the checks */
    CHECK(slocks_ok(&s), "sound");
    s.l[1].idx = NDST;
    ok = !slocks_ok(&s);
    s.l[1].idx = D_DYN;
    s.l[1].kind = MT_LFO + 1u;
    ok &= !slocks_ok(&s);
    s.l[1].kind = MT_CABLE;
    s.l[1].val = NAN;
    ok &= !slocks_ok(&s);
    s.l[1].val = 0.0f;
    s.n = NLOCKS + 1u;
    ok &= !slocks_ok(&s);
    CHECK(ok, "a target out of range, an unknown kind, a NaN, too many: refused");
    return done("scene");
}
