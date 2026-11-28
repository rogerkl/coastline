/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* BENCH's CPU view: what an operation costs on the FM-1's core, timed in the main loop (the best of 16 runs, so an
 * interrupt in one does not count). A float add, multiply and divide each waiting on the last (their latency); a load
 * waiting on the last (a chase through 1 KB); loads and stores in a row; a spill (a value stored and read back, then
 * added to: what a register the compiler ran short of costs); a call; and 256 adds in four chains as straight code
 * (as many as the core can overlap) in the flash, run cold (the first time since power-on: the flash's misses) and
 * warm, and the same code in RAM. In cycles at the clock it runs at (360 or 396 MHz) x 10. The host has none of it:
 * all 0. */
#pragma once
#include <stdint.h>

enum { PR_FADD, PR_FMUL, PR_FDIV, PR_LOAD, PR_LOADS, PR_STORE, PR_SPILL, PR_CALL, PR_COLD, PR_WARM, PR_RAM, PR_N };
extern const char *const PROBE_NAME[PR_N];

/* runs them (about a millisecond); c10[k]: probe k's cycles an operation x 10. The cold run is the first call's: later
 * calls keep it */
void probe_run(uint16_t *c10);
