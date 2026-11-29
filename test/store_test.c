/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The store with the scenes (app.h: DESIGN.md decisions 33, 46) on fm1-base's device/storage.c against a simulated
 * NOR flash: the slots' 104 objects pooled in 65 sectors from 0x97000, whose first 32 were the 16 A/B pairs before
 * the scenes (a pool larger than the area it replaces: fm1-base's own test has LOOM-8's, smaller).
 *   - the projects saved before the scenes load where they are, before and after the boot's move (nothing to move);
 *     sectors past them holding anything at all (a unit's flash as it comes) are not mistaken for copies
 *   - every slot's first five objects saved, twice: all load, each with its previous copy; the other objects untouched
 *   - many saves of random objects and lengths: everything loads as last saved, the pool never full
 *   - decision 46's scenes 5..12: new objects until the pool is full, then refused with nothing written; with a sector
 *     free every stored object saved again in turn (app.c proj_write's room rule); an emptied scene's object erased,
 *     its sectors free again
 * Built by test/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/app.h"
#define NPROJ (APP_NPROJ_OBJ / 2u)            /* (proj/project.h) */

static uint8_t nor[0x100000];
static int st_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, nor + off, n); return 0; }
static int st_erase(uint32_t off)
{
    memset(nor + off, 0xFF, 4096);
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    uint32_t i;
    for (i = 0; i < n; i++)
        nor[off + i] &= s[i];
    return 0;
}
#include "../fm1-base/device/storage.c"

static const uint32_t MAP[OBJ_NOBJ] = APP_STORE_MAP;
static int fails, checks;
static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        fails++;
        printf("FAIL %s\n", what);
    }
}

/* a copy as the A/B store before the pool wrote it (the firmware before the scenes) */
static void old_copy(uint32_t obj, uint32_t copy, uint32_t seq, const uint8_t *p, uint32_t len)
{
    st_hdr_t h;
    uint32_t base = MAP[obj] + copy * ST_SECTOR;
    memset(nor + base, 0xFF, ST_SECTOR);
    memcpy(nor + base + ST_PAYLOAD_OFF, p, len);
    memset(&h, 0, sizeof h);
    h.magic = ST_MAGIC, h.type = (uint16_t)obj, h.slot = (uint16_t)copy, h.seq = seq, h.len = len;
    h.crc = st_crc32(p, len);
    h.rsv[0] = h.rsv[1] = 0xFFFFFFFFu;
    h.hcrc = st_crc32(&h, sizeof h - 4u);
    memcpy(nor + base, &h, sizeof h);
}
static void fill(uint8_t *p, uint32_t len, uint32_t salt)
{
    uint32_t i;
    for (i = 0; i < len; i++)
        p[i] = (uint8_t)(salt * 131u + i * 7u + (i >> 8));
}
static uint8_t want[OBJ_NOBJ][ST_PAYLOAD_MAX];
static int want_len[OBJ_NOBJ];
static int loads_as(uint32_t obj)
{
    static uint8_t got[ST_PAYLOAD_MAX];
    int n = st_load(obj, got, sizeof got);
    return want_len[obj] <= 0 ? n < 0 : n == want_len[obj] && !memcmp(got, want[obj], (size_t)n);
}
static int all_load(void)
{
    uint32_t o;
    for (o = 0; o < OBJ_NOBJ; o++)
        if (!loads_as(o))
            return 0;
    return 1;
}
static void save(uint32_t o, uint32_t len, uint32_t salt, int *ok)
{
    fill(want[o], len, salt);
    want_len[o] = (int)len;
    *ok &= st_save(o, want[o], len) == 0;
}

int main(void)
{
    uint32_t s, k, o, i;
    int ok;

    /* before the scenes: slots 1, 2, 4 and 8 saved (a project and its lanes, A/B), one with an older copy beside it;
     * the presets and settings at their pairs; the sectors past the old pairs as a unit may have them (not erased) */
    memset(nor, 0xFF, sizeof nor);
    for (i = 0xB7000u; i < 0xD8000u; i++)
        nor[i] = (uint8_t)(i * 2654435761u >> 24);
    for (s = 0; s < NPROJ; s++) {
        if (s != 0 && s != 1 && s != 3 && s != 7)
            continue;
        for (k = 0; k < 2u; k++) {
            uint8_t old[ST_PAYLOAD_MAX];
            o = OBJ_PROJ0 + 2u * s + k;
            fill(want[o], k ? 3204u : 2828u, o);
            want_len[o] = k ? 3204 : 2828;
            if (s == 1) {
                fill(old, (uint32_t)want_len[o], o + 50u);
                old_copy(o, 0, 3u, old, (uint32_t)want_len[o]);
                old_copy(o, 1, 4u, want[o], (uint32_t)want_len[o]);
            } else {
                old_copy(o, s & 1u, 1u, want[o], (uint32_t)want_len[o]);
            }
        }
    }
    fill(want[OBJ_PRESETS0], 3716, 9);
    want_len[OBJ_PRESETS0] = 3716;
    old_copy(OBJ_PRESETS0, 0, 2u, want[OBJ_PRESETS0], 3716);
    fill(want[OBJ_SETTINGS], 60, 10);
    want_len[OBJ_SETTINGS] = 60;
    old_copy(OBJ_SETTINGS, 1, 7u, want[OBJ_SETTINGS], 60);
    st_pool_scan = APP_STORE_POOL_OLD;
    check("before the boot's move: every project loads where it is (the old pairs are the pool's first sectors)",
          all_load());
    check("the move: nothing to move, the whole pool read from then", st_pool_boot() == 0 &&
                                                                       st_pool_scan == APP_STORE_POOL_N);
    check("after it: every object as before, the scenes 2..4 none", all_load());
    check("room: the 65 sectors less the 8 current copies (the older one is free)", st_pool_room() == 65 - 8);

    /* every slot's five objects saved, twice */
    ok = 1;
    for (s = 0; s < NPROJ; s++) {
        save(OBJ_PROJ0 + 2u * s, 3424u, 100u + s, &ok);
        save(OBJ_PROJ0 + 2u * s + 1u, 3204u, 200u + s, &ok);
        for (k = 0; k < 3u; k++)
            save(OBJ_SCN0 + 3u * s + k, 3204u, 300u + s * 3u + k, &ok);
    }
    check("all eight slots' five objects saved", ok && all_load());
    ok = 1;
    for (o = OBJ_PROJ0; o < OBJ_SCN5; o++) {
        static uint8_t prev[ST_PAYLOAD_MAX], got[ST_PAYLOAD_MAX];
        uint32_t n = (uint32_t)want_len[o];
        memcpy(prev, want[o], n);
        save(o, n, 400u + o, &ok);
        ok &= st_load_prev(o, got, sizeof got) == (int)n && !memcmp(got, prev, n);
    }
    check("saved again: all load, each with its previous copy kept (40 + 25 sectors)", ok && all_load());
    check("the presets and the settings untouched", loads_as(OBJ_PRESETS0) && loads_as(OBJ_SETTINGS));

    /* many saves at random: everything as last saved, never full */
    srand(7);
    ok = 1;
    for (i = 0; i < 3000u; i++) {
        o = OBJ_PROJ0 + (uint32_t)rand() % (APP_NPROJ_OBJ + APP_NSCN_OBJ);
        save(o, 1u + (uint32_t)rand() % PLAT_STORE_MAX, 1000u + i, &ok);
        if (i % 97u == 0)
            ok &= all_load();
    }
    check("3000 saves of random objects and lengths: all as last saved, the pool never full", ok && all_load());

    /* decision 46: scenes 5..12 are new objects, each a sector more, until the pool is full */
    {
        int r, full = 0, saved = 0;
        uint32_t room0 = (uint32_t)st_pool_room(), j;
        for (o = OBJ_SCN5; o < OBJ_NOBJ && !full; o++) {
            static uint8_t buf[ST_PAYLOAD_MAX];
            fill(buf, 3336u, 5000u + o);
            r = st_save(o, buf, 3336u);
            if (r == 0) {
                memcpy(want[o], buf, 3336u);
                want_len[o] = 3336;
                saved++;
            } else {
                full = r == -8;
            }
        }
        check("scenes 5..12: new objects saved till the pool is full (a sector each), then refused", full &&
              saved >= (int)room0 && st_pool_room() == 0);
        check("refused: nothing written, everything as last saved", all_load());
        o = OBJ_PROJ0 + 3u;
        r = st_save(o, want[o], (uint32_t)want_len[o]);
        check("no sector free: an object stored already cannot be saved again either (-8: app.c needs one free)",
              r == -8 && all_load());
        o = OBJ_SCN5 + 2u;                       /* an emptied scene: erased, its sectors free */
        check("an empty scene's object (a save of none) erased: its sector free, it loads as none",
              st_save(o, want[o], 0) == 0 && st_load(o, want[o], ST_PAYLOAD_MAX) < 0 && st_pool_room() >= 1);
        want_len[o] = 0;
        ok = 1;                                  /* one sector free: each stored object saved again in turn */
        for (j = OBJ_PROJ0; j < OBJ_NOBJ; j++)
            if (want_len[j] > 0)
                save(j, (uint32_t)want_len[j], 7000u + j, &ok);
        check("with one sector free, every stored object saved again in turn (each frees its old copy for the next)",
              ok && all_load());
    }
    printf("store: %d checks, %s\n", checks, fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
