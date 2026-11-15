/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets (DESIGN.md section 10, decisions 20-23): what a project slot keeps (two store objects:
 * proj_t and the lanes), the voice presets (two objects of 16), the names, and the copies (a voice, a lane). A preset
 * keeps its voice's patch rows; given to another voice, the sources that were the voice's own (its outputs, its lanes,
 * its MIDI channel) become the new voice's. */
#pragma once
#include <stdint.h>
#include "../dsp/voice.h"
#include "../patch/matrix.h"
#include "../macro/macro.h"
#include "../seq/lane.h"
#include "../fx/fxpar.h"
#include "../lfo/lfopar.h"

#define NPROJ 8u                                /* project slots */
#define NPRESETS 32u                            /* voice presets, */
#define PRESETS_PER_OBJ 16u                     /* in two store objects */
#define NAME_LEN 12u                            /* a name: padded with spaces, no NUL */
#define PROJ_MAGIC 0x504A3033u                  /* "PJ03" */
#define LANES_MAGIC 0x4C4E3031u                 /* "LN01" */
#define PRESETS_MAGIC 0x56503032u               /* "VP02" */

typedef struct {
    uint32_t magic;
    char name[NAME_LEN];
    char vname[MX_VOICES][NAME_LEN];            /* the voices' names */
    voice_panel_t panel[MX_VOICES];
    float bpm;                                  /* 20..300 */
    uint8_t gscale, groot;                      /* the global scale (SC_*) and root (0..11) */
    uint8_t overdrive, drift, wood;             /* GLO's character: 0/1, 0..100 %, 0..100 % */
    uint8_t vmute;                              /* bit v: voice v muted in the mix */
    uint8_t dsync;                              /* the delay's time: 1 a division of the clock, 0 free */
    uint8_t rsv;
    float fx[FXP_N];                            /* the send effect's parameters (fx/fxpar.h) */
    lfo_par_t lfo;                              /* the four LFOs (lfo/lfopar.h) */
    matrix_t mx;
    macros_t mc;
} proj_t;

typedef struct {
    uint32_t magic;
    lane_t lane[MX_LANES];
} lanes_store_t;

typedef struct {
    char name[NAME_LEN];
    uint8_t used;                               /* stored (an unused one loads nothing) */
    uint8_t from;                               /* the voice it was taken from: whose sources are its own */
    uint8_t rsv[2];
    voice_panel_t panel;
    row_t row[NDST];
} vpreset_t;

typedef struct {
    uint32_t magic;
    vpreset_t p[PRESETS_PER_OBJ];
} presets_store_t;

/* INIT: four voices at the 0-Coast default, the normals only, eight lanes of 16 empty steps */
void proj_init(proj_t *p, lanes_store_t *l);
int proj_ok(const proj_t *p);                   /* a loaded one makes sense */
int lanes_ok(const lanes_store_t *l);
int presets_ok(const presets_store_t *s);
void presets_init(presets_store_t *s);          /* none used */

/* names: ' ', A-Z, 0-9 and a few signs */
void name_set(char *n, const char *s);          /* from a C string, padded (cut at NAME_LEN) */
void name_text(const char *n, char *out);       /* to a C string without the trailing spaces (out: NAME_LEN + 1) */
int name_blank(const char *n);
int name_ok(const char *n);                     /* only the set's characters */
int name_step(char *n, uint32_t cur, int32_t e);   /* the character at cur stepped e through the set (stops at the
                                                    * ends; one not in the set counts as a space): 1 if it changed */
char name_char(uint32_t i);                     /* the set's i-th character (for tests), 0 past the end */

/* presets and copies */
uint32_t src_remap(uint32_t src, uint32_t from, uint32_t to);   /* voice from's own sources become voice to's */
void row_remap(row_t *r, uint32_t from, uint32_t to);
void preset_take(vpreset_t *pr, const proj_t *p, uint32_t v);  /* voice v into a preset (used, from v) */
void preset_give(const vpreset_t *pr, proj_t *p, uint32_t v, int with_patch);   /* a preset into voice v: its panel
                                                                                  * and name, its rows if asked */
void preset_init(vpreset_t *pr);                /* INIT: the default panel, the normals only */
void voice_copy(proj_t *p, uint32_t from, uint32_t to);   /* panel, name and patch rows */
void lane_copy(lane_t *dst, const lane_t *src); /* steps and settings; the target keeps its role, FOLLOW and mute */
