/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The send effect's parameters (fx.h), apart from its DSP: what a project keeps and a macro can learn. All 0..1. */
#pragma once

enum { FXP_DTIME, FXP_DFB, FXP_DTONE, FXP_DLEVEL, FXP_RDECAY, FXP_RTONE, FXP_RFROMD, FXP_RLEVEL, FXP_N };

void fx_defaults(float *par);                   /* SYNC 1/8 dotted, FB 35 %, TONE 50 %, delay level 70 %; DECAY 60 %,
                                                 * TONE 50 %, FROM DELAY 30 %, reverb level 70 % */
int fx_par_ok(const float *par);                /* each 0..1 */
