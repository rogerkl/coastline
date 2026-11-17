/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Macros (DESIGN.md section 8): eight pages of four knob slots, each driving up to four targets: a voice panel
 * parameter or a cable's amount, on one voice or ALL, or an FX parameter, over a range (MIN > MAX turns it the other
 * way).
 *   ABS: the slot keeps a position 0..1; turning sets each target to MIN + position x (MAX - MIN).
 *   REL: each detent adds 1 % of each target's range; inside its range a target stays in it, outside it walks in.
 * The targets are moved in the panels and the matrix a macro_ctx_t points at (the app's settings). */
#pragma once
#include <stdint.h>
#include "../dsp/voice.h"
#include "../patch/matrix.h"
#include "../fx/fxpar.h"
#include "../lfo/lfopar.h"

#define NMPAGES 8u
#define NMSLOTS 4u
#define NMTARGETS 4u
#define MV_ALL 4u                               /* mtarget_t.voice: every voice */

enum { MT_NONE, MT_PARAM, MT_CABLE, MT_FX, MT_LFO };   /* MT_FX: an FX parameter (fx/fxpar.h FXP_*), MT_LFO: an LFO's
                                                         * (lfo/lfopar.h LFP_*): no voice */
enum { MM_REL, MM_ABS };

typedef struct {
    uint8_t kind;                               /* MT_* */
    uint8_t voice;                              /* 0..3, MV_ALL */
    uint8_t idx;                                /* MT_PARAM: VP_*; MT_CABLE: the row (D_*); MT_FX: FXP_*; MT_LFO: LFP_* */
    uint8_t slot;                               /* MT_CABLE: 0 A, 1 B */
    float lo, hi;                               /* MIN and MAX: the parameter's own units; a cable's amount in %, -100..100 to a tenth */
} mtarget_t;
typedef struct {
    mtarget_t t[NMTARGETS];
    uint8_t n;                                  /* targets */
    uint8_t mode;                               /* MM_REL (the default), MM_ABS */
    uint8_t rsv[2];
    float pos;                                  /* ABS: the knob's position, 0..1 */
} mslot_t;
typedef struct {
    mslot_t s[NMSLOTS];
} mpage_t;
typedef struct {
    uint32_t magic;
    mpage_t p[NMPAGES];
} macros_t;

typedef struct {
    voice_panel_t *panel;                       /* the four voices' panels */
    matrix_t *mx;                               /* the matrix */
    float *fx;                                  /* the FX parameters (FXP_N) */
    float *lfo;                                 /* the LFOs' (LFP_N) */
} macro_ctx_t;

void macros_init(macros_t *m);                  /* (the magic is the caller's) */
int macros_ok(const macros_t *m);
float macro_param_lo(int vp);                   /* a panel parameter's range */
float macro_param_hi(int vp);
float mt_get(const macro_ctx_t *c, const mtarget_t *t, uint32_t v);   /* on voice v */
void mt_set(const macro_ctx_t *c, const mtarget_t *t, uint32_t v, float x);   /* kept in the parameter's range */
/* d detents (accelerated): ABS moves the position, REL each target; 1 % each */
void macro_turn(mslot_t *s, const macro_ctx_t *c, int32_t d);
float macro_shown(const mslot_t *s, const macro_ctx_t *c);   /* the arc, 0..1: ABS its position, REL the targets' mean */
/* learn: a target from what was turned (its value before and after): a new one, or the same one's MAX; 0 when full */
int macro_learn(mslot_t *s, uint8_t kind, uint8_t voice, uint8_t idx, uint8_t slot, float before, float after);
void macro_remove(mslot_t *s, uint32_t i);
void macro_label(const mslot_t *s, char *t);    /* "BAL 1+2", "MULT ALL", "C3 DYN CV", "-" (16 bytes) */
const char *macro_param_name(int vp);           /* "BALANCE" */
const char *macro_fx_name(int i);               /* "DLY FB" */
const char *macro_lfo_name(int i);              /* "LF1 RATE" */
