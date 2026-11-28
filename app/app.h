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
#define APP_CPU_396                      /* app_cpu_396: GLO CLOCK's CPU, 396 MHz from the next start (decision 45) */
void app_log(void (*line)(const char *t));

/* the store: the unit's settings, the panel calibration (the platform's), Bluetooth's address and pairing, the voice
 * presets (two objects of 16), and the eight project slots: five objects each, the project and its four scenes' lanes
 * (proj/project.h): the project and scene 1 as OBJ_PROJ0 + 2s and + 2s + 1 (the numbers they had before the scenes),
 * scenes 2..4 as OBJ_SCN0 + 3s + 0..2. The slots' 40 objects share a pool (fm1-base device/storage.c APP_STORE_POOL):
 * 65 sectors from 0x97000, whose first 32 were their A/B pairs before the scenes (read where they are; the map keeps
 * those offsets for the host's flash image, and 1, outside it, for the scenes); the rest an A/B pair each */
#define APP_NPROJ_OBJ 16u                /* NPROJ x 2: the projects and scene 1 */
#define APP_NSCN_OBJ 24u                 /* NPROJ x 3: scenes 2..4 */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_PRESETS0, OBJ_PRESETS1, OBJ_PROJ0, OBJ_SCN0 = OBJ_PROJ0 + APP_NPROJ_OBJ,
       OBJ_NOBJ = OBJ_SCN0 + APP_NSCN_OBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u, 0xD8000u, \
    0x97000u, 0x99000u, 0x9B000u, 0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, 0xA5000u, \
    0xA7000u, 0xA9000u, 0xAB000u, 0xAD000u, 0xAF000u, 0xB1000u, 0xB3000u, 0xB5000u, \
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u}
#define APP_STORE_POOL
#define APP_STORE_POOL_BASE 0x97000u
#define APP_STORE_POOL_N 65u             /* 0x97000..0xD7FFF: 40 current copies, 25 for the previous ones */
#define APP_STORE_POOL_OLD 32u           /* the A/B pairs before the pool: its first 32 sectors */
#define APP_STORE_POOL_OBJ0 OBJ_PROJ0
#define APP_STORE_POOL_OBJN (APP_NPROJ_OBJ + APP_NSCN_OBJ)

/* backup and restore over USB (fm1.toml backup = true; fm1-base tools/fm1_backup.py --magic CSTL): the settings, the
 * presets and every project slot with its scenes, all or nothing (DESIGN.md decision 22). Version 2 (the scenes'
 * objects); a version-1 backup restores after tools/backup_upgrade.py */
#define APP_BACKUP_OBJS {OBJ_SETTINGS, OBJ_PRESETS0, OBJ_PRESETS1, \
    OBJ_PROJ0 + 0, OBJ_PROJ0 + 1, OBJ_PROJ0 + 2, OBJ_PROJ0 + 3, OBJ_PROJ0 + 4, OBJ_PROJ0 + 5, OBJ_PROJ0 + 6, \
    OBJ_PROJ0 + 7, OBJ_PROJ0 + 8, OBJ_PROJ0 + 9, OBJ_PROJ0 + 10, OBJ_PROJ0 + 11, OBJ_PROJ0 + 12, OBJ_PROJ0 + 13, \
    OBJ_PROJ0 + 14, OBJ_PROJ0 + 15, \
    OBJ_SCN0 + 0, OBJ_SCN0 + 1, OBJ_SCN0 + 2, OBJ_SCN0 + 3, OBJ_SCN0 + 4, OBJ_SCN0 + 5, OBJ_SCN0 + 6, OBJ_SCN0 + 7, \
    OBJ_SCN0 + 8, OBJ_SCN0 + 9, OBJ_SCN0 + 10, OBJ_SCN0 + 11, OBJ_SCN0 + 12, OBJ_SCN0 + 13, OBJ_SCN0 + 14, \
    OBJ_SCN0 + 15, OBJ_SCN0 + 16, OBJ_SCN0 + 17, OBJ_SCN0 + 18, OBJ_SCN0 + 19, OBJ_SCN0 + 20, OBJ_SCN0 + 21, \
    OBJ_SCN0 + 22, OBJ_SCN0 + 23}
#define APP_BACKUP_MAGIC 0x4C545343u     /* "CSTL" */
#define APP_BACKUP_VERSION 2u
#define APP_BACKUP_WHAT "REPLACES ALL PROJECTS"
int app_backup_playing(void);            /* 1: no restore now (STOP FIRST) */
void app_backup_flush(void);             /* a backup starts: the unit's settings saved (projects are saved by hand) */
void app_backup_hold(int on);            /* no saving while a backup streams */
void app_backup_restored(void);          /* everything from the flash again */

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
/* the app's own script commands (ui/expect.c): "demo shipped" (DEMO is proj/demo_data.h, not the scripts' fixture) */
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
