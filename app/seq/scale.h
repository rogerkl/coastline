/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* Scales: a 12-bit mask each (bit i: i semitones above the root is in it), quantising to the nearest note in the scale,
 * and stepping through its degrees (the SEQ page's NOTE knob). Notes are MIDI numbers. */
#pragma once
#include <stdint.h>

enum {
    SC_CHROMATIC, SC_MAJOR, SC_MINOR, SC_DORIAN, SC_PHRYGIAN, SC_LYDIAN, SC_MIXOLYDIAN, SC_HARMONIC, SC_MELODIC,
    SC_PENTA_MAJOR, SC_PENTA_MINOR, SC_BLUES, SC_WHOLE, SC_N
};

const char *scale_name(int scale);           /* "MAJOR", ... (short, for the screen) */
int scale_has(int scale, int root, int note);
int scale_quantize(int note, int scale, int root);       /* the nearest note in it (a tie goes down) */
int scale_step(int note, int scale, int root, int degrees);   /* quantised, then `degrees` steps up or down, 0..127 */
const char *note_name(int note);              /* the pitch class: "C", "C#", ... */
