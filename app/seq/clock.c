/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The master clock (clock.h) */
#include "clock.h"
#include "../dsp/coast.h"

#define TPS_OF(bpm) ((bpm) * (float)PPQN / (60.0f * COAST_FS))

void clk_init(clk_t *c, float bpm)
{
    uint8_t *b = (uint8_t *)c;
    uint32_t i;
    for (i = 0; i < sizeof *c; i++)
        b[i] = 0;
    c->bpm = bpm;
    c->tps = TPS_OF(bpm);
}

static void restart(clk_t *c, uint32_t tick)
{
    c->tick = tick;
    c->frac = 0.0f;
    c->epoch++;
}

void clk_start(clk_t *c)
{
    restart(c, 0);
    c->mticks = 0;
    c->running = 1;
}

void clk_stop(clk_t *c) { c->running = 0; }

void clk_continue(clk_t *c) { c->running = 1; }

void clk_midi(clk_t *c, uint8_t status, uint32_t spp, uint32_t at)
{
    if (c->source != CLK_MIDI)
        return;
    switch (status) {
    case 0xF8:
        c->mt[c->mi] = at;
        c->mi = (c->mi + 1u) % MIDI_TICKS;
        if (c->mn < MIDI_TICKS)
            c->mn++;
        if (c->mn >= 2u) {                      /* the tempo over the ticks kept: up to a beat */
            uint32_t newest = c->mt[(c->mi + MIDI_TICKS - 1u) % MIDI_TICKS];
            uint32_t oldest = c->mt[(c->mi + MIDI_TICKS - c->mn) % MIDI_TICKS];
            if (newest != oldest)
                c->mtps = 4.0f * (float)(c->mn - 1u) / (float)(newest - oldest);
        }
        if (c->running)
            c->mticks++;
        break;
    case 0xFA:
        clk_start(c);
        break;
    case 0xFB:
        c->running = 1;
        break;
    case 0xFC:
        c->running = 0;
        break;
    case 0xF2:
        c->mticks = spp * 6u;                   /* (a 16th is 6 MIDI ticks) */
        restart(c, c->mticks * 4u);
        break;
    default:
        break;
    }
}

void clk_block_begin(clk_t *c, uint32_t n)
{
    if (c->source != CLK_MIDI) {
        c->tps = TPS_OF(c->bpm);
        return;
    }
    if (c->mtps <= 0.0f || c->mn < 2u) {        /* no tempo yet: still */
        c->tps = 1e-9f;
        return;
    }
    {
        /* where MIDI says we are: its last tick, and on at its tempo, but not past the next tick; we follow it, never
         * stepping back, and this block may not run past that limit either */
        uint32_t last = c->mt[(c->mi + MIDI_TICKS - 1u) % MIDI_TICKS], base = c->mticks * 4u;
        float ahead = (float)(c->sample - last) * c->mtps, room;
        if (ahead > 3.999f)
            ahead = 3.999f;
        if (c->running) {
            float have = (float)(int32_t)(c->tick - base) + c->frac;
            if (ahead > have) {                 /* behind MIDI: catch up */
                uint32_t w = (uint32_t)ahead;
                c->tick = base + w;
                c->frac = ahead - (float)w;
                have = ahead;
            }
            room = 3.999f - have;
            c->tps = c->mtps;
            if ((float)n * c->tps > room)       /* (no further than the next MIDI tick in this block) */
                c->tps = room > 0.0f ? room / (float)n : 1e-9f;
        } else {
            c->tps = c->mtps;
        }
    }
}

void clk_block_end(clk_t *c, uint32_t n)
{
    c->sample += n;
    if (c->running) {
        float f = c->frac + (float)n * c->tps;
        uint32_t w = (uint32_t)f;
        c->tick += w;
        c->frac = f - (float)w;
    }
}

float clk_bpm_now(const clk_t *c)
{
    if (c->source != CLK_MIDI)
        return c->bpm;
    return c->mn >= 2u ? c->mtps * 60.0f * COAST_FS / (float)PPQN : 0.0f;
}
