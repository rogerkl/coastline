/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The patch matrix (app/patch; DESIGN.md section 7): names and the source picker; slot A's cable turns a normal off
 * (not 1V/OCT's); loops are marked; a row is its normal plus its cables at the right scale; gate rows and negative
 * amounts; a cable switched off adds nothing; lane, wrap, clock and MIDI sources; where a voice's block is cut; and an
 * audio row at audio rate, exactly one block late, through two voices as the app runs them. Built by test/run.sh */
#include "test.h"
#include "eval.h"

static void ctx_zero(srcctx_t *c)
{
    uint32_t i;
    memset(c, 0, sizeof *c);
    for (i = 0; i < MX_LANES; i++) {
        c->ov[i] = -1;
        c->wrap_ago[i] = 100000u;
    }
}

int main(void)
{
    static float bufs[MX_VOICES][8][256], row[256];
    matrix_t m;
    srcctx_t c;
    char t[16];
    uint32_t v, o;
    lane_t lb;
    voice_in_t in;

    /* names */
    src_name(SRC_V(0, VO_SLP), t);
    CHECK(!strcmp(t, "1.SLP"), "1.SLP: %s", t);
    src_name(SRC_L(3, LO_CV), t);
    CHECK(!strcmp(t, "2B.CV"), "2B.CV: %s", t);
    src_name(SRC_L(6, LO_GT), t);
    CHECK(!strcmp(t, "4A.GT"), "4A.GT: %s", t);
    src_name(SRC_M(0, MO_VEL), t);
    CHECK(!strcmp(t, "M1.VEL"), "M1.VEL: %s", t);
    src_name(SRC_CLK, t);
    CHECK(!strcmp(t, "CLK"), "CLK: %s", t);
    src_name(SRC_OFS, t);
    CHECK(!strcmp(t, "OFS"), "OFS: %s", t);
    CHECK(NSRC == 99u, "%u sources (98 and none)", (unsigned)NSRC);
    /* the LFOs, after OFS: their assignable wave named by its shape */
    src_name(SRC_LFO(0, 0), t);
    CHECK(!strcmp(t, "LF1.SIN"), "LF1.SIN: %s", t);
    src_name(SRC_LFO(3, 1), t);
    CHECK(!strcmp(t, "LF4.SQR"), "LF4.SQR: %s", t);
    src_name(SRC_LFO(1, 2), t);
    CHECK(!strcmp(t, "LF2.ASG"), "no shapes registered: LF2.ASG (%s)", t);
    {
        static const uint8_t SH[4] = {LSH_RAMP, LSH_TRI, LSH_SAW, LSH_TRAP};
        src_lfo_shapes(SH);
        src_name(SRC_LFO(1, 2), t);
        CHECK(!strcmp(t, "LF2.TRI"), "the assignable wave by its shape: %s", t);
        src_lfo_shapes(0);
    }
    CHECK(src_lfo(SRC_LFO(2, 1)) == 2 && src_lfo(SRC_OFS) == -1 && src_voice(SRC_LFO(0, 0)) == -1, "src_lfo");

    /* the picker: audio rows list the audio sources first; a group at a time */
    CHECK(src_pick(SRC_NONE, 1, 1) == SRC_V(0, VO_TRI) && src_pick(SRC_V(0, VO_SLP), 1, 1) == SRC_V(0, VO_DYN) &&
          src_pick(SRC_V(0, VO_DYN), 1, 1) == SRC_V(1, VO_TRI), "audio rows: TRI SQR SLP DYN of each voice first");
    CHECK(src_pick(SRC_V(0, VO_SLP), 1, 0) == SRC_V(0, VO_EOC), "control rows: in order");
    CHECK(src_pick(SRC_NONE, -1, 0) == SRC_NONE && src_pick(SRC_LFO(3, 2), 1, 0) == SRC_LFO(3, 2),
          "the picker stops at its ends");
    CHECK(src_pick(SRC_OFS, 1, 0) == SRC_LFO(0, 0) && src_group_jump(SRC_OFS, 1, 0) == SRC_LFO(0, 0),
          "the LFOs after OFS, a group of their own");
    CHECK(src_group_jump(SRC_V(0, VO_EOC), 1, 0) == SRC_V(1, VO_TRI), "group jump: voice 1 -> voice 2");
    CHECK(src_group_jump(SRC_V(3, VO_TRI), 1, 0) == SRC_L(0, LO_CV), "group jump: voice 4 -> lanes 1A/1B");
    CHECK(src_group_jump(SRC_L(1, LO_MOD), -1, 0) == SRC_L(0, LO_CV), "group jump back: to the group's first");
    CHECK(src_group_jump(SRC_L(0, LO_CV), -1, 0) == SRC_V(3, VO_TRI), "group jump back from a first: the group before");

    /* the normals, and slot A turning one off */
    matrix_init(&m);
    CHECK(m.r[1][D_MULT].n && m.r[1][D_VOCT].n && !m.r[1][D_LINFM].n, "the normals on, none where there are none");
    matrix_set_src(&m, 1, D_MULT, 1, SRC_OFS);
    CHECK(m.r[1][D_MULT].n, "slot B leaves the normal on");
    matrix_set_src(&m, 1, D_MULT, 0, SRC_V(0, VO_SLP));
    CHECK(!m.r[1][D_MULT].n && m.r[1][D_MULT].c[0].amt == 100 && m.r[1][D_MULT].c[0].on, "slot A turns it off; +100 %%, on");
    matrix_set_src(&m, 1, D_VOCT, 0, SRC_V(0, VO_SLP));
    CHECK(m.r[1][D_VOCT].n, "1V/OCT's normal stays on");
    CHECK(matrix_ok(&m), "the matrix makes sense");

    /* loops */
    CHECK(!matrix_loop(&m, 1, D_MULT), "1 -> 2: no loop");
    matrix_set_src(&m, 0, D_OVT, 0, SRC_V(1, VO_DYN));
    CHECK(matrix_loop(&m, 1, D_MULT) && matrix_loop(&m, 0, D_OVT), "1 -> 2 -> 1: both rows marked");
    m.r[0][D_OVT].c[0].on = 0;
    CHECK(!matrix_loop(&m, 1, D_MULT), "a cable off closes no loop");
    matrix_set_src(&m, 2, D_LINFM, 0, SRC_V(2, VO_SLP));
    CHECK(matrix_loop(&m, 2, D_LINFM), "a voice into itself: a loop");
    {
        uint16_t list[64];
        int n = matrix_list(&m, list, 64);
        CHECK(n == 5 && list[0] == (0 << 8 | D_OVT << 1 | 0) && list[4] == (2 << 8 | D_LINFM << 1 | 0),
              "the cables, by voice, row and slot: %d", n);
    }

    /* the mix's rows (decision 31): after RND CLOCK, no normal, read by the mix; they close no loop */
    CHECK(NDST == 18 && D_LEVEL == 15 && D_PAN == 16 && D_SEND == 17 && NDST_PJ03 == 15u, "18 rows, the three appended");
    CHECK(!strcmp(dst_name(D_LEVEL), "LEVEL") && !strcmp(dst_name(D_PAN), "PAN") && !strcmp(dst_name(D_SEND), "SEND"),
          "their names");
    CHECK(dst_kind(D_LEVEL) == DK_MIX && dst_kind(D_PAN) == DK_MIX && dst_kind(D_SEND) == DK_MIX &&
          !dst_normal(D_LEVEL) && !dst_normal(D_PAN) && !dst_normal(D_SEND), "the mix's, no normals");
    CHECK(!m.r[3][D_PAN].n && !matrix_row_on(&m, 3, D_PAN), "PAN: empty");
    matrix_set_src(&m, 3, D_PAN, 0, SRC_LFO(0, 0));
    CHECK(!m.r[3][D_PAN].n && matrix_row_on(&m, 3, D_PAN) && m.r[3][D_PAN].c[0].amt == 100, "an LFO into PAN");
    matrix_set_src(&m, 2, D_LEVEL, 0, SRC_V(2, VO_DYN));
    CHECK(!matrix_loop(&m, 2, D_LEVEL), "a voice into its own LEVEL: no loop");
    matrix_set_src(&m, 0, D_SEND, 0, SRC_V(1, VO_CON));
    matrix_set_src(&m, 1, D_SEND, 0, SRC_V(0, VO_CON));
    CHECK(!matrix_loop(&m, 0, D_SEND) && !matrix_loop(&m, 1, D_SEND) && !matrix_loop(&m, 1, D_MULT),
          "1 -> 2's SEND, 2 -> 1's SEND: no loop");
    m.r[3][D_PAN].c[0].on = 0;
    CHECK(!matrix_row_on(&m, 3, D_PAN), "a cable off: the row isn't on");
    CHECK(matrix_ok(&m), "the matrix makes sense");

    /* a row's sum: the normal (when on) and the cables */
    ctx_zero(&c);
    for (v = 0; v < MX_VOICES; v++)
        for (o = 0; o < 8u; o++) {
            uint32_t i;
            for (i = 0; i < 256u; i++)
                bufs[v][o][i] = (float)(v * 10u + o);   /* voice v's output o: 10 v + o volts */
            c.vout[v][o] = bufs[v][o];
        }
    lane_default(&lb);
    matrix_init(&m);
    matrix_set_src(&m, 1, D_MULT, 0, SRC_V(0, VO_SLP));     /* 2 V */
    m.r[1][D_MULT].c[0].amt = 50;
    matrix_set_src(&m, 1, D_MULT, 1, SRC_OFS);
    m.r[1][D_MULT].c[1].amt = -10;                          /* -0.8 V */
    eval_inputs(&m, 1, &lb, &c, 0, &in);
    CHECK(fabs((double)in.multiply_cv - 0.2) < 1e-5 && (in.patched & IN_MULT_CV), "MULT CV: %.3f V, normal off",
          (double)in.multiply_cv);
    m.r[1][D_MULT].n = 1;
    eval_inputs(&m, 1, &lb, &c, 0, &in);
    CHECK(!(in.patched & IN_MULT_CV), "the normal back on (the voice adds Slope to the cables)");
    m.r[1][D_MULT].c[1].on = 0;
    CHECK(fabs((double)row_cables(&m, 1, D_MULT, &c, 0) - 1.0) < 1e-5, "a cable off adds nothing");
    /* gate rows: a negative amount from a positive source never fires */
    m.r[1][D_GATE].n = 0;
    matrix_set_src(&m, 1, D_GATE, 0, SRC_OFS);
    m.r[1][D_GATE].c[0].amt = -100;
    eval_inputs(&m, 1, &lb, &c, 0, &in);
    CHECK(in.gate < GATE_ON, "OFS at -100 %% into CONTOUR GATE: %.1f V, below the threshold", (double)in.gate);

    /* the amount's thousandths (decision 35): in the byte that held only on, so what was saved before reads the same */
    {
        cable_t k;
        uint8_t raw[3] = {(uint8_t)SRC_OFS, (uint8_t)(int8_t)-37, 1u};
        int32_t x, y;
        CHECK(sizeof(cable_t) == 3u && sizeof(row_t) == 7u, "a cable 3 bytes, a row 7 (the formats unchanged)");
        memcpy(&k, raw, 3);
        CHECK(k.src == SRC_OFS && k.on == 1u && k.fine == 0 && cable_milli(&k) == -370 && cable_ok(&k),
              "a cable saved before: on, -0.37, no thousandths");
        raw[2] = 0u;
        memcpy(&k, raw, 3);
        CHECK(k.on == 0u && cable_milli(&k) == -370, "off");
        cable_set_milli(&k, -45);
        CHECK(k.amt == -4 && k.fine == -5 && k.on == 0u && cable_milli(&k) == -45 && cable_ok(&k), "-0.045: -4, -5");
        cable_set_milli(&k, 1007);
        CHECK(cable_milli(&k) == 1000 && k.fine == 0, "clamped at +1.000");
        k.on = 1u;
        k.fine = 3;
        CHECK(!cable_ok(&k), "+1.003 refused");
        k.amt = 50;
        k.fine = -9;
        CHECK(cable_ok(&k) && cable_milli(&k) == 491, "a thousandths' byte of either sign reads (+0.491)");
        CHECK(amt_step(0, 1) == 1 && amt_step(0, 8) == 8 && amt_step(95, 8) == 130 && amt_step(99, 1) == 100 &&
              amt_step(100, 1) == 110 && amt_step(105, 1) == 110 && amt_step(110, -1) == 100 && amt_step(100, -1) == 99 &&
              amt_step(105, -1) == 100, "K4 up and down: by 0.001 within +-0.100, by 0.01 beyond, to the hundredth");
        CHECK(amt_step(0, -1) == -1 && amt_step(-99, -1) == -100 && amt_step(-100, -1) == -110 &&
              amt_step(-105, 1) == -100 && amt_step(-105, -1) == -110 && amt_step(-100, 1) == -99,
              "the same below 0");
        CHECK(amt_step(990, 8) == 1000 && amt_step(-995, -3) == -1000, "stops at +-1.000");
        x = 0;
        for (y = 0; y < 150; y++)
            x = amt_step(x, 1);
        for (y = 0; y < 150; y++)
            x = amt_step(x, -1);
        CHECK(x == 0, "150 detents up (+0.600) and down: back at 0 (%d)", (int)x);
        /* a slight vibrato: +0.004 x OFS (8 V) into 1V/OCT: 32 mV, 38 cents; 1 % would have been 80 mV */
        matrix_init(&m);
        matrix_set_src(&m, 0, D_VOCT, 0, SRC_OFS);
        cable_set_milli(&m.r[0][D_VOCT].c[0], 4);
        CHECK(matrix_ok(&m), "a fine amount makes sense");
        CHECK(fabs((double)row_cables(&m, 0, D_VOCT, &c, 0) - 0.032) < 1e-6, "+0.004 x 8 V: %.4f V",
              (double)row_cables(&m, 0, D_VOCT, &c, 0));
        m.r[0][D_VOCT].c[0].fine = 10;
        CHECK(!matrix_ok(&m), "ten thousandths refused");
        matrix_init(&m);
        matrix_set_src(&m, 1, D_MULT, 0, SRC_V(0, VO_SLP));
        m.r[1][D_MULT].c[0].amt = 50;
        matrix_set_src(&m, 1, D_MULT, 1, SRC_OFS);
        m.r[1][D_MULT].c[1].amt = -10;
    }

    /* lanes: the gate from the change list, a key over it, the wrap pulse; the clock; MIDI */
    {
        lane_change_t ch[2];
        ch[0].off = 100;
        ch[0].o.cv = 0.5f;
        ch[0].o.gate = GATE_V;
        ch[0].o.mod = 4.0f;
        ch[0].o.wrap = 1;
        c.lch[6] = ch;
        c.nlch[6] = 1;
        CHECK(src_at(&c, SRC_L(6, LO_GT), 50) == 0.0f && src_at(&c, SRC_L(6, LO_GT), 150) == GATE_V,
              "4A.GT from its changes");
        CHECK(src_at(&c, SRC_L(6, LO_MOD), 150) == 4.0f, "4A.MOD");
        CHECK(src_at(&c, SRC_L(6, LO_WRP), 100) == GATE_V && src_at(&c, SRC_L(6, LO_WRP), 100 + WRAP_PULSE - 1) == GATE_V &&
              src_at(&c, SRC_L(6, LO_WRP), 100 + WRAP_PULSE) == 0.0f, "4A.WRP: a 5 ms pulse");
        c.wrap_ago[5] = 100;
        CHECK(src_at(&c, SRC_L(5, LO_WRP), 0) == GATE_V && src_at(&c, SRC_L(5, LO_WRP), WRAP_PULSE - 100) == 0.0f,
              "a wrap pulse from the block before ends on time");
        c.ov[6] = 60;
        CHECK(src_at(&c, SRC_L(6, LO_CV), 0) == 1.0f && src_at(&c, SRC_L(6, LO_GT), 0) == GATE_V, "a key over 4A");
        c.mute[2] = 1;
        c.lstart[2].gate = GATE_V;
        CHECK(src_at(&c, SRC_L(2, LO_GT), 0) == 0.0f, "a muted lane's gate");
        c.lstart[2].gate = 0.0f;                 /* a key on the voice's other lane: the gate only (decision 49) */
        c.lstart[2].cv = 0.5f;
        c.ovg[2] = 1;
        CHECK(src_at(&c, SRC_L(2, LO_GT), 0) == GATE_V && src_at(&c, SRC_L(2, LO_CV), 0) == 0.5f,
              "ovg: the gate up, the lane's own CV, muted too");
        c.ov[2] = 72;
        CHECK(src_at(&c, SRC_L(2, LO_CV), 0) == 2.0f && src_at(&c, SRC_L(2, LO_GT), 0) == GATE_V, "a key over it wins");
        c.ov[2] = -1;
        c.ovg[2] = 0;
        CHECK(src_at(&c, SRC_L(2, LO_GT), 0) == 0.0f, "and without it, muted again");
        c.mute[2] = 0;                           /* a released note's pitch until the lane's own next note (decision 50) */
        c.hold_cv[2] = 0.75f;
        c.hold_end[2] = 100;
        CHECK(src_at(&c, SRC_L(2, LO_CV), 0) == 0.75f && src_at(&c, SRC_L(2, LO_CV), 99) == 0.75f &&
              src_at(&c, SRC_L(2, LO_GT), 50) == 0.0f, "held: the note's pitch, the lane's gate");
        CHECK(src_at(&c, SRC_L(2, LO_CV), 100) == 0.5f, "from the lane's own note, its CV");
        c.ov[2] = 60;
        CHECK(src_at(&c, SRC_L(2, LO_CV), 0) == 1.0f, "a key over it wins");
        c.ov[2] = -1;
        c.hold_end[2] = 0;
        CHECK(src_at(&c, SRC_L(2, LO_CV), 0) == 0.5f, "none: the lane's");
        c.cl_start = 1;
        {
            uint16_t off[1] = {30};
            uint8_t lv[1] = {0};
            c.cl_off = off;
            c.cl_lv = lv;
            c.ncl = 1;
            CHECK(src_at(&c, SRC_CLK, 29) == GATE_V && src_at(&c, SRC_CLK, 30) == 0.0f, "CLK from its edges");
            CHECK(eval_next_cut(&m, 0, &c, 0, 256) == 30, "a voice cuts at the clock (RANDOM CLOCK's normal)");
            c.ncl = 0;
        }
        c.midi[2][MO_VEL] = 5.0f;
        CHECK(src_at(&c, SRC_M(2, MO_VEL), 0) == 5.0f, "M3.VEL");
        CHECK(src_at(&c, SRC_V(3, VO_DYN), 0) == 36.0f, "4.DYN from last block's buffer");
        /* cuts: a lane in a cable; a voice's output every 32 samples */
        matrix_init(&m);
        matrix_set_src(&m, 0, D_DECAY, 0, SRC_L(6, LO_MOD));
        CHECK(eval_next_cut(&m, 0, &c, 0, 256) == 100, "a cabled lane cuts the block: %u", eval_next_cut(&m, 0, &c, 0, 256));
        matrix_set_src(&m, 0, D_OVT, 0, SRC_V(2, VO_CON));
        CHECK(eval_next_cut(&m, 0, &c, 0, 256) == TICK && eval_next_cut(&m, 0, &c, 64, 256) == 96,
              "a voice's output: every %u samples", TICK);
        /* an LFO: read at any sample (its phase at the block's start and its step); every 32 samples on a control row */
        c.lfo.l[1].ph0 = 0.0f;
        c.lfo.l[1].inc = 0.25f / 100.0f;        /* a quarter cycle in 100 samples */
        c.lfo.l[1].amp = 1.0f;
        c.lfo.l[1].shape = LSH_RAMP;
        c.lfo.l[1].uni = 0;
        CHECK(fabsf(src_at(&c, SRC_LFO(1, LW_SIN), 100) - 5.0f) < 0.01f &&
              fabsf(src_at(&c, SRC_LFO(1, LW_SQR), 100) - 5.0f) < 0.01f &&
              fabsf(src_at(&c, SRC_LFO(1, LW_ASG), 100) + 2.5f) < 0.01f, "the three waves of an LFO at sample 100");
        matrix_init(&m);
        matrix_set_src(&m, 0, D_PAN, 0, SRC_LFO(1, LW_SIN));
        matrix_set_src(&m, 0, D_LEVEL, 0, SRC_LFO(1, LW_SQR));
        CHECK(eval_next_cut(&m, 0, &c, 0, 256) == 256, "an LFO into PAN and LEVEL: the voice isn't cut for it (%u)",
              eval_next_cut(&m, 0, &c, 0, 256));
        CHECK(fabsf(row_cables(&m, 0, D_PAN, &c, 100) - 5.0f) < 0.01f, "PAN's cables: the LFO at sample 100");
        matrix_set_src(&m, 0, D_DYN, 0, SRC_LFO(1, LW_SIN));
        CHECK(eval_next_cut(&m, 0, &c, 0, 256) == TICK, "an LFO in a cable: every %u samples", TICK);
        /* RANDOM CLOCK (decision 37): its cables a sample each (eval_audio, the voice's clock_audio), so no cut for
         * them, its normal off; Random's output from last block's buffer, a sample each, into an audio row too */
        c.nlch[6] = 0;                          /* (4A's change at 100 is voice 4's own cut) */
        bufs[3][VO_RND][5] = 9.5f;
        bufs[3][VO_SQR][7] = 0.0f;
        CHECK(src_at(&c, SRC_V(3, VO_RND), 0) == 37.0f && src_at(&c, SRC_V(3, VO_RND), 5) == 9.5f,
              "4.RND from last block's buffer, a sample each");
        matrix_init(&m);
        matrix_set_src(&m, 3, D_CLOCK, 0, SRC_V(3, VO_SQR));
        matrix_set_src(&m, 3, D_BALIN, 0, SRC_V(3, VO_RND));
        CHECK(eval_next_cut(&m, 3, &c, 0, 256) == 256, "4.SQR into RANDOM CLOCK: no cut (%u)",
              eval_next_cut(&m, 3, &c, 0, 256));
        CHECK(eval_audio(&m, 3, D_CLOCK, &c, row, 256) && row[0] == 31.0f && row[7] == 0.0f && row[8] == 31.0f,
              "RANDOM CLOCK's cables a sample each");
        eval_inputs(&m, 3, &lb, &c, 0, &in);
        CHECK(in.clock == 0.0f, "RANDOM CLOCK's input: its normal only (off here; the cables in clock_audio)");
        CHECK(eval_audio(&m, 3, D_BALIN, &c, row, 256) && row[0] == 37.0f && row[5] == 9.5f, "4.RND into BALANCE IN");
        m.r[3][D_CLOCK].n = 1;
        c.cl_start = 1;
        c.ncl = 0;
        CHECK(eval_next_cut(&m, 3, &c, 0, 256) == 256 && (eval_inputs(&m, 3, &lb, &c, 0, &in), in.clock == GATE_V),
              "its normal on: the clock, cut at its edges (none here)");
        bufs[3][VO_RND][5] = 37.0f;
        bufs[3][VO_SQR][7] = 31.0f;
        c.lch[6] = 0;
        c.nlch[6] = 0;
    }

    /* an audio row at audio rate, one block late: voice 1's Triangle into voice 2's LIN FM, as the app runs them (each
     * voice's outputs in two buffers by turns: the cables read last block's) */
    {
        static float out[2][MX_VOICES][7][256], y[65536 + 4096], fm_in[65536 + 4096], tri1[65536 + 4096];
        static float fmbuf[256];
        voice_t vo[2];
        voice_panel_t p;
        uint32_t blk, k, cur = 0;
        double f1 = 220.0, f2 = 1000.0, side, carrier;
        long i;
        voice_panel_default(&p);
        p.f[VP_BALANCE] = 0.0f;
        p.f[VP_LINFM] = 0.5f;
        p.cycle = 0;
        for (k = 0; k < 2u; k++)
            voice_init(&vo[k], &p, 1u + k);
        matrix_init(&m);
        matrix_set_src(&m, 1, D_LINFM, 0, SRC_V(0, VO_TRI));
        ctx_zero(&c);
        for (blk = 0; blk < (65536u + 4096u) / 256u; blk++) {
            for (k = 0; k < 2u; k++) {          /* last block's outputs as the sources */
                for (o = 0; o < 7u; o++)
                    c.vout[k][o] = out[cur ^ 1u][k][o];
            }
            for (k = 0; k < 2u; k++) {
                voice_out_t vout = {out[cur][k][0], out[cur][k][1], out[cur][k][2], out[cur][k][3], out[cur][k][4],
                                    out[cur][k][5], out[cur][k][6], 0};
                memset(&in, 0, sizeof in);
                in.voct = (float)log2((k ? f2 : f1) / (double)C3_HZ);
                in.patched = IN_DYN_CV;
                in.dynamics_cv = 8.0f;
                in.linfm_audio = k && eval_audio(&m, 1, D_LINFM, &c, fmbuf, 256) ? fmbuf : 0;
                voice_render(&vo[k], &p, &in, &vout, 0, 256);
                if (k) {
                    for (i = 0; i < 256; i++) {
                        y[blk * 256u + (uint32_t)i] = out[cur][1][6][i];
                        fm_in[blk * 256u + (uint32_t)i] = in.linfm_audio ? fmbuf[i] : 0.0f;
                    }
                } else {
                    for (i = 0; i < 256; i++)
                        tri1[blk * 256u + (uint32_t)i] = out[cur][0][0][i];
                }
            }
            cur ^= 1u;
        }
        {
            double worst = 0.0;
            for (i = 4096; i < 65536; i++)
                if (fabs((double)fm_in[i] - (double)tri1[i - 256]) > worst)
                    worst = fabs((double)fm_in[i] - (double)tri1[i - 256]);
            CHECK(worst < 1e-6, "LIN FM's input is voice 1's Triangle exactly 256 samples late (%.2e off)", worst);
        }
        carrier = amp_at(y + 4096, 65536, f2);
        side = amp_at(y + 4096, 65536, f2 + f1) + amp_at(y + 4096, 65536, f2 - f1);
        printf("patch: 1.TRI into 2's LIN FM: carrier %.3f, first sidebands %.3f\n", carrier, side);
        CHECK(side > 0.1 * carrier, "no FM sidebands at %g +- %g Hz", f2, f1);
    }
    return done("patch");
}
