/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A lane (DESIGN.md section 6): a CV and gate sequence of up to 64 steps, free-running at its own division and in its
 * own direction. lane_t is what the pages edit and a project saves; lane_run_t is where it is (the render's).
 *
 * In the render: lane_block lists where in the block the lane's outputs change (each step's start, its swing, its
 * ratchet parts, the gates' ends), against the master clock (clock.h); the caller cuts each voice's block there.
 * The definitions (DESIGN.md section 6): a step is a 16th at x1; gate length 5..100 % of a step or a TIE (held into
 * the next, no new gate); probability drawn once a step; ratchet 1..4 parts; swing delays every second step by
 * (swing - 50 %) x 2 steps; the CV moves only on a step that plays (an empty B lane's is C3: empty_c3). */
#pragma once
#include <stdint.h>
#include "clock.h"

#define LANE_STEPS 64u
#define NLANES 8u

enum { STEP_GATE = 1u, STEP_TIE = 2u };
typedef struct {
    uint8_t note;                       /* MIDI number (48 = C3 = 0 V) */
    uint8_t flags;                      /* STEP_GATE, STEP_TIE */
    uint8_t len;                        /* gate length, 5..100 % of the step */
    uint8_t prob;                       /* 0..100 % */
    uint8_t mod;                        /* 0..100 % (0..8 V) */
    uint8_t ratchet;                    /* 1..4 */
} step_t;

enum { DIR_FWD, DIR_REV, DIR_PINGPONG, DIR_RANDOM, DIR_DRUNK, DIR_N };
enum { ROLE_TRIG, ROLE_OSC, ROLE_FREE, ROLE_N };      /* B lanes: what reaches Slope (DESIGN.md section 6) */
enum { DIV_X4, DIV_X3, DIV_X2, DIV_16T, DIV_X1, DIV_8T, DIV_D2, DIV_4T, DIV_D4, DIV_D8, DIV_D16, DIV_N };
#define SCALE_GLOBAL 0u                 /* lane_t.scale: 0 follows the global scale; else 1 + SC_* */

typedef struct {
    step_t step[LANE_STEPS];
    uint8_t length;                     /* 1..64 */
    uint8_t first;                      /* the first step, 0..63 (the lane runs from it, wrapping past 64) */
    uint8_t div, dir;                   /* DIV_*, DIR_* */
    uint8_t swing;                      /* 50..75 % */
    uint8_t scale, root;                /* SCALE_GLOBAL or 1 + SC_*; root 0..11 */
    uint8_t role, follow;               /* B lanes: ROLE_*, and OSC's FOLLOW A */
    uint8_t mute;
    int8_t transpose;                   /* -24..+24 semitones */
    int8_t octave;                      /* -3..+3 */
    uint8_t offset;                     /* every step later by a note value (lane_offset_name), shorter than a step */
    uint8_t rsv[3];
} lane_t;
#define NOFFSET 17u                     /* OFFSET's values: 0, 1/64 .. 1/1 */

typedef struct {
    float cv, gate, mod;                /* V */
    uint8_t wrap;                       /* the lane's cycle began here */
} lane_out_t;
typedef struct {
    uint16_t off;                       /* the sample in the block */
    lane_out_t o;                       /* the outputs from there */
} lane_change_t;

typedef struct {
    uint32_t epoch;                     /* the clock's start this run belongs to */
    uint32_t step_tick, next_tick;      /* the current step's grid tick, the next one's */
    uint32_t st;                        /* the step's ticks in use (a new division waits for the next step) */
    int16_t k;                          /* where in the lane, 0..length-1 (-1: not started) */
    int8_t way;                         /* ping-pong's and drunk's direction */
    uint32_t count;                     /* steps since the start */
    float ev_t[9];                      /* this step's events: ticks after step_tick, */
    uint8_t ev_g[9];                    /* and the gate from there */
    uint8_t nev, iev;
    float step_cv, step_mod;            /* this step's CV and MOD (from its first gate) */
    lane_out_t o;                       /* the outputs now */
    uint32_t rng;
    uint8_t empty_c3;                   /* (the caller's, after lane_run_init) a B lane: with no step that can play, its
                                         * CV and MOD at 0 V (C3) while its gate is down, whatever it played before
                                         * (a scene switch, its steps cleared): FOLLOW A's unison (decision 10) */
} lane_run_t;

void lane_default(lane_t *l);                    /* 16 empty steps at C3, x1, forward */
uint32_t lane_offset_ticks(const lane_t *l);     /* OFFSET in clock ticks: the value, or the longest below a step */
uint32_t lane_offset_max(uint32_t div);          /* the longest OFFSET (its index) shorter than a step of div */
const char *lane_offset_name(uint32_t i);        /* "1/16T" */
int lane_duplicate(lane_t *l);                   /* the steps played (from FIRST, LENGTH of them) copied after
                                                  * themselves, LENGTH doubled; 0 (nothing changed) past 64 */
void lane_run_init(lane_run_t *r, uint32_t seed);
int lane_step_ticks(int div);
const char *lane_div_name(int div);
const char *lane_dir_name(int dir);
const char *lane_role_name(int role);
/* a note as the lane plays it: transposed, in its scale (scale, root: the global ones when the lane follows them),
 * its octave on: 1V/Oct from C3 */
float lane_note_volts(const lane_t *l, int note, int gscale, int groot);
/* the lane's changes in this block (n samples; the clock at the block's start): up to max, in order; their count */
uint32_t lane_block(const lane_t *l, lane_run_t *r, const clk_t *c, uint32_t n, int gscale, int groot,
                    lane_change_t *ch, uint32_t max);
/* a scene switch (seq/scene.h, DESIGN.md decision 33): the lane plays next from then on.
 *   restart 1: at tick `at` it starts again from FIRST (its step count from 0, its steps from there; the step it was
 *     in ends there); at LANE_SW_WRAP: at the step where it would begin its cycle again (lane 1A in SW_1AEND)
 *   restart 0: from its next step at or after tick at, where it is (its place wrapped into the new length)
 *   gscale, groot: the global scale and root its steps take from the switch on (another project's: a project asked
 *     for while playing, decision 39; a scene's: the ones it was given)
 * lane_block_sw sets done, and tick: the step's tick where it switched */
#define LANE_SW_WRAP 0xFFFFFFFFu
typedef struct {
    const lane_t *next;
    uint32_t at;
    uint8_t restart;
    uint8_t done;
    uint32_t tick;
    int gscale, groot;
} lane_sw_t;
uint32_t lane_block_sw(const lane_t *l, lane_run_t *r, const clk_t *c, uint32_t n, int gscale, int groot,
                       lane_change_t *ch, uint32_t max, lane_sw_t *sw);   /* (sw 0: none, as lane_block) */
/* the step the lane is on (its index in step[]), -1 before the first */
int lane_now(const lane_t *l, const lane_run_t *r);
/* no step that can play: none with a gate and a chance (probability above 0) from FIRST, LENGTH of them */
int lane_empty(const lane_t *l);
