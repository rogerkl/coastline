/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Scenes (DESIGN.md sections 6 and 8, decisions 33-34, 46): twelve a project, each its own eight lanes and up to
 * sixteen locks (a scene_t: proj/project.h): targets a macro could learn (a voice's parameter, a cable's amount, an FX
 * or LFO parameter) held at the scene's own values while it plays.
 *
 * The live values (the project's panels, matrix, FX and LFOs) are what everything reads and turns. While a scene
 * plays, its locked targets hold its values there and own[] keeps what each was before (the voice's own sound):
 * leaving the scene puts those back. Each frame scene_sync takes a turned locked target's value into its lock, so
 * turning a locked knob changes the scene's value and any other knob changes the project in every scene. */
#pragma once
#include <stdint.h>
#include "../macro/macro.h"

#define NSCENES 12u                             /* (decision 46; four before it) */
#define NLOCKS 16u                              /* locks a scene */
enum { SW_BAR, SW_STEP, SW_1AEND, SW_N };       /* when a queued scene starts (the project's SWITCH) */

typedef struct {
    uint8_t kind;                               /* as mtarget_t's: MT_PARAM, MT_CABLE (voice 0..3), MT_FX, MT_LFO */
    uint8_t voice;                              /* 0..3 (0 for MT_FX and MT_LFO) */
    uint8_t idx;                                /* VP_*, the row (D_*), FXP_*, LFP_* */
    uint8_t slot;                               /* MT_CABLE: 0 A, 1 B */
    float val;                                  /* the scene's value, in the target's units (a cable's: -100..100) */
} slock_t;

typedef struct {
    slock_t l[NLOCKS];
    uint8_t n;                                  /* locks */
    uint8_t rsv[3];
} slocks_t;

int slocks_ok(const slocks_t *s);
int slock_find(const slocks_t *s, uint8_t kind, uint8_t voice, uint8_t idx, uint8_t slot);   /* its index, -1 none */
float slock_live(const macro_ctx_t *c, const slock_t *l);       /* its target's live value */
void slock_put(const macro_ctx_t *c, const slock_t *l, float x);   /* its target live at x (kept in its range) */
const char *slock_name(const slock_t *l, char *t);   /* "2 MULTIPLY", "C3 DYN CV A", "DLY FB" (24 bytes): t */

/* the playing scene: enter (own[i] := its target's live value, then the target := the lock's), leave (each target back
 * to own[i]), sync (each lock := its target's live value) */
void scene_enter(const macro_ctx_t *c, const slocks_t *s, float *own);
void scene_leave(const macro_ctx_t *c, const slocks_t *s, const float *own);
void scene_sync(const macro_ctx_t *c, slocks_t *s);

/* learn in the playing scene: what was turned (its value before and after): a new lock at after, its own value before,
 * or the same target's lock moved to after. Its index, -1 when the scene has NLOCKS already */
int scene_learn(slocks_t *s, float *own, uint8_t kind, uint8_t voice, uint8_t idx, uint8_t slot, float before,
                float after);
/* lock i removed. In the playing scene (own: its own values; c not 0) its target goes back to its own value first;
 * another scene has no own values (own 0) */
void scene_unlock(const macro_ctx_t *c, slocks_t *s, float *own, uint32_t i);
