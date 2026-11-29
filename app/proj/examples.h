/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The example projects (DESIGN.md decision 36): a slot never saved holds its example, if it has one; saving into the
 * slot replaces it. Each is a project saved and backed up, made into data by tools/demo_from_backup.py --example N
 * (app/proj/exampleN_data.h); this table, by slot, is the only hand-written part: an example added is one tool run
 * and one line here. app.c open_example loads one as it loads the DEMO (open_data). */
#pragma once
#include <stdint.h>
#include "example1_data.h"
#include "example2_data.h"

typedef struct {
    const uint8_t *proj;                        /* proj_t as saved (0: the slot has no example) */
    uint32_t proj_len;
    const uint8_t *lanes1;                      /* scene 1 as saved (a scene_t, or before decision 46 its lanes_store_t) */
    uint32_t lanes1_len;
    const uint8_t *const *scene;                /* scenes 2.. (0, or an entry 0: empty) */
    const uint32_t *scene_len;
    uint32_t nscene;                            /* (scene[]'s entries) */
} example_t;

/* an example's scenes 2.., when the tool found some that play (EXn_SCENES) */
#ifdef EX1_SCENES
#define EX1_SC EX1_SCENE, EX1_SCENE_LEN, (uint32_t)(sizeof EX1_SCENE / sizeof EX1_SCENE[0])
#else
#define EX1_SC 0, 0, 0
#endif
#ifdef EX2_SCENES
#define EX2_SC EX2_SCENE, EX2_SCENE_LEN, (uint32_t)(sizeof EX2_SCENE / sizeof EX2_SCENE[0])
#else
#define EX2_SC 0, 0, 0
#endif

static const example_t EXAMPLE[8] = {
    {EX1_PROJ, sizeof EX1_PROJ, EX1_LANES, sizeof EX1_LANES, EX1_SC},      /* 1: SLOPE SYNC */
    {EX2_PROJ, sizeof EX2_PROJ, EX2_LANES, sizeof EX2_LANES, EX2_SC},      /* 2: BOILING */
};
