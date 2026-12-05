/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The voices' MIDI channels (DESIGN.md decision 49): a voice's channel plays its lane A, the next one its lane B (none
 * past channel 16, or with the voice OFF). The defaults 1 (+2), 3 (+4), 5 (+6), 7 (+8); settings saved before lane B
 * had a channel, at the old defaults 1, 2, 3, 4, move to them once (others are kept). Channels are 0..15, MIDI_OFF. */
#pragma once
#include <stdint.h>

#define MIDI_OFF 16u                     /* no channel */

static inline uint32_t midi_b_ch(uint32_t a) { return a < 15u ? a + 1u : MIDI_OFF; }

/* the settings' channels for four voices and their flag (0: saved before lane B had a channel); 1 when they moved */
static inline int midi_ch_upgrade(uint8_t ch[4], uint8_t *flag)
{
    int moved = 0;
    if (!*flag && ch[0] == 0u && ch[1] == 1u && ch[2] == 2u && ch[3] == 3u) {
        ch[1] = 2u;
        ch[2] = 4u;
        ch[3] = 6u;
        moved = 1;
    }
    *flag = 1u;
    return moved;
}
