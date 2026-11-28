/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* BENCH's CPU view (probe.h). No inline asm (the build allows it in the BSP only): the inputs come from volatiles and
 * the results go to one, so nothing is worked out at compile time or dropped, and float sums are never regrouped (no
 * -ffast-math), so a chain stays a chain. */
#include "probe.h"
#include "plat.h"

const char *const PROBE_NAME[PR_N] = {"FADD", "FMUL", "FDIV", "LOAD", "LOADS", "STORE", "SPILL", "CALL", "FLASH COLD",
                                      "FLASH", "RAM"};

#ifdef PLAT_HOST
void probe_run(uint16_t *c10)                    /* (the host's numbers would say nothing of the FM-1's) */
{
    uint32_t k;
    for (k = 0; k < PR_N; k++)
        c10[k] = 0;
}
#else

#define RUNS 16u
#define CHASE 256u                               /* 1 KB of indices */
#define R4(s) s s s s
#define R16(s) R4(s) R4(s) R4(s) R4(s)
#define R64(s) R16(s) R16(s) R16(s) R16(s)

static uint32_t chase[CHASE];
static float row[512];
static volatile float v_one = 1.0f, v_step = 1.0000001f, sink;
static volatile uint32_t v_zero, isink;
static uint16_t cold10;

/* cycles x 10 an operation for t ticks over n operations (a tick: 15 cycles at 360 MHz, 16.5 at 396) */
static uint16_t c10_of(uint32_t t, uint32_t n)
{
    uint32_t c = t * (plat_cpu_396() ? 165u : 150u) / n;
    return (uint16_t)(c > 65535u ? 65535u : c);
}

static void chase_init(void)                     /* one cycle through every entry, in a scattered order */
{
    uint32_t i, k = 0;
    for (i = 1; i < CHASE; i++) {                /* 97 is prime to 256: i x 97 visits each once */
        uint32_t nx = (i * 97u) & (CHASE - 1u);
        chase[k] = nx;
        k = nx;
    }
    chase[k] = 0;
}

__attribute__((noinline)) static float inc1(float x) { return x + 1.0f; }

/* 256 adds in four chains, as straight code: in the flash, and in RAM */
#define ADDS                                                                                                           \
    float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;                                                                  \
    R64(a0 += y0; a1 += y1; a2 += y2; a3 += y3;)                                                                       \
    return a0 + a1 + a2 + a3;
__attribute__((noinline)) static float adds_flash(float y0, float y1, float y2, float y3) { ADDS }
PLAT_RAM_CODE __attribute__((noinline)) static float adds_ram(float y0, float y1, float y2, float y3) { ADDS }

#define BEST(k, t) best[k] = (t) < best[k] ? (t) : best[k]

void probe_run(uint16_t *c10)
{
    static int first = 1;
    uint32_t best[PR_N], r, k;
    float (*ram)(float, float, float, float) = PLAT_FAR(adds_ram);
    for (k = 0; k < PR_N; k++)
        best[k] = 0xFFFFFFFFu;
    if (first) {                                 /* the straight code's first run: from the flash */
        float y = v_one;
        uint32_t t0 = plat_ticks24();
        sink = adds_flash(y, y * 1.1f, y * 1.2f, y * 1.3f);
        cold10 = c10_of(plat_ticks24() - t0, 256u);
        first = 0;
    }
    chase_init();
    for (k = 0; k < 512u; k++)
        row[k] = (float)k;
    for (r = 0; r < RUNS; r++) {
        uint32_t t0, j, i;
        float x = v_one, y = v_step, s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
        volatile float slot = 0.0f;
        t0 = plat_ticks24();                     /* each operation waiting on the last */
        for (j = 0; j < 64u; j++) {
            R16(x = x + y;)
        }
        BEST(PR_FADD, plat_ticks24() - t0);
        t0 = plat_ticks24();
        for (j = 0; j < 64u; j++) {
            R16(x = x * y;)
        }
        BEST(PR_FMUL, plat_ticks24() - t0);
        t0 = plat_ticks24();
        for (j = 0; j < 64u; j++) {
            R16(x = y / x;)
        }
        BEST(PR_FDIV, plat_ticks24() - t0);
        i = v_zero;
        t0 = plat_ticks24();
        for (j = 0; j < 64u; j++) {
            R16(i = chase[i];)
        }
        BEST(PR_LOAD, plat_ticks24() - t0);
        isink = i;
        t0 = plat_ticks24();                     /* loads in a row, into four sums */
        for (j = 0; j < 512u; j += 4u) {
            s0 += row[j];
            s1 += row[j + 1u];
            s2 += row[j + 2u];
            s3 += row[j + 3u];
        }
        BEST(PR_LOADS, plat_ticks24() - t0);
        sink = s0 + s1 + s2 + s3;
        t0 = plat_ticks24();                     /* stores in a row */
        for (j = 0; j < 512u; j++)
            row[j] = x;
        BEST(PR_STORE, plat_ticks24() - t0);
        t0 = plat_ticks24();                     /* a spill: stored, read back, added to */
        for (j = 0; j < 64u; j++) {
            R16(slot = x; x = slot + y;)
        }
        BEST(PR_SPILL, plat_ticks24() - t0);
        t0 = plat_ticks24();
        for (j = 0; j < 64u; j++) {
            R16(x = inc1(x);)
        }
        BEST(PR_CALL, plat_ticks24() - t0);
        sink = x;
        t0 = plat_ticks24();
        sink = adds_flash(y, y * 1.1f, y * 1.2f, y * 1.3f);
        BEST(PR_WARM, plat_ticks24() - t0);
        t0 = plat_ticks24();
        sink = ram(y, y * 1.1f, y * 1.2f, y * 1.3f);
        BEST(PR_RAM, plat_ticks24() - t0);
    }
    for (k = 0; k < PR_N; k++)
        c10[k] = c10_of(best[k], k == PR_LOADS || k == PR_STORE ? 512u : k == PR_WARM || k == PR_RAM ? 256u : 1024u);
    c10[PR_COLD] = cold10;
}
#endif
