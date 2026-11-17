/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Macros (app/macro; DESIGN.md section 8): ABS maps its position into each target's range (MIN > MAX inverts) and
 * jumps on the first move; REL adds a share of each range a detent, keeps a target inside its range, and walks one in
 * from outside without a jump; ALL moves every voice; cable amounts are targets; learn adds targets (the value before
 * as MIN, after as MAX), the same one again moves its MAX, four at most; remove; the labels. Built by test/run.sh */
#include "test.h"
#include "macro.h"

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
}

int main(void)
{
    mslot_t s;
    char t[24];
    int i;

    /* learn: Balance on voices 1 and 2 (0.35 -> 0.7, 0.55 -> 0.2), Balance on 1 again (-> 0.8) */
    fresh();
    memset(&s, 0, sizeof s);
    CHECK(macro_learn(&s, MT_PARAM, 0, VP_BALANCE, 0, 0.35f, 0.7f) && macro_learn(&s, MT_PARAM, 1, VP_BALANCE, 0, 0.55f, 0.2f),
          "learn two targets");
    CHECK(s.n == 2 && s.t[0].lo == 0.35f && s.t[0].hi == 0.7f && s.t[1].lo == 0.55f && s.t[1].hi == 0.2f,
          "before -> MIN, after -> MAX");
    macro_learn(&s, MT_PARAM, 0, VP_BALANCE, 0, 0.7f, 0.8f);
    CHECK(s.n == 2 && s.t[0].lo == 0.35f && s.t[0].hi == 0.8f, "the same parameter again moves its MAX");
    macro_label(&s, t);
    CHECK(!strcmp(t, "BAL 1+2"), "label %s", t);

    /* ABS: the position into each range, voice 2's inverted; it jumps on the first move */
    s.mode = MM_ABS;
    s.pos = 0.5f;
    pan[0].f[VP_BALANCE] = 0.0f;
    macro_turn(&s, &C, 10);                     /* 0.6 */
    CHECK(fabsf(pan[0].f[VP_BALANCE] - (0.35f + 0.6f * 0.45f)) < 1e-5f, "ABS voice 1: %.4f", (double)pan[0].f[VP_BALANCE]);
    CHECK(fabsf(pan[1].f[VP_BALANCE] - (0.55f - 0.6f * 0.35f)) < 1e-5f, "ABS voice 2 (inverted): %.4f",
          (double)pan[1].f[VP_BALANCE]);
    CHECK(fabsf(macro_shown(&s, &C) - 0.6f) < 1e-6f, "ABS shows its position");
    macro_turn(&s, &C, 1000);
    CHECK(s.pos == 1.0f && fabsf(pan[0].f[VP_BALANCE] - 0.8f) < 1e-6f, "ABS stops at the end of its range");

    /* REL: a share of the range a detent; inside stays inside; outside walks in */
    s.mode = MM_REL;
    pan[0].f[VP_BALANCE] = 0.5f;
    pan[1].f[VP_BALANCE] = 0.3f;
    macro_turn(&s, &C, 10);                     /* +10 % of each range */
    CHECK(fabsf(pan[0].f[VP_BALANCE] - (0.5f + 0.1f * 0.45f)) < 1e-5f, "REL voice 1: %.4f", (double)pan[0].f[VP_BALANCE]);
    CHECK(fabsf(pan[1].f[VP_BALANCE] - (0.3f - 0.1f * 0.35f)) < 1e-5f, "REL voice 2 goes the other way: %.4f",
          (double)pan[1].f[VP_BALANCE]);
    macro_turn(&s, &C, 1000);
    CHECK(fabsf(pan[0].f[VP_BALANCE] - 0.8f) < 1e-6f && fabsf(pan[1].f[VP_BALANCE] - 0.2f) < 1e-6f,
          "REL stays inside the ranges: %.3f %.3f", (double)pan[0].f[VP_BALANCE], (double)pan[1].f[VP_BALANCE]);
    pan[0].f[VP_BALANCE] = 0.05f;               /* outside (below MIN 0.35): walks in, no jump */
    macro_turn(&s, &C, 5);
    CHECK(fabsf(pan[0].f[VP_BALANCE] - (0.05f + 0.05f * 0.45f)) < 1e-5f, "REL from outside: %.4f (no jump)",
          (double)pan[0].f[VP_BALANCE]);
    for (i = 0; i < 100; i++)                    /* (1 % of 0.45 a detent: about 62 to get in) */
        macro_turn(&s, &C, 1);
    CHECK(pan[0].f[VP_BALANCE] >= 0.35f && pan[0].f[VP_BALANCE] <= 0.8f, "REL walked in: %.3f", (double)pan[0].f[VP_BALANCE]);
    CHECK(macro_shown(&s, &C) >= 0.0f && macro_shown(&s, &C) <= 1.0f, "REL shows the targets' mean place");

    /* ALL: Multiply on every voice, 20..70 % */
    fresh();
    memset(&s, 0, sizeof s);
    macro_learn(&s, MT_PARAM, MV_ALL, VP_MULTIPLY, 0, 0.2f, 0.7f);
    s.mode = MM_ABS;
    macro_turn(&s, &C, 50);
    for (i = 0; i < (int)MX_VOICES; i++)
        CHECK(fabsf(pan[i].f[VP_MULTIPLY] - 0.45f) < 1e-5f, "ALL: voice %d at %.3f", i + 1, (double)pan[i].f[VP_MULTIPLY]);
    macro_label(&s, t);
    CHECK(!strcmp(t, "MULT ALL"), "label %s", t);

    /* a cable's amount: 0 -> +100 */
    fresh();
    matrix_set_src(&mx, 2, D_DYN, 0, SRC_OFS);
    mx.r[2][D_DYN].c[0].amt = 0;
    memset(&s, 0, sizeof s);
    macro_learn(&s, MT_CABLE, 2, D_DYN, 0, 0.0f, 100.0f);
    s.mode = MM_ABS;
    macro_turn(&s, &C, 25);
    CHECK(mx.r[2][D_DYN].c[0].amt == 25, "a cable faded in: %d", mx.r[2][D_DYN].c[0].amt);
    macro_label(&s, t);
    CHECK(!strcmp(t, "C3 DYN CV"), "label %s", t);
    /* REL on a narrow range (100 -> 50: half a percent a detent, the amount's thousandths: decision 35) */
    memset(&s, 0, sizeof s);
    macro_learn(&s, MT_CABLE, 2, D_DYN, 0, 100.0f, 50.0f);
    mx.r[2][D_DYN].c[0].amt = 60;
    for (i = 0; i < 10; i++)
        macro_turn(&s, &C, 1);
    CHECK(cable_milli(&mx.r[2][D_DYN].c[0]) == 550, "REL cable towards MAX: %d", (int)cable_milli(&mx.r[2][D_DYN].c[0]));
    for (i = 0; i < 10; i++)
        macro_turn(&s, &C, 1);
    CHECK(cable_milli(&mx.r[2][D_DYN].c[0]) == 500, "REL cable at MAX: %d", (int)cable_milli(&mx.r[2][D_DYN].c[0]));
    for (i = 0; i < 20; i++)
        macro_turn(&s, &C, -1);
    CHECK(cable_milli(&mx.r[2][D_DYN].c[0]) == 600, "REL cable back: %d", (int)cable_milli(&mx.r[2][D_DYN].c[0]));
    /* narrower (100 -> 99: a hundredth of a percent a detent): a thousandth a detent at least, both ways, never stuck */
    memset(&s, 0, sizeof s);
    macro_learn(&s, MT_CABLE, 2, D_DYN, 0, 100.0f, 99.0f);
    mx.r[2][D_DYN].c[0].amt = 100;
    for (i = 0; i < 3; i++)
        macro_turn(&s, &C, 1);
    CHECK(cable_milli(&mx.r[2][D_DYN].c[0]) == 997, "REL cable, a thousandth a detent: %d",
          (int)cable_milli(&mx.r[2][D_DYN].c[0]));
    for (i = 0; i < 20; i++)
        macro_turn(&s, &C, 1);
    CHECK(cable_milli(&mx.r[2][D_DYN].c[0]) == 990, "REL cable, at MAX: %d", (int)cable_milli(&mx.r[2][D_DYN].c[0]));
    for (i = 0; i < 4; i++)
        macro_turn(&s, &C, -1);
    CHECK(cable_milli(&mx.r[2][D_DYN].c[0]) == 994, "REL cable, back: %d", (int)cable_milli(&mx.r[2][D_DYN].c[0]));
    /* ABS to a fraction of a percent: 0 -> 1 % at a quarter, 0.25 %: +0.003 (rounded to the thousandth) */
    memset(&s, 0, sizeof s);
    macro_learn(&s, MT_CABLE, 2, D_DYN, 0, 0.0f, 1.0f);
    s.mode = MM_ABS;
    macro_turn(&s, &C, 25);
    CHECK(cable_milli(&mx.r[2][D_DYN].c[0]) == 3, "ABS, a fine amount: %d", (int)cable_milli(&mx.r[2][D_DYN].c[0]));
    CHECK(fabsf(mt_get(&C, &s.t[0], 2) - 0.3f) < 1e-5f, "read back in %%: %.3f", (double)mt_get(&C, &s.t[0], 2));

    /* an FX parameter: the plate's DECAY 0.6 -> 0.9, ABS; the label */
    memset(&s, 0, sizeof s);
    fxp[FXP_RDECAY] = 0.6f;
    macro_learn(&s, MT_FX, 0, FXP_RDECAY, 0, 0.6f, 0.9f);
    s.mode = MM_ABS;
    macro_turn(&s, &C, 50);
    CHECK(fabsf(fxp[FXP_RDECAY] - 0.75f) < 1e-5f, "an FX target: %.3f", (double)fxp[FXP_RDECAY]);
    macro_turn(&s, &C, 1000);
    CHECK(fxp[FXP_RDECAY] == 0.9f, "FX in its range");
    macro_label(&s, t);
    CHECK(!strcmp(t, "REV DEC"), "label %s", t);
    s.mode = MM_REL;
    macro_turn(&s, &C, -10);
    CHECK(fabsf(fxp[FXP_RDECAY] - 0.87f) < 1e-5f, "REL on FX: %.3f", (double)fxp[FXP_RDECAY]);

    /* an LFO's parameter: LFO 2's rate 0.3 -> 0.7, ABS; the label */
    memset(&s, 0, sizeof s);
    macro_learn(&s, MT_LFO, 0, LFP_RATE + 1, 0, 0.3f, 0.7f);
    s.mode = MM_ABS;
    macro_turn(&s, &C, 50);
    CHECK(fabsf(lfp[LFP_RATE + 1] - 0.5f) < 1e-5f, "an LFO target: %.3f", (double)lfp[LFP_RATE + 1]);
    macro_label(&s, t);
    CHECK(!strcmp(t, "LF2 RATE"), "label %s", t);

    /* four at most; remove */
    memset(&s, 0, sizeof s);
    for (i = 0; i < 5; i++)
        macro_learn(&s, MT_PARAM, 0, (uint8_t)(VP_RISE + i), 0, 0.0f, 1.0f);
    CHECK(s.n == 4, "%d targets: four at most", s.n);
    CHECK(!macro_learn(&s, MT_PARAM, 1, VP_LEVEL, 0, 0.0f, 1.0f), "a fifth refused");
    macro_remove(&s, 1);
    CHECK(s.n == 3 && s.t[1].idx == VP_SLOPE_RESP, "remove the second: the rest move up");
    macro_label(&s, t);
    CHECK(!strcmp(t, "RISE 1 +"), "label with other parameters: %s", t);
    {
        macros_t m;
        macros_init(&m);
        m.p[0].s[0] = s;
        CHECK(macros_ok(&m), "macros make sense");
        m.p[0].s[0].t[0].idx = 200;
        CHECK(!macros_ok(&m), "a bad target refused");
    }
    return done("macro");
}
