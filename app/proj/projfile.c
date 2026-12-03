/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A project slot or a voice preset as a file (projfile.h, DESIGN.md decision 48) */
#include "projfile.h"

static void put16(uint8_t *b, uint32_t v)
{
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *b, uint32_t v)
{
    put16(b, v);
    put16(b + 2, v >> 16);
}
static uint32_t get16(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8; }
static uint32_t get32(const uint8_t *b) { return get16(b) | get16(b + 2) << 16; }

uint32_t pf_crc(uint32_t c, const void *d, uint32_t n)
{
    const uint8_t *b = (const uint8_t *)d;
    uint32_t k;
    c = ~c;
    while (n--)
        for (c ^= *b++, k = 0; k < 8u; k++)
            c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    return ~c;
}

uint32_t pf_part_max(uint32_t id) { return id == 0u ? PROJ_LOAD_MAX : id < PF_NPART ? (uint32_t)sizeof(scene_t) : 0u; }

static void head(uint8_t *h, uint32_t magic, uint32_t count)
{
    put32(h, magic);
    put16(h + 4, PF_VERSION);
    put16(h + 6, count);
    put32(h + 8, 0);
    put32(h + 12, pf_crc(0, h, 12));
}

static void rec(uint8_t *r, uint32_t id, uint32_t len, uint32_t crc)
{
    put16(r, id);
    put16(r + 2, len);
    put32(r + 4, crc);
}

uint32_t pf_size(const uint32_t *len)
{
    uint32_t id, n = PF_HEAD + PF_TAIL;
    if (!len[0])
        return 0;
    for (id = 0; id < PF_NPART; id++)
        if (len[id])
            n += PF_REC + len[id];
    return n;
}

/* the bytes of a piece of the file (src, n of them, at the file's position at) that fall in [off, end) */
static void give(const uint8_t *src, uint32_t at, uint32_t n, uint32_t off, uint32_t end, uint8_t *dst)
{
    uint32_t p = at > off ? at : off, e = at + n < end ? at + n : end;
    for (; p < e; p++)
        dst[p - off] = src[p - at];
}

static int load(const pf_src_t *s, uint32_t id)
{
    return s->load(s->ctx, id, s->buf, PF_PART_MAX) == (int)s->len[id] ? 0 : -1;
}

int pf_read(const pf_src_t *s, uint32_t off, uint8_t *dst, uint32_t n)
{
    uint8_t h[PF_HEAD], r[PF_REC], t[PF_TAIL];
    uint32_t size = pf_size(s->len), end, at, id, count = 0, c;
    if (off >= size)
        return 0;
    end = n < size - off ? off + n : size;
    for (id = 0; id < PF_NPART; id++)
        count += s->len[id] ? 1u : 0u;
    head(h, PF_MAGIC_PROJ, count);
    give(h, 0, PF_HEAD, off, end, dst);
    at = PF_HEAD;
    for (id = 0; id < PF_NPART && at < end; id++) {
        uint32_t len = s->len[id];
        if (!len)
            continue;
        if (at + PF_REC + len > off) {          /* (this record in the bytes asked for) */
            if (load(s, id))
                return -1;
            if (at + PF_REC > off) {
                rec(r, id, len, pf_crc(0, s->buf, len));
                give(r, at, PF_REC, off, end, dst);
            }
            give(s->buf, at + PF_REC, len, off, end, dst);
        }
        at += PF_REC + len;
    }
    if (end > size - PF_TAIL) {                 /* the tail: every part again */
        c = pf_crc(0, h, PF_HEAD);
        for (id = 0; id < PF_NPART; id++) {
            uint32_t len = s->len[id];
            if (!len)
                continue;
            if (load(s, id))
                return -1;
            rec(r, id, len, pf_crc(0, s->buf, len));
            c = pf_crc(pf_crc(c, r, PF_REC), s->buf, len);
        }
        put32(t, c);
        give(t, size - PF_TAIL, PF_TAIL, off, end, dst);
    }
    return (int)(end - off);
}

int pf_check(const uint8_t *f, uint32_t size, uint32_t magic, pf_parts_t *out)
{
    uint32_t i, count, at, last, seen = 0, npart = magic == PF_MAGIC_PROJ ? PF_NPART : 1u, version;
    for (i = 0; i < PF_NPART; i++) {
        out->p[i] = 0;
        out->len[i] = 0;
    }
    if (!f || size < 4u || get32(f) != magic)
        return PF_KIND;
    if (size < PF_HEAD + PF_TAIL || pf_crc(0, f, 12) != get32(f + 12))
        return PF_DAMAGED;
    version = get16(f + 4);
    if (version > PF_VERSION)
        return PF_NEWER;
    count = get16(f + 6);
    last = size - PF_TAIL;
    if (!version || !count || count > npart || pf_crc(0, f, last) != get32(f + last))
        return PF_DAMAGED;
    for (at = PF_HEAD, i = 0; i < count; i++) {
        uint32_t id, len, max;
        if (last - at < PF_REC)
            return PF_DAMAGED;
        id = get16(f + at), len = get16(f + at + 2);
        max = magic == PF_MAGIC_PROJ ? pf_part_max(id) : PF_PRESET_LEN;
        if (id >= npart || (seen >> id & 1u) || !len || len > max || len > last - at - PF_REC ||
            pf_crc(0, f + at + PF_REC, len) != get32(f + at + 4))
            return PF_DAMAGED;
        seen |= 1u << id;
        out->p[id] = f + at + PF_REC;
        out->len[id] = len;
        at += PF_REC + len;
    }
    if (at != last || !out->p[0] || (magic == PF_MAGIC_PRESET && out->len[0] != PF_PRESET_LEN))
        return PF_DAMAGED;
    return PF_OK;
}

void pf_preset_make(const vpreset_t *p, uint8_t *out)
{
    const uint8_t *b = (const uint8_t *)p;
    uint32_t i;
    head(out, PF_MAGIC_PRESET, 1);
    put32(out + PF_HEAD + PF_REC, PRESETS_MAGIC);
    for (i = 0; i < sizeof *p; i++)
        out[PF_HEAD + PF_REC + 4u + i] = b[i];
    rec(out + PF_HEAD, 0, PF_PRESET_LEN, pf_crc(0, out + PF_HEAD + PF_REC, PF_PRESET_LEN));
    put32(out + PF_PRESET_SIZE - PF_TAIL, pf_crc(0, out, PF_PRESET_SIZE - PF_TAIL));
}

int pf_preset_take(const uint8_t *f, uint32_t size, vpreset_t *out)
{
    pf_parts_t pp;
    uint8_t *b = (uint8_t *)out;
    uint32_t i;
    int r = pf_check(f, size, PF_MAGIC_PRESET, &pp);
    if (r != PF_OK)
        return r;
    if (get32(pp.p[0]) != PRESETS_MAGIC)
        return PF_NEWER;                        /* (a format of a later firmware: this one has written no other) */
    for (i = 0; i < sizeof *out; i++)
        b[i] = pp.p[0][4u + i];
    return out->used == 1u && preset_ok1(out) ? PF_OK : PF_DAMAGED;
}
