/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Projects and voice presets (DESIGN.md section 10, decisions 20-23, 33-34, 46): what a project slot keeps (a store
 * object for proj_t, one for each scene that has anything in it: scene_t, its lanes and locks), the voice presets (two
 * objects of 16), the names, and the copies (a voice, a lane, a scene). A preset keeps its voice's patch rows; given
 * to another voice, the sources that were the voice's own (its outputs, its lanes, its MIDI channel) become the new
 * voice's. It keeps its B lane's ROLE and FOLLOW A too, which a load with the rows sets (decision 53). */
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
#define PROJ_MAGIC 0x504A3037u                  /* "PJ07" (decision 46: the scenes' locks in the scenes) */
#define SCENE_MAGIC 0x53433037u                 /* "SC07": a scene (scene_t) */
#define LANES_MAGIC 0x4C4E3031u                 /* "LN01": a scene before decision 46 (lanes_store_t: no locks) */
#define NSCENES_PJ06 4u                         /* the scenes a PJ05 or PJ06 project had */
#define PROJ_LOAD_MAX 3552u                     /* the largest project object (PJ06's): a load's buffer (proj_load_t) */
#define PROJ_MAGIC_PJ06 0x504A3036u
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
    uint8_t scene;                              /* the playing scene, 0..NSCENES-1 (its lanes and locks: the app's) */
    uint8_t sw;                                 /* SWITCH: when a queued scene starts (SW_*) */
    uint8_t rsv2[2];
    float own[NLOCKS];                          /* the playing scene's locked targets' own values */
} proj_t;

typedef union {                                 /* a project as it loads: room for an older, larger format */
    proj_t p;
    uint8_t raw[PROJ_LOAD_MAX];
} proj_load_t;

/* a scene: its eight lanes and its locks (decision 46: they were the project's) */
typedef struct {
    uint32_t magic;
    lane_t lane[MX_LANES];
    slocks_t lk;
} scene_t;

typedef struct {                                /* a scene's object before decision 46 (LANES_MAGIC) */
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
    uint8_t brole;                              /* its B lane's ROLE: 1 + ROLE_*, 0 none (decision 53: the padding of the
                                                 * presets saved before, zero; older firmwares don't read it) */
    uint8_t bfollow;                            /* and its FOLLOW A */
} vpreset_t;
_Static_assert(sizeof(vpreset_t) == 236u, "a preset's size is VP04's (16 to a store object, the files' 240 bytes)");

typedef struct {
    uint32_t magic;
    vpreset_t p[PRESETS_PER_OBJ];
} presets_store_t;

/* INIT: four voices at the 0-Coast default, the normals only, scene 1 playing (s, unless 0: empty, eight lanes of 16
 * empty steps), SWITCH at the bar, no locks */
void proj_init(proj_t *p, scene_t *s);
void scene_init(scene_t *s);                    /* an empty scene: eight lanes of 16 empty steps, no locks */
int scene_used(const scene_t *s);               /* anything in it (the lanes not as scene_init's, their mutes aside:
                                                 * every scene's; or a lock): it is stored (decision 46) */
void scenes_mutes(scene_t *s, uint32_t from);   /* s[NSCENES]: every scene's lane mutes as scene from's (a mute is the
                                                 * lane's in every scene: decision 33) */
int proj_ok(const proj_t *p);                   /* a loaded one makes sense */
int scene_ok(const scene_t *s);
int presets_ok(const presets_store_t *s);
int preset_ok1(const vpreset_t *p);            /* one preset makes sense (an unused one: its name only) */
/* len bytes loaded into b (PROJ_LOAD_MAX): this format, or an older one upgraded in place to a proj_t (PJ03: the
 * matrix's mix rows empty; PJ03 and PJ04: scene 1 playing, SWITCH at the bar, no locks; PJ05 and before: the voices'
 * EQ flat at its default frequencies; PJ06 and before: the scenes' locks handed out into lk4[NSCENES_PJ06], or none:
 * an old project's four scenes take them, scene_upgrade), 1 (*old 1 if it was older); else 0. Then proj_ok as for any
 * load */
int proj_upgrade(proj_load_t *b, int len, slocks_t *lk4, int *old);
/* a scene's object of len bytes loaded into s: this format, or LANES_MAGIC's (its locks lk: an old project's, or 0
 * for none) made one in place, 1; else 0. Then scene_ok */
int scene_upgrade(scene_t *s, int len, const slocks_t *lk);
int presets_upgrade(presets_store_t *s, int len);
int proj_head_ok(uint32_t magic);               /* a slot's head: a project, of this format or one proj_upgrade takes */
uint32_t proj_size_pj03(void);                  /* (tests, the DEMO) */
uint32_t proj_size_pj04(void);
uint32_t proj_size_pj05(void);
uint32_t proj_size_pj06(void);
uint32_t presets_size_vp02(void);
uint32_t presets_size_vp03(void);
void presets_init(presets_store_t *s);          /* none used */
void preset_clear(vpreset_t *pr);               /* unused, as at a first start */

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
void preset_init(vpreset_t *pr);                /* INIT: the default panel, the normals only, B in TRIG (FOLLOW A on) */
void voice_copy(proj_t *p, uint32_t from, uint32_t to);   /* panel, name and patch rows */
/* a voice's B lane ROLE and FOLLOW A (decision 53), which a preset and a voice copy carry: into the scenes s[NSCENES]
 * that have anything in them (scene_used, as they were before) and those in live (bit k: scene k, the ones playing or
 * about to), not the other empty ones (they stay as INIT has them, and unstored) */
void preset_lane_take(vpreset_t *pr, const lane_t *b);   /* b: the voice's B lane (the playing scene's) */
void preset_lane_give(const vpreset_t *pr, scene_t *s, uint32_t live, uint32_t v);   /* none (brole 0): nothing */
void voice_lanes_copy(scene_t *s, uint32_t live, uint32_t from, uint32_t to);   /* each scene's from its own */
void lane_copy(lane_t *dst, const lane_t *src); /* steps and settings; the target keeps its role, FOLLOW and mute */
void scene_copy(scene_t *s, uint32_t from, uint32_t to);   /* scene from's lanes and locks (s[NSCENES]) into scene to */
uint32_t proj_crc(const void *d, uint32_t n);   /* zlib's CRC-32 (what a save would write: unchanged, not written) */
