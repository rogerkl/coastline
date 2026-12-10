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
/* USB audio on the computer's or phone's clock: the FM-1 resamples its output to the host's 44.1 or 48 kHz (the host
 * picks) and sends it on a synchronous endpoint (felucca-bsp's FELUCCA_UAC_HOST_CLOCK, read by usb.c after this header;
 * FM1B_UAC_48K, fm1-base's unity.c; 48 kHz on the host's clock is patches/bsp/), not at its crystal's 44,117.6 Hz on
 * an asynchronous one. On an Android phone (SM-87, 2026-12-02) recordings clicked at the crystal's rate, and at the
 * host's 44.1 its own audio path took only 44 frames of each 45-frame packet (a click pair every 10 ms); at 48 kHz,
 * 48 frames every packet, they're clean */
#define FELUCCA_UAC_HOST_CLOCK 1
#define FM1B_UAC_48K 1
/* and a whole block more in hand (fm1-base's FM1B_UAC_DEEP: a 4 KB ring in the pool, 5.8 ms more latency): the ring
 * is filled when a render ends, and without it a render past ~2 ms of its 5.8 ran it dry. On the host's clock the
 * loop then held the fill at that edge: the step learned ~+0.2 %, the ring ran dry over and over, a pitch sawtooth
 * (a held tone, 2026-12-03: 33 cents peak to peak at 3.3 Hz, heard as a warble) */
#define FM1B_UAC_DEEP 1
#define APP_USB_HOST_NAME                /* GLO USB: the headphones' (or a MIDI device's) name (plat_usb_host_name) */
#define APP_CPU_396                      /* app_cpu_396: GLO CLOCK's CPU, 396 MHz from the next start (decision 45) */
#define FM1B_ERASE_SLICED 1              /* a store erase in windows of about 1 ms, the sound on between them (decision 21;
                                         * fm1-base unity.c: a flash part that does not suspend: one window, silenced) */
/* the app's saves pace the flash's windows (decision 21; fm1-base felucca-bsp chip/fm1_flash_api.h): each window (an
 * erase's slice, a 256-byte page's program: up to ~2 ms with the interrupts off) that would run into the next audio
 * block waits, the interrupts on, until that block's render is done (app_flash_wait, app_flash_waited); the longest
 * window measured for that (app_flash_window). Only the app's own saves (the main loop, the interrupts on): fm1-base's
 * other writes as they were */
int app_flash_wait(void);
void app_flash_waited(void);
void app_flash_window(int start);
#define FM1_FLASH_ENTER() do {                                                                                        \
        if (app_flash_wait()) {                                                                                       \
            irq_restore(FM1_FLASH_ICFG_READ() | 0x300u);                                                              \
            app_flash_waited();                                                                                       \
            (void)irq_save();                                                                                         \
        }                                                                                                             \
        app_flash_window(1);                                                                                          \
    } while (0)
#define FM1_FLASH_LEAVE() app_flash_window(0)
void app_log(void (*line)(const char *t));

/* the store: the unit's settings, the panel calibration (the platform's), Bluetooth's address and pairing, the voice
 * presets (two objects of 16), and the eight project slots: the project and each of its twelve scenes (proj/project.h
 * scene_t) an object, a scene's only while it has anything in it (decision 46): the project and scene 1 as OBJ_PROJ0 +
 * 2s and + 2s + 1 (the numbers they had before the scenes), scenes 2..4 as OBJ_SCN0 + 3s + 0..2 (before decision 46),
 * scenes 5..12 as OBJ_SCN5 + 8s + 0..7. The slots' 104 objects share a pool (fm1-base device/storage.c
 * APP_STORE_POOL): 65 sectors from 0x97000, a sector a saved object's copy (the empty ones take none), whose first 32
 * were their A/B pairs before the scenes (read where they are; the map keeps those offsets for the host's flash image,
 * and 1, outside it, for the scenes); the rest an A/B pair each */
#define APP_NPROJ_OBJ 16u                /* NPROJ x 2: the projects and scene 1 */
#define APP_NSCN_OBJ 24u                 /* NPROJ x 3: scenes 2..4 */
#define APP_NSCN5_OBJ 64u                /* NPROJ x 8: scenes 5..12 */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_PRESETS0, OBJ_PRESETS1, OBJ_PROJ0, OBJ_SCN0 = OBJ_PROJ0 + APP_NPROJ_OBJ,
       OBJ_SCN5 = OBJ_SCN0 + APP_NSCN_OBJ, OBJ_NOBJ = OBJ_SCN5 + APP_NSCN5_OBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u, 0xD8000u, \
    0x97000u, 0x99000u, 0x9B000u, 0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, 0xA5000u, \
    0xA7000u, 0xA9000u, 0xAB000u, 0xAD000u, 0xAF000u, 0xB1000u, 0xB3000u, 0xB5000u, \
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, \
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, \
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, \
    1u, 1u, 1u, 1u}
#define APP_STORE_POOL
#define APP_STORE_POOL_BASE 0x97000u
#define APP_STORE_POOL_N 65u             /* 0x97000..0xD7FFF: the saved objects' copies, current and previous */
#define APP_STORE_POOL_OLD 32u           /* the A/B pairs before the pool: its first 32 sectors */
#define APP_STORE_POOL_OBJ0 OBJ_PROJ0
#define APP_STORE_POOL_OBJN (APP_NPROJ_OBJ + APP_NSCN_OBJ + APP_NSCN5_OBJ)

/* backup and restore over USB (fm1.toml backup = true; fm1-base tools/fm1_backup.py --magic CSTL): the settings, the
 * presets and every project slot with its scenes, all or nothing (DESIGN.md decision 22). Version 3 (decision 46:
 * scenes 5..12's objects at the end); a version-2 backup restores as it is (those absent: empty), a version-1 after
 * tools/backup_upgrade.py */
#define APP_BACKUP_OBJS {OBJ_SETTINGS, OBJ_PRESETS0, OBJ_PRESETS1, \
    OBJ_PROJ0 + 0, OBJ_PROJ0 + 1, OBJ_PROJ0 + 2, OBJ_PROJ0 + 3, OBJ_PROJ0 + 4, OBJ_PROJ0 + 5, OBJ_PROJ0 + 6, \
    OBJ_PROJ0 + 7, OBJ_PROJ0 + 8, OBJ_PROJ0 + 9, OBJ_PROJ0 + 10, OBJ_PROJ0 + 11, OBJ_PROJ0 + 12, OBJ_PROJ0 + 13, \
    OBJ_PROJ0 + 14, OBJ_PROJ0 + 15, OBJ_SCN0 + 0, OBJ_SCN0 + 1, OBJ_SCN0 + 2, OBJ_SCN0 + 3, OBJ_SCN0 + 4, \
    OBJ_SCN0 + 5, OBJ_SCN0 + 6, OBJ_SCN0 + 7, OBJ_SCN0 + 8, OBJ_SCN0 + 9, OBJ_SCN0 + 10, OBJ_SCN0 + 11, \
    OBJ_SCN0 + 12, OBJ_SCN0 + 13, OBJ_SCN0 + 14, OBJ_SCN0 + 15, OBJ_SCN0 + 16, OBJ_SCN0 + 17, OBJ_SCN0 + 18, \
    OBJ_SCN0 + 19, OBJ_SCN0 + 20, OBJ_SCN0 + 21, OBJ_SCN0 + 22, OBJ_SCN0 + 23, OBJ_SCN5 + 0, OBJ_SCN5 + 1, \
    OBJ_SCN5 + 2, OBJ_SCN5 + 3, OBJ_SCN5 + 4, OBJ_SCN5 + 5, OBJ_SCN5 + 6, OBJ_SCN5 + 7, OBJ_SCN5 + 8, OBJ_SCN5 + 9, \
    OBJ_SCN5 + 10, OBJ_SCN5 + 11, OBJ_SCN5 + 12, OBJ_SCN5 + 13, OBJ_SCN5 + 14, OBJ_SCN5 + 15, OBJ_SCN5 + 16, \
    OBJ_SCN5 + 17, OBJ_SCN5 + 18, OBJ_SCN5 + 19, OBJ_SCN5 + 20, OBJ_SCN5 + 21, OBJ_SCN5 + 22, OBJ_SCN5 + 23, \
    OBJ_SCN5 + 24, OBJ_SCN5 + 25, OBJ_SCN5 + 26, OBJ_SCN5 + 27, OBJ_SCN5 + 28, OBJ_SCN5 + 29, OBJ_SCN5 + 30, \
    OBJ_SCN5 + 31, OBJ_SCN5 + 32, OBJ_SCN5 + 33, OBJ_SCN5 + 34, OBJ_SCN5 + 35, OBJ_SCN5 + 36, OBJ_SCN5 + 37, \
    OBJ_SCN5 + 38, OBJ_SCN5 + 39, OBJ_SCN5 + 40, OBJ_SCN5 + 41, OBJ_SCN5 + 42, OBJ_SCN5 + 43, OBJ_SCN5 + 44, \
    OBJ_SCN5 + 45, OBJ_SCN5 + 46, OBJ_SCN5 + 47, OBJ_SCN5 + 48, OBJ_SCN5 + 49, OBJ_SCN5 + 50, OBJ_SCN5 + 51, \
    OBJ_SCN5 + 52, OBJ_SCN5 + 53, OBJ_SCN5 + 54, OBJ_SCN5 + 55, OBJ_SCN5 + 56, OBJ_SCN5 + 57, OBJ_SCN5 + 58, \
    OBJ_SCN5 + 59, OBJ_SCN5 + 60, OBJ_SCN5 + 61, OBJ_SCN5 + 62, OBJ_SCN5 + 63}
#define APP_BACKUP_MAGIC 0x4C545343u     /* "CSTL" */
#define APP_BACKUP_VERSION 3u
#define APP_BACKUP_VERSION_MIN 2u
#define APP_BACKUP_WHAT "REPLACES ALL PROJECTS"
int app_backup_playing(void);            /* 1: no restore now (STOP FIRST) */
void app_backup_flush(void);             /* a backup starts: the unit's settings saved (projects are saved by hand) */
void app_backup_hold(int on);            /* no saving while a backup streams */
void app_backup_restored(void);          /* everything from the flash again */
/* the app's scratch of a store object's size (app.c, in the pool), lent to a restore (fm1-base backup.c: in place of
 * its own bu_buf, so it costs no RAM): a part of a project file as it is read, a part going into the store */
extern uint8_t app_io_buf[PLAT_STORE_MAX];
#define APP_BACKUP_BUF app_io_buf

/* Projects and voice presets as files over USB (DESIGN.md decision 48; fm1-base's companion: fm1.toml companion,
 * docs/COMPANION.md; app/files.c): project-1 .. project-8 (a slot as saved), then preset-01 .. preset-32. The
 * PROJECTS page (app/site/projects) looks for the tag "files=projects/1" */
#define APP_FILES
#define APP_FILE_COUNT
#define APP_COMPANION_EXTRAS "files=projects/1"
int app_file(uint32_t i, plat_file_info_t *f);
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n);
int app_file_begin(uint32_t i, uint32_t size);
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n);
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc);
int app_file_delete(uint32_t i);
int app_file_busy(void);                 /* 1: no write or delete now (playing, a project asked for, a backup) */
uint32_t app_file_count(void);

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
