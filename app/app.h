/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* COASTLINE: the app's half of the contract with the platform (fm1-base: device/unity.c, host/plat_host.c), its
 * settings and its store. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "COASTLINE"
#define APP_SPLASH_RGB RGB(64, 170, 200)
#define APP_PALETTE 2                    /* gfx.c's CYAN */
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz (dsp/coast.h VOICE_MAXN) */
#define APP_LOG                          /* the BENCH table over USB-MIDI: tools/fm1_remote.py log */
void app_log(void (*line)(const char *t));

/* the store: the app's objects (the settings, the four voices and the patch; the eight lanes; the macros), the panel
 * calibration (the platform's) and Bluetooth's address and pairing, and their flash offsets (two 4 KiB sectors each) */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_LANES, OBJ_MACROS, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u, 0xD8000u}

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */

/* the host simulator's checks (host/plat_host.c "expect"): app.c app_expect lists them */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
