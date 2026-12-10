/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* COASTLINE, milestone 7: four voices of the 0-Coast model (dsp/voice.h) played by eight step-sequencer lanes (seq/lane.h:
 * A and B per voice) on one master clock (seq/clock.h), the keys and MIDI, with the patch matrix (patch/: each input's
 * normal and two cables). The pages: the voice EDIT pages (ui/edit.c), SEQ and LANES (ui/seq.c), LANE (ui/lane.c), the
 * keys and recording (ui/keys.c), PATCH and CABLES (ui/patch.c), HOME's Perform and Macro pages (ui/perform.c,
 * ui/macro.c; macro/: the macros), PROJECT and VOICE PRESETS (ui/project.c; proj/: projects, presets, names, copies),
 * FX's mixer, delay and plate (ui/fx.c; fx/: the send effect), and GLO with BENCH (ui/glo.c). Part of the unity build
 * (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope; the C files of dsp, seq,
 * patch, macro, proj and fx are compiled apart at -O2 (fm1.toml o2). */
#include "fastmath.h"
#include "dsp/voice.h"
#include "dsp/limiter.h"
#include "dsp/dcblock.h"
#include "seq/clock.h"
#include "seq/lane.h"
#include "seq/scale.h"
#include "seq/route.h"
#include "seq/midich.h"
#include "patch/matrix.h"
#include "patch/eval.h"
#include "macro/macro.h"
#include "proj/project.h"
#include "proj/projfile.h"
#include "proj/demo_data.h"
#include "proj/examples.h"
#include "fx/fx.h"
#include "bench/probe.h"
#include "bench/vprobe.h"

#define NVOICES 4u
#define NOUT 8u                          /* a voice's output buffers (voice_out_t, Random's the last) */
#define MAXCH 24u                        /* a lane's changes in a block at most */

/* ------------------------------------------------------------------ settings --- */
/* the unit's settings (OBJ_SETTINGS) and the working project (proj/project.h: prj and the lanes, two store objects a
 * slot; DESIGN.md section 10, decision 20) */
#define SET_MAGIC 0x434C3036u            /* "CL06": another magic loads the defaults */
enum { GRP_EDIT, GRP_GLO, GRP_SEQ, GRP_LANE, GRP_PATCH, GRP_HOME, GRP_PROJ, GRP_FX, GRP_ENV };
#define PROJ_NONE 0xFFu                  /* settings_t.proj: no slot (INIT or DEMO loaded) */
typedef struct {
    uint32_t magic;
    uint8_t voice, lane;                 /* the selected voice (ALGORITHM) and lane (0..7: voice x 2 + B) */
    uint8_t last_b[NVOICES];             /* (no longer used: ALGORITHM steps through the lanes, decision 27) */
    uint8_t group, page, glo_page, seq_page, lane_page, step_page;   /* GRP_*, and each group's page */
    uint8_t quality;
    uint8_t cores_old;                   /* (no longer used: always two cores, decision 42) */
    int8_t octave;                       /* the keys: -2..+2 */
    uint8_t keyboard;                    /* SCL: the keys play on SEQ and LANES too */
    uint8_t clock_src;                   /* CLK_INT, CLK_MIDI */
    uint8_t midi_ch[NVOICES];            /* each voice's MIDI channel, 0..15, MIDI_OFF: its lane A; lane B on the next
                                          * (seq/midich.h, decision 49) */
    uint8_t bench_voices, worst;         /* BENCH */
    uint8_t patch_page;                  /* PATCH or CABLES */
    uint8_t home_page;                   /* HOME: 0 Perform, 1..8 MACRO 1..8 */
    uint8_t proj;                        /* the current project slot, 0..NPROJ-1, PROJ_NONE */
    uint8_t fx_page;                     /* FX: LEVEL, SEND, PAN, DELAY, REVERB */
    uint8_t env_page;                    /* ENV: 0 SLOPE, 1 CONTOUR (decision 39; set.page is EDIT's own) */
    uint8_t cpu396;                      /* GLO CLOCK K4: the CPU at 396 MHz from the next start (app_cpu_396) */
    uint8_t midi_b;                      /* 1: saved since lane B had a MIDI channel (0: the old defaults move once) */
    uint8_t rsv[3];
} settings_t;
static settings_t set;
static proj_t prj;                       /* the working project */
static scene_t scn[NSCENES] PLAT_POOL;   /* its twelve scenes: lanes and locks (decision 46) */
static proj_load_t pbuf_load PLAT_POOL;  /* a project read and checked before it replaces the working one (room for an
                                          * older, larger format), */
#define pbuf (pbuf_load.p)
static scene_t sbuf PLAT_POOL;           /* and one of its scenes at a time: the one it starts on (while playing: the
                                          * one asked for plays from here, pjsw), or one being checked */
uint8_t app_io_buf[PLAT_STORE_MAX] __attribute__((aligned(4))) PLAT_POOL;   /* (app.h: a restore's, a file's part) */
static int32_t io_obj = -1;              /* the store object app_io_buf holds (files.c's reads: a part loaded once), -1
                                          * none: a save, a backup or a preset's file in it since */
static int io_len;
static int32_t io_slot = -1;             /* the slot whose parts' lengths io_parts holds (files.c: looked up in the store
                                          * once a file, not at each piece the companion reads), -1 none: a save or a
                                          * restore since (io_forget) */
static uint32_t io_parts[PF_NPART];
static uint32_t io_scans;                /* the times files.c looked them up (the simulator's "fscan") */
static void io_forget(void)              /* the store changed: what app_io_buf and io_parts hold, gone */
{
    io_obj = -1;
    io_slot = -1;
}
static volatile uint8_t scene_play;      /* the scene playing (the render's): its lanes are `lanes` */
static uint16_t scenes_used;             /* bit k: scene k has anything in it (scene_used; scene_frame keeps it, a scene
                                          * a frame): the HOME pages' boxes and keys (decision 46) */
#define lanes (scn[scene_play].lane)
#define mc (prj.mc)                      /* its macros */
static uint8_t set_dirty;                /* the project changed since it was loaded or saved */
static uint8_t unit_dirty;               /* the unit's settings changed since they were saved */
static uint8_t land_save;                /* a project landed while playing: the settings (its slot) saved at the stop */
static volatile uint8_t solo;            /* a voice soloed (1..4; 0 none): the others silent in the mix (ui/keys.c) */
static int two_cores;                    /* the second core took the job at this start (decision 42: always asked) */
static uint32_t cores_now(void) { return two_cores && plat_cpu2_on() ? 2u : 1u; }   /* (1: it failed, cpu2_fallback) */

/* The coded demo: the host scripts' fixture (they know its values), and the DEMO when demo_data.h's no longer fits.
 * Four voices that sound different (a bass; a Lock-tracked Slope an octave up, blended in through Overtone (its B lane
 * in OSC role, following A); a percussive AD; a high pluck), each A lane a short pattern in eighths (8, 5, 7 and 3
 * steps: they drift against each other) */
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

static void fixture_proj(proj_t *p)              /* the coded demo: its project (its scene 1: fixture_scene) */
{
    static const char *const NAME[NVOICES] = {"BASS", "LOCK OCTAVE", "PERC", "PLUCK"};
    uint32_t v;
    proj_init(p, 0);
    name_set(p->name, "DEMO");
    for (v = 0; v < NVOICES; v++) {
        voice_defaults(v, &p->panel[v]);
        name_set(p->vname[v], NAME[v]);
    }
}

static void fixture_scene(scene_t *sc)           /* and its scene 1 (the others empty) */
{
    static const int8_t P0[8] = {-12, 0, -5, -2, -12, 3, -5, -7}, P1[5] = {7, 10, 12, 15, 10},
                        P2[7] = {12, 19, 15, 24, 17, 22, 14}, P3[3] = {24, 31, 27};
    static const int8_t *const P[NVOICES] = {P0, P1, P2, P3};
    static const uint8_t LEN[NVOICES] = {8, 5, 7, 3};
    uint32_t v, i;
    scene_init(sc);
    for (v = 0; v < NVOICES; v++) {
        lane_t *a = &sc->lane[2 * v];
        a->length = LEN[v];
        a->div = DIV_D2;
        for (i = 0; i < LEN[v]; i++) {
            a->step[i].note = (uint8_t)(48 + P[v][i]);
            a->step[i].flags = STEP_GATE;
        }
    }
    sc->lane[3].role = ROLE_OSC;
}

/* the host simulator's scripts start from the fixture ("demo shipped" gives them the DEMO); not the browser emulator,
 * which is the same simulator in WebAssembly (PLAT_WEB) and starts as the FM-1 does */
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
#define SCRIPT_FIXTURE 1
#endif
#ifdef PLAT_HOST
static int host_shipped_demo;
static int host_room = -1;                       /* the simulator's store has no pool (room -1): a script's "room N" */
#endif

static int store_room(void)                      /* the store's sectors free (plat_store_room); -1: no pool to count */
{
#ifdef PLAT_HOST
    if (host_room >= 0)
        return host_room;
#endif
    return plat_store_room();
}

/* ---------------------------------------------------------------- loading --- */
/* A project loads from a source (decision 46): its project into pbuf (open_*), then its scenes one at a time
 * (scene_fetch): a slot's objects (a scene with none: an empty one), the DEMO's or an example's data
 * (tools/demo_from_backup.py: a project and its scenes as saved, this format or an older one), the coded demo, INIT.
 * An older project's four scenes take its locks (proj_upgrade's lk4), and its slot is written whole at the next save */
enum { PS_SLOT, PS_DATA, PS_FIXTURE, PS_INIT };
static struct {
    uint8_t kind, slot, old;                     /* PS_*; the slot (PS_SLOT); an older format */
    const uint8_t *s1;                           /* PS_DATA: scene 1 as saved, */
    uint32_t s1len, nsc;
    const uint8_t *const *sc;                    /* and scenes 2.. (nsc of them; an entry 0: empty) */
    const uint32_t *sclen;
    slocks_t lk4[NSCENES_PJ06];                  /* an older project's scenes' locks */
} psrc;

static uint32_t scn_obj(uint32_t s, uint32_t k)  /* slot s's scene k (app.h) */
{
    return k == 0u ? OBJ_PROJ0 + 2u * s + 1u
                   : k < NSCENES_PJ06 ? OBJ_SCN0 + 3u * s + k - 1u : OBJ_SCN5 + 8u * s + k - NSCENES_PJ06;
}

static void psrc_reset(uint32_t kind)
{
    uint8_t *b = (uint8_t *)&psrc;
    uint32_t i;
    for (i = 0; i < sizeof psrc; i++)
        b[i] = 0;
    psrc.kind = (uint8_t)kind;
}

static int scene_bytes(scene_t *dst, const uint8_t *d, uint32_t len, const slocks_t *lk)   /* data as saved */
{
    uint32_t i;
    if (!d || len > sizeof *dst)
        return 0;
    for (i = 0; i < len; i++)
        ((uint8_t *)dst)[i] = d[i];
    return scene_upgrade(dst, (int)len, lk) && scene_ok(dst);
}

/* the source's scene k into dst: 1 if it makes sense (none: an empty one, with an older project's locks); a damaged
 * one: 0 (dst empty) */
static int scene_fetch(uint32_t k, scene_t *dst)
{
    const slocks_t *lk = psrc.old && k < NSCENES_PJ06 ? &psrc.lk4[k] : 0;
    int n, ok = -1;                              /* (-1: none) */
    if (psrc.kind == PS_SLOT) {
        n = plat_store_load(scn_obj(psrc.slot, k), dst, sizeof *dst);
        if (n >= 0)
            ok = scene_upgrade(dst, n, lk) && scene_ok(dst);
    } else if (psrc.kind == PS_DATA) {
        if (k == 0u) {
            if (psrc.s1)
                ok = scene_bytes(dst, psrc.s1, psrc.s1len, lk);
        } else if (psrc.sc && k - 1u < psrc.nsc && psrc.sc[k - 1u])
            ok = scene_bytes(dst, psrc.sc[k - 1u], psrc.sclen[k - 1u], lk);
    } else if (psrc.kind == PS_FIXTURE && k == 0u) {
        fixture_scene(dst);
        ok = 1;
    }
    if (ok > 0)
        return 1;
    scene_init(dst);
    if (lk)
        dst->lk = *lk;
    return ok < 0;
}

static int proj_check(void)                      /* every scene of the source makes sense (each checked in sbuf) */
{
    uint32_t k;
    for (k = 0; k < NSCENES; k++)
        if (!scene_fetch(k, &sbuf))
            return 0;
    return 1;
}

/* data made by tools/demo_from_backup.py (the DEMO, an example): its project (plen bytes, this format or one
 * proj_upgrade takes), scene 1, scenes 2.. where it has them; it starts on scene 1, whichever was playing when it was
 * saved. 1 if it all makes sense */
static int open_data(const uint8_t *pd, uint32_t plen, const uint8_t *s1, uint32_t s1len, const uint8_t *const *sc,
                     const uint32_t *sclen, uint32_t nsc)
{
    uint32_t i;
    int old;
    psrc_reset(PS_DATA);
    if (!pd || plen > sizeof pbuf_load.raw)
        return 0;
    for (i = 0; i < plen; i++)
        pbuf_load.raw[i] = pd[i];
    if (!proj_upgrade(&pbuf_load, (int)plen, psrc.lk4, &old) || !proj_ok(&pbuf))
        return 0;
    psrc.old = (uint8_t)old;
    psrc.s1 = s1;
    psrc.s1len = s1len;
    psrc.sc = sc;
    psrc.sclen = sclen;
    psrc.nsc = nsc;
    if (!proj_check())
        return 0;
    if (pbuf.scene) {                            /* that scene's locked targets back to their own values, then scene
                                                  * 1's */
        macro_ctx_t c = {pbuf.panel, &pbuf.mx, pbuf.fx, pbuf.lfo.f};
        scene_fetch(pbuf.scene, &sbuf);
        scene_leave(&c, &sbuf.lk, pbuf.own);
        pbuf.scene = 0;
        scene_fetch(0, &sbuf);
        scene_enter(&c, &sbuf.lk, pbuf.own);
    }
    return 1;
}

static void open_init(void)                      /* INIT: twelve empty scenes */
{
    psrc_reset(PS_INIT);
    proj_init(&pbuf, 0);
}

static void open_fixture(void)
{
    psrc_reset(PS_FIXTURE);
    fixture_proj(&pbuf);
}

/* DEMO, the first start and PROJECT's DEMO entry: proj/demo_data.h (a project saved and backed up, made into data by
 * tools/demo_from_backup.py), if it is this format or one proj_upgrade takes, and makes sense; else the coded demo.
 * It starts on scene 1 (DESIGN.md section 10) */
static void open_demo(void)
{
#ifdef SCRIPT_FIXTURE
    if (!host_shipped_demo) {
        open_fixture();
        return;
    }
#endif
#ifdef DEMO_SCENES
    if (open_data(DEMO_PROJ, sizeof DEMO_PROJ, DEMO_LANES, sizeof DEMO_LANES, DEMO_SCENE, DEMO_SCENE_LEN,
                  (uint32_t)(sizeof DEMO_SCENE / sizeof DEMO_SCENE[0])))
        return;
#else
    if (open_data(DEMO_PROJ, sizeof DEMO_PROJ, DEMO_LANES, sizeof DEMO_LANES, 0, 0, 0))
        return;
#endif
    open_fixture();
}

/* slot s's example (proj/examples.h, DESIGN.md decision 36), 0 none (the host scripts' fixture has none until "demo
 * shipped") */
static const example_t *example_of(uint32_t s)
{
#ifdef SCRIPT_FIXTURE
    if (!host_shipped_demo)
        return 0;
#endif
    if (s >= NPROJ || s >= sizeof EXAMPLE / sizeof EXAMPLE[0] || !EXAMPLE[s].proj)
        return 0;
    return &EXAMPLE[s];
}

static int open_example(uint32_t s)              /* as the DEMO loads: 1 if it has one that loads */
{
    const example_t *e = example_of(s);
    return e && open_data(e->proj, e->proj_len, e->lanes1, e->lanes1_len, e->scene, e->scene_len, e->nscene);
}

static void settings_defaults(void)
{
    uint32_t v;
    set.magic = SET_MAGIC;
    for (v = 0; v < NVOICES; v++) {
        set.last_b[v] = 0;
        set.midi_ch[v] = (uint8_t)(2u * v);      /* 1 (+2), 3 (+4), 5 (+6), 7 (+8) */
    }
    set.midi_b = 1;
    set.voice = set.lane = 0;
    set.group = GRP_EDIT;
    set.page = set.glo_page = set.seq_page = set.lane_page = set.step_page = 0;
    set.quality = QUALITY_2X;
    set.cores_old = 0;
    set.octave = 0;
    set.keyboard = 0;
    set.clock_src = CLK_INT;
    set.bench_voices = NVOICES;
    set.worst = 0;
    set.patch_page = 0;
    set.home_page = 0;
    set.proj = 0;                                /* the first start: DEMO, in the first slot with nothing in it, not
                                                  * saved (load_all: slot 1 may hold an example) */
    set.fx_page = 0;
    set.env_page = 0;
    set.cpu396 = 0;                              /* (the stock 360 MHz: decision 45) */
}

/* the start, before the rest (plat.h APP_CPU_396): 1 = the CPU at 396 MHz, as the saved settings ask (decision 45;
 * fm1-base starts at 360 after a start that failed, and in safe mode) */
int app_cpu_396(void)
{
    settings_t s;
    return plat_store_head(OBJ_SETTINGS, &s, sizeof s) == (int)sizeof s && s.magic == SET_MAGIC && s.cpu396 == 1u;
}

static int settings_ok(void)
{
    uint32_t v;
    if (set.magic != SET_MAGIC || set.voice >= NVOICES || set.lane >= NLANES || set.group > GRP_ENV || set.fx_page > 4u ||
        set.home_page > NMPAGES || set.patch_page > 1u || (set.proj >= NPROJ && set.proj != PROJ_NONE) ||
        set.page >= 6u || set.glo_page > 6u || set.seq_page > 1u || set.lane_page > 2u || set.step_page > 3u ||
        set.quality >= QUALITY_N || set.octave < -2 || set.octave > 2 ||
        set.clock_src > CLK_MIDI || set.bench_voices < 1u || set.bench_voices > NVOICES || set.worst > 2u ||
        set.env_page > 1u || set.cpu396 > 1u)
        return 0;
    for (v = 0; v < NVOICES; v++)
        if (set.midi_ch[v] > MIDI_OFF)
            return 0;
    midi_ch_upgrade(set.midi_ch, &set.midi_b);   /* (saved before lane B had a channel: 1, 2, 3, 4 to 1, 3, 5, 7) */
    if (set.group == GRP_PROJ)                   /* (PROJECT is a dialog: the start is on EDIT) */
        set.group = GRP_EDIT;
    if (set.page == 2u || set.page == 3u) {      /* saved before ENV had SLOPE and CONTOUR to itself (decision 39):
                                                  * that page on ENV, EDIT on OSC */
        set.env_page = (uint8_t)(set.page - 2u);
        if (set.group == GRP_EDIT)
            set.group = GRP_ENV;
        set.page = 0;
    }
    return 1;
}

/* ------------------------------------------------------------------- sound --- */
static voice_t voices[NVOICES] PLAT_POOL;
/* the voices' outputs, two blocks by turns: the cables read last block's (decision 13) while this one's is made */
static float vbuf[2][NVOICES][NOUT][APP_BLOCK] PLAT_POOL;
static uint32_t vcur;
static dcblock_t vdc[NVOICES];           /* each voice's DC blocker (decision 51: after DYN, before the EQ) */
static eq_t veq[NVOICES];                /* each voice's EQ (decision 41: after DYN, before LEVEL, PAN and SEND) */
static float eqbuf[NVOICES][APP_BLOCK];  /* the two's output this block (the EQ in place), */
static const float *mix_in[NVOICES];     /* and what the mix takes of the voice: that */
static float audio_rows[NVOICES][3][APP_BLOCK];  /* the audio rows' cables (LIN FM, BALANCE IN) a block, and RANDOM
                                                  * CLOCK's (decision 37; not in the pool: the scenes are, 46) */
static srcctx_t ctx;                     /* the block's sources (patch/eval.h) */
static lfo_t lfos;                       /* the four LFOs' running phases (lfo/lfo.h) */
static volatile float midi_src[NVOICES][NMO];   /* on each voice's MIDI channel: note, velocity, mod wheel, AT (V) */
static uint32_t wrap_ago[NLANES];

static clk_t clk;
static lane_run_t lrun[NLANES];
/* the scenes in the render (DESIGN.md decision 33): the UI asks for one (scene_q; scene_play: none asked), the render
 * switches the lanes to it as SWITCH says (prj.sw: at the bar, at each lane's next step, when lane 1A wraps) or at once
 * while stopped; lsc: the scene each lane plays meanwhile. scene_play follows at the first lane switched */
#define BAR_TICKS (4u * PPQN)
static volatile uint8_t scene_q;
static uint8_t lsc[NLANES];
static struct {
    uint8_t on, target, mode, started, wrapped;  /* armed; for which scene; SW_*; a lane switched; 1A did (SW_1AEND) */
    uint32_t at;                                 /* the tick (SW_BAR, SW_1AEND once 1A switched; SW_STEP: from) */
} swr;
/* a project asked for while playing (DESIGN.md decision 40; pbuf holds it, sbuf the scene it starts on): the render
 * switches the lanes to it as the playing project's SWITCH says (at the bar, or when lane 1A wraps: every lane from
 * FIRST; STEP, or stopped: the UI takes it at once) and plays its sound (rp) from the block its first lane switched
 * in; the UI takes it (proj_take: its other scenes then) once every lane has, or the clock stopped */
static struct {
    uint8_t on, armed, mode, wrapped;            /* asked for; its tick set (the render's); SW_*; 1A did (SW_1AEND) */
    volatile uint8_t lmask;                      /* bit l: lane l switched to it */
    uint32_t at;                                 /* the tick (SW_BAR; SW_1AEND once 1A switched) */
    uint8_t sel, from;                           /* (the UI's: the PROJECT entry, where it came from: open_slot's) */
} pjsw;
#define PJSW_ALL ((uint8_t)((1u << NLANES) - 1u))
static volatile uint32_t rend_n, rend_t0;        /* renders done, the last one's start (plat_ticks24): the flash's
                                                 * windows wait for the next (app_flash_wait) */
static const proj_t *rp = &prj;                  /* the project the render plays: the working one, or the one asked for */
#define rlane(l) (*((pjsw.lmask >> (l) & 1u) ? &sbuf.lane[l] : &scn[lsc[l]].lane[l]))   /* the
                                                 * lane l plays (the render's) */
static uint32_t scenes_live(void)                /* bit k: the render plays scene k of the working project, or is about
                                                 * to (asked for, a switch armed; a lane not yet switched to a project
                                                 * asked for) */
{
    uint32_t l, m = 1u << scene_play | 1u << scene_q | (swr.on ? 1u << swr.target : 0u);
    for (l = 0; l < NLANES; l++)
        if (!(pjsw.lmask >> l & 1u))
            m |= 1u << lsc[l];
    return m;
}
static lane_change_t lch[NLANES][MAXCH];
static uint32_t nlch[NLANES];
static volatile int32_t ov_note[NLANES] = {-1, -1, -1, -1, -1, -1, -1, -1};   /* a held key or MIDI note on the lane */
static volatile int32_t ov_follow[NLANES] = {-1, -1, -1, -1, -1, -1, -1, -1};  /* a key on the voice's other lane: the
                                                 * lane follows it unless it plays its own steps (decision 49) */
static volatile int32_t ov_hold[NLANES] = {-1, -1, -1, -1, -1, -1, -1, -1};    /* the render's: the last key's or MIDI
                                                 * note's pitch on the lane, kept after its release (decision 50) */
static uint8_t hold_iv[NLANES];                  /* and whether it was an interval (B in OSC FOLLOW A) */
static volatile uint8_t tr_req;          /* the transport, asked by the UI: 1 start, 2 stop */
static volatile int32_t now_lane[NLANES] = {-1, -1, -1, -1, -1, -1, -1, -1};   /* the note each lane plays at the
                                                 * block's end as the voice takes it (-1: its gate down) */
static volatile int32_t now_lcv[NLANES];         /* and its CV then, mV (its gate up or down) */
static int32_t shown_note[NVOICES] = {-1, -1, -1, -1};          /* each voice's last note, for the screen */

/* the global clock (16ths, high their first half): Random's normal; its edges this block */
static uint16_t cl_off[8];
static uint8_t cl_lv[8], cl_start;
static uint32_t ncl, nvoices_now, block_n;
static voice_panel_t block_panel[NVOICES];

/* where the render's time goes (BENCH's PROFILE): each part's ticks summed over about a second (the CPU line's window),
 * then its mean a block in us. A voice's parts are summed by the core that renders it (3 and 4 on the second), and
 * read after plat_cpu2_wait */
enum { PF_SEQ, PF_WAIT, PF_MIX, PF_FX, PF_OUT, PF_MIX2, PF_FXD, PF_MX, PF_VO = PF_MX + NVOICES,
       PF_EQ = PF_VO + NVOICES, PF_N = PF_EQ + NVOICES };   /* (MIX: core 1's share, voices 1 and 2; MIX2: the second
                                                             * core's; FX: the plate pass, the second's; FXD: the delay
                                                             * pass, the first's) */
static uint32_t pf_acc[PF_N];
static volatile uint16_t pf_us[PF_N];

/* MIDI notes for the main loop to record (the render plays them at once) */
typedef struct {
    uint8_t lane, note, on;
} midi_rec_t;
static midi_rec_t mrec[16];
static volatile uint32_t mrec_w, mrec_r;

static void clock_edges(uint32_t n)
{
    ncl = 0;
    cl_start = (uint8_t)(clk.running && clk.tick % TICKS_16TH < TICKS_16TH / 2u);
    if (clk.running) {
        uint32_t e = (clk.tick / (TICKS_16TH / 2u) + 1u) * (TICKS_16TH / 2u);
        while (ncl < 8u) {
            float t = clk_samples_to(&clk, e, 0.0f);
            uint32_t off;
            if (t >= (float)n)
                break;
            off = t <= 0.0f ? 0u : (uint32_t)t + ((float)(uint32_t)t < t ? 1u : 0u);
            if (off >= n)
                break;
            cl_off[ncl] = (uint16_t)off;
            cl_lv[ncl++] = (uint8_t)(e % TICKS_16TH == 0u);
            e += TICKS_16TH / 2u;
        }
    }
}

static void render_voice(uint32_t v)
{
    voice_out_t out = {vbuf[vcur][v][0], vbuf[vcur][v][1], vbuf[vcur][v][2], vbuf[vcur][v][3], vbuf[vcur][v][4],
                       vbuf[vcur][v][5], vbuf[vcur][v][6], vbuf[vcur][v][7]};
    voice_in_t in;
    uint32_t pos = 0;
    const float *lin = 0, *bal = 0, *rclk = 0;
    lane_out_t a;
    cutplan_t cp;
    uint32_t t = plat_ticks24(), t1;             /* (the profile: the matrix, the voice, the EQ) */
    if (eval_audio(&rp->mx, v, D_LINFM, &ctx, audio_rows[v][0], block_n))   /* the audio rows, a sample each */
        lin = audio_rows[v][0];
    if (eval_audio(&rp->mx, v, D_BALIN, &ctx, audio_rows[v][1], block_n))
        bal = audio_rows[v][1];
    if (eval_audio(&rp->mx, v, D_CLOCK, &ctx, audio_rows[v][2], block_n))
        rclk = audio_rows[v][2];
    if (set.worst)                               /* BENCH: its own Slope (last block's) into Lin FM */
        lin = vbuf[vcur ^ 1u][v][2];
    eval_cut_plan(&rp->mx, v, &cp);
    while (pos < block_n) {                      /* cut where an input may change */
        uint32_t next = eval_next_cut_p(&cp, &ctx, pos, block_n);
        eval_inputs(&rp->mx, v, &rlane(2u * v + 1u), &ctx, pos, &in);
        if (set.worst) {                         /* BENCH: the gate held open, so every voice sounds */
            in.patched |= IN_DYN_CV;
            in.dynamics_cv = CV_FULL;
        }
        in.linfm_audio = lin ? lin + pos : 0;
        in.balance_audio = bal ? bal + pos : 0;
        in.clock_audio = rclk ? rclk + pos : 0;
        t1 = plat_ticks24();
        pf_acc[PF_MX + v] += t1 - t;
        voice_render(&voices[v], &block_panel[v], &in, &out, pos, next - pos);
        t = plat_ticks24();
        pf_acc[PF_VO + v] += t - t1;
        pos = next;
    }
    dc_render(&vdc[v], out.dyn, eqbuf[v], block_n);   /* (DYN, the matrix's source, stays before them: a CV too) */
    mix_in[v] = eq_render(&veq[v], &block_panel[v].f[VP_EQ_G1], &block_panel[v].f[VP_EQ_F1], eqbuf[v], eqbuf[v],
                          block_n);
    pf_acc[PF_EQ + v] += plat_ticks24() - t;
    a = ctx_lane(&ctx, 2u * v + 1u, block_n - 1u);
    now_lane[2u * v + 1u] = a.gate > 0.0f ? 48 + (int32_t)fm_floorf(a.cv * 12.0f + 0.5f) : -1;
    now_lcv[2u * v + 1u] = (int32_t)fm_floorf(a.cv * 1000.0f + 0.5f);
    a = ctx_lane(&ctx, 2u * v, block_n - 1u);
    now_lane[2u * v] = a.gate > 0.0f ? 48 + (int32_t)fm_floorf(a.cv * 12.0f + 0.5f) : -1;
    now_lcv[2u * v] = (int32_t)fm_floorf(a.cv * 1000.0f + 0.5f);
    if (now_lane[2u * v] >= 0)
        shown_note[v] = now_lane[2u * v];
}

/* what the render costs: the last block, the last second's peak and mean (% of the block's time, x 10), and BENCH's
 * measurement while it runs */
static volatile uint32_t cpu_us, cpu_peak10, cpu_avg10;
static volatile uint32_t meas_peak10, meas_sum10, meas_n, meas_reset;
static uint32_t win_n, win_peak, win_sum;
static float gain_now, pan_l[NVOICES], pan_r[NVOICES], send_g[NVOICES];
static volatile float mix_now[NVOICES][3];        /* each voice's LEVEL, PAN and SEND as the mix has them now (the
                                                  * knobs and the matrix's rows, decision 31): the mixer pages */
/* the send effect (fx/fx.h): its lines in the pool; the mix and the send a block */
static fx_t fxs;
static int16_t fx_dline[2u * FX_DLEN] PLAT_POOL, fx_rline[FX_RLEN] PLAT_POOL;
static float mix_l[APP_BLOCK], mix_r[APP_BLOCK], mix_s[APP_BLOCK];   /* (not the pool: its 8 KB of headroom) */
static volatile float vmeter[NVOICES];           /* each voice's peak after its level (V), the mixer's meters: the UI
                                                  * takes it and lets it fall */
static volatile uint8_t fx_ran;                  /* the effect ran in the last block */
/* voice v into a mix (ml, mr: left and right; ms: the send): 5 V = -6 dB a voice, its level, pan and send (after the
 * level and the mute) ramped across the block, or every TICK samples when its LEVEL, PAN or SEND row has a cable
 * (decision 31); added, or set (set_lr: the left and right, and the send; set_s: the send) by the first voice into
 * them; its meter. One voice a loop: its gains stay in registers (the core has 16; BENCH's CPU view: a load costs two
 * float operations, a store three) */
static void mix_target(uint32_t v, uint32_t off, float *tl, float *tr, float *ts);
static void mix_voice(uint32_t v, float *ml, float *mr, float *ms, int set_lr, int set_s)
{
    const float *x = v < nvoices_now ? mix_in[v] : 0;
    float gl = pan_l[v], gr = pan_r[v], gs = send_g[v], p = 0.0f;
    uint32_t n = block_n, i0, i1, i;
    int cabled = matrix_row_live(&rp->mx, (int)v, D_LEVEL) || matrix_row_live(&rp->mx, (int)v, D_PAN) ||
                 matrix_row_live(&rp->mx, (int)v, D_SEND);
    for (i0 = 0; i0 < n; i0 = i1) {
        float tl, tr, ts, span, dl, dr, ds;
        i1 = cabled ? (i0 + TICK < n ? i0 + TICK : n) : n;
        span = (float)(i1 - i0);
        mix_target(v, i1 - 1u, &tl, &tr, &ts);
        dl = (tl - gl) / span;
        dr = (tr - gr) / span;
        ds = (ts - gs) / span;
        pan_l[v] = tl;
        pan_r[v] = tr;
        send_g[v] = ts;
        if (!x) {                                /* (not rendered: its gains move on, nothing sounds) */
            gl = tl, gr = tr, gs = ts;
            continue;
        }
        if (set_lr)
            for (i = i0; i < i1; i++) {
                float y = x[i];
                ml[i] = y * gl;
                mr[i] = y * gr;
                ms[i] = y * gs;
                p = fm_maxf(p, fm_fabsf(y));
                gl += dl;
                gr += dr;
                gs += ds;
            }
        else if (set_s)
            for (i = i0; i < i1; i++) {
                float y = x[i];
                ml[i] += y * gl;
                mr[i] += y * gr;
                ms[i] = y * gs;
                p = fm_maxf(p, fm_fabsf(y));
                gl += dl;
                gr += dr;
                gs += ds;
            }
        else
            for (i = i0; i < i1; i++) {
                float y = x[i];
                ml[i] += y * gl;
                mr[i] += y * gr;
                ms[i] += y * gs;
                p = fm_maxf(p, fm_fabsf(y));
                gl += dl;
                gr += dr;
                gs += ds;
            }
    }
    if (!x && (set_lr || set_s))
        for (i = 0; i < n; i++) {
            if (set_lr)
                ml[i] = mr[i] = 0.0f;
            ms[i] = 0.0f;
        }
    vmeter[v] = fm_maxf(vmeter[v], p * fm_sqrtf(pan_l[v] * pan_l[v] + pan_r[v] * pan_r[v]));   /* (after the level) */
}

/* The send effect runs a block behind (decision 43), in two passes: the delay pass, then the plate pass on the second
 * core after its voices, once fx_d_ready says the delay pass is done. The delay pass runs on the first core at the
 * block's start (while the second renders voices 3 and 4) when that shortens the block, else on the second just
 * before the plate: fx_place decides from the last block's times; the samples are the same either way. Its returns go into mix_l and mix_r, then voices 3 and 4 onto them (mix_s set: the delay
 * pass has taken the last block's send); voices 1 and 2 are mixed on the first core meanwhile, into mix1_*, added
 * after the wait (fx_late: the delay's repeats on time; the plate a block later) */
static uint8_t fx_go;                            /* it runs this block (set before the job is handed over) */
static volatile uint8_t fx_d_ready;              /* the delay pass is done (the first core; plat_cpu2_sync first) */
static uint32_t fx_n;                            /* the last block's send: its samples (0: none yet), */
static float fx_speak;                           /* and its peak */
static float mix1_l[APP_BLOCK], mix1_r[APP_BLOCK], mix1_s[APP_BLOCK];   /* voices 1 and 2's share */
static uint8_t fxd_on1 = 1;                      /* the delay pass on the first core this block (fx_place) */
static volatile uint32_t fxd_ticks, c2_ticks;    /* last block: the delay pass, and the second core's whole job */
static uint32_t c1_ticks;                        /* and the first core's work before its wait */
static uint32_t fxd1_n;                          /* blocks with it on the first, this second (the profile's) */
static volatile uint32_t fxd1_shown;             /* and the last second's */
static volatile uint16_t vt_us[VT_N];            /* the voices' own parts (voice.h VT_*), us a block, the four summed */

static void fx_delay_job(void)                   /* the delay pass, then the flag (either core) */
{
    uint32_t t = plat_ticks24(), d;
    if (fx_go)
        fx_render_delay(&fxs, mix_s, fx_n);
    plat_cpu2_sync();
    fx_d_ready = 1;
    d = plat_ticks24() - t;
    fxd_ticks = d;
    pf_acc[PF_FXD] += d;
}

/* where the next block's delay pass runs: the core whose share it shortens the block's end, from the last block's
 * times (each core's work and the pass's own), moved only when that saves more than 50 us (no flutter) */
static void fx_place(void)
{
    uint32_t d = fxd_ticks, a = c1_ticks, b = c2_ticks, now, alt;
    if (fxd_on1) {
        now = a > b ? a : b;
        alt = (a > d ? a - d : 0u) > b + d ? (a > d ? a - d : 0u) : b + d;
    } else {
        now = a > b ? a : b;
        alt = a + d > (b > d ? b - d : 0u) ? a + d : (b > d ? b - d : 0u);
    }
    if (alt + 50u * PLAT_TICKS_PER_US < now)
        fxd_on1 = (uint8_t)!fxd_on1;
}

static void fx_job(void)                         /* the second core's: the plate pass into mix_l and mix_r */
{
    uint32_t t = plat_ticks24(), i;
    for (i = 0; i < block_n; i++)
        mix_l[i] = mix_r[i] = 0.0f;
    while (!fx_d_ready)                          /* (the delay pass first: done long since, mostly) */
        plat_cpu2_sync();
    plat_cpu2_sync();
    if (fx_go)                                   /* (nothing sent and nothing left to hear: no CPU) */
        fx_render_plate(&fxs, mix_l, mix_r, fx_n);
    fx_ran = fx_go;
    pf_acc[PF_FX] += plat_ticks24() - t;
}

static void cpu2_job(uint32_t arg)               /* the second core: voices 3 and 4, (the delay pass,) the plate
                                                  * pass, their mix */
{
    uint32_t v, t, t0 = plat_ticks24();
    (void)arg;
    for (v = 2; v < nvoices_now; v++)
        render_voice(v);
    if (!fxd_on1)
        fx_delay_job();
    fx_job();
    t = plat_ticks24();
    mix_voice(2, mix_l, mix_r, mix_s, 0, 1);
    mix_voice(3, mix_l, mix_r, mix_s, 0, 0);
    pf_acc[PF_MIX2] += plat_ticks24() - t;
    c2_ticks = plat_ticks24() - t0;
}

/* the selected voice's recent sound, for the EDIT pages' graphs (the frame only draws them): a ring long enough for two
 * periods of a low note, its Triangle and its output; and its Slope, Contour, Random and Math now */
#define SCOPE_N 4096u
#define SCOPE_Q 4096.0f                          /* (the rings' units a volt: 16-bit, decision 46's room) */
static int16_t scope_tri[SCOPE_N] PLAT_POOL, scope_dyn[SCOPE_N] PLAT_POOL;
static volatile uint32_t scope_w;
static volatile float scope_slope, scope_contour, scope_random, scope_math;
static volatile uint32_t scope_seq;

/* MIDI in (audio interrupt): the clock's real-time messages with when they came; notes on a voice's channel play its A
 * lane, on the next channel its B lane (decisions 5, 49), and go to the main loop for recording */
static void midi_in(uint32_t t0)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu, v, b;
        if (st >= 0xF8u || st == 0xF2u) {
            uint32_t ago = (t0 - plat_midi_in_t24()) / PLAT_TICKS_PER_US;   /* us before this block */
            uint32_t at = clk.sample - (ago > 50000u ? 0u : ago * 44u / 1000u);
            clk_midi(&clk, (uint8_t)st, d1 | d2 << 7, at);
            continue;
        }
        for (v = 0; v < NVOICES; v++)
            for (b = 0; b < 2u; b++) {           /* lane A on the voice's channel, lane B on the next */
                uint32_t l = 2u * v + b;
                if ((b ? midi_b_ch(set.midi_ch[v]) : set.midi_ch[v]) != (st & 0x0Fu))
                    continue;
                if (!b && (st & 0xF0u) == 0xB0u && d1 == 1u) {   /* the sources, lane A's channel's: mod wheel, AT */
                    midi_src[v][MO_MW] = (float)d2 * (8.0f / 127.0f);
                    continue;
                }
                if (!b && ((st & 0xF0u) == 0xD0u || (st & 0xF0u) == 0xA0u)) {
                    midi_src[v][MO_AT] = (float)((st & 0xF0u) == 0xD0u ? d1 : d2) * (8.0f / 127.0f);
                    continue;
                }
                if ((st & 0xF0u) == 0x90u && d2) {
                    if (!b) {
                        midi_src[v][MO_NT] = (float)((int32_t)d1 - 48) * (1.0f / 12.0f);
                        midi_src[v][MO_VEL] = (float)d2 * (8.0f / 127.0f);
                    }
                    ov_note[l] = (int32_t)d1;
                } else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) {
                    if (ov_note[l] == (int32_t)d1)
                        ov_note[l] = -1;
                } else {
                    continue;
                }
                if (mrec_w - mrec_r < 16u) {
                    midi_rec_t *m = &mrec[mrec_w % 16u];
                    m->lane = (uint8_t)l;
                    m->note = (uint8_t)d1;
                    m->on = (st & 0xF0u) == 0x90u && d2;
                    mrec_w++;
                }
            }
    }
}

/* voice v's gains in the mix at the block's sample off: its LEVEL, PAN and SEND knobs (as the voice has them now) plus
 * their rows' cables (decision 31: the knob the offset, CV_FULL its whole range), clamped; a mute or solo silences it
 * (a mute ramps), the send is after the level */
static void mix_target(uint32_t v, uint32_t off, float *tl, float *tr, float *ts)
{
    const float *f = voices[v].sm.f;
    float lv = fm_clampf(f[VP_LEVEL] + row_cables(&rp->mx, v, D_LEVEL, &ctx, off) * (1.0f / CV_FULL), 0.0f, 1.0f);
    float pn = fm_clampf(f[VP_PAN] + row_cables(&rp->mx, v, D_PAN, &ctx, off) * (2.0f / CV_FULL), -1.0f, 1.0f);
    float sn = fm_clampf(f[VP_SEND] + row_cables(&rp->mx, v, D_SEND, &ctx, off) * (1.0f / CV_FULL), 0.0f, 1.0f);
    float on = v < nvoices_now && !(rp->vmute >> v & 1u) && (!solo || solo == v + 1u) ? 1.0f : 0.0f;
    float a = (pn + 1.0f) * (FM_PI * 0.25f), g = lv * on;
    *tl = g * fm_cosf(a);
    *tr = g * fm_sinf(a);
    *ts = g * (set.worst == 2u ? 1.0f : sn);    /* (BENCH's +FX: every send full) */
    mix_now[v][0] = lv;
    mix_now[v][1] = pn;
    mix_now[v][2] = sn;
}

static void scene_arm(void)                      /* the block's start: a switch to arm (or done at once, stopped) */
{
    uint32_t q = scene_q, l, t;
    if (q >= NSCENES || pjsw.on)                 /* (a project asked for: no scene switch meanwhile) */
        return;
    if (!clk.running) {                          /* stopped: at once */
        for (l = 0; l < NLANES; l++)
            lsc[l] = (uint8_t)q;
        scene_play = (uint8_t)q;
        swr.on = swr.started = swr.wrapped = 0;
        return;
    }
    if (swr.started)                             /* (under way: it finishes first) */
        return;
    if (q == scene_play) {                       /* none asked, or taken back */
        swr.on = 0;
        return;
    }
    if (swr.on && swr.target == q)
        return;
    t = clk.tick + (clk.frac > 0.0f ? 1u : 0u);  /* (now, in whole ticks) */
    swr.on = 1;
    swr.target = (uint8_t)q;
    swr.mode = prj.sw < SW_N ? prj.sw : SW_BAR;
    swr.wrapped = 0;
    swr.at = swr.mode == SW_BAR ? (t + BAR_TICKS - 1u) / BAR_TICKS * BAR_TICKS : t;
}

static lane_sw_t *scene_lane_sw(uint32_t l, lane_sw_t *sw)   /* lane l's switch this block, 0 none */
{
    if (!swr.on || pjsw.on || lsc[l] == swr.target)
        return 0;
    sw->next = &scn[swr.target].lane[l];
    sw->gscale = prj.gscale;
    sw->groot = prj.groot;
    sw->done = 0;
    sw->tick = 0;
    sw->restart = swr.mode != SW_STEP;
    sw->at = swr.at;
    if (swr.mode == SW_1AEND) {                  /* lane 1A when it wraps; the others at that tick, once it has */
        if (l == 0)
            sw->at = LANE_SW_WRAP;
        else if (!swr.wrapped)
            return 0;
    }
    return sw;
}

static void scene_lane_done(uint32_t l, uint32_t tick)
{
    lsc[l] = swr.target;
    swr.started = 1;
    scene_play = swr.target;
    if (l == 0 && swr.mode == SW_1AEND) {
        swr.wrapped = 1;
        swr.at = tick;
    }
}

static void scene_block_end(void)               /* every lane switched: done */
{
    uint32_t l;
    if (!swr.on)
        return;
    for (l = 0; l < NLANES && lsc[l] == swr.target; l++)
        ;
    if (l == NLANES)
        swr.on = swr.started = swr.wrapped = 0;
}

static void proj_arm(void)                       /* the block's start: a project asked for, its tick (as scene_arm) */
{
    uint32_t t;
    if (!pjsw.on || pjsw.armed || !clk.running)
        return;
    t = clk.tick + (clk.frac > 0.0f ? 1u : 0u);
    pjsw.at = pjsw.mode == SW_BAR ? (t + BAR_TICKS - 1u) / BAR_TICKS * BAR_TICKS : t;
    pjsw.armed = 1;
}

static lane_sw_t *proj_lane_sw(uint32_t l, lane_sw_t *sw)   /* lane l's switch to the project asked for, 0 none */
{
    if (!pjsw.armed || (pjsw.lmask >> l & 1u))
        return 0;
    sw->next = &sbuf.lane[l];                    /* (the project asked for: its first scene, decision 46) */
    sw->done = 0;
    sw->tick = 0;
    sw->restart = 1;                             /* (every lane from FIRST) */
    sw->at = pjsw.at;
    sw->gscale = pbuf.gscale;
    sw->groot = pbuf.groot;
    if (pjsw.mode == SW_1AEND) {                 /* lane 1A when it wraps; the others at that tick, once it has */
        if (l == 0)
            sw->at = LANE_SW_WRAP;
        else if (!pjsw.wrapped)
            return 0;
    }
    return sw;
}

static void proj_lane_done(uint32_t l, uint32_t tick)
{
    pjsw.lmask |= (uint8_t)(1u << l);
    if (l == 0 && pjsw.mode == SW_1AEND) {
        pjsw.wrapped = 1;
        pjsw.at = tick;
    }
}

#ifdef PLAT_HOST
/* the scripts' fingerprint of the sound (ui/expect.c "hash", "raw"): FNV-1a over the output (24 bits) and over every
 * voice output buffer this block, and the output into a raw file (int32 pairs) */
#include <stdio.h>
static uint32_t host_hash_out = 2166136261u, host_hash_v = 2166136261u;
static FILE *host_raw;
static uint32_t fnv(uint32_t h, const void *p, uint32_t bytes)
{
    const uint8_t *b = (const uint8_t *)p;
    while (bytes--)
        h = (h ^ *b++) * 16777619u;
    return h;
}
static void host_tap(const int32_t *lr, uint32_t n)
{
    uint32_t v;
    host_hash_out = fnv(host_hash_out, lr, 8u * n);
    for (v = 0; v < NVOICES; v++) {
        host_hash_v = fnv(host_hash_v, vbuf[vcur ^ 1u][v], (uint32_t)sizeof vbuf[0][0]);
        if (mix_in[v])
            host_hash_v = fnv(host_hash_v, mix_in[v], 4u * n);
    }
    if (host_raw)
        fwrite(lr, 8u, n, host_raw);
}
#endif

/* where lane l plays a note of its own in this block of n (its gate up, or its CV moved: a released key's pitch ends
 * there, decision 50): 0 when its gate is up from the start, n when it plays none */
static uint32_t lane_own_note(uint32_t l, uint32_t n)
{
    float cv = ctx.lstart[l].cv;
    uint32_t i;
    if (ctx.lstart[l].gate > 0.0f)
        return 0;
    for (i = 0; i < nlch[l]; i++) {
        if (lch[l][i].o.gate > 0.0f || lch[l][i].o.cv != cv)
            return lch[l][i].off;
        cv = lch[l][i].o.cv;
    }
    return n;
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t0 = plat_ticks24(), t1, t2, th, v, l, i, us, pct10, on2, sv, a_took, iv;
    float gain = (float)master_q12 * (1.0f / 4096.0f), k;
    int was = clk.running, gs = rp->gscale, groot = rp->groot;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    block_n = n;
    clk.source = set.clock_src;
    clk.bpm = rp->bpm;
    midi_in(t0);
    if (tr_req && clk.source == CLK_INT) {       /* PLAY (with the internal clock: MIDI's transport is MIDI's) */
        if (tr_req == 1u)
            clk_start(&clk);
        else
            clk_stop(&clk);
    }
    tr_req = 0;
    clk_block_begin(&clk, n);
    scene_arm();
    proj_arm();
    for (l = 0; l < NLANES; l++) {
        lane_sw_t sw, *ps = pjsw.on ? proj_lane_sw(l, &sw) : scene_lane_sw(l, &sw);
        if (was && !clk.running)
            lrun[l].o.gate = 0.0f;               /* stopped: the gates down */
        ctx.lstart[l] = lrun[l].o;
        nlch[l] = lane_block_sw(&rlane(l), &lrun[l], &clk, n, gs, groot, lch[l], MAXCH, ps);
        if (ps && sw.done) {
            if (pjsw.on)
                proj_lane_done(l, sw.tick);
            else
                scene_lane_done(l, sw.tick);
        }
    }
    scene_block_end();
    if (pjsw.lmask)                              /* (the project asked for: its sound from the block it began in) */
        rp = &pbuf;
    clock_edges(n);
    for (v = 0; v < NVOICES; v++) {              /* the block's sources: the voices' from last block */
        for (i = 0; i < NOUT; i++)
            ctx.vout[v][i] = vbuf[vcur ^ 1u][v][i];
        ctx.vmath[v] = voices[v].math;
        for (i = 0; i < NMO; i++)
            ctx.midi[v][i] = midi_src[v][i];
    }
    a_took = 0;                                  /* voices whose A lane took the key on their B (decision 52) */
    for (l = 0; l < NLANES; l++) {
        ctx.lch[l] = lch[l];
        ctx.nlch[l] = nlch[l];
        int32_t fo = ov_follow[l];
        ctx.ov[l] = ov_note[l];
        ctx.ovg[l] = 0;
        ctx.mute[l] = rlane(l).mute;
        if ((l & 1u) && (a_took >> (l / 2u) & 1u) && ctx.ov[l] == ov_follow[l - 1u]) {   /* the key on this B lane went to
                                                 * A (below): B takes only its gate, its interval its own */
            ctx.ov[l] = -1;
            ctx.ovg[l] = 1;
        }
        if (ctx.ov[l] < 0 && fo >= 0 &&
            !(clk.running && !rlane(l).mute && !lane_empty(&rlane(l)))) {   /* a key on the voice's other lane, this
                                                 * one not playing its own steps (decision 49): its note and gate; with
                                                 * B in OSC FOLLOW A (B's notes intervals, A's pitches) B takes only the
                                                 * gate, and a key on B is A's note, B its gate (decision 52) */
            const lane_t *lb = &rlane(l | 1u);
            if (!(lb->role == ROLE_OSC && lb->follow)) {
                ctx.ov[l] = fo;
            } else if (l & 1u) {
                ctx.ovg[l] = 1;
            } else {
                ctx.ov[l] = fo;
                a_took |= 1u << (l / 2u);
            }
        }
        ctx.hold_end[l] = 0;
        iv = (l & 1u) && rlane(l).role == ROLE_OSC && rlane(l).follow;   /* (its notes intervals) */
        if (ctx.ov[l] >= 0) {                    /* a key's or MIDI note's pitch stays after its release, until the
                                                  * lane plays a note of its own or another comes (decision 50) */
            ov_hold[l] = ctx.ov[l];
            hold_iv[l] = iv;
        } else if (ov_hold[l] >= 0 && hold_iv[l] != iv) {
            ov_hold[l] = -1;                     /* the lane's role changed since: a pitch is no interval, nor the other
                                                  * way round (decision 52) */
        } else if (ov_hold[l] >= 0) {
            ctx.hold_end[l] = lane_own_note(l, n);
            ctx.hold_cv[l] = (float)(ov_hold[l] - 48) * (1.0f / 12.0f);
            if (ctx.hold_end[l] < n)
                ov_hold[l] = -1;
        }
        ctx.wrap_ago[l] = wrap_ago[l];
    }
    ctx.cl_start = cl_start;
    ctx.cl_off = cl_off;
    ctx.cl_lv = cl_lv;
    ctx.ncl = ncl;
    lfo_block(&lfos, &rp->lfo, &clk, n, &ctx.lfo);   /* the four LFOs: their phases and steps this block */

    nvoices_now = set.bench_voices;
    for (v = 0; v < NVOICES; v++) {
        block_panel[v] = rp->panel[v];
        if (set.worst) {                         /* BENCH: an audio-rate Slope into Lin FM and Overtone */
            block_panel[v].track = TRACK_LOCK;
            block_panel[v].f[VP_FALL] = 0.5f;
            block_panel[v].f[VP_OVERTONE] = 0.4f;   /* (both partials: the dearest) */
            block_panel[v].f[VP_MULTIPLY] = 1.0f;
            block_panel[v].f[VP_MULT_ATT] = 1.0f;
            block_panel[v].f[VP_LINFM] = 0.6f;
            block_panel[v].f[VP_DYNAMICS] = 1.0f;   /* (and its gate open: render_voice) */
            block_panel[v].f[VP_EQ_G1] = block_panel[v].f[VP_EQ_G3] = 6.0f;   /* (every EQ band on) */
            block_panel[v].f[VP_EQ_G2] = block_panel[v].f[VP_EQ_G4] = -6.0f;
        }
        voices[v].quality = set.quality;
        voices[v].overdrive = rp->overdrive;
        voices[v].drift_amt = (float)rp->drift * 0.01f;
        voices[v].wood_amt = (float)rp->wood * 0.01f;
    }
    {                                            /* the send effect's settings, for the job (the last block's send) */
        float fxp[FXP_N];
        for (i = 0; i < FXP_N; i++)
            fxp[i] = rp->fx[i];
        if (set.worst == 2u) {                   /* BENCH's +FX: long feedback, a long plate */
            fxp[FXP_DFB] = fxp[FXP_RDECAY] = 0.9f;
            fxp[FXP_RFROMD] = 0.5f;
            fxp[FXP_DLEVEL] = fxp[FXP_RLEVEL] = 1.0f;
        }
        fx_set(&fxs, fxp, fx_delay_s(fxp[FXP_DTIME], rp->dsync, clk_bpm_now(&clk), 0));
        fx_go = (uint8_t)(fx_n && (fx_speak >= FX_QUIET_V || !fx_idle(&fxs)));
    }
    fx_d_ready = 0;
    fx_place();
    fxd1_n += fxd_on1;
#ifdef PLAT_HOST
    if (fxd_on1)
        fx_delay_job();                          /* (the simulated second core runs its job at once: the pass first) */
#endif
    t1 = plat_ticks24();
    pf_acc[PF_SEQ] += t1 - t0;
    th = t1;                                     /* (the first core's work from here to its wait: fx_place) */
    on2 = two_cores && plat_cpu2_on() && plat_cpu2_run(cpu2_job, 0);
#ifndef PLAT_HOST
    if (fxd_on1)
        fx_delay_job();                          /* (the second core meanwhile on voices 3 and 4) */
#endif
    for (v = 0; v < 2u && v < nvoices_now; v++)
        render_voice(v);
    t1 = plat_ticks24();
    mix_voice(0, mix1_l, mix1_r, mix1_s, 1, 1);  /* voices 1 and 2's share, before the wait */
    mix_voice(1, mix1_l, mix1_r, mix1_s, 0, 0);
    t2 = plat_ticks24();
    pf_acc[PF_MIX] += t2 - t1;
    c1_ticks = t2 - th;
    if (on2)
        on2 = plat_cpu2_wait() == 0;             /* (-1: it dropped the job, cpu2_fallback) */
    t1 = plat_ticks24();
    pf_acc[PF_WAIT] += t1 - t2;
    if (!on2)                                    /* one core, or the job dropped: its share here */
        cpu2_job(0);

    /* the mix: voices 1 and 2's share onto the second core's (voices 3 and 4, and the send effect's returns); x MASTER,
     * then the soft clipper (four voices rarely peak together: the defaults peak at -6 dBFS at full MASTER) */
    t2 = plat_ticks24();
    k = 0.5f / OSC_V;
    {
        float speak = 0.0f;
        for (i = 0; i < n; i++) {
            float ss = mix_s[i] + mix1_s[i];
            mix_l[i] += mix1_l[i];
            mix_r[i] += mix1_r[i];
            mix_s[i] = ss;
            speak = fm_maxf(speak, fm_fabsf(ss));
        }
        fx_speak = speak;
    }
    fx_n = n;                                    /* (the next block's delay pass sends it through the effect) */
    t1 = plat_ticks24();
    pf_acc[PF_MIX] += t1 - t2;
    t2 = t1;
    for (i = 0; i < n; i++) {
        gain_now += (gain - gain_now) * 0.004f;  /* ~5 ms: turning MASTER does not click */
        lr[2 * i] = (int32_t)(soft_clip(mix_l[i] * k * gain_now) * 8388607.0f);
        lr[2 * i + 1] = (int32_t)(soft_clip(mix_r[i] * k * gain_now) * 8388607.0f);
    }

    sv = set.voice;                              /* the graphs' ring */
    for (i = 0; i < n; i++) {
        uint32_t w = (scope_w + i) & (SCOPE_N - 1u);
        scope_tri[w] = (int16_t)fm_clampf(vbuf[vcur][sv][0][i] * SCOPE_Q, -32767.0f, 32767.0f);
        scope_dyn[w] = (int16_t)fm_clampf(vbuf[vcur][sv][6][i] * SCOPE_Q, -32767.0f, 32767.0f);
    }
    scope_w = (scope_w + n) & (SCOPE_N - 1u);
    scope_slope = vbuf[vcur][sv][2][n - 1];
    scope_contour = vbuf[vcur][sv][4][n - 1];
    scope_random = voices[sv].random;
    scope_math = voices[sv].math;
    scope_seq++;
    for (l = 0; l < NLANES; l++) {               /* the wrap pulses go on into the next block */
        uint32_t j, ago = wrap_ago[l] + n;
        for (j = 0; j < nlch[l]; j++)
            if (lch[l][j].o.wrap)
                ago = n - lch[l][j].off;
        wrap_ago[l] = ago > 100000u ? 100000u : ago;
    }
    vcur ^= 1u;                                  /* this block's outputs are the next block's sources */
    clk_block_end(&clk, n);
#ifdef PLAT_HOST
    host_tap(lr, n);
#endif

    t1 = plat_ticks24();
    pf_acc[PF_OUT] += t1 - t2;
    rend_t0 = t0;                                /* (the flash's windows wait for the next one: app_flash_wait) */
    rend_n++;
    us = (t1 - t0) / PLAT_TICKS_PER_US;
    pct10 = us * 1000u / (n * 1000000u / 44118u);
    cpu_us = us;
    if (pct10 > win_peak)
        win_peak = pct10;
    win_sum += pct10;
    if (++win_n >= 172u) {                       /* about a second */
        cpu_peak10 = win_peak;
        cpu_avg10 = win_sum / win_n;
        for (i = 0; i < PF_N; i++) {
            pf_us[i] = (uint16_t)(pf_acc[i] / (win_n * PLAT_TICKS_PER_US));
            pf_acc[i] = 0;
        }
        fxd1_shown = fxd1_n * 100u / win_n;     /* (% of the blocks) */
        fxd1_n = 0;
        for (i = 0; i < VT_N; i++) {            /* (each voice's own sums: the second core is done by now) */
            uint32_t s = 0, w;
            for (w = 0; w < NVOICES; w++) {
                s += voices[w].pt[i];
                voices[w].pt[i] = 0;
            }
            vt_us[i] = (uint16_t)(s / (win_n * PLAT_TICKS_PER_US));
        }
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
    for (v = 0; v < NLANES; v++)
        ov_note[v] = ov_follow[v] = ov_hold[v] = -1;
    clk_stop(&clk);
    for (v = 0; v < NVOICES; v++)
        voice_init(&voices[v], &prj.panel[v], 1u + v);
}

/* ------------------------------------------------------------------ the store --- */
/* the voice presets, whole; a project read and checked before it replaces the working one; the slots' names */
static presets_store_t pre[2];                   /* (not the pool: the scenes', decision 46) */
static char slot_name[NPROJ][NAME_LEN];
static uint8_t slot_used;                        /* bit s: slot s holds a project */
static uint8_t save_hold;                        /* a backup streams: no saves meanwhile */
static uint32_t save_us;                         /* the last save took (for the device's number: GLO's debug line) */
static uint8_t saved_slot = PROJ_NONE;           /* the slot the working project was loaded from or saved into, */
static uint32_t saved_crc[1u + NSCENES];         /* and its objects' CRCs then (proj_write: unchanged, not written), */
static uint16_t saved_used;                      /* and the scenes stored (bit k: scene k had anything in it) */
static uint16_t saved_mask;                      /* what the last project save wrote: bit 0 the project, 1 + k scene k */
static uint8_t proj_usb;                         /* the working project's slot written or emptied over USB since it was
                                                  * loaded or saved (decision 48): a SAVE into it asks first */

static vpreset_t *preset(uint32_t i) { return &pre[(i / PRESETS_PER_OBJ) & 1u].p[i % PRESETS_PER_OBJ]; }

static void presets_load(void)
{
    uint32_t i;
    for (i = 0; i < 2u; i++)
        if (!presets_upgrade(&pre[i], plat_store_load(OBJ_PRESETS0 + i, &pre[i], sizeof pre[i])) ||
            !presets_ok(&pre[i]))
            presets_init(&pre[i]);
}

static void slots_scan(void)                     /* which slots hold a project (saved, or their example: decision
                                                  * 36), and their names */
{
    struct {
        uint32_t magic;
        char name[NAME_LEN];
    } h;
    uint32_t s, i;
    slot_used = 0;
    for (s = 0; s < NPROJ; s++) {
        const char *n = h.name;
        if (plat_store_head(OBJ_PROJ0 + 2u * s, &h, sizeof h) != (int)sizeof h || !proj_head_ok(h.magic) ||
            !name_ok(h.name)) {
            const example_t *e = example_of(s);  /* (its name in its data: the head of every format) */
            if (plat_store_size(OBJ_PROJ0 + 2u * s) >= 0 || !e || e->proj_len < 4u + NAME_LEN ||
                !proj_head_ok((uint32_t)e->proj[0] | (uint32_t)e->proj[1] << 8 | (uint32_t)e->proj[2] << 16 |
                              (uint32_t)e->proj[3] << 24))
                continue;                        /* (a slot that holds something unreadable: not its example) */
            n = (const char *)e->proj + 4u;
        }
        slot_used |= (uint8_t)(1u << s);
        for (i = 0; i < NAME_LEN; i++)
            slot_name[s][i] = n[i];
    }
}

#define FROM_FLASH 1
#define FROM_EXAMPLE 2
static int open_slot(uint32_t s)                 /* slot s into pbuf, whole and sound (an older format upgraded; its
                                                  * scenes checked): FROM_FLASH; never saved (or unreadable), its
                                                  * example: FROM_EXAMPLE (decision 36); else 0 */
{
    int n, old;
    if (s >= NPROJ)
        return 0;
    psrc_reset(PS_SLOT);
    psrc.slot = (uint8_t)s;
    n = plat_store_load(OBJ_PROJ0 + 2u * s, pbuf_load.raw, sizeof pbuf_load.raw);
    if (n < 0)
        return open_example(s) ? FROM_EXAMPLE : 0;
    if (!proj_upgrade(&pbuf_load, n, psrc.lk4, &old) || !proj_ok(&pbuf))
        return 0;
    psrc.old = (uint8_t)old;
    return proj_check() ? FROM_FLASH : 0;
}

/* The project opened (pbuf, psrc) replaces the working one (s: the slot it came from, PROJ_NONE), its scenes fetched
 * one at a time (decision 46): first those the render does not read now, straight into scn; then, between two blocks
 * (plat_lock), the project and the scene it starts on (from sbuf: asked for while playing, the render has switched
 * every lane to it there); last the ones the render was reading. The panels glide to it; the lanes take their new
 * steps from the next step */
static void proj_take(uint32_t s)
{
    uint32_t f, k, l, start = pbuf.scene % NSCENES;
    int landed = pjsw.on && pjsw.lmask == PJSW_ALL;   /* (the render plays sbuf only) */
    uint32_t busy = landed ? 0u : scenes_live();
    for (k = 0; k < NSCENES; k++)
        if (k != start && !(busy >> k & 1u))
            scene_fetch(k, &scn[k]);
    if (!landed)
        scene_fetch(start, &sbuf);
    f = plat_lock();
    prj = pbuf;
    scn[start] = sbuf;
    scene_play = scene_q = (uint8_t)start;
    for (l = 0; l < NLANES; l++)
        lsc[l] = (uint8_t)start;
    swr.on = swr.started = swr.wrapped = 0;
    pjsw.on = pjsw.armed = 0;
    pjsw.lmask = 0;
    rp = &prj;
    plat_unlock(f);
    for (k = 0; k < NSCENES; k++)
        if (k != start && (busy >> k & 1u))
            scene_fetch(k, &scn[k]);
    scenes_mutes(scn, start);                    /* (a mute is the lane's in every scene: decision 33) */
    saved_slot = PROJ_NONE;
    saved_used = 0;
    saved_crc[0] = proj_crc(&prj, sizeof prj);
    for (k = 0; k < NSCENES; k++) {
        saved_crc[1u + k] = 0;
        if (scene_used(&scn[k])) {
            saved_used |= (uint16_t)(1u << k);
            saved_crc[1u + k] = proj_crc(&scn[k], sizeof scn[k]);
        }
    }
    if (s < NPROJ && !psrc.old)                  /* (an older format: the next save writes it whole) */
        saved_slot = (uint8_t)s;
    set_dirty = 0;
    proj_usb = 0;
}

static int proj_ask(void)                        /* pbuf, sbuf asked for while playing (decision 40; pjsw.sel, .from
                                                  * set): 1 armed (SWITCH at the bar or 1A END: the render switches to
                                                  * it, ui/project.c project_poll takes it), 0 to take at once (stopped,
                                                  * STEP) */
{
    uint32_t f;
    if (!clk.running || prj.sw == SW_STEP)
        return 0;
    f = plat_lock();
    pjsw.on = 1;
    pjsw.armed = pjsw.wrapped = 0;
    pjsw.lmask = 0;
    pjsw.mode = prj.sw < SW_N ? prj.sw : SW_BAR;
    swr.on = swr.started = swr.wrapped = 0;      /* (a scene asked for: dropped) */
    scene_q = scene_play;
    plat_unlock(f);
    return 1;
}

static int proj_unask(void)                      /* a project asked for: taken back before pbuf is read again; 1 if
                                                  * a lane has switched to it already (it lands first) */
{
    uint32_t f = plat_lock();
    int busy = pjsw.on && pjsw.lmask;
    if (!busy)
        pjsw.on = pjsw.armed = 0;
    plat_unlock(f);
    return busy;
}

/* the flash's windows paced by the render (app.h FM1_FLASH_ENTER, decision 21): an app save's window that would run
 * into the next block (the last render's start + a block, less the longest window seen and a margin) waits for that
 * render first, so the render never starts late by more than what a window after it leaves over */
#define BLOCK_US (APP_BLOCK * 1000000u / 44118u)
#define FLW_GUESS 2100u                          /* (the longest window before one is measured: a page's program, 1.7
                                                  * to 1.9 ms on an FM-1 whatever its bytes, an erase's slice 1.03) */
#define FLW_MARGIN 100u
static uint8_t flash_pace;                       /* an app save under way (main loop, interrupts on) */
static uint32_t flw_t, flw_est = FLW_GUESS;      /* (a window's start; the longest seen) */

int app_flash_wait(void)                         /* (interrupts off, before a window) 1: wait for the render first */
{
    uint32_t since;
    if (!flash_pace || !rend_n)
        return 0;
    since = (plat_ticks24() - rend_t0) / PLAT_TICKS_PER_US;
    if (since >= 2u * BLOCK_US)                  /* (no render lately: none to wait for) */
        return 0;
    return since + flw_est + FLW_MARGIN > BLOCK_US;
}

void app_flash_waited(void)                      /* (interrupts on) until the next render is done, two blocks at most */
{
    uint32_t n = rend_n, t = plat_ticks24();
    while (rend_n == n && plat_ticks24() - t < 2u * BLOCK_US * PLAT_TICKS_PER_US)
        ;
}

void app_flash_window(int start)                 /* (interrupts off) a window's length: the longest, for the waits */
{
    uint32_t us;
    if (start) {
        flw_t = plat_ticks24();
        return;
    }
    us = (plat_ticks24() - flw_t) / PLAT_TICKS_PER_US;
    if (flash_pace && us > flw_est)
        flw_est = us < BLOCK_US ? us : BLOCK_US;
}

static int store_save(uint32_t obj, const void *src, uint32_t len)   /* plat_store_save, its windows paced */
{
    int rc;
    io_forget();
    flash_pace = 1;
    rc = plat_store_save(obj, src, len);
    flash_pace = 0;
    return rc;
}

static int settings_save(void)
{
    if (save_hold || store_save(OBJ_SETTINGS, &set, sizeof set) != 0)
        return 0;
    unit_dirty = 0;
    land_save = 0;
    return 1;
}

/* The store has room for a slot's save (fm1-base storage.c): fresh new objects (a sector each), again objects stored
 * already written again (a copy frees its old one for the next: one sector for them all), ndel objects emptied first
 * (a sector back each). The simulator's store counts no room unless a script says ("room N") */
static int store_fits(uint32_t fresh, uint32_t again, uint32_t ndel)
{
    int room = store_room();
    return room < 0 || (uint32_t)room + ndel >= fresh + (again ? 1u : 0u);
}

/* The working project into slot s, and the unit's settings (decision 46): the project and each scene that has
 * anything in it, those that changed since the slot was loaded or saved (another slot: all of them); the slot's
 * objects for scenes now empty erased. Only if the store has room for it all (store_fits): else nothing is written,
 * -1. 1 saved, 0 failed */
static int proj_write(uint32_t s)
{
    uint32_t t0, i, k, c[1u + NSCENES], used = 0, wr = 0, del = 0, fresh = 0, again = 0, ndel = 0;
    int ok = 1;
    if (save_hold || s >= NPROJ)
        return 0;
    prj.magic = PROJ_MAGIC;
    c[0] = proj_crc(&prj, sizeof prj);
    for (k = 0; k < NSCENES; k++) {
        c[1u + k] = 0;
        if (scene_used(&scn[k])) {
            used |= 1u << k;
            scn[k].magic = SCENE_MAGIC;
            c[1u + k] = proj_crc(&scn[k], sizeof scn[k]);
        }
    }
    if (saved_slot != s || c[0] != saved_crc[0])
        wr |= 1u;
    for (k = 0; k < NSCENES; k++) {
        int there = plat_store_size(scn_obj(s, k)) >= 0;
        if (used >> k & 1u) {
            if (saved_slot != s || !(saved_used >> k & 1u) || c[1u + k] != saved_crc[1u + k]) {
                wr |= 2u << k;
                if (there)
                    again++;
                else
                    fresh++;
            }
        } else if (there) {
            del |= 1u << k;
            ndel++;
        }
    }
    if ((wr & 1u) && plat_store_size(OBJ_PROJ0 + 2u * s) >= 0)
        again++;
    else if (wr & 1u)
        fresh++;
    if (!store_fits(fresh, again, ndel)) {
        saved_mask = 0;
        return -1;                               /* (no room: nothing written, nothing erased) */
    }
    t0 = plat_ticks24();
    saved_slot = PROJ_NONE;                      /* (part written: the next save writes them all) */
    for (k = 0; ok && k < NSCENES; k++)          /* the empty scenes' objects first: their sectors back */
        if (del >> k & 1u)
            ok = store_save(scn_obj(s, k), &scn[k], 0) == 0;
    if (ok && (wr & 1u))
        ok = store_save(OBJ_PROJ0 + 2u * s, &prj, sizeof prj) == 0;
    for (k = 0; ok && k < NSCENES; k++)
        if (wr >> (k + 1u) & 1u)
            ok = store_save(scn_obj(s, k), &scn[k], sizeof scn[k]) == 0;
    save_us = (plat_ticks24() - t0) / PLAT_TICKS_PER_US;
    saved_mask = (uint16_t)wr;
    if (!ok)
        return 0;
    for (k = 0; k < 1u + NSCENES; k++)
        saved_crc[k] = c[k];
    saved_used = (uint16_t)used;
    saved_slot = (uint8_t)s;
    slot_used |= (uint8_t)(1u << s);
    for (i = 0; i < NAME_LEN; i++)
        slot_name[s][i] = prj.name[i];
    set_dirty = 0;
    proj_usb = 0;
    set.proj = (uint8_t)s;
    return settings_save();
}

static int presets_write(uint32_t i)             /* the object that holds preset i */
{
    uint32_t o = (i / PRESETS_PER_OBJ) & 1u, t0 = plat_ticks24();
    int ok = !save_hold && store_save(OBJ_PRESETS0 + o, &pre[o], sizeof pre[o]) == 0;
    save_us = (plat_ticks24() - t0) / PLAT_TICKS_PER_US;
    return ok;
}

static uint32_t load_all(void)                   /* the settings, the presets, the slots and the current project (into
                                                  * pbuf): the slot it was saved in, PROJ_NONE (the DEMO; a
                                                  * slot's example, not saved: set.proj still its slot) */
{
    int from, fresh = 0;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || !settings_ok()) {
        settings_defaults();
        fresh = 1;
    }
    presets_load();
    slots_scan();
    if (fresh) {                                 /* the first start: the DEMO in the first slot with nothing in it (no
                                                  * example: a quick save never replaces one) */
        for (set.proj = 0; set.proj < NPROJ && (slot_used >> set.proj & 1u); set.proj++)
            ;
        if (set.proj >= NPROJ)
            set.proj = PROJ_NONE;
    }
    from = open_slot(set.proj);
    if (from == FROM_FLASH)
        return set.proj;
    if (from == FROM_EXAMPLE)
        return PROJ_NONE;
    open_demo();                                 /* (none, empty or damaged: DEMO) */
    return PROJ_NONE;
}

/* backup and restore over USB (app.h, fm1-base device/backup.c) */
int app_backup_playing(void) { return clk.running; }
void app_backup_flush(void)
{
    if (unit_dirty || land_save)
        settings_save();
}
void app_backup_hold(int on)
{
    save_hold = (uint8_t)(on != 0);
    io_forget();                                 /* (a restore takes app_io_buf and rewrites the store) */
}
void app_backup_restored(void)
{
    io_forget();
    proj_take(load_all());
    unit_dirty = 0;
}

void app_init(void)
{
    uint32_t v;
    proj_take(load_all());
    solo = 0;                                    /* (a solo is not kept) */
    for (v = 0; v < NVOICES; v++) {
        voice_init(&voices[v], &prj.panel[v], 1u + v);
        eq_init(&veq[v]);
        dc_init(&vdc[v]);
    }
    for (v = 0; v < NLANES; v++) {
        lane_run_init(&lrun[v], 0x9E3779B9u * (v + 1u));
        lrun[v].empty_c3 = (uint8_t)(v & 1u);    /* (B lanes: empty, at C3) */
    }
    fx_init(&fxs, fx_dline, fx_rline);
    fx_late(&fxs, APP_BLOCK);                    /* (its returns a block behind: decision 43) */
    voice_clock = plat_ticks24;                  /* (BENCH's profile of the voices' own parts) */
    lfo_init(&lfos);
    src_lfo_shapes(prj.lfo.shape);               /* (the LFOs' assignable waves named by their shapes) */
    clk_init(&clk, prj.bpm);
    clk.source = set.clock_src;                  /* stopped until PLAY (decision 47) */
    if (plat_cpu2_set(1) == 0)                   /* two cores (decision 42; only now, at power-on, may it start); one
                                                  * if it does not answer or was barred after a failure */
        two_cores = 1;
}

#include "ui/common.c"

/* ------------------------------------------------------------------ scenes --- */
static const char *const SW_NAME[SW_N] = {"BAR", "STEP", "1A END"};
static const char *const SW_WHEN[SW_N] = {"AT THE BAR", "AT THE NEXT STEP", "WHEN 1A ENDS"};

static void lane_mute(uint32_t l, uint32_t m)    /* lane l's mute, in every scene (decision 33) */
{
    uint32_t k;
    for (k = 0; k < NSCENES; k++)
        scn[k].lane[l].mute = (uint8_t)(m != 0);
    set_dirty = 1;
}

static void scene_frame(void)                    /* each frame: a turned locked target into its lock; the render
                                                  * switched scenes: the old one's own values back, the new one's
                                                  * locks on (the panels glide there) */
{
    static uint32_t next;                        /* (the scene whose used bit this frame refreshes) */
    macro_ctx_t c = {prj.panel, &prj.mx, prj.fx, prj.lfo.f};
    uint8_t s = scene_play;
    next = (next + 1u) % NSCENES;
    scenes_used = (uint16_t)((scenes_used & ~(1u << next)) | (uint32_t)(scene_used(&scn[next]) != 0) << next);
    scene_sync(&c, &scn[prj.scene].lk);
    if (s == prj.scene)
        return;
    scene_leave(&c, &scn[prj.scene].lk, prj.own);
    prj.scene = s;
    scene_enter(&c, &scn[s].lk, prj.own);
    set_dirty = 1;
    ui.redraw = 1;
}

static void locks_lift(void)                     /* around a change of a voice's own sound (a preset, a voice copy): */
{                                                /* the playing scene's locks off, */
    macro_ctx_t c = {prj.panel, &prj.mx, prj.fx, prj.lfo.f};
    scene_sync(&c, &scn[prj.scene].lk);
    scene_leave(&c, &scn[prj.scene].lk, prj.own);
}
static void locks_put(void)                      /* and on again over it */
{
    macro_ctx_t c = {prj.panel, &prj.mx, prj.fx, prj.lfo.f};
    scene_enter(&c, &scn[prj.scene].lk, prj.own);
}

static void scene_pick(uint32_t s)               /* a scene key tapped: asked for (at once while stopped); the playing
                                                  * one's: a switch asked for taken back (a project asked for: none
                                                  * meanwhile, decision 40) */
{
    char t[12] = "SCENE ", u[4];
    if (s >= NSCENES)
        return;
    scene_text(s, u);
    text_cat(t, u);
    if (pjsw.on) {
        app_say("PROJECT", "ASKED FOR");
        return;
    }
    scene_q = (uint8_t)s;
    if (s == scene_play)
        app_say(t, "PLAYS");
    else
        app_say(t, clk.running ? SW_WHEN[prj.sw < SW_N ? prj.sw : 0] : "");
    ui.redraw = 1;
}

#include "ui/edit.c"
#include "ui/lfo.c"
#include "ui/glo.c"
#include "ui/seq.c"
#include "ui/lane.c"
#include "ui/keys.c"
#include "ui/patch.c"
#include "ui/perform.c"
#include "ui/macro.c"
#include "ui/scene.c"
#include "ui/project.c"
#include "ui/fx.c"
#include "files.c"                               /* (projects and presets over USB: after common.c's text) */

/* a screen reader that starts listening (or asks) hears where it is */
static void speak(void)
{
    static const char *const V[NVOICES] = {"VOICE 1. ", "VOICE 2. ", "VOICE 3. ", "VOICE 4. "};
    char t[48];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        if (set.group == GRP_GLO) {
            text_cat(t, GLO_TABS[set.glo_page]);
        } else if (set.group == GRP_HOME) {
            text_cat(t, HOME_TABS[set.home_page]);
        } else if (set.group == GRP_PROJ) {
            text_cat(t, "PROJECT");
        } else if (set.group == GRP_FX) {
            text_cat(t, "FX ");
            text_cat(t, FX_TABS[set.fx_page]);
        } else if (set.group == GRP_PATCH) {
            text_cat(t, V[set.voice]);
            text_cat(t, set.patch_page ? "CABLES" : "PATCH");
        } else if (set.group == GRP_SEQ || set.group == GRP_LANE) {
            text_cat(t, "LANE ");
            text_cat(t, LANE_TAG[set.lane]);
            text_cat(t, ". ");
            text_cat(t, set.group == GRP_SEQ ? SEQ_TABS[set.seq_page] : LANE_TABS[set.lane_page]);
        } else {
            text_cat(t, V[set.voice]);
            text_cat(t, vp.on ? "VOICE PRESETS" : PAGE_NAME[voice_page()]);
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* ------------------------------------------------------------------ input --- */
static uint8_t oct_used;                         /* OCT- (bit 0), OCT+ (bit 1) did something on press or as a modifier:
                                                  * no octave change on release */
static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), k;
    int32_t e;
    keys_input(btn, keys);                       /* the keys: steps, mutes, lanes, notes (ui/keys.c) */
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if ((btn & bit) && !(ui.btn & bit)) {    /* pressed */
            if (k == B_EDIT) {
                edit_button();
            } else if (k == B_ENV) {
                env_button();
            } else if (k == B_GLO) {
                glo_button();
            } else if (k == B_SEQ || k == B_ARP) {
                kb.mod_used &= (uint8_t)~(k == B_SEQ ? 1u : 2u);   /* (acts on release: ui/keys.c) */
            } else if (k == B_SEL) {
                scl_press();
            } else if (k == B_REC) {
                rec_button();
            } else if (k == B_PLAY) {
                tr_req = clk.running ? 2u : 1u;
            } else if (k == B_SAVE) {
                save_press();                    /* (acts on release: ui/project.c) */
            } else if (k == B_LFO) {
                patch_button();
            } else if (k == B_FX) {
                fx_button();
            } else if (k == B_HOME) {
                home_used = 0;                   /* (acts on release: ui/perform.c) */
            } else if (k == B_OCTDN || k == B_OCTUP) {
                oct_used &= (uint8_t)~(k == B_OCTUP ? 2u : 1u);
                if (k == B_OCTUP && ((btn >> B_ARP) & 1u) && lane_dup()) {   /* ARP held: DUPLICATE (ui/lane.c) */
                    oct_used |= 2u;
                    kb.mod_used |= 2u;           /* (ARP was a modifier: no page on its release) */
                } else if (project_oct(k))               /* (PROJECT, the VOICE PRESETS sheet: ui/project.c) */
                    oct_used |= 3u;
                else if (k == B_OCTUP && offer_take())   /* (the OSC offer, ui/edit.c) */
                    oct_used |= 2u;
                else if (k == B_OCTDN && (sheet_remove() || lks_remove()))   /* (the MACRO EDIT sheet, ui/macro.c;
                                                                               * the SCENE sheet, ui/scene.c) */
                    oct_used |= 1u;
                else if (set.group == GRP_PATCH)
                    patch_oct(k), oct_used |= 3u;
                else if (glo_oct(k))                     /* (BENCH's AUTO) */
                    oct_used |= 2u;
            }
            ui.redraw = 1;
        } else if (!(btn & bit) && (ui.btn & bit)) {     /* released */
            if (k == B_SEL)
                scl_release();
            else if (k == B_HOME && !home_used)
                home_button();
            else if (k == B_SAVE)
                save_release();
            else if ((k == B_SEQ || k == B_ARP) && !(kb.mod_used & (k == B_SEQ ? 1u : 2u)))   /* (no modifier: the page) */
                k == B_SEQ ? seq_button() : lane_button();
            else if ((k == B_OCTDN || k == B_OCTUP) && !(oct_used & (k == B_OCTUP ? 2u : 1u)))
                keys_octave(k);                  /* the keys' octave (unless OCT+ was held for a knob) */
            ui.redraw = 1;
        }
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        enc_speed(k, e);
        ui.redraw = 1;
        if (k == EN_ALGO) {                      /* the lane, on every page, and with it its voice */
            if (!save_algo(e))                   /* (SAVE held on EDIT: a voice copy's target) */
                algo_lane(e);
        } else if (sheet_turn(k, e) || lks_turn(k, e)) {   /* the MACRO EDIT or SCENE sheet while its key is held */
            ;
        } else if (presets_turn(k, e)) {         /* the VOICE PRESETS sheet (PRESETS on EDIT) */
            ;
        } else if (voice_group() && ((btn >> B_OCTUP) & 1u) && k >= EN_K1 && k <= EN_K4) {
            patch_from_here(k);                  /* OCT+ held + a knob: that input's row in PATCH */
            oct_used |= 2u;
        } else if ((btn >> B_SEL) & 1u) {        /* SCL held: the global scale and root (on EQ the bands' frequencies:
                                                  * ui/edit.c, decision 41) */
            if (eq_scl_turn(k, e))
                kb.scl_turned = 1;
            else
                scl_turn(k, e);
        } else if (seq_turn(k, e)) {             /* steps held on SEQ, or the record cursor */
            ;
        } else if (set.group == GRP_GLO) {
            glo_turn(k, e);
        } else if (set.group == GRP_LANE) {
            lane_turn(k, e);
        } else if (set.group == GRP_PATCH) {
            patch_turn(k, e);
        } else if (set.group == GRP_HOME) {
            home_turn(k, e);
        } else if (set.group == GRP_PROJ) {
            project_turn(k, e);
        } else if (set.group == GRP_FX) {
            fx_turn(k, e);
        } else if (voice_group()) {
            edit_turn(k, e);
        }
    }
    ui.keys = keys;
    ui.btn = btn;
    keys_lights(btn);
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
    project_poll();                              /* a project asked for while playing, switched to (ui/project.c) */
    scene_frame();
    input();
    speak();
    save_poll();                                 /* a save waiting for "SAVING" to be drawn (ui/project.c) */
    bench_step();
    usb_frame(now);                              /* the USB port's host: its news, the headphones' counters (ui/glo.c) */
    rec_poll();                                  /* MIDI notes to record (ui/keys.c) */
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (now - ui.drawn_at >= 50u && scope_seq != last_seq) {   /* the graphs and playheads move: 20 times a second */
        last_seq = scope_seq;
        ui.redraw = 1;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        ui.drawn_at = now;
        if (set.group == GRP_GLO)
            draw_glo();
        else if (set.group == GRP_SEQ)
            draw_seq();
        else if (set.group == GRP_LANE)
            draw_lane();
        else if (set.group == GRP_PATCH)
            draw_patch();
        else if (set.group == GRP_HOME)
            draw_home();
        else if (set.group == GRP_PROJ)
            draw_project();
        else if (set.group == GRP_FX)
            draw_fx();
        else if (vp.on)
            draw_presets();
        else
            draw_edit();
        if (pend.what)
            pend.drawn = 1;
    }
}

#ifdef PLAT_HOST
#include "ui/expect.c"
#endif
