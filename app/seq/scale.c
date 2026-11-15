/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Scales (scale.h) */
#include "scale.h"

static const uint16_t MASK[SC_N] = {
    0xFFFu,                                    /* chromatic */
    0xAB5u,                                    /* major: 0 2 4 5 7 9 11 */
    0x5ADu,                                    /* minor: 0 2 3 5 7 8 10 */
    0x6ADu,                                    /* dorian: 0 2 3 5 7 9 10 */
    0x5ABu,                                    /* phrygian: 0 1 3 5 7 8 10 */
    0xAD5u,                                    /* lydian: 0 2 4 6 7 9 11 */
    0x6B5u,                                    /* mixolydian: 0 2 4 5 7 9 10 */
    0x9ADu,                                    /* harmonic minor: 0 2 3 5 7 8 11 */
    0xAADu,                                    /* melodic minor: 0 2 3 5 7 9 11 */
    0x295u,                                    /* pentatonic major: 0 2 4 7 9 */
    0x4A9u,                                    /* pentatonic minor: 0 3 5 7 10 */
    0x4E9u,                                    /* blues: 0 3 5 6 7 10 */
    0x555u,                                    /* whole tone: 0 2 4 6 8 10 */
};
static const char *const NAME[SC_N] = {"CHROMATIC", "MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYDIAN",
                                       "HARM MINOR", "MEL MINOR", "PENTA MAJ", "PENTA MIN", "BLUES", "WHOLE TONE"};

const char *scale_name(int scale) { return NAME[(unsigned)scale < SC_N ? scale : 0]; }

const char *note_name(int note)
{
    static const char *const N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return N[((note % 12) + 12) % 12];
}

int scale_has(int scale, int root, int note)
{
    int i = (((note - root) % 12) + 12) % 12;
    return (MASK[(unsigned)scale < SC_N ? scale : 0] >> i) & 1;
}

int scale_quantize(int note, int scale, int root)
{
    int d;
    for (d = 0; d < 12; d++) {                  /* the nearest: below first, so a tie goes down */
        if (scale_has(scale, root, note - d))
            return note - d;
        if (scale_has(scale, root, note + d))
            return note + d;
    }
    return note;
}

int scale_step(int note, int scale, int root, int degrees)
{
    int n = scale_quantize(note, scale, root);
    while (degrees > 0 && n < 127) {
        n++;
        if (scale_has(scale, root, n))
            degrees--;
    }
    while (degrees < 0 && n > 0) {
        n--;
        if (scale_has(scale, root, n))
            degrees++;
    }
    return n < 0 ? 0 : n > 127 ? 127 : n;
}
