/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The host simulator's checks (host/plat_host.c "expect"; app.h APP_HOST_EXPECT). Part of app.c, host builds only.
 *   vNpM      voice N's panel parameter M (dsp/voice.h VP_*) x 1000        vNmode   its Slope MODE (0..3)
 *   noteN     what voice N sounds (MIDI number, -1 none); lnL lane L's note as its voice takes it (-1: gate down), lvL
 *             its CV then (V x 1000, gate up or down: a key's, a held one's, the lane's; decisions 49, 50)
 *   lNx       lane N's setting x: len first div dir swing scale root trans oct role follow mute ofs (OFFSET's
 *             index); lNnow its step; lNcv, lNmod its CV and MOD out now (V x 1000)
 *   lNsSSf    lane N's step SS (two digits) field f: n note, g flags, l length, p probability, m MOD, r ratchet
 *   and voice, lane, group, page, quality, overdrive, drift, wood, cores, playing, octave, keyboard, rec, gscale,
 *   groot, bpm (x 10, as measured), clock_src, chN (voice N's MIDI channel), bench_voices, worst, dirty, auto,
 *   auto_have, vmute (the voices muted, a bit each), learn (page x 10 + slot, 1-based; 0 none), sheet (the slot key
 *   held, 0-based; -1 none), ssel (the sheet's target)
 *   qPSx      macro page P (1..8) slot S (1..4): n targets, m mode (0 REL, 1 ABS), p position x 1000;
 *   qPStTf    its target T (0-based) field f: k kind (1 parameter, 2 cable), v voice (4 ALL), i parameter or row,
 *             s cable slot, l MIN x 1000, h MAX x 1000
 *   proj (the current slot, 0-based; -1 none), psel (PROJECT's entry: 8 INIT, 9 DEMO), slotN (1: slot N, 0-based, holds
 *   a project), pchK (the project name's character K, as a number), vchVK (voice V's name), presetNN (1: preset NN,
 *   0-based, used), vpon (the VOICE PRESETS sheet open), vpsel (its entry: 0 INIT, 1..32), vpatch (its PATCH: loading
 *   brings the rows), udirty (the unit's settings changed), lsave (a project landed while playing: the settings
 *   saved at the stop), fxN (FX parameter N, fx/fxpar.h FXP_*, x 1000), dsync (the
 *   delay in SYNC), fxran (the send effect ran in the last block), solo (the voice soloed, 1..4; 0 none), lfmode, lfsel
 *   (LFO SET's LFO), lfpN (the LFOs' float N x 1000), lfXN (LFO N's division d, shape h, sync s, range u, phase o, SIN
 *   v x 1000), mixVx (voice V's level l, pan p, send s in the mix now, the knobs and the matrix's rows: x 1000), wrote
 *   (what the last project save wrote: bit 0 the project, bit 1 + k scene k), scene (the scene playing, 1..12), sq (the
 *   scene asked for), sw (SWITCH: 0 BAR, 1 STEP, 2 1A END), lscN (the scene lane N plays), sKlN... (scene K's lane N,
 *   as lN...; K 1..9, then a, b, c for scenes 10..12, as everywhere a scene is named in a key), lock (the scene in LOCK
 *   learn, 1..12; 0 none), lkheld (the SCENE sheet's scene, 0 none), lkSn (scene S's locks), lkSiIf (its lock I's
 *   field f: k kind (macro.h MT_*), v voice, i its index, s slot, x its value x 1000, o its own value x 1000: the scene
 *   playing's), sused (bit k: scene k has anything in it), stS (slot S's scenes stored: bit k scene k; decision 46),
 *   klit, kdim (the keys' lights: bit k physical key k lit, dim), room (the store's sectors free; -1 no pool, as the
 *   simulator's store unless "room N" says), pq (the PROJECT entry asked for while playing, decision 40: 0..7 a slot, 8
 *   INIT, 9 DEMO; -1 none), eqN (voice N's EQ: its bands running, bit b band b; decision 41), bview (BENCH's view: 0
 *   TABLE, 1 PROFILE, 2 CPU, 3 VOICE), cpu396 (GLO CLOCK's CPU: 1 396 MHz from the next start), pusb (the working
 *   project's slot written or emptied over USB since: decision 48), fscan (the times files.c looked up a slot's parts
 *   in the store since the last fscan check, which starts the count again: once a file read over USB, again after a
 *   save; --serve passes the app only its expects).
 * Commands: "profile NAME" (the render's parts, BENCH's PROFILE, printed), "room N" (the store's sectors free from now
 *   on, for STORE FULL; -1 none counted), "hash NAME", "raw FILE", "demo shipped" (below) */

#include <stdio.h>

static int scene_of(char c)                      /* a scene in a key: '1'..'9', 'a'..'c' (scenes 10..12); -1 */
{
    int k = c >= '1' && c <= '9' ? c - '1' : c >= 'a' && c <= 'c' ? c - 'a' + 9 : -1;
    return k < (int)NSCENES ? k : -1;
}

static int lane_field(const lane_t *l, const lane_run_t *r, const char *f, int *got)
{
    static const char *const F[] = {"len", "first", "div", "dir", "swing", "scale", "root", "trans", "oct", "role",
                                    "follow", "mute", "now", "ofs", "cv", "mod"};
    const int v[] = {l->length, l->first, l->div, l->dir, l->swing, l->scale, l->root, l->transpose, l->octave,
                     l->role, l->follow, l->mute, lane_now(l, r), l->offset, roundi(r->o.cv * 1000.0f),
                     roundi(r->o.mod * 1000.0f)};
    uint32_t i;
    for (i = 0; i < sizeof F / sizeof F[0]; i++)
        if (!strcmp(f, F[i])) {
            *got = v[i];
            return 1;
        }
    if (f[0] == 's' && f[1] >= '0' && f[1] <= '9' && f[2] >= '0' && f[2] <= '9') {
        const step_t *s = &l->step[((f[1] - '0') * 10 + (f[2] - '0')) % LANE_STEPS];
        switch (f[3]) {
        case 'n': *got = s->note; return 1;
        case 'g': *got = s->flags; return 1;
        case 'l': *got = s->len; return 1;
        case 'p': *got = s->prob; return 1;
        case 'm': *got = s->mod; return 1;
        case 'r': *got = s->ratchet; return 1;
        default: return 0;
        }
    }
    return 0;
}

/* mVDDx: voice V's row DD (two digits, patch/matrix.h D_*): n its normal; as / aa / ao slot A's source, amount (in
 * thousandths: 1000 is +1.00), on; bs / ba / bo slot B's */
static int matrix_field(const char *w, int *got)
{
    int v = w[1] - '0', d = (w[2] - '0') * 10 + (w[3] - '0');
    const row_t *r;
    if (v < 0 || v >= (int)MX_VOICES || d < 0 || d >= NDST)
        return 0;
    r = &prj.mx.r[v][d];
    if (w[4] == 'n' && !w[5]) {
        *got = r->n;
        return 1;
    }
    if ((w[4] == 'a' || w[4] == 'b') && w[5] && !w[6]) {
        const cable_t *c = &r->c[w[4] == 'b'];
        *got = w[5] == 's' ? c->src : w[5] == 'a' ? (int)cable_milli(c) : c->on;
        return 1;
    }
    return 0;
}

static int macro_field(const char *w, int *got)
{
    int p = w[1] - '1', sl = w[2] - '1';
    const mslot_t *s;
    if (p < 0 || p >= (int)NMPAGES || sl < 0 || sl >= (int)NMSLOTS || !w[3])
        return 0;
    s = &mc.p[p].s[sl];
    if (!w[4]) {
        switch (w[3]) {
        case 'n': *got = s->n; return 1;
        case 'm': *got = s->mode; return 1;
        case 'p': *got = (int)roundi(s->pos * 1000.0f); return 1;
        default: return 0;
        }
    }
    if (w[3] == 't' && w[4] >= '0' && w[4] < '0' + (int)NMTARGETS && w[5] && !w[6]) {
        const mtarget_t *t = &s->t[w[4] - '0'];
        switch (w[5]) {
        case 'k': *got = t->kind; return 1;
        case 'v': *got = t->voice; return 1;
        case 'i': *got = t->idx; return 1;
        case 's': *got = t->slot; return 1;
        case 'l': *got = (int)roundi(t->lo * 1000.0f); return 1;
        case 'h': *got = (int)roundi(t->hi * 1000.0f); return 1;
        default: return 0;
        }
    }
    return 0;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b;
    (void)c;
    (void)d;
    if (!strcmp(cmd, "demo") && !strcmp(a, "shipped")) {   /* DEMO from proj/demo_data.h and the slots' examples
                                                            * (proj/examples.h) from now on */
        host_shipped_demo = 1;
        slots_scan();
        return 1;
    }
    if (!strcmp(cmd, "room")) {                  /* room N: the store's sectors free from now on (the simulator's
                                                  * store has no pool: -1, any save fits) */
        host_room = atoi(a);
        return 1;
    }
    if (!strcmp(cmd, "hash")) {                  /* the sound's fingerprint since the last: output, voices */
        printf("hash %s: out %08X voices %08X\n", a, (unsigned)host_hash_out, (unsigned)host_hash_v);
        host_hash_out = host_hash_v = 2166136261u;
        return 1;
    }
    if (!strcmp(cmd, "raw")) {                   /* raw FILE: the output (int32 pairs) into FILE; raw stop */
        if (host_raw)
            fclose(host_raw);
        host_raw = strcmp(a, "stop") ? fopen(a, "wb") : 0;
        return 1;
    }
    if (!strcmp(cmd, "profile")) {               /* the render's parts (BENCH's PROFILE): mean us a block, the last second */
        static const char *const P[PF_MX] = {"seq", "wait", "mix", "fx", "out", "mix2", "fxd"};
        uint32_t i, v;
        printf("profile %s:", a);
        for (i = 0; i < PF_MX; i++)
            printf(" %s %u", P[i], (unsigned)pf_us[i]);
        for (v = 0; v < NVOICES; v++)
            printf(" | v%u %u %u %u", (unsigned)v + 1u, (unsigned)pf_us[PF_MX + v], (unsigned)pf_us[PF_VO + v],
                   (unsigned)pf_us[PF_EQ + v]);
        printf(" | delay pass on core 1 %u %% | render %u\n", (unsigned)fxd1_shown, (unsigned)cpu_us);
        return 1;
    }
    return 0;
}

int app_expect(const char *what, int *got)
{
    int n = what[1] - '0';
    if (what[0] == 'm' && n >= 0 && n <= 3 && strlen(what) >= 5u)
        return matrix_field(what, got);
    if (what[0] == 'q' && what[1] >= '1' && what[1] <= '8')
        return macro_field(what, got);
    if (!strncmp(what, "fx", 2) && what[2] >= '0' && what[2] < '0' + FXP_N && !what[3]) {
        *got = (int)roundi(prj.fx[what[2] - '0'] * 1000.0f);
        return 1;
    }
    if (!strncmp(what, "lfp", 3) && what[3]) {  /* lfpN: the LFOs' float N (lfo/lfopar.h LFP_*) x 1000 */
        *got = (int)roundi(prj.lfo.f[atoi(what + 3) % LFP_N] * 1000.0f);
        return 1;
    }
    if (!strncmp(what, "lf", 2) && what[2] && what[3] >= '0' && what[3] <= '3' && !what[4]) {
        uint32_t i = (uint32_t)(what[3] - '0');   /* lfXN: LFO N's division (d), shape (h), sync (s), range (u), phase
                                                   * at the block's start x 1000 (o), its SIN there x 1000 (v) */
        switch (what[2]) {
        case 'd': *got = prj.lfo.div[i]; return 1;
        case 'h': *got = prj.lfo.shape[i]; return 1;
        case 's': *got = prj.lfo.sync[i]; return 1;
        case 'u': *got = prj.lfo.uni[i]; return 1;
        case 'o': *got = (int)roundi((ctx.lfo.l[i].ph0 - fm_floorf(ctx.lfo.l[i].ph0)) * 1000.0f); return 1;
        case 'v': *got = (int)roundi(lfo_wave(&ctx.lfo.l[i], LW_SIN, 0.0f) * 1000.0f); return 1;
        default: return 0;
        }
    }
    if (!strncmp(what, "slot", 4) && what[4] >= '0' && what[4] < '0' + (int)NPROJ && !what[5]) {
        *got = slot_used >> (what[4] - '0') & 1u;
        return 1;
    }
    if (!strncmp(what, "pch", 3) && what[3]) {
        *got = prj.name[atoi(what + 3) % NAME_LEN];
        return 1;
    }
    if (!strncmp(what, "vch", 3) && what[3] >= '0' && what[3] <= '3' && what[4]) {
        *got = prj.vname[what[3] - '0'][atoi(what + 4) % NAME_LEN];
        return 1;
    }
    if (!strncmp(what, "preset", 6) && what[6]) {
        *got = preset((uint32_t)atoi(what + 6) % NPRESETS)->used;
        return 1;
    }
    if (!strcmp(what, "prow") || !strcmp(what, "pslot") || !strcmp(what, "csel") || !strcmp(what, "ploop") ||
        !strcmp(what, "ncables")) {
        uint16_t list[MX_VOICES * NDST * 2];
        *got = !strcmp(what, "prow") ? pt.row : !strcmp(what, "pslot") ? pt.slot : !strcmp(what, "csel") ? pt.csel :
               !strcmp(what, "ploop") ? matrix_loop(&prj.mx, (int)set.voice, pt.row) :
               matrix_list(&prj.mx, list, (int)(sizeof list / sizeof list[0]));
        return 1;
    }
    if (!strncmp(what, "mix", 3) && what[3] >= '0' && what[3] <= '3' && what[4] && !what[5]) {
        int k = what[4] == 'l' ? 0 : what[4] == 'p' ? 1 : what[4] == 's' ? 2 : -1;
        if (k < 0)
            return 0;
        *got = (int)roundi(mix_now[what[3] - '0'][k] * 1000.0f);
        return 1;
    }
    if (what[0] == 'v' && n >= 0 && n < (int)NVOICES && what[2] == 'p') {
        *got = (int)roundi(prj.panel[n].f[atoi(what + 3) % VP_N] * 1000.0f);
        return 1;
    }
    if (what[0] == 'v' && n >= 0 && n < (int)NVOICES && !strcmp(what + 2, "mode")) {
        *got = mode_of(&prj.panel[n]);
        return 1;
    }
    if (what[0] == 'l' && n >= 0 && n < (int)NLANES && what[2])
        return lane_field(&lanes[n], &lrun[n], what + 2, got);
    if (what[0] == 's' && scene_of(what[1]) >= 0 && what[2] == 'l' && what[3] >= '0' && what[3] <= '7' &&
        what[4])                                 /* sKlN...: scene K's lane N (as lN...) */
        return lane_field(&scn[scene_of(what[1])].lane[what[3] - '0'], &lrun[what[3] - '0'], what + 4, got);
    if (!strncmp(what, "lk", 2) && scene_of(what[2]) >= 0) {   /* lkSn, lkSiIf: scene S's locks */
        const slocks_t *lk = &scn[scene_of(what[2])].lk;
        int i = atoi(what + 4);
        const char *f = what + 4;
        if (what[3] == 'n' && !what[4]) {
            *got = lk->n;
            return 1;
        }
        if (what[3] != 'i' || i < 0 || i >= (int)NLOCKS)
            return 0;
        while (*f >= '0' && *f <= '9')
            f++;
        if (f[1])
            return 0;
        *got = f[0] == 'k' ? lk->l[i].kind : f[0] == 'v' ? lk->l[i].voice : f[0] == 'i' ? lk->l[i].idx :
               f[0] == 's' ? lk->l[i].slot : f[0] == 'x' ? (int)roundi(lk->l[i].val * 1000.0f) :
               f[0] == 'o' ? (int)roundi(prj.own[i] * 1000.0f) : -999999;
        return f[0] == 'k' || f[0] == 'v' || f[0] == 'i' || f[0] == 's' || f[0] == 'x' || f[0] == 'o';
    }
    if (!strcmp(what, "sused")) {                /* bit k: scene k has anything in it (decision 46) */
        uint32_t k;
        *got = 0;
        for (k = 0; k < NSCENES; k++)
            *got |= scene_used(&scn[k]) ? 1 << k : 0;
        return 1;
    }
    if (!strncmp(what, "st", 2) && what[2] >= '0' && what[2] <= '7' && !what[3]) {   /* stS: slot S's scenes stored */
        uint32_t k;
        *got = 0;
        for (k = 0; k < NSCENES; k++)
            *got |= plat_store_size(scn_obj((uint32_t)(what[2] - '0'), k)) >= 0 ? 1 << k : 0;
        return 1;
    }
    if (!strncmp(what, "lsc", 3) && what[3] >= '0' && what[3] <= '7' && !what[4]) {
        *got = lsc[what[3] - '0'] + 1;
        return 1;
    }
    if (!strncmp(what, "note", 4) && what[4] >= '0' && what[4] <= '3') {
        *got = now_lane[2 * (what[4] - '0')];
        return 1;
    }
    if (!strncmp(what, "ln", 2) && what[2] >= '0' && what[2] <= '7' && !what[3]) {   /* lnL: lane L's note as its voice
                                                                                   * took it last block (-1: gate down) */
        *got = now_lane[what[2] - '0'];
        return 1;
    }
    if (!strncmp(what, "lv", 2) && what[2] >= '0' && what[2] <= '7' && !what[3]) {   /* lvL: and its CV, mV (gate up
                                                                                   * or down) */
        *got = now_lcv[what[2] - '0'];
        return 1;
    }
    if (!strncmp(what, "eq", 2) && what[2] >= '0' && what[2] <= '3' && !what[3]) {   /* eqN: voice N's EQ bands
                                                                                 * running (bits) */
        *got = veq[what[2] - '0'].on;
        return 1;
    }
    if (!strcmp(what, "fscan")) {                /* (counted again from this check) */
        *got = (int)io_scans;
        io_scans = 0;
        return 1;
    }
    if (!strncmp(what, "ch", 2) && what[2] >= '0' && what[2] <= '3') {
        *got = set.midi_ch[what[2] - '0'];
        return 1;
    }
    {
        static const char *const K[] = {"voice", "lane", "group", "quality", "overdrive", "drift", "wood", "cores",
                                        "playing", "octave", "keyboard", "rec", "gscale", "groot", "clock_src",
                                        "bench_voices", "worst", "dirty", "auto", "auto_have", "vmute", "learn",
                                        "sheet", "ssel", "proj", "psel", "vpon", "vpsel", "vpatch", "udirty",
                                        "dsync", "fxran", "solo", "lfmode", "lfsel", "wrote", "scene", "sq",
                                        "sw", "lock", "lkheld", "pq", "bview", "cpu396", "klit", "kdim",
                                        "room", "lsave", "pusb"};
        const int V[] = {set.voice, set.lane, set.group, set.quality, prj.overdrive, prj.drift, prj.wood,
                         (int)cores_now(), clk.running, set.octave, set.keyboard, kb.rec, prj.gscale, prj.groot,
                         set.clock_src, set.bench_voices, set.worst, set_dirty, bench.on, bench.have, prj.vmute,
                         learn.on ? (learn.page + 1) * 10 + learn.slot + 1 : 0, sheet.slot, sheet.sel,
                         set.proj < NPROJ ? set.proj : -1, pj.sel, vp.on, vp.sel, vp.patch, unit_dirty, prj.dsync,
                         fx_ran, solo, prj.lfo.mode, lfo_sel, saved_mask, scene_play + 1, scene_q + 1, prj.sw,
                         lock.on ? lock.scene + 1 : 0, lks.scene + 1, pjsw.on ? pjsw.sel : -1, bench.view,
                         set.cpu396, (int)lights_lit, (int)lights_dim, store_room(), land_save, proj_usb};
        uint32_t i;
        for (i = 0; i < sizeof K / sizeof K[0]; i++)
            if (!strcmp(what, K[i])) {
                *got = V[i];
                return 1;
            }
    }
    if (!strcmp(what, "usb_port")) {             /* GLO USB's PORT: 0 COMPUTER, 1 HEADPHONES */
        *got = usbp.host;
        return 1;
    }
    if (!strcmp(what, "page")) {
        *got = set.group == GRP_GLO ? set.glo_page : set.group == GRP_SEQ ? set.seq_page :
               set.group == GRP_LANE ? set.lane_page : set.group == GRP_PATCH ? set.patch_page :
               set.group == GRP_HOME ? set.home_page : set.group == GRP_FX ? set.fx_page : voice_page();
        return 1;
    }
    if (!strcmp(what, "bpm")) {
        *got = (int)roundi(clk_bpm_now(&clk) * 10.0f);
        return 1;
    }
    return 0;
}
