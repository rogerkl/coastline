/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The master clock, in the render: 96 ticks a quarter note (PPQN), counted as a whole number of ticks and the way to the
 * next, so every lane works from one count and lanes at any division stay aligned for good. Its own tempo (CLK_INT) or
 * MIDI clock in (CLK_MIDI: 24 a quarter, 4 of ours each): the tempo from the last beat's ticks, the position following
 * each tick and never stepping back; start, continue, stop and song position.
 *
 * A block: clk_block_begin (the tempo, where the clock is), then the lanes place their events with clk_samples_to,
 * then clk_block_end (on n samples). Times in samples are the render's own count (clk_t.sample). */
#pragma once
#include <stdint.h>

#define PPQN 96u
#define TICKS_16TH 24u
#define MIDI_TICKS 25u                  /* the MIDI tick times kept: a beat's intervals */

enum { CLK_INT, CLK_MIDI };

typedef struct {
    float bpm;                          /* the tempo of CLK_INT, 20..300 */
    uint8_t source;                     /* CLK_INT or CLK_MIDI */
    uint8_t running;                    /* the transport */
    uint32_t epoch;                     /* counts starts and song positions: the lanes start again when it changes */
    uint32_t tick;                      /* whole ticks since the start, at the block's start */
    float frac;                         /* and the way to the next, 0..1 */
    float tps;                          /* ticks a sample this block */
    uint32_t sample;                    /* samples since power-on, at the block's start */
    /* MIDI clock in */
    uint32_t mticks;                    /* MIDI ticks since the start or the song position */
    uint32_t mt[MIDI_TICKS];            /* when the last ticks came (samples), a ring */
    uint32_t mn, mi;                    /* how many kept, where the next goes */
    float mtps;                         /* the tempo they give, our ticks a sample */
} clk_t;

void clk_init(clk_t *c, float bpm);
void clk_start(clk_t *c);               /* from the start */
void clk_stop(clk_t *c);
void clk_continue(clk_t *c);
/* MIDI real-time in, before the block: 0xF8 tick, 0xFA start, 0xFB continue, 0xFC stop, 0xF2 song position (spp, in
 * 16ths); at: when it came (samples, the clk_t.sample count; before the block's start) */
void clk_midi(clk_t *c, uint8_t status, uint32_t spp, uint32_t at);
void clk_block_begin(clk_t *c, uint32_t n);
void clk_block_end(clk_t *c, uint32_t n);
float clk_bpm_now(const clk_t *c);      /* the tempo playing (CLK_MIDI: as measured; 0 while none) */

/* samples from the block's start to the tick position t + f (f may be past 1), negative before it */
static inline float clk_samples_to(const clk_t *c, uint32_t t, float f)
{
    return ((float)(int32_t)(t - c->tick) + f - c->frac) / c->tps;
}
