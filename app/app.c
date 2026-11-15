/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* COASTLINE, milestone 1: one voice of the 0-Coast model (dsp/voice.h) played by a hard-coded pattern, the keys and
 * MIDI. The VOICE page (EDIT) sets its panel; the BENCH page (GLO) shows what it costs and measures it (AUTO).
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope;
 * dsp/*.c are compiled apart at -O2 (fm1.toml o2). */
#include "fastmath.h"
#include "dsp/voice.h"

#define COPIES_MAX 4u                    /* BENCH: the voice rendered up to four times, as four voices would cost */
#define NOUT 7u                          /* a voice's output buffers (voice_out_t) */

/* ------------------------------------------------------------------ settings --- */
#define SET_MAGIC 0x434C3031u            /* "CL01": another magic loads the defaults */
typedef struct {
    uint32_t magic;
    voice_panel_t panel;                 /* the voice's panel */
    uint8_t quality;                     /* QUALITY_*: alias control (GLO's in the end, decision 6) */
    uint8_t overdrive;                   /* Lin FM overdrive (GLO's) */
    uint8_t copies;                      /* BENCH: 1..4 */
    uint8_t worst;                       /* BENCH: the worst-case patch */
    uint8_t cores;                       /* BENCH: 1 or 2, from the next start */
    int8_t octave;                       /* the keys: -2..+2 */
    uint8_t playing;                     /* the pattern runs */
    uint8_t rsv[1];
} settings_t;
static settings_t set;
static uint8_t set_dirty;
static int two_cores;                    /* the second core took the job at this start */

static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    voice_panel_default(&set.panel);
    set.quality = QUALITY_2X;
    set.overdrive = 1;
    set.copies = 1;
    set.worst = 0;
    set.cores = 1;
    set.octave = 0;
    set.playing = 1;
}

static int settings_ok(void)
{
    uint32_t i;
    if (set.magic != SET_MAGIC || set.quality >= QUALITY_N || set.copies < 1u || set.copies > COPIES_MAX ||
        set.cores < 1u || set.cores > 2u || set.octave < -2 || set.octave > 2 || set.panel.track >= TRACK_N)
        return 0;
    for (i = 0; i < VP_N; i++)
        if (!(set.panel.f[i] >= -100.0f && set.panel.f[i] <= 100.0f))   /* (NaN fails too) */
            return 0;
    return 1;
}

/* ------------------------------------------------------------------- sound --- */
/* the voices (copies 2..4 for BENCH only), their outputs, and last block's Slope (the worst case's Lin FM) */
static voice_t voices[COPIES_MAX] PLAT_POOL;
static float vbuf[COPIES_MAX][NOUT][APP_BLOCK] PLAT_POOL;
static float fm_prev[COPIES_MAX][APP_BLOCK] PLAT_POOL;

/* the pattern: eighths at 120 BPM, half-length gates; semitones from C3 */
#define STEP_LEN 11029u
#define GATE_LEN 5514u
#define PAT_STEPS 8u
static const int8_t PATTERN[PAT_STEPS] = {-12, 0, -5, -2, -12, 3, -5, -7};
static uint32_t pat_pos;                 /* samples into the pattern (the render's) */
static volatile int32_t key_note = -1;   /* a held key or MIDI note (MIDI number), -1 none: it takes over lane A */
static volatile int32_t now_note = -1;   /* what sounds, for the screen (-1 none) */
static float last_voct;                  /* the pitch held after the last note (its release keeps it) */

/* a block cut where the inputs change (a note, a gate's edge): voice_in_t is constant within each piece */
typedef struct {
    uint16_t off, len;
    float voct, gate;
} seg_t;
static seg_t segs[8];
static uint32_t nsegs, ncopies, block_n;
static voice_panel_t block_panel;        /* the panel this block (the worst case's changes applied) */

static void plan_block(uint32_t n)
{
    uint32_t i = 0;
    int32_t kn = key_note;
    nsegs = 0;
    while (i < n && nsegs < 8u) {
        uint32_t len = n - i, within = pat_pos % STEP_LEN, step = (pat_pos / STEP_LEN) % PAT_STEPS;
        float voct = last_voct, gate = 0.0f;
        if (set.playing) {                       /* the pattern runs on underneath a held key */
            len = within < GATE_LEN ? GATE_LEN - within : STEP_LEN - within;
            if (len > n - i)
                len = n - i;
            if (kn < 0) {
                voct = (float)PATTERN[step] * (1.0f / 12.0f);
                gate = within < GATE_LEN ? GATE_V : 0.0f;
            }
            pat_pos = (pat_pos + len) % (STEP_LEN * PAT_STEPS);
        }
        if (kn >= 0) {
            voct = (float)(kn - 48) * (1.0f / 12.0f);
            gate = GATE_V;
        }
        segs[nsegs].off = (uint16_t)i;
        segs[nsegs].len = (uint16_t)len;
        segs[nsegs].voct = voct;
        segs[nsegs].gate = gate;
        nsegs++;
        last_voct = voct;
        i += len;
    }
    now_note = segs[0].gate > 0.0f ? 48 + (int32_t)fm_floorf(segs[0].voct * 12.0f + 0.5f) : -1;
}

static void render_copy(uint32_t c)
{
    voice_t *v = &voices[c];
    voice_out_t out = {vbuf[c][0], vbuf[c][1], vbuf[c][2], vbuf[c][3], vbuf[c][4], vbuf[c][5], vbuf[c][6]};
    voice_in_t in;
    uint32_t s, i;
    uint8_t *z = (uint8_t *)&in;
    for (i = 0; i < sizeof in; i++)
        z[i] = 0;
    for (s = 0; s < nsegs; s++) {
        in.voct = segs[s].voct;
        in.gate = segs[s].gate;
        in.slope_time = block_panel.track != TRACK_OFF ? segs[s].voct : 0.0f;   /* M1: Slope follows the note */
        in.linfm_audio = set.worst ? fm_prev[c] + segs[s].off : 0;
        voice_render(v, &block_panel, &in, &out, segs[s].off, segs[s].len);
    }
    for (i = 0; i < block_n; i++)
        fm_prev[c][i] = vbuf[c][2][i];
}

static void cpu2_job(uint32_t arg)               /* the second core: copies 3 and 4 */
{
    uint32_t c;
    (void)arg;
    for (c = 2; c < ncopies; c++)
        render_copy(c);
}

/* what the render costs: the last block, the last second's peak and mean (% of the block's time, x 10), and BENCH's
 * measurement while it runs */
static volatile uint32_t cpu_us, cpu_peak10, cpu_avg10;
static volatile uint32_t meas_peak10, meas_sum10, meas_n, meas_reset;
static uint32_t win_n, win_peak, win_sum;
static float gain_now, pan_l[COPIES_MAX], pan_r[COPIES_MAX];

static volatile uint32_t midi_count;
static void midi_in(void)                        /* audio interrupt: MIDI notes on any channel play the voice */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if ((st & 0xF0u) == 0x90u && d2) {
            key_note = (int32_t)d1;
            midi_count++;
        } else if (((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) && key_note == (int32_t)d1) {
            key_note = -1;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t0 = plat_ticks24(), c, i, us, pct10, on2;
    float gain = (float)master_q12 * (1.0f / 4096.0f), k, gl[COPIES_MAX], gr[COPIES_MAX], dl[COPIES_MAX], dr[COPIES_MAX];
    midi_in();
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    block_n = n;
    ncopies = set.copies;
    block_panel = set.panel;
    if (set.worst) {                             /* the worst case: an audio-rate Slope into Lin FM and Overtone */
        block_panel.track = TRACK_LOCK;
        block_panel.f[VP_FALL] = 0.5f;
        block_panel.f[VP_OVERTONE] = 1.0f;
        block_panel.f[VP_MULTIPLY] = 1.0f;
        block_panel.f[VP_MULT_ATT] = 1.0f;
        block_panel.f[VP_LINFM] = 0.6f;
    }
    for (c = 0; c < ncopies; c++) {
        voices[c].quality = set.quality;
        voices[c].overdrive = set.overdrive;
    }
    plan_block(n);
    on2 = two_cores && ncopies > 2u && plat_cpu2_on() && plat_cpu2_run(cpu2_job, 0);
    for (c = 0; c < (on2 ? 2u : ncopies); c++)
        render_copy(c);
    if (on2 && plat_cpu2_wait() != 0)
        cpu2_job(0);                             /* it dropped the job (cpu2_fallback): here */

    /* the mix: 5 V = -6 dBFS a voice (four voices will need a limiter: milestone 2), the copies shared out, level
     * and pan ramped across the block */
    k = 0.5f / OSC_V * 8388607.0f / (float)ncopies;
    for (c = 0; c < ncopies; c++) {
        float lv = voices[c].sm.f[VP_LEVEL], a = (voices[c].sm.f[VP_PAN] + 1.0f) * (FM_PI * 0.25f);
        float tl = lv * fm_cosf(a), tr = lv * fm_sinf(a);
        gl[c] = pan_l[c];
        gr[c] = pan_r[c];
        dl[c] = (tl - gl[c]) / (float)n;
        dr[c] = (tr - gr[c]) / (float)n;
        pan_l[c] = tl;
        pan_r[c] = tr;
    }
    for (i = 0; i < n; i++) {
        float l = 0.0f, r = 0.0f;
        gain_now += (gain - gain_now) * 0.004f;  /* ~5 ms: turning MASTER does not click */
        for (c = 0; c < ncopies; c++) {
            float y = vbuf[c][6][i];
            l += y * gl[c];
            r += y * gr[c];
            gl[c] += dl[c];
            gr[c] += dr[c];
        }
        l *= k * gain_now;
        r *= k * gain_now;
        lr[2 * i] = (int32_t)fm_clampf(l, -8388607.0f, 8388607.0f);
        lr[2 * i + 1] = (int32_t)fm_clampf(r, -8388607.0f, 8388607.0f);
    }

    us = (plat_ticks24() - t0) / PLAT_TICKS_PER_US;
    pct10 = us * 1000u / (n * 1000000u / 44118u);
    cpu_us = us;
    if (pct10 > win_peak)
        win_peak = pct10;
    win_sum += pct10;
    if (++win_n >= 172u) {                       /* about a second */
        cpu_peak10 = win_peak;
        cpu_avg10 = win_sum / win_n;
        win_n = win_peak = win_sum = 0;
    }
    if (meas_reset) {
        meas_reset = 0;
        meas_peak10 = meas_sum10 = meas_n = 0;
    }
    if (pct10 > meas_peak10)
        meas_peak10 = pct10;
    meas_sum10 += pct10;
    meas_n++;
}

void app_panic(void)
{
    uint32_t c;
    key_note = -1;
    set.playing = 0;
    for (c = 0; c < COPIES_MAX; c++)
        voice_init(&voices[c], &set.panel, 1u + c);
}

void app_init(void)
{
    uint32_t c;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || !settings_ok())
        settings_defaults();
    for (c = 0; c < COPIES_MAX; c++)
        voice_init(&voices[c], &set.panel, 1u + c);
    if (set.cores == 2u && plat_cpu2_set(1) == 0)   /* (only now, at power-on, may it start) */
        two_cores = 1;
}

#include "ui/dev.c"
