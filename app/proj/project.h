/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets (DESIGN.md section 10, decisions 20-23, 33-34): what a project slot keeps (five store
 * objects: proj_t and its four scenes' lanes), the voice presets (two objects of 16), the names, and the copies (a
 * voice, a lane, a scene). A preset keeps its voice's patch rows; given to another voice, the sources that were the
 * voice's own (its outputs, its lanes, its MIDI channel) become the new voice's. */
#pragma once
#include <stdint.h>
#include "../dsp/voice.h"
#include "../patch/matrix.h"
#include "../macro/macro.h"
#include "../seq/lane.h"
#include "../fx/fxpar.h"
#include "../lfo/lfopar.h"
#include "../seq/scene.h"

#define NPROJ 8u                                /* project slots */
#define NPRESETS 32u                            /* voice presets, */
#define PRESETS_PER_OBJ 16u                     /* in two store objects */
#define NAME_LEN 12u                            /* a name: padded with spaces, no NUL */
#define PROJ_MAGIC 0x504A3036u                  /* "PJ06" (decision 41: the voices' EQ in their panels) */
#define LANES_MAGIC 0x4C4E3031u                 /* "LN01" (a scene's) */
#define PRESETS_MAGIC 0x56503034u               /* "VP04" (decision 41: the EQ, a preset's panel packed) */
#define PROJ_MAGIC_PJ05 0x504A3035u             /* the formats before: upgraded as they load (proj_upgrade) */
#define PROJ_MAGIC_PJ04 0x504A3034u
#define PROJ_MAGIC_PJ03 0x504A3033u
#define PRESETS_MAGIC_VP03 0x56503033u
#define PRESETS_MAGIC_VP02 0x56503032u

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
    uint8_t scene;                              /* the playing scene, 0..NSCENES-1 (its lanes: the app's) */
    uint8_t sw;                                 /* SWITCH: when a queued scene starts (SW_*) */
    uint8_t rsv2[2];
    slocks_t lk[NSCENES];                       /* each scene's locks (seq/scene.h) */
    float own[NLOCKS];                          /* the playing scene's locked targets' own values */
} proj_t;

typedef struct {
    uint32_t magic;
    lane_t lane[MX_LANES];
} lanes_store_t;

/* a preset's panel is packed (decision 41: the store takes 3,840 bytes an object, 16 presets to one): the values from
 * before the EQ as they are, the EQ on its knobs' grids (half dB, a semitone); preset_panel unpacks it */
typedef struct {
    char name[NAME_LEN];
    uint8_t used;                               /* stored (an unused one loads nothing) */
    uint8_t from;                               /* the voice it was taken from: whose sources are its own */
    uint8_t cycle, track;                       /* the panel's */
    float f[VP_N_PJ05];                         /* its values before the EQ (VP_PITCH..VP_SEND) */
    int8_t eq_g[EQ_BANDS];                      /* the EQ's gains, half dB */
    uint8_t eq_f[EQ_BANDS];                     /* its frequencies, semitones above 20 Hz */
    row_t row[NDST];
} vpreset_t;

typedef struct {
    uint32_t magic;
    vpreset_t p[PRESETS_PER_OBJ];
} presets_store_t;

/* INIT: four voices at the 0-Coast default, the normals only, eight lanes of 16 empty steps (scene 1's; the other
 * scenes' as lanes_init), scene 1 playing, SWITCH at the bar, no locks */
void proj_init(proj_t *p, lanes_store_t *l);
void lanes_init(lanes_store_t *l);              /* an empty scene: eight lanes of 16 empty steps */
void scenes_mutes(lanes_store_t *l, uint32_t from);   /* l[NSCENES]: every scene's lane mutes as scene from's (a mute is
                                                       * the lane's in all four scenes: decision 33) */
int proj_ok(const proj_t *p);                   /* a loaded one makes sense */
int lanes_ok(const lanes_store_t *l);
int presets_ok(const presets_store_t *s);
/* len bytes loaded into p (s): this format, or an older one upgraded in place (PJ03: the matrix's mix rows empty; PJ03
 * and PJ04: scene 1 playing, SWITCH at the bar, no locks; PJ05 and before, VP03 and before: the voices' EQ flat at its
 * default frequencies), 1; else 0. Then proj_ok (presets_ok) as for any load */
int proj_upgrade(proj_t *p, int len);
int presets_upgrade(presets_store_t *s, int len);
int proj_head_ok(uint32_t magic);               /* a slot's head: a project, of this format or one proj_upgrade takes */
uint32_t proj_size_pj03(void);                  /* (tests, the DEMO) */
uint32_t proj_size_pj04(void);
uint32_t proj_size_pj05(void);
uint32_t presets_size_vp02(void);
uint32_t presets_size_vp03(void);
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
void preset_take(vpreset_t *pr, const proj_t *p, uint32_t v);  /* voice v into a preset (used, from v; the EQ to its
                                                                 * grids) */
void preset_panel(const vpreset_t *pr, voice_panel_t *out);    /* its panel, unpacked */
void preset_give(const vpreset_t *pr, proj_t *p, uint32_t v, int with_patch);   /* a preset into voice v: its panel
                                                                                  * and name, its rows if asked */
void preset_init(vpreset_t *pr);                /* INIT: the default panel, the normals only */
void voice_copy(proj_t *p, uint32_t from, uint32_t to);   /* panel, name and patch rows */
void lane_copy(lane_t *dst, const lane_t *src); /* steps and settings; the target keeps its role, FOLLOW and mute */
void scene_copy(proj_t *p, lanes_store_t *l, uint32_t from, uint32_t to);   /* scene from's lanes (l[NSCENES]) and
                                                                            * locks into scene to */
uint32_t proj_crc(const void *d, uint32_t n);   /* zlib's CRC-32 (what a save would write: unchanged, not written) */
