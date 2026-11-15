/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* COASTLINE, milestone 2: four voices of the 0-Coast model (dsp/voice.h), each with its normals, played by four
 * hard-coded patterns (until the lanes, milestone 3), the keys and MIDI; the voice EDIT pages (ui/edit.c) and GLO with
 * BENCH (ui/glo.c). Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and
 * announce.c are in scope; dsp/*.c are compiled apart at -O2 (fm1.toml o2). */
#include "fastmath.h"
#include "dsp/voice.h"
#include "dsp/limiter.h"

#define NVOICES 4u
#define NOUT 7u                          /* a voice's output buffers (voice_out_t) */

/* ------------------------------------------------------------------ settings --- */
/* until milestone 6's projects: the four panels and the global settings, one store object */
#define SET_MAGIC 0x434C3032u            /* "CL02": another magic loads the defaults */
enum { GRP_EDIT, GRP_GLO };
typedef struct {
    uint32_t magic;
    voice_panel_t panel[NVOICES];
    uint8_t voice;                       /* the selected voice, 0..3 (ALGORITHM) */
    uint8_t group, page, glo_page;       /* GRP_*, the EDIT page, the GLO page */
    uint8_t quality;                     /* QUALITY_*: alias control (decision 6) */
    uint8_t overdrive;                   /* Lin FM overdrive */
    uint8_t drift, wood;                 /* character: 0..100 % */
    uint8_t cores;                       /* 1 or 2, from the next start */
    int8_t octave;                       /* the keys: -2..+2 */
    uint8_t playing;                     /* the patterns run */
    uint8_t pat_on;                      /* bit v: voice v's pattern plays */
    uint8_t bench_voices;                /* BENCH: voices rendered, 1..4 */
    uint8_t worst;                       /* BENCH: the worst-case patch on the voices */
    uint8_t rsv[2];
} settings_t;
static settings_t set;
static uint8_t set_dirty;
static int two_cores;                    /* the second core took the job at this start */

/* four voices that sound different from the start (a stand-in for presets): a bass; a Lock-tracked Slope an
 * octave up, blended in through Overtone; a percussive AD; a high pluck */
static void voice_defaults(uint32_t v, voice_panel_t *p)
{
    voice_panel_default(p);
    if (v == 1) {
        p->track = TRACK_LOCK;
        p->f[VP_RISE] = 0.5f;
        p->f[VP_FALL] = 36.0f / 48.0f;            /* +12 */
        p->f[VP_OVERTONE] = 0.92f;
        p->f[VP_MULTIPLY] = 0.3f;
        p->f[VP_MULT_ATT] = 0.0f;
        p->f[VP_BALANCE] = 0.55f;
        p->f[VP_SUSTAIN] = 0.5f;
        p->f[VP_LEVEL] = 0.6f;
        p->f[VP_PAN] = -0.35f;
    } else if (v == 2) {
        p->cycle = 0;
        p->f[VP_OVERTONE] = 0.12f;
        p->f[VP_MULTIPLY] = 0.55f;
        p->f[VP_ONSET] = 0.0f;
        p->f[VP_SUSTAIN] = 0.0f;
        p->f[VP_DECAY] = 0.3f;
        p->f[VP_BALANCE] = 0.6f;
        p->f[VP_LEVEL] = 0.6f;
        p->f[VP_PAN] = 0.35f;
    } else if (v == 3) {
        p->f[VP_OVERTONE] = 0.5f;
        p->f[VP_MULTIPLY] = 0.2f;
        p->f[VP_ONSET] = 0.0f;
        p->f[VP_SUSTAIN] = 0.0f;
        p->f[VP_DECAY] = 0.25f;
        p->f[VP_BALANCE] = 0.3f;
        p->f[VP_LEVEL] = 0.5f;
        p->f[VP_PAN] = 0.15f;
    }
}

static void settings_defaults(void)
{
    uint32_t v;
    set.magic = SET_MAGIC;
    for (v = 0; v < NVOICES; v++)
        voice_defaults(v, &set.panel[v]);
    set.voice = 0;
    set.group = GRP_EDIT;
    set.page = 0;
    set.glo_page = 0;
    set.quality = QUALITY_2X;
    set.overdrive = 1;
    set.drift = 0;
    set.wood = 0;
    set.cores = 1;
    set.octave = 0;
    set.playing = 1;
    set.pat_on = 0x0Fu;
    set.bench_voices = NVOICES;
    set.worst = 0;
}

static int settings_ok(void)
{
    uint32_t v, i;
    if (set.magic != SET_MAGIC || set.voice >= NVOICES || set.group > GRP_GLO || set.page >= 6u || set.glo_page > 1u ||
        set.quality >= QUALITY_N || set.drift > 100u || set.wood > 100u || set.cores < 1u || set.cores > 2u ||
        set.octave < -2 || set.octave > 2 || set.bench_voices < 1u || set.bench_voices > NVOICES)
        return 0;
    for (v = 0; v < NVOICES; v++) {
        if (set.panel[v].track >= TRACK_N)
            return 0;
        for (i = 0; i < VP_N; i++)
            if (!(set.panel[v].f[i] >= -100.0f && set.panel[v].f[i] <= 100.0f))   /* (NaN fails too) */
                return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------- sound --- */
static voice_t voices[NVOICES] PLAT_POOL;
static float vbuf[NVOICES][NOUT][APP_BLOCK] PLAT_POOL;
static float fm_prev[NVOICES][APP_BLOCK] PLAT_POOL;   /* BENCH's worst case: last block's Slope into Lin FM */

/* the patterns (semitones from C3), on one grid of eighths at 120 BPM, half-length gates; each voice steps through its
 * own length, so they drift against each other (polymeter) */
#define STEP_LEN 11029u
#define GATE_LEN 5514u
static const int8_t PAT0[8] = {-12, 0, -5, -2, -12, 3, -5, -7};
static const int8_t PAT1[5] = {7, 10, 12, 15, 10};
static const int8_t PAT2[7] = {12, 19, 15, 24, 17, 22, 14};
static const int8_t PAT3[3] = {24, 31, 27};
static const int8_t *const PAT[NVOICES] = {PAT0, PAT1, PAT2, PAT3};
static const uint8_t PAT_LEN[NVOICES] = {8, 5, 7, 3};
static uint32_t grid_step, grid_pos;     /* the eighth we are in, and samples into it (the render's) */
static volatile int32_t key_note = -1;   /* a held key or MIDI note for the selected voice (MIDI number), -1 none */
static volatile uint8_t key_voice;       /* the voice it plays */
static volatile int32_t now_note[NVOICES] = {-1, -1, -1, -1};   /* what each voice sounds, for the screen */
static int32_t shown_note[NVOICES] = {-1, -1, -1, -1};   /* each voice's last note, for the screen */
static float last_voct[NVOICES];         /* each voice's pitch held after its note (its release keeps it) */

/* a block cut where the grid changes (a step, a gate's end): the inputs are constant within each piece */
typedef struct {
    uint16_t off, len;
    uint32_t step;                       /* the grid's eighth */
    uint8_t gate_part;                   /* in the first half of the eighth: gates and the clock high */
} piece_t;
static piece_t pieces[4];
static uint32_t npieces, nvoices_now, block_n;
static voice_panel_t block_panel[NVOICES];

static void plan_block(uint32_t n)
{
    uint32_t i = 0;
    npieces = 0;
    while (i < n && npieces < 4u) {
        uint32_t len = n - i;
        pieces[npieces].off = (uint16_t)i;
        pieces[npieces].step = grid_step;
        pieces[npieces].gate_part = (uint8_t)(set.playing && grid_pos < GATE_LEN);
        if (set.playing) {
            uint32_t to = grid_pos < GATE_LEN ? GATE_LEN - grid_pos : STEP_LEN - grid_pos;
            if (len > to)
                len = to;
            grid_pos += len;
            if (grid_pos >= STEP_LEN) {
                grid_pos = 0;
                grid_step++;
            }
        }
        pieces[npieces].len = (uint16_t)len;
        npieces++;
        i += len;
    }
}

static void render_voice(uint32_t v)
{
    voice_out_t out = {vbuf[v][0], vbuf[v][1], vbuf[v][2], vbuf[v][3], vbuf[v][4], vbuf[v][5], vbuf[v][6]};
    voice_in_t in;
    int32_t kn = key_voice == v ? key_note : -1;
    uint32_t s, i;
    uint8_t *z = (uint8_t *)&in;
    for (i = 0; i < sizeof in; i++)
        z[i] = 0;
    now_note[v] = -1;
    for (s = 0; s < npieces; s++) {
        const piece_t *pc = &pieces[s];
        float voct = last_voct[v], gate = 0.0f;
        if (kn >= 0) {                           /* a held key takes over the pattern */
            voct = (float)(kn - 48) * (1.0f / 12.0f);
            gate = GATE_V;
        } else if (set.playing && (set.pat_on >> v & 1u)) {
            voct = (float)PAT[v][pc->step % PAT_LEN[v]] * (1.0f / 12.0f);
            gate = pc->gate_part ? GATE_V : 0.0f;
        }
        if (s == 0 && gate > 0.0f)
            now_note[v] = shown_note[v] = 48 + (int32_t)fm_floorf(voct * 12.0f + 0.5f);
        last_voct[v] = voct;
        in.voct = voct;
        in.gate = gate;
        in.clock = pc->gate_part ? GATE_V : 0.0f;    /* the global clock: Random's normal */
        in.slope_time = block_panel[v].track != TRACK_OFF ? voct : 0.0f;   /* until the lanes: Slope follows the note */
        in.linfm_audio = set.worst ? fm_prev[v] + pc->off : 0;
        voice_render(&voices[v], &block_panel[v], &in, &out, pc->off, pc->len);
    }
    if (set.worst)
        for (i = 0; i < block_n; i++)
            fm_prev[v][i] = vbuf[v][2][i];
}

static void cpu2_job(uint32_t arg)               /* the second core: voices 3 and 4 */
{
    uint32_t v;
    (void)arg;
    for (v = 2; v < nvoices_now; v++)
        render_voice(v);
}

/* what the render costs: the last block, the last second's peak and mean (% of the block's time, x 10), and BENCH's
 * measurement while it runs */
static volatile uint32_t cpu_us, cpu_peak10, cpu_avg10;
static volatile uint32_t meas_peak10, meas_sum10, meas_n, meas_reset;
static uint32_t win_n, win_peak, win_sum;
static float gain_now, pan_l[NVOICES], pan_r[NVOICES];

/* the selected voice's recent sound, for the EDIT pages' graphs (the frame only draws them): a ring long enough for two
 * periods of a low note, its Triangle and its output; and its Slope, Contour, Random and Math now */
#define SCOPE_N 4096u
static float scope_tri[SCOPE_N] PLAT_POOL, scope_dyn[SCOPE_N] PLAT_POOL;
static volatile uint32_t scope_w;        /* where the render writes next (the oldest sample) */
static volatile float scope_slope, scope_contour, scope_random, scope_math;
static volatile uint32_t scope_seq;

static void midi_in(void)                        /* audio interrupt: MIDI notes on any channel play the selected voice */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if ((st & 0xF0u) == 0x90u && d2) {
            key_voice = set.voice;
            key_note = (int32_t)d1;
        } else if (((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) && key_note == (int32_t)d1) {
            key_note = -1;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t0 = plat_ticks24(), v, i, us, pct10, on2, sv;
    float gain = (float)master_q12 * (1.0f / 4096.0f), k, gl[NVOICES], gr[NVOICES], dl[NVOICES], dr[NVOICES];
    midi_in();
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    block_n = n;
    nvoices_now = set.bench_voices;
    for (v = 0; v < NVOICES; v++) {
        block_panel[v] = set.panel[v];
        if (set.worst) {                         /* BENCH: an audio-rate Slope into Lin FM and Overtone */
            block_panel[v].track = TRACK_LOCK;
            block_panel[v].f[VP_FALL] = 0.5f;
            block_panel[v].f[VP_OVERTONE] = 0.4f;   /* (both partials: the dearest) */
            block_panel[v].f[VP_MULTIPLY] = 1.0f;
            block_panel[v].f[VP_MULT_ATT] = 1.0f;
            block_panel[v].f[VP_LINFM] = 0.6f;
        }
        voices[v].quality = set.quality;
        voices[v].overdrive = set.overdrive;
        voices[v].drift_amt = (float)set.drift * 0.01f;
        voices[v].wood_amt = (float)set.wood * 0.01f;
    }
    plan_block(n);
    on2 = two_cores && nvoices_now > 2u && plat_cpu2_on() && plat_cpu2_run(cpu2_job, 0);
    for (v = 0; v < (on2 ? 2u : nvoices_now); v++)
        render_voice(v);
    if (on2 && plat_cpu2_wait() != 0)
        cpu2_job(0);                             /* it dropped the job (cpu2_fallback): here */

    /* the mix: 5 V = -6 dBFS a voice, level and pan ramped across the block, x MASTER, then the soft clipper (four
     * voices rarely peak together: the defaults peak at -6 dBFS at full MASTER) */
    k = 0.5f / OSC_V;
    for (v = 0; v < NVOICES; v++) {
        float lv = v < nvoices_now ? voices[v].sm.f[VP_LEVEL] : 0.0f;
        float a = (voices[v].sm.f[VP_PAN] + 1.0f) * (FM_PI * 0.25f), tl = lv * fm_cosf(a), tr = lv * fm_sinf(a);
        gl[v] = pan_l[v];
        gr[v] = pan_r[v];
        dl[v] = (tl - gl[v]) / (float)n;
        dr[v] = (tr - gr[v]) / (float)n;
        pan_l[v] = tl;
        pan_r[v] = tr;
    }
    for (i = 0; i < n; i++) {
        float l = 0.0f, r = 0.0f;
        gain_now += (gain - gain_now) * 0.004f;  /* ~5 ms: turning MASTER does not click */
        for (v = 0; v < nvoices_now; v++) {
            float y = vbuf[v][6][i];
            l += y * gl[v];
            r += y * gr[v];
            gl[v] += dl[v];
            gr[v] += dr[v];
        }
        lr[2 * i] = (int32_t)(soft_clip(l * k * gain_now) * 8388607.0f);
        lr[2 * i + 1] = (int32_t)(soft_clip(r * k * gain_now) * 8388607.0f);
    }

    sv = set.voice;                              /* the graphs' ring */
    for (i = 0; i < n; i++) {
        uint32_t w = (scope_w + i) & (SCOPE_N - 1u);
        scope_tri[w] = vbuf[sv][0][i];
        scope_dyn[w] = vbuf[sv][6][i];
    }
    scope_w = (scope_w + n) & (SCOPE_N - 1u);
    scope_slope = vbuf[sv][2][n - 1];
    scope_contour = vbuf[sv][4][n - 1];
    scope_random = voices[sv].random;
    scope_math = voices[sv].math;
    scope_seq++;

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
    uint32_t v;
    key_note = -1;
    set.playing = 0;
    for (v = 0; v < NVOICES; v++)
        voice_init(&voices[v], &set.panel[v], 1u + v);
}

void app_init(void)
{
    uint32_t v;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || !settings_ok())
        settings_defaults();
    for (v = 0; v < NVOICES; v++)
        voice_init(&voices[v], &set.panel[v], 1u + v);
    if (set.cores == 2u && plat_cpu2_set(1) == 0)   /* (only now, at power-on, may it start) */
        two_cores = 1;
}

#include "ui/common.c"
#include "ui/edit.c"
#include "ui/glo.c"

/* a screen reader that starts listening (or asks) hears where it is */
static void speak(void)
{
    static const char *const V[NVOICES] = {"VOICE 1. ", "VOICE 2. ", "VOICE 3. ", "VOICE 4. "};
    char t[48];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        if (set.group == GRP_GLO) {
            text_cat(t, GLO_TABS[set.glo_page]);
        } else {
            text_cat(t, V[set.voice]);
            text_cat(t, PAGE_NAME[set.page]);
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* ------------------------------------------------------------------ input --- */
static void input(void)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    static uint8_t play_used;                    /* PLAY held: a white key toggled a voice (no transport on release) */
    uint32_t btn = plat_buttons(), keys = plat_keys(), k;
    int play_held = (btn >> B_PLAY) & 1u;
    int32_t e;
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        int32_t note = 53 + (int32_t)k + 12 * set.octave;
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t w;
            for (w = 0; w < NVOICES && WK[w] != k; w++)
                ;
            if (play_held && w < NVOICES) {      /* PLAY + white key 1..4: that voice's pattern on or off */
                set.pat_on ^= (uint8_t)(1u << w);
                set_dirty = 1;
                play_used = 1;
                ui.redraw = 1;
            } else if (!play_held) {
                key_voice = set.voice;
                key_note = note;
            }
        } else if (!(keys & bit) && (ui.keys & bit) && key_note == note) {
            key_note = -1;
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if ((btn & bit) && !(ui.btn & bit)) {    /* pressed */
            if (k == B_PLAY)
                play_used = 0;
            else if (k == B_EDIT)
                edit_button();
            else if (k == B_ENV)
                env_button();
            else if (k == B_GLO)
                glo_button();
            else if (k == B_SAVE) {
                if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
                    set_dirty = 0;
                    app_say("SAVED", "");
                } else {
                    app_say("SAVE", "FAILED");
                }
            } else if (set.group == GRP_GLO) {
                glo_press(k);
            } else {
                edit_press(k);
            }
            ui.redraw = 1;
        } else if (!(btn & bit) && (ui.btn & bit) && k == B_PLAY && !play_used) {   /* PLAY released: the transport */
            set.playing = (uint8_t)!set.playing;
            set_dirty = 1;
            ui.redraw = 1;
        }
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        enc_speed(k, e);
        ui.redraw = 1;
        if (k == EN_ALGO) {                      /* the voice, on every page */
            int32_t v = clamp((int32_t)set.voice + e, 0, NVOICES - 1);
            if (v != set.voice) {
                key_note = -1;
                set.voice = (uint8_t)v;
            }
        } else if (set.group == GRP_GLO) {
            glo_turn(k, e);
        } else {
            edit_turn(k, e);
        }
    }
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (set_dirty ? 1u << B_SAVE : 0u) | (set.playing ? 1u << B_PLAY : 0u) |
                  (set.group == GRP_GLO ? 1u << B_GLO : (set.page == PG_SLOPE || set.page == PG_CONTOUR) ?
                                                         (1u << B_EDIT | 1u << B_ENV) : 1u << B_EDIT),
              keys);
}

void app_input_only(void) { input(); }

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
}

void app_frame(void)
{
    uint32_t now = plat_ms();
    static uint32_t last_seq;
    input();
    speak();
    bench_step();
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (now - ui.drawn_at >= 50u && scope_seq != last_seq) {   /* the graphs and numbers move: 20 times a second */
        last_seq = scope_seq;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        ui.drawn_at = now;
        if (set.group == GRP_GLO)
            draw_glo();
        else
            draw_edit();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (what[0] == 'v' && what[1] >= '0' && what[1] <= '3' && what[2] == 'p')   /* vNpM: voice N's parameter M x 1000 */
        *got = (int)roundi(set.panel[what[1] - '0'].f[atoi(what + 3) % VP_N] * 1000.0f);
    else if (what[0] == 'v' && what[1] >= '0' && what[1] <= '3' && !strcmp(what + 2, "mode"))
        *got = mode_of(&set.panel[what[1] - '0']);
    else if (!strncmp(what, "note", 4) && what[4] >= '0' && what[4] <= '3')   /* noteN: what voice N sounds, -1 none */
        *got = now_note[what[4] - '0'];
    else if (!strcmp(what, "voice"))
        *got = set.voice;
    else if (!strcmp(what, "group"))
        *got = set.group;
    else if (!strcmp(what, "page"))
        *got = set.group == GRP_GLO ? set.glo_page : set.page;
    else if (!strcmp(what, "quality"))
        *got = set.quality;
    else if (!strcmp(what, "overdrive"))
        *got = set.overdrive;
    else if (!strcmp(what, "drift"))
        *got = set.drift;
    else if (!strcmp(what, "wood"))
        *got = set.wood;
    else if (!strcmp(what, "cores"))
        *got = set.cores;
    else if (!strcmp(what, "playing"))
        *got = set.playing;
    else if (!strcmp(what, "pat_on"))
        *got = set.pat_on;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "bench_voices"))
        *got = set.bench_voices;
    else if (!strcmp(what, "worst"))
        *got = set.worst;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "auto"))
        *got = bench.on;
    else if (!strcmp(what, "auto_have"))
        *got = bench.have;
    else
        return 0;
    return 1;
}
#endif
