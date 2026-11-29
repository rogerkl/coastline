/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* PATCH and CABLES (DESIGN.md section 7; LFO, and LFO again to switch).
 *   PATCH: the selected voice's 15 inputs, a row each: its normal (N) and two cables (A, B), each a source and an
 *          amount. K1 the row, K2 the slot, K3 the source (audio sources first on the audio rows; PRESETS a group at a
 *          time), K4 the amount (on N: the normal on or off). OCT- clears the slot (and after "patch from here", on an
 *          empty slot, goes back to EDIT); OCT+ switches its cable off and on. Gate rows carry a small pulse, rows that
 *          close a loop an @. ALGORITHM picks the voice.
 *   CABLES: every cable in the project, by voice and row. SELECT or K1 scroll, K4 the amount, OCT+ off and on; LFO goes
 *          back to PATCH at the selected cable.
 *   Patch from here: on an EDIT or ENV page, OCT+ held + a knob opens PATCH at that knob's input, slot A.
 * Part of app.c (the unity build). */

static struct {
    uint8_t row, slot, top;              /* PATCH: the row, the slot (0 N, 1 A, 2 B), the first row shown */
    uint8_t from_edit;                   /* opened by "patch from here": the group + 1 (EDIT or ENV) OCT- on an
                                          * empty slot goes back to; 0 not */
    uint16_t csel, ctop;                 /* CABLES: the selected cable, the first shown */
} pt;

#define PATCH_ROWS 9u

static void patch_show_row(void)
{
    if (pt.row < pt.top)
        pt.top = pt.row;
    if (pt.row >= pt.top + PATCH_ROWS)
        pt.top = (uint8_t)(pt.row - PATCH_ROWS + 1u);
}

static void patch_button(void)                   /* LFO: PATCH; again, CABLES; again, PATCH at the selected cable */
{
    if (set.group != GRP_PATCH) {
        set.group = GRP_PATCH;
        set.patch_page = 0;
        pt.from_edit = 0;
        return;
    }
    if (set.patch_page == 0u) {
        set.patch_page = 1;
        return;
    }
    {
        uint16_t list[MX_VOICES * NDST * 2];
        int n = matrix_list(&prj.mx, list, (int)(sizeof list / sizeof list[0]));
        if (n > 0 && pt.csel < n) {
            uint16_t c = list[pt.csel];
            select_voice(c >> 8);
            pt.row = (uint8_t)((c >> 1) & 0x7Fu);
            pt.slot = (uint8_t)(1u + (c & 1u));
            patch_show_row();
        }
    }
    set.patch_page = 0;
}

/* EDIT's knobs to their inputs (patch from here) */
static int knob_row(const knob_t *k)
{
    switch (k->idx) {
    case VP_PITCH:
    case VP_FINE:
        return D_VOCT;
    case VP_LINFM:
        return D_LINFM;
    case VP_OVERTONE:
    case VP_OVT_ATT:
        return D_OVT;
    case VP_MULTIPLY:
    case VP_MULT_ATT:
        return D_MULT;
    case VP_RISE:
    case VP_FALL:
        return D_TIME;
    case K_MODE:
        return D_CYCLE;
    case VP_DECAY:
        return D_DECAY;
    case VP_BALANCE:
        return D_BALCV;
    case VP_DYNAMICS:
        return D_DYN;
    case VP_MATH_ATT:
        return D_MATH2;
    case VP_LEVEL:
        return D_LEVEL;
    case VP_PAN:
        return D_PAN;
    default:
        return -1;
    }
}

static void patch_from_here(uint32_t enc)
{
    int d = knob_row(&KNOBS[voice_page()][enc - EN_K1]);
    if (d < 0) {
        app_say("NO CV", "INPUT");
        return;
    }
    pt.from_edit = (uint8_t)(set.group + 1u);
    set.group = GRP_PATCH;
    set.patch_page = 0;
    pt.row = (uint8_t)d;
    pt.slot = 1;
    patch_show_row();
}

/* the inputs whose knob scales what comes in, cables too (as on the 0-Coast): LIN FM, OVT CV, MULT CV, MATH CH2. At 0
 * (the default for three of them) a cable there does nothing: PATCH shows the knob and its N slot's K4 sets it. The
 * mix's rows (LEVEL, PAN, SEND: decision 31) show theirs the same way; there the knob is the offset the cables add to */
static int row_knob(int d)
{
    return d == D_LINFM ? VP_LINFM : d == D_OVT ? VP_OVT_ATT : d == D_MULT ? VP_MULT_ATT : d == D_MATH2 ? VP_MATH_ATT :
           d == D_LEVEL ? VP_LEVEL : d == D_PAN ? VP_PAN : d == D_SEND ? VP_SEND : -1;
}

static int row_shut(uint32_t v, int d)           /* the row's knob is at 0: its cables are silent */
{
    int k = row_knob(d);
    return k >= 0 && dst_kind(d) != DK_MIX && prj.panel[v].f[k] == 0.0f;
}

static void patch_oct(uint32_t b)                /* OCT-: clear (or back); OCT+: the cable (N: the normal) off and on */
{
    if (set.patch_page == 0u) {
        row_t *r = &prj.mx.r[set.voice][pt.row];
        cable_t *c = pt.slot ? &r->c[pt.slot - 1u] : 0;
        if (b == B_OCTDN) {
            if (c && c->src != SRC_NONE) {
                c->src = SRC_NONE;
                cable_set_milli(c, 0);
                c->on = 0;
                set_dirty = 1;
            } else if (pt.from_edit) {
                set.group = (uint8_t)(pt.from_edit - 1u);
                pt.from_edit = 0;
            }
        } else if (c && c->src != SRC_NONE) {
            c->on ^= 1u;
            set_dirty = 1;
        } else if (!c && dst_normal(pt.row) && pt.row != D_VOCT) {
            r->n ^= 1u;                          /* (1V/OCT's stays on) */
            set_dirty = 1;
        }
    } else if (b == B_OCTUP) {
        uint16_t list[MX_VOICES * NDST * 2];
        int n = matrix_list(&prj.mx, list, (int)(sizeof list / sizeof list[0]));
        if (pt.csel < n) {
            uint16_t c = list[pt.csel];
            prj.mx.r[c >> 8][(c >> 1) & 0x7Fu].c[c & 1u].on ^= 1u;
            set_dirty = 1;
        }
    }
}

static void patch_turn(uint32_t enc, int32_t e)
{
    if (set.patch_page == 1u) {                  /* CABLES */
        uint16_t list[MX_VOICES * NDST * 2];
        int n = matrix_list(&prj.mx, list, (int)(sizeof list / sizeof list[0]));
        if (n == 0)
            return;
        if (enc == EN_SELECT || enc == EN_K1) {
            pt.csel = (uint16_t)clamp((int32_t)pt.csel + e, 0, n - 1);
        } else if (enc == EN_K4 && pt.csel < n) {
            uint16_t c = list[pt.csel];
            cable_t *cb = &prj.mx.r[c >> 8][(c >> 1) & 0x7Fu].c[c & 1u];
            cable_set_milli(cb, amt_step(cable_milli(cb), accel(e)));
            set_dirty = 1;
        }
        return;
    }
    {
        row_t *r = &prj.mx.r[set.voice][pt.row];
        cable_t *c = pt.slot ? &r->c[pt.slot - 1u] : 0;
        int audio = dst_kind(pt.row) == DK_AUDIO;
        switch (enc) {
        case EN_K1:
        case EN_SELECT:
            pt.row = (uint8_t)clamp((int32_t)pt.row + e, 0, NDST - 1);
            patch_show_row();
            return;
        case EN_K2:
            pt.slot = (uint8_t)clamp((int32_t)pt.slot + e, 0, 2);
            return;
        case EN_K3:
        case EN_PRESET:
            if (!c)
                return;
        {
            uint32_t was = c->src;
            matrix_set_src(&prj.mx, set.voice, pt.row, pt.slot - 1,
                           enc == EN_K3 ? src_pick(c->src, e, audio) : src_group_jump(c->src, e, audio));
            if (c->src == SRC_NONE) {
                cable_set_milli(c, 0);
                c->on = 0;
            } else if (was == SRC_NONE && row_shut(set.voice, pt.row)) {   /* patched into a closed input */
                char t[24];
                t[0] = 0;
                text_cat(t, knob_of(row_knob(pt.row))->name);
                text_cat(t, " AT 0%");
                app_say(t, "N + K4 OPENS IT");
            }
            break;
        }
        case EN_K4:
            if (!c && row_knob(pt.row) >= 0) {   /* N: the input's knob */
                int vp = row_knob(pt.row);
                const knob_t *k = knob_of(vp);
                float before = prj.panel[set.voice].f[vp];
                knob_turn(&prj.panel[set.voice], k, e);
                learn_param(set.voice, vp, before, prj.panel[set.voice].f[vp]);
            } else if (!c) {
                if (dst_normal(pt.row) && pt.row != D_VOCT)
                    r->n = e > 0;                /* the normal on or off (1V/OCT's stays on) */
            } else if (c->src != SRC_NONE) {
                float before = (float)cable_milli(c) * 0.1f;   /* (in %, as the macros and locks have it) */
                cable_set_milli(c, amt_step(cable_milli(c), accel(e)));   /* (finer near 0: decision 35) */
                learn_cable(set.voice, pt.row, pt.slot - 1, before, (float)cable_milli(c) * 0.1f);   /* (a macro or
                                                                                               * lock learning takes it) */
            }
            break;
        default:
            return;
        }
        set_dirty = 1;
    }
}

/* ------------------------------------------------------------------- draw --- */
static void cable_text(const cable_t *c, char *t, int with_amt)   /* "2.SLP +0.62", "LF1.SIN +0.004" */
{
    char u[12];
    src_name(c->src, t);
    if (c->src == SRC_NONE) {
        t[0] = '-';
        t[1] = 0;
        return;
    }
    if (with_amt) {
        text_cat(t, " ");
        amt_text(cable_milli(c), u);
        text_cat(t, u);
    }
}

static void gate_icon(int32_t x, int32_t y, uint16_t c)   /* a small pulse */
{
    cv_line(x, y + 7, x + 2, y + 7, c);
    cv_line(x + 2, y + 7, x + 2, y + 2, c);
    cv_line(x + 2, y + 2, x + 5, y + 2, c);
    cv_line(x + 5, y + 2, x + 5, y + 7, c);
    cv_line(x + 5, y + 7, x + 7, y + 7, c);
}

static void draw_patch_rows(void)
{
    uint16_t vc = VOICE_RGB[set.voice];
    char t[64], u[16];                           /* (t: "KNOB 100%: THE CABLES ARE SILENT (N + K4)  NOW 100%") */
    uint32_t i;
    cv_begin(240, 144, C_BLACK);
    cv_text(4, 0, &FONT_T, "INPUT", C_DIM);
    cv_text(68, 0, &FONT_T, "N", C_DIM);
    cv_text(84, 0, &FONT_T, "A", C_DIM);
    cv_text(160, 0, &FONT_T, "B", C_DIM);
    for (i = 0; i < PATCH_ROWS && pt.top + i < NDST; i++) {
        uint32_t d = pt.top + i, s;
        const row_t *r = &prj.mx.r[set.voice][d];
        int32_t y = 14 + (int32_t)i * 14, sel = d == pt.row;
        if (sel)
            cv_rect(0, y - 1, 240, 14, C_LINE);
        cv_text(4, y, &FONT_T, dst_name((int)d), sel ? C_WHITE : C_GRAY);
        if (dst_kind((int)d) == DK_GATE)
            gate_icon(54, y + 1, C_GRAY);
        if (matrix_loop(&prj.mx, (int)set.voice, (int)d))
            cv_text(54, y, &FONT_T, "@", C_AMB);
        if (dst_normal((int)d)) {                /* N: lit when on */
            cv_rect(66, y + 2, 9, 9, r->n ? vc : C_LINE);
            if (sel && pt.slot == 0u)
                cv_rect(64, y, 13, 1, C_WHITE);
        }
        for (s = 0; s < 2u; s++) {
            const cable_t *c = &r->c[s];
            int32_t x = s ? 160 : 84;
            cable_text(c, t, 1);
            if (sel && pt.slot == s + 1u)
                cv_rect(x - 2, y - 1, 74, 14, C_DIM);
            cv_text(x, y, &FONT_T, t, c->src == SRC_NONE ? C_DIM : !c->on ? C_GRAY :
                                      row_shut(set.voice, (int)d) ? C_AMB : C_WHITE);   /* (highlighted: its knob at 0) */
        }
    }
    cv_blit(0, 22);
    cv_begin(240, 74, C_BLACK);                  /* the selected slot, in words */
    {
        const row_t *r = &prj.mx.r[set.voice][pt.row];
        t[0] = 0;
        text_cat(t, dst_name(pt.row));
        text_cat(t, pt.slot == 0u ? "  N " : pt.slot == 1u ? "  A " : "  B ");
        if (pt.slot == 0u) {
            text_cat(t, !dst_normal(pt.row) ? "NONE" : r->n ? "ON" : "OFF");
        } else {
            const cable_t *c = &r->c[pt.slot - 1u];
            cable_text(c, u, 1);
            text_cat(t, u);
            if (c->src != SRC_NONE && !c->on)
                text_cat(t, " OFF");
        }
        cv_text(6, 2, &FONT_XS, t, C_WHITE);
        if (row_knob(pt.row) >= 0) {             /* the input's knob: it scales the cables too (the mix's: their offset) */
            const knob_t *k = knob_of(row_knob(pt.row));
            int shut = row_shut(set.voice, pt.row);
            t[0] = 0;
            text_cat(t, "KNOB ");
            knob_value(&prj.panel[set.voice], k, u);
            text_cat(t, u);
            text_cat(t, shut ? ": THE CABLES ARE SILENT (N + K4)" : "");
            if (dst_kind(pt.row) == DK_MIX && matrix_row_on(&prj.mx, (int)set.voice, pt.row)) {
                voice_panel_t now = prj.panel[set.voice];   /* where the cables have it now */
                now.f[row_knob(pt.row)] = mix_now[set.voice][pt.row - D_LEVEL];
                knob_value(&now, k, u);
                text_cat(t, "  NOW ");
                text_cat(t, u);
            }
            cv_text(6, 18, &FONT_T, t, shut ? C_AMB : C_GRAY);
        }
        if (matrix_loop(&prj.mx, (int)set.voice, pt.row))
            cv_text(6, 30, &FONT_T, "@ A LOOP: ONE BLOCK LATE, AS EVERY VOICE'S OUTPUT", C_AMB);
        cv_text(6, 44, &FONT_T, pt.slot == 0u && row_knob(pt.row) >= 0 ? "K1 ROW  K2 SLOT  K4 THE INPUT'S KNOB" :
                                "K1 ROW  K2 SLOT  K3 SOURCE  K4 AMOUNT", C_GRAY);
        cv_text(6, 57, &FONT_T, "PRESETS GROUP  OCT- CLEAR  OCT+ OFF/ON", C_DIM);
    }
    cv_blit(0, 166);
}

static void draw_cables(void)
{
    uint16_t list[MX_VOICES * NDST * 2];
    int n = matrix_list(&prj.mx, list, (int)(sizeof list / sizeof list[0])), i;
    char t[32], u[16];
    if (pt.csel >= n && n > 0)
        pt.csel = (uint16_t)(n - 1);
    if (pt.csel < pt.ctop)
        pt.ctop = pt.csel;
    if (pt.csel >= pt.ctop + 13u)
        pt.ctop = (uint16_t)(pt.csel - 12u);
    for (i = 0; i < 13; i++) {                   /* 13 rows over two strips: 9, then 4 */
        int idx = pt.ctop + i;
        int32_t y = (i < 9 ? i : i - 9) * 16;
        if (i == 0)
            cv_begin(240, 144, C_BLACK);
        else if (i == 9)
            cv_begin(240, 74, C_BLACK);
        if (n == 0 && i == 0)
            cv_text(6, 2, &FONT_XS, "NO CABLES: THE NORMALS ONLY", C_GRAY);
        if (idx < n) {
            uint16_t c = list[idx];
            uint32_t v = c >> 8, d = (c >> 1) & 0x7Fu, s = c & 1u;
            const cable_t *cb = &prj.mx.r[v][d].c[s];
            int sel = idx == pt.csel;
            if (sel)
                cv_rect(0, y, 240, 16, C_LINE);
            cv_rect(4, y + 2, 12, 12, VOICE_RGB[v]);
            fixed_text((int32_t)v + 1, 0, 0, u);
            cv_text(7, y + 2, &FONT_T, u, C_BLACK);
            t[0] = 0;
            text_cat(t, dst_name((int)d));
            text_cat(t, s ? " B " : " A ");
            cable_text(cb, u, 1);
            text_cat(t, u);
            cv_text(22, y + 1, &FONT_XS, t, cb->on ? (sel ? C_WHITE : C_HI) : C_DIM);
            if (!cb->on)
                cv_text(214, y + 2, &FONT_T, "OFF", C_GRAY);
        }
        if (i == 8)
            cv_blit(0, 22);
        else if (i == 12) {
            cv_text(6, 66 - 2, &FONT_T, "K4 AMOUNT  OCT+ OFF/ON  LFO: TO PATCH", C_DIM);
            cv_blit(0, 166);
        }
    }
}

static void draw_patch(void)
{
    static const char *const TABS[2] = {"PATCH", "CABLES"};
    static const char *const TAG[NVOICES] = {"V1", "V2", "V3", "V4"};
    draw_top(TAG[set.voice], VOICE_RGB[set.voice], TABS, 2, set.patch_page);
    if (set.patch_page == 0u)
        draw_patch_rows();
    else
        draw_cables();
}
