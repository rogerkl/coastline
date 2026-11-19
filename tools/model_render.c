/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The voice model rendered the way a 0-Coast was recorded (documentation/0coast-measurements.md): a held drone (a
 * voltage into Dynamics CV, as a held note with Sustain at full gives), knobs set, one knob stepped through values for
 * SECS each. tools/model_compare.py builds and runs it.
 *
 *   model_render OUT.wav VOCT SECS [name=value ...] [sweep=name:v0,v1,...]
 *
 * VOCT: the pitch on 1V/Oct (0 V is C3); names as the panel's (voice.h VP_*, lower case: overtone, multiply,
 * mult_att, balance, dynamics, ...), and cycle=0/1, quality=0..3 (default 2x), dyncv=V (into Dynamics, default 9.1:
 * a 0-Coast's Sustain at full). Writes a mono 24-bit WAV of the voice's Dynamics output / 16 (+-8 V is +-0.5), at
 * 44118 Hz. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "voice.h"

static const char *NAMES[VP_N] = {"pitch", "fine", "linfm", "overtone", "ovt_att", "multiply", "mult_att", "rise",
                                  "fall", "slope_resp", "onset", "sustain", "decay", "contour_resp", "balance",
                                  "dynamics", "math_att", "level", "pan", "glide", "send"};

static int param(const char *n)
{
    int i;
    for (i = 0; i < VP_N; i++)
        if (NAMES[i] && !strcmp(NAMES[i], n))
            return i;
    fprintf(stderr, "model_render: no parameter '%s'\n", n);
    exit(1);
}

static void put16(FILE *f, unsigned v) { fputc((int)(v & 255u), f); fputc((int)((v >> 8) & 255u), f); }
static void put32(FILE *f, unsigned long v) { put16(f, (unsigned)(v & 0xFFFFu)); put16(f, (unsigned)(v >> 16)); }

#define MAXSTEPS 256
static float tri[256], sq[256], sl[256], eoc[256], con[256], eon[256], dyn[256];

int main(int argc, char **argv)
{
    voice_t v;
    voice_panel_t p;
    voice_in_t in;
    voice_out_t out = {tri, sq, sl, eoc, con, eon, dyn, 0};
    float secs, steps[MAXSTEPS];
    int sweep = -1, nst = 1, i, s, quality = QUALITY_2X;
    long n, pos;
    FILE *f;
    if (argc < 4) {
        fprintf(stderr, "model_render OUT.wav VOCT SECS [name=value ...] [sweep=name:v0,v1,...]\n");
        return 1;
    }
    voice_panel_default(&p);
    p.cycle = 0;
    p.f[VP_DYNAMICS] = 1.0f;
    memset(&in, 0, sizeof in);
    in.voct = (float)atof(argv[2]);
    in.patched = IN_DYN_CV;
    in.dynamics_cv = 9.1f;
    secs = (float)atof(argv[3]);
    steps[0] = 0.0f;
    for (i = 4; i < argc; i++) {
        char *eq = strchr(argv[i], '=');
        if (!eq)
            continue;
        *eq = 0;
        if (!strcmp(argv[i], "sweep")) {
            char *c = strchr(eq + 1, ':'), *t;
            if (!c) {
                fprintf(stderr, "model_render: sweep=name:v0,v1,...\n");
                return 1;
            }
            *c = 0;
            sweep = param(eq + 1);
            nst = 0;
            for (t = strtok(c + 1, ","); t && nst < MAXSTEPS; t = strtok(0, ","))
                steps[nst++] = (float)atof(t);
        } else if (!strcmp(argv[i], "cycle")) {
            p.cycle = (uint8_t)atoi(eq + 1);
        } else if (!strcmp(argv[i], "quality")) {
            quality = atoi(eq + 1);
        } else if (!strcmp(argv[i], "dyncv")) {
            in.dynamics_cv = (float)atof(eq + 1);
        } else {
            p.f[param(argv[i])] = (float)atof(eq + 1);
        }
    }
    n = (long)(secs * COAST_FS);
    if (sweep >= 0)
        p.f[sweep] = steps[0];
    voice_init(&v, &p, 1u);
    v.quality = (uint8_t)quality;
    v.no_skip = 1;
    f = fopen(argv[1], "wb");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    fputs("RIFF", f);
    put32(f, 36ul + (unsigned long)(n * nst * 3));
    fputs("WAVEfmt ", f);
    put32(f, 16ul);
    put16(f, 1u);
    put16(f, 1u);
    put32(f, 44118ul);
    put32(f, 44118ul * 3ul);
    put16(f, 3u);
    put16(f, 24u);
    fputs("data", f);
    put32(f, (unsigned long)(n * nst * 3));
    for (s = 0; s < nst; s++) {
        if (sweep >= 0)
            p.f[sweep] = steps[s];
        for (pos = 0; pos < n; pos += 256) {
            uint32_t k = (uint32_t)(n - pos < 256 ? n - pos : 256), j;
            voice_render(&v, &p, &in, &out, 0, k);
            for (j = 0; j < k; j++) {
                long q = (long)(dyn[j] * (1.0f / 16.0f) * 8388608.0f);
                q = q > 8388607L ? 8388607L : q < -8388608L ? -8388608L : q;
                fputc((int)(q & 255), f);
                fputc((int)((q >> 8) & 255), f);
                fputc((int)((q >> 16) & 255), f);
            }
        }
    }
    fclose(f);
    return 0;
}
