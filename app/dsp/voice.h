/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* One voice: the 0-Coast's signal path (DESIGN.md section 4) and its normals.
 *
 *   Oscillator (Triangle, Square) -> Overtone (+ Slope, a fixed wire) -> Multiply -> Balance (OVRTN side)
 *   Balance input (normalled: Triangle) -> Balance (FUND side) -> Dynamics -> out
 *   Slope -> Multiply CV, Contour -> Dynamics CV, offsets -> Balance CV and Math channel 2 (normals)
 *
 * What reaches the inputs from outside (the lanes' CV and gates, the matrix's cables) comes in a voice_in_t, constant
 * for a call: the caller splits a block where an input changes (a gate's edge, a note). The panel (voice_panel_t) is
 * what the UI sets and a project saves; the voice glides to it (no zipper). The quality (alias control), drift and
 * woodiness are GLO's.
 *
 * A silent voice (Contour idle, the gate closed, nothing patched into Dynamics) skips Overtone, Multiply, the
 * oversampling and the gate; its oscillator, Slope and Contour still run, as their outputs are sources. */
#pragma once
#include "osc.h"
#include "overtone.h"
#include "multiply.h"
#include "slope.h"
#include "contour.h"
#include "dynamics.h"
#include "vmath.h"
#include "random.h"
#include "os.h"
#include "eq.h"

/* the panel, by parameter: knobs 0..1 unless noted */
enum {
    VP_PITCH,                     /* semitones, -PITCH_RANGE..+PITCH_RANGE */
    VP_FINE,                      /* cents, -FINE_RANGE..+FINE_RANGE */
    VP_LINFM,                     /* Lin FM input attenuator */
    VP_OVERTONE, VP_OVT_ATT,      /* Overtone, its CV attenuator */
    VP_MULTIPLY, VP_MULT_ATT,     /* Multiply, its CV attenuverter (-1..1) */
    VP_RISE, VP_FALL,             /* Slope (Lock: Rise = skew, Fall = interval) */
    VP_SLOPE_RESP,                /* -1 log .. 0 linear .. +1 expo */
    VP_ONSET, VP_SUSTAIN, VP_DECAY,
    VP_CONTOUR_RESP,              /* 0 linear .. 1 expo */
    VP_BALANCE, VP_DYNAMICS,
    VP_MATH_ATT,                  /* Voltage Math channel 2's attenuverter (-1..1) */
    VP_LEVEL, VP_PAN,             /* the output (new): level 0..1, pan -1..1 */
    VP_GLIDE,                     /* lane A's pitch glides: 0 off, else a time constant (tune.h GLIDE_T_*) */
    VP_SEND,                      /* the FX send, 0..1 (the mix's: after LEVEL and the mute; fx/fx.h) */
    VP_EQ_G1, VP_EQ_G2, VP_EQ_G3, VP_EQ_G4,   /* the EQ's gains, dB (-EQ_DB..+EQ_DB; decision 41: the mix's, eq.h) */
    VP_EQ_F1, VP_EQ_F2, VP_EQ_F3, VP_EQ_F4,   /* and frequencies, semitones above 20 Hz (each band's range) */
    VP_N
};
#define VP_N_PJ05 (VP_EQ_G1)              /* the panel before the EQ (proj/project.c's upgrade, the presets' layout) */
typedef struct {
    float f[VP_N];
    uint8_t cycle;                /* Slope's Cycle button */
    uint8_t track;                /* TRACK_OFF, TRACK_CAL, TRACK_LOCK */
} voice_panel_t;

/* the inputs whose normal (inside the voice) is off: their row's N in the matrix (DESIGN.md section 7, decision 1).
 * Normal on or off, the row's cables come in the matching voice_in_t field and add to it */
enum {
    IN_MULT_CV = 1u << 0,         /* normal: Slope */
    IN_BAL_IN = 1u << 1,          /* normal: Triangle (balance_audio carries the cables) */
    IN_BAL_CV = 1u << 2,          /* normal: an offset (the knob sets the balance) */
    IN_DYN_CV = 1u << 3,          /* normal: Contour */
    IN_MATH2 = 1u << 4            /* normal: an offset */
};

typedef struct {
    float voct;                   /* 1V/Oct (V): lane A's pitch and the cables, summed */
    float linfm;                  /* Lin FM input (V), when linfm_audio is 0 */
    const float *linfm_audio;     /* or a sample each (from the call's first), 0: none */
    const float *balance_audio;   /* the Balance input's cables a sample each (0: none) */
    float overtone_cv, multiply_cv, slope_time, decay_cv, balance_cv, dynamics_cv, math1, math2;   /* V */
    float gate, trig, cycle, clock;   /* Contour Gate, Slope Trigger and Cycle, Random's clock: levels (V) */
    const float *clock_audio;     /* Random's clock: its cables a sample each (from the call's first), added to clock;
                                     0: none (decision 37: a voice's square clocks it at audio rate) */
    float sync;                   /* Slope's phase reset (lane B's gate in OSC role): a rising edge (V) */
    uint32_t patched;             /* IN_*: normals off */
} voice_in_t;

/* the outputs, a sample each (VOICE_MAXN floats each): what the matrix will offer as sources (rnd may be 0: not kept) */
typedef struct {
    float *tri, *sq, *slope, *eoc, *contour, *eon, *dyn, *rnd;
} voice_out_t;

enum { QUALITY_NONE, QUALITY_ADAA, QUALITY_2X, QUALITY_4X, QUALITY_N };

/* BENCH's profile of the voice's own parts (VT_*: the per-call set-up, the three passes, a silent call's loop): with a
 * clock set (the app's plat_ticks24), voice_render adds each part's ticks to the voice's pt[] (each voice is rendered
 * by one core a block, so no two write one) */
enum { VT_SETUP, VT_CTL, VT_AUDIO, VT_GATE, VT_SILENT, VT_N };
extern uint32_t (*voice_clock)(void);

typedef struct {
    voice_panel_t sm;             /* the panel as the voice has it now (gliding to the target) */
    osc_t osc;
    slope_t slope;
    contour_t con;
    lpg_t lpg;
    rnd_t rnd;
    adaa_t adaa;
    hb_t hb1, hb2;                /* 4x's first stage; the last stage */
    float s_hx, s_hy;             /* Slope into Overtone: its DC taken out */
    ovt_t ovt;                    /* the Overtone path's state */
    ovt_rate_t orate;             /* its filters at the rate it runs at, */
    float orate_fs;               /* worked out for this rate (0: not yet) */
    float s_last, g_last, gn_last;   /* the last sample's Slope (no DC), Multiply's gain and scale: the oversampled path
                                        ramps */
    float t_last;                 /* quality 1: the last Fundamental (it waits as long as ADAA's folder) */
    float random, math;           /* Random's last value (out->rnd has it a sample each) and Voltage Math's output
                                     (V), held for the call */
    uint32_t lpg_left;            /* samples until the low-pass gate's next target */
    float glide_v;                /* Glide: lane A's pitch as it has got to (V) */
    float drift_t, drift_1, drift_2;   /* Drift: where it heads, and its two smoothing stages (-1..1) */
    int32_t drift_left;           /* samples until it heads somewhere new */
    rnd_t drift_rnd;
    float wood_c;                 /* Woodiness: the gate's control as the vactrol lets it go */
    float drift_amt, wood_amt;    /* GLO's: 0..1 */
    uint8_t quality;              /* QUALITY_*: GLO's */
    uint8_t overdrive;            /* Lin FM overdrive: GLO's */
    uint8_t glide_set;            /* glide_v holds a pitch */
    uint8_t skipping;             /* silent last call: the audio path was skipped */
    uint8_t no_skip;              /* (tests: never skip) */
    uint8_t sync_hi;              /* the sync input was high */
    uint32_t pt[VT_N];            /* where its time goes (voice_clock's ticks, summed: the caller reads and clears) */
    float slope_in[5], con_in[5]; /* what slope_control and contour_control were last given (the same again: their
                                     outputs as they are, not worked out again) */
    int32_t slope_track;
    uint8_t slope_ok, con_ok;
} voice_t;


void voice_panel_default(voice_panel_t *p);
float voice_glide_time(float knob);           /* s; 0 at 0 (off) */
void voice_init(voice_t *v, const voice_panel_t *p, uint32_t seed);
/* n (1..VOICE_MAXN) samples into out at off: the panel glides towards *target */
void voice_render(voice_t *v, const voice_panel_t *target, const voice_in_t *in, const voice_out_t *out, uint32_t off,
                  uint32_t n);
