/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The patch matrix (matrix.h) */
#include "matrix.h"

static const char *const DNAME[NDST] = {"1V/OCT", "LIN FM", "OVT CV", "MULT CV", "SLP TRIG", "SLP TIME",   /* (9 at most: */
                                        "SLP CYCLE", "CNT GATE", "CNT DECAY", "BAL IN", "BAL CV", "DYN CV",   /* PATCH's   */
                                        "MATH CH1", "MATH CH2", "RND CLOCK", "LEVEL", "PAN", "SEND"};          /* column)   */
static const uint8_t DKIND[NDST] = {DK_CV, DK_AUDIO, DK_CV, DK_CV, DK_GATE, DK_CV, DK_GATE, DK_GATE, DK_CV, DK_AUDIO,
                                    DK_CV, DK_CV, DK_CV, DK_CV, DK_GATE, DK_MIX, DK_MIX, DK_MIX};
static const uint8_t DNORMAL[NDST] = {1, 0, 0, 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 1, 1, 0, 0, 0};
static const char *const VO_NAME[NVO] = {"TRI", "SQR", "SLP", "EOC", "CON", "EON", "DYN", "RND", "MTH"};
static const char *const LO_NAME[NLO] = {"CV", "GT", "MOD", "WRP"};
static const char *const MO_NAME[NMO] = {"NT", "VEL", "MW", "AT"};

const char *dst_name(int d) { return DNAME[(unsigned)d < NDST ? d : 0]; }
int dst_kind(int d) { return DKIND[(unsigned)d < NDST ? d : 0]; }
int dst_normal(int d) { return DNORMAL[(unsigned)d < NDST ? d : 0]; }

static void cat(char *t, const char *s)
{
    while (*t)
        t++;
    while (*s)
        *t++ = *s++;
    *t = 0;
}

static const uint8_t *lfo_shapes;               /* (src_lfo_shapes) */

void src_name(uint32_t src, char *t)
{
    char p[4] = {0, 0, 0, 0};
    t[0] = 0;
    if (src == SRC_NONE || src >= NSRC) {
        cat(t, "NONE");
    } else if (src < SRC_L(0, 0)) {
        uint32_t i = src - SRC_V(0, 0);
        p[0] = (char)('1' + i / NVO);
        p[1] = '.';
        cat(t, p);
        cat(t, VO_NAME[i % NVO]);
    } else if (src < SRC_CLK) {
        uint32_t i = src - SRC_L(0, 0), l = i / NLO;
        p[0] = (char)('1' + l / 2u);
        p[1] = (l & 1u) ? 'B' : 'A';
        p[2] = '.';
        cat(t, p);
        cat(t, LO_NAME[i % NLO]);
    } else if (src == SRC_CLK) {
        cat(t, "CLK");
    } else if (src < SRC_OFS) {
        uint32_t i = src - SRC_M(0, 0);
        p[0] = 'M';
        p[1] = (char)('1' + i / NMO);
        p[2] = '.';
        cat(t, p);
        cat(t, MO_NAME[i % NMO]);
    } else if (src == SRC_OFS) {
        cat(t, "OFS");
    } else {                                    /* an LFO: "LF1.SIN", "LF1.SQR", "LF1.TRI" (its assignable wave) */
        static const char *const SH[4] = {"RMP", "SAW", "TRI", "TRP"};
        uint32_t i = src - SRC_LFO(0, 0), l = i / NLFO_W, w = i % NLFO_W;
        p[0] = 'L';
        p[1] = 'F';
        p[2] = (char)('1' + l);
        cat(t, p);
        cat(t, ".");
        cat(t, w == 0u ? "SIN" : w == 1u ? "SQR" : lfo_shapes && lfo_shapes[l] < 4u ? SH[lfo_shapes[l]] : "ASG");
    }
}

int src_lfo(uint32_t src)
{
    return src >= SRC_LFO(0, 0) && src < NSRC ? (int)((src - SRC_LFO(0, 0)) / NLFO_W) : -1;
}
void src_lfo_shapes(const uint8_t *shapes) { lfo_shapes = shapes; }

int src_voice(uint32_t src)
{
    return src >= SRC_V(0, 0) && src < SRC_L(0, 0) ? (int)((src - SRC_V(0, 0)) / NVO) : -1;
}
int src_lane(uint32_t src)
{
    return src >= SRC_L(0, 0) && src < SRC_CLK ? (int)((src - SRC_L(0, 0)) / NLO) : -1;
}
int src_is_audio(uint32_t src)
{
    uint32_t o;
    if (src_voice(src) < 0)
        return 0;
    o = (src - SRC_V(0, 0)) % NVO;
    return o == VO_TRI || o == VO_SQR || o == VO_SLP || o == VO_DYN;
}

static int group_of(uint32_t src)               /* a voice's outputs 0..3, a voice's lanes 4..7, clock and offset 8, MIDI 9,
                                                 * the LFOs 10 */
{
    if (src == SRC_NONE)
        return -1;
    if (src_lfo(src) >= 0)
        return 10;
    if (src_voice(src) >= 0)
        return src_voice(src);
    if (src_lane(src) >= 0)
        return 4 + src_lane(src) / 2;
    if (src == SRC_CLK || src == SRC_OFS)
        return 8;
    return 9;
}

/* the picker's two orders: as numbered; and the audio sources first */
static uint8_t order[2][NSRC];
static uint8_t order_made;
static void make_orders(void)
{
    uint32_t s, k = 0;
    for (s = 0; s < NSRC; s++)
        order[0][s] = (uint8_t)s;
    order[1][k++] = SRC_NONE;
    for (s = 1; s < NSRC; s++)
        if (src_is_audio(s))
            order[1][k++] = (uint8_t)s;
    for (s = 1; s < NSRC; s++)
        if (!src_is_audio(s))
            order[1][k++] = (uint8_t)s;
    order_made = 1;
}

static int pos_of(const uint8_t *o, uint32_t src)
{
    int i;
    for (i = 0; i < (int)NSRC; i++)
        if (o[i] == src)
            return i;
    return 0;
}

uint32_t src_pick(uint32_t src, int e, int audio_row)
{
    const uint8_t *o;
    int p;
    if (!order_made)
        make_orders();
    o = order[audio_row ? 1 : 0];
    p = pos_of(o, src) + e;
    p = p < 0 ? 0 : p >= (int)NSRC ? (int)NSRC - 1 : p;
    return o[p];
}

uint32_t src_group_jump(uint32_t src, int e, int audio_row)
{
    const uint8_t *o;
    int p, g;
    if (!order_made)
        make_orders();
    o = order[audio_row ? 1 : 0];
    p = pos_of(o, src);
    for (; e > 0; e--) {                        /* on to the next group's first */
        g = group_of(o[p]);
        while (p < (int)NSRC - 1 && group_of(o[p]) == g)
            p++;
    }
    for (; e < 0; e++) {                        /* back to this group's first, or the one before's */
        if (p > 0 && group_of(o[p - 1]) == group_of(o[p]))
            while (p > 0 && group_of(o[p - 1]) == group_of(o[p]))
                p--;
        else if (p > 0) {
            p--;
            while (p > 0 && group_of(o[p - 1]) == group_of(o[p]))
                p--;
        }
    }
    return o[p];
}

void matrix_init(matrix_t *m)
{
    uint8_t *b = (uint8_t *)m;
    uint32_t i, v, d;
    for (i = 0; i < sizeof *m; i++)
        b[i] = 0;
    for (v = 0; v < MX_VOICES; v++)
        for (d = 0; d < NDST; d++)
            m->r[v][d].n = (uint8_t)DNORMAL[d];
}

/* the stored format: a cable 3 bytes, a row 7, on every compiler (the device's too) */
typedef char cable_size_check[sizeof(cable_t) == 3u && sizeof(row_t) == 7u ? 1 : -1];

int32_t cable_milli(const cable_t *c) { return (int32_t)c->amt * 10 + (int32_t)c->fine; }

void cable_set_milli(cable_t *c, int32_t m)
{
    m = m < -1000 ? -1000 : m > 1000 ? 1000 : m;
    c->amt = (int8_t)(m / 10);                  /* (both toward 0: fine has amt's sign) */
    c->fine = (int8_t)(m % 10);
}

float cable_gain(const cable_t *c) { return (float)cable_milli(c) * 0.001f; }

int cable_ok(const cable_t *c)
{
    int32_t m = cable_milli(c);
    return c->src < NSRC && c->amt >= -100 && c->amt <= 100 && c->fine >= -9 && c->fine <= 9 && m >= -1000 && m <= 1000;
}

static int32_t floor10(int32_t m) { return m >= 0 ? m / 10 * 10 : -((-m + 9) / 10 * 10); }

int32_t amt_step(int32_t m, int32_t d)
{
    for (; d > 0 && m < 1000; d--)              /* up: fine from -0.100 to +0.099, else to the next hundredth */
        m = m < -AMT_FINE || m >= AMT_FINE ? floor10(m) + 10 : m + 1;
    for (; d < 0 && m > -1000; d++)             /* down: the mirror */
        m = m > AMT_FINE || m <= -AMT_FINE ? -floor10(-m) - 10 : m - 1;
    return m < -1000 ? -1000 : m > 1000 ? 1000 : m;
}

int matrix_ok(const matrix_t *m)
{
    uint32_t v, d, s;
    for (v = 0; v < MX_VOICES; v++)
        for (d = 0; d < NDST; d++) {
            if (m->r[v][d].n > 1u)
                return 0;
            for (s = 0; s < 2u; s++) {
                const cable_t *c = &m->r[v][d].c[s];
                if (!cable_ok(c))
                    return 0;
            }
        }
    return 1;
}

void matrix_set_src(matrix_t *m, int v, int d, int slot, uint32_t src)
{
    row_t *r = &m->r[v][d];
    cable_t *c = &r->c[slot & 1];
    if (c->src == SRC_NONE && src != SRC_NONE) {
        cable_set_milli(c, 1000);
        c->on = 1;
        if (slot == 0 && d != D_VOCT && DNORMAL[d])
            r->n = 0;                           /* a switching jack: the cable replaces the normal */
    }
    c->src = (uint8_t)src;
}

int matrix_loop(const matrix_t *m, int v, int d)
{
    uint8_t reach[MX_VOICES][MX_VOICES];
    uint32_t a, b, k, dd, s;
    if (DKIND[(unsigned)d < NDST ? d : 0] == DK_MIX)
        return 0;                                /* the mix's rows don't feed the voice */
    for (a = 0; a < MX_VOICES; a++)              /* a reaches b: a cable on in b's (voice's) rows from a's output */
        for (b = 0; b < MX_VOICES; b++) {
            reach[a][b] = 0;
            for (dd = 0; dd < NDST; dd++)
                for (s = 0; s < 2u && DKIND[dd] != DK_MIX; s++) {
                    const cable_t *c = &m->r[b][dd].c[s];
                    if (c->on && src_voice(c->src) == (int)a)
                        reach[a][b] = 1;
                }
        }
    for (k = 0; k < MX_VOICES; k++)
        for (a = 0; a < MX_VOICES; a++)
            for (b = 0; b < MX_VOICES; b++)
                if (reach[a][k] && reach[k][b])
                    reach[a][b] = 1;
    for (s = 0; s < 2u; s++) {                  /* this row's cables from voice u: a loop if v reaches u (or u is v) */
        const cable_t *c = &m->r[v][d].c[s];
        int u = c->on ? src_voice(c->src) : -1;
        if (u >= 0 && (u == v || reach[v][u]))
            return 1;
    }
    return 0;
}

int matrix_row_on(const matrix_t *m, int v, int d)
{
    const row_t *r = &m->r[v][d];
    return (r->c[0].on && r->c[0].src != SRC_NONE) || (r->c[1].on && r->c[1].src != SRC_NONE);
}

int matrix_list(const matrix_t *m, uint16_t *out, int max)
{
    int n = 0;
    uint32_t v, d, s;
    for (v = 0; v < MX_VOICES; v++)
        for (d = 0; d < NDST; d++)
            for (s = 0; s < 2u; s++)
                if (m->r[v][d].c[s].src != SRC_NONE && n < max)
                    out[n++] = (uint16_t)(v << 8 | d << 1 | s);
    return n;
}
