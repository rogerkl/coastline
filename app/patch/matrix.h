/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The patch matrix (DESIGN.md section 7): every input of every voice is a row with its normal (switchable) and two
 * cables, each a source and an amount (-1.000..+1.000) that can be switched off; so are the voice's LEVEL, PAN and SEND in the
 * mix (decision 31). This is the data and what the pages need to
 * know about it (names, the source picker's order, loops); eval.h turns it into the voices' inputs. */
#pragma once
#include <stdint.h>

#define MX_VOICES 4u
#define MX_LANES 8u

/* the rows: a voice's inputs, then its place in the mix (decision 31: LEVEL, PAN, SEND; the knob the offset) */
enum { D_VOCT, D_LINFM, D_OVT, D_MULT, D_TRIG, D_TIME, D_CYCLE, D_GATE, D_DECAY, D_BALIN, D_BALCV, D_DYN, D_MATH1,
       D_MATH2, D_CLOCK, D_LEVEL, D_PAN, D_SEND, NDST };
#define NDST_PJ03 15u                           /* the rows before decision 31 (proj/project.c's upgrade) */
/* a row's kind: read as a level, as a gate (above 2 V), a sample each; read by the mix (not the voice: no loop) */
enum { DK_CV, DK_GATE, DK_AUDIO, DK_MIX };

/* the sources: none, each voice's outputs, each lane's, the clock, MIDI on each voice's channel, the offset */
enum { VO_TRI, VO_SQR, VO_SLP, VO_EOC, VO_CON, VO_EON, VO_DYN, VO_RND, VO_MTH, NVO };
enum { LO_CV, LO_GT, LO_MOD, LO_WRP, NLO };
enum { MO_NT, MO_VEL, MO_MW, MO_AT, NMO };
#define SRC_NONE 0u
#define SRC_V(v, o) (1u + (uint32_t)(v) * NVO + (uint32_t)(o))
#define SRC_L(l, o) (1u + MX_VOICES * NVO + (uint32_t)(l) * NLO + (uint32_t)(o))
#define SRC_CLK (1u + MX_VOICES * NVO + MX_LANES * NLO)
#define SRC_M(v, o) (SRC_CLK + 1u + (uint32_t)(v) * NMO + (uint32_t)(o))
#define SRC_OFS (SRC_CLK + 1u + MX_VOICES * NMO)
#define MX_LFOS 4u                              /* the global LFOs (lfo/lfo.h), after OFS: SIN, SQR, the assignable */
#define NLFO_W 3u
#define SRC_LFO(i, w) (SRC_OFS + 1u + (uint32_t)(i) * NLFO_W + (uint32_t)(w))
#define NSRC (SRC_OFS + 1u + MX_LFOS * NLFO_W)
#define OFFSET_V 8.0f                           /* OFS: one unit sweeps a knob's range */

/* a cable's amount, -1.000..+1.000 (decision 35): amt its hundredths, fine its thousandths (-9..+9, amt's sign). fine
 * sits in the byte that held only on, at 0 in a project or preset saved before: they read as they were */
typedef struct {
    uint8_t src;                                /* SRC_*, SRC_NONE: an empty slot */
    int8_t amt;                                 /* -100..+100 hundredths */
    uint8_t on : 1;                             /* switched on (an off cable keeps its source and amount) */
    int8_t fine : 7;                            /* -9..+9 thousandths */
} cable_t;
typedef struct {
    cable_t c[2];                               /* slots A and B */
    uint8_t n;                                  /* the normal on */
} row_t;
typedef struct {
    row_t r[MX_VOICES][NDST];
} matrix_t;

const char *dst_name(int d);                    /* "MULT CV" */
int dst_kind(int d);
int dst_normal(int d);                          /* the row has a normal (0: only cables) */
void src_name(uint32_t src, char *t);           /* "1.SLP", "2B.CV", "M1.VEL", "CLK", "OFS", "NONE" (8 bytes) */
int src_voice(uint32_t src);                    /* the voice whose output it is, -1 */
int src_lane(uint32_t src);                     /* the lane, -1 */
int src_is_audio(uint32_t src);                 /* a voice's Triangle, Square, Slope or Dynamic */
int src_lfo(uint32_t src);                      /* the LFO it is (0..3), -1 */
void src_lfo_shapes(const uint8_t *shapes);     /* the LFOs' assignable waves (lfo/lfopar.h LSH_*, four), for the names
                                                 * ("LF1.TRI"); 0: "LF1.ASG" */
/* the source picker: e steps on from src (audio rows list the audio sources first); a group at a time (a voice's
 * outputs, a voice's lanes, the clock and offset, MIDI, the LFOs) */
uint32_t src_pick(uint32_t src, int e, int audio_row);
uint32_t src_group_jump(uint32_t src, int e, int audio_row);

/* the amount in thousandths, -1000..+1000; set (clamped), as a gain (-1..+1); a cable as loaded makes sense */
int32_t cable_milli(const cable_t *c);
void cable_set_milli(cable_t *c, int32_t m);
float cable_gain(const cable_t *c);
int cable_ok(const cable_t *c);
/* m (thousandths) turned d detents: by 0.001 within +-0.100 (AMT_FINE), beyond by 0.01 (to the next hundredth) */
#define AMT_FINE 100
int32_t amt_step(int32_t m, int32_t d);

void matrix_init(matrix_t *m);                  /* the normals on, no cables */
int matrix_ok(const matrix_t *m);               /* (a loaded one makes sense) */
/* a slot's source: slot A getting one where there was none turns the normal off (not 1V/OCT's), as a switching jack;
 * a new cable starts on, at +100 % */
void matrix_set_src(matrix_t *m, int v, int d, int slot, uint32_t src);
int matrix_loop(const matrix_t *m, int v, int d);   /* the row's cables (on) close a loop through the voices */
int matrix_row_on(const matrix_t *m, int v, int d); /* the row has a cable on (with a source) */
/* a cable that changes something: on, with a source, its amount not 0 (one at 0, a macro's or a scene's to raise, is
 * left out of the sums and the cuts until it is raised) */
static inline int cable_live(const cable_t *c) { return c->on && c->src != SRC_NONE && (c->amt != 0 || c->fine != 0); }
static inline int matrix_row_live(const matrix_t *m, int v, int d)
{
    return cable_live(&m->r[v][d].c[0]) || cable_live(&m->r[v][d].c[1]);
}
/* every cable with a source, by voice, row and slot: v << 8 | d << 1 | slot; their count (at most max) */
int matrix_list(const matrix_t *m, uint16_t *out, int max);
