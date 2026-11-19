/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The example projects (DESIGN.md decision 36): a slot never saved holds its example, if it has one; saving into the
 * slot replaces it. Each is a project saved and backed up, made into data by tools/demo_from_backup.py --example N
 * (app/proj/exampleN_data.h); this table, by slot, is the only hand-written part: an example added is one tool run
 * and one line here. app.c example_project loads one as it loads the DEMO (proj_from_data). */
#pragma once
#include <stdint.h>
#include "example1_data.h"

typedef struct {
    const uint8_t *proj;                        /* proj_t as saved (0: the slot has no example) */
    uint32_t proj_len;
    const uint8_t *lanes1;                      /* scene 1's lanes_store_t */
    uint32_t lanes1_len;
    const uint8_t *const *scene;                /* scenes 2..4 (0, or an entry 0: empty) */
    const uint32_t *scene_len;
} example_t;

static const example_t EXAMPLE[8] = {
    {EX1_PROJ, sizeof EX1_PROJ, EX1_LANES, sizeof EX1_LANES, 0, 0},        /* 1: SLOPE SYNC */
};
