/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A project slot or a voice preset as a file (app/proj/projfile.c; DESIGN.md decision 48): a project's file from its
 * parts, its size and its bytes at every offset the same however they are asked for, against a serialisation made
 * here; its parts back from it, the same bytes; each kind of damage refused (the head's, a record's and the tail's
 * CRC, an id twice or out of range, no project, an empty or too long part, a count that does not match, bytes after
 * the records, a newer version, another kind of file); a part that changed meanwhile; an empty slot; the preset's file
 * both ways (its B lane's ROLE and FOLLOW A too, decision 53), an unused or damaged preset refused; preset_ok1. Built by
 * test/run.sh */
#include "test.h"
#include "projfile.h"

static proj_t p;
static scene_t sc[NSCENES];
static uint8_t old_proj[PROJ_LOAD_MAX];          /* a project part of an older format's length */
static const uint8_t *part[PF_NPART];
static uint32_t plen[PF_NPART];
static int changed;                              /* the load gives a part one byte shorter */
static int loads;
static uint8_t buf[PF_PART_MAX];
static uint8_t whole[PF_PROJ_MAX], got[PF_PROJ_MAX], f[PF_PROJ_MAX + 64];

static int load(void *ctx, uint32_t id, uint8_t *dst, uint32_t max)
{
    (void)ctx;
    loads++;
    if (id >= PF_NPART || !part[id] || plen[id] > max)
        return -1;
    memcpy(dst, part[id], plen[id]);
    return (int)plen[id] - (changed ? 1 : 0);
}

static void w16(uint8_t *b, uint32_t v)
{
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)(v >> 8);
}
static void w32(uint8_t *b, uint32_t v)
{
    w16(b, v);
    w16(b + 2, v >> 16);
}
static uint32_t r32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

/* a file made here: the head (count as given, version), the records (ids, lengths, bytes; their CRCs right), the
 * tail; its size */
static uint32_t build(uint8_t *o, uint32_t magic, uint32_t version, uint32_t count, const uint32_t *ids,
                      const uint32_t *lens, const uint8_t *const *data, uint32_t nrec)
{
    uint32_t at = PF_HEAD, i;
    w32(o, magic);
    w16(o + 4, version);
    w16(o + 6, count);
    w32(o + 8, 0);
    w32(o + 12, proj_crc(o, 12));
    for (i = 0; i < nrec; i++) {
        w16(o + at, ids[i]);
        w16(o + at + 2, lens[i]);
        w32(o + at + 4, proj_crc(data[i], lens[i]));
        memcpy(o + at + PF_REC, data[i], lens[i]);
        at += PF_REC + lens[i];
    }
    w32(o + at, proj_crc(o, at));
    return at + PF_TAIL;
}

static uint32_t serialise(uint8_t *o)            /* the source's parts as the format says, made here */
{
    uint32_t ids[PF_NPART], lens[PF_NPART], n = 0, id;
    const uint8_t *data[PF_NPART];
    for (id = 0; id < PF_NPART; id++)
        if (part[id]) {
            ids[n] = id;
            lens[n] = plen[id];
            data[n++] = part[id];
        }
    return build(o, PF_MAGIC_PROJ, PF_VERSION, n, ids, lens, data, n);
}

static void source(pf_src_t *s)
{
    uint32_t id;
    for (id = 0; id < PF_NPART; id++)
        s->len[id] = part[id] ? plen[id] : 0u;
    s->load = load;
    s->ctx = 0;
    s->buf = buf;
}

static int proj_check_bytes(const uint8_t *o, uint32_t size)
{
    pf_parts_t pp;
    return pf_check(o, size, PF_MAGIC_PROJ, &pp);
}

int main(void)
{
    pf_src_t s;
    pf_parts_t pp;
    uint32_t size, n, off, id, i, ids[4], lens[4];
    const uint8_t *data[4];
    vpreset_t pr, back;
    uint8_t pf[PF_PRESET_SIZE + 8];
    char t[NAME_LEN + 1];
    int ok, r;

    CHECK(PF_PROJ_MAX <= 0xB000u, "a project's file (%u B) fits the staging area (45,056 B)", (unsigned)PF_PROJ_MAX);
    CHECK(PF_PRESET_SIZE == 16u + 8u + 4u + 236u + 4u, "a preset's file: %u B", (unsigned)PF_PRESET_SIZE);
    CHECK(pf_crc(pf_crc(0, "1234", 4), "56789", 5) == 0xCBF43926u && proj_crc("123456789", 9) == 0xCBF43926u,
          "the CRC-32 is zlib's, chained");

    /* a project: its object and scenes 1, 4 and 12 (the others empty: no record) */
    proj_init(&p, &sc[0]);
    name_set(p.name, "MYSONG");
    for (i = 1; i < NSCENES; i++)
        scene_init(&sc[i]);
    sc[3].lane[2].step[5].flags |= STEP_GATE;
    sc[11].lane[7].length = 9;
    part[0] = (const uint8_t *)&p, plen[0] = sizeof p;
    part[1] = (const uint8_t *)&sc[0], plen[1] = sizeof sc[0];
    part[4] = (const uint8_t *)&sc[3], plen[4] = sizeof sc[3];
    part[12] = (const uint8_t *)&sc[11], plen[12] = sizeof sc[11];
    source(&s);
    size = pf_size(s.len);
    CHECK(size == PF_HEAD + PF_REC + sizeof p + 3u * (PF_REC + sizeof(scene_t)) + PF_TAIL, "its size: %u", (unsigned)size);
    n = serialise(whole);
    CHECK(n == size, "made here: %u B", (unsigned)n);

    /* its bytes: all at once, then a byte at a time at every offset, then in companion-sized reads and odd sizes */
    memset(got, 0xA5, sizeof got);
    r = pf_read(&s, 0, got, PF_PROJ_MAX);
    CHECK(r == (int)size && !memcmp(got, whole, size), "read whole: the format's bytes (%d)", r);
    ok = 1;
    for (off = 0; off < size; off++) {
        uint8_t b = 0;
        ok &= pf_read(&s, off, &b, 1) == 1 && b == whole[off];
    }
    CHECK(ok, "a byte at a time at every offset");
    for (n = 1; n <= 600u; n += n < 16u ? 1u : 61u) {
        memset(got, 0, sizeof got);
        ok = 1;
        for (off = 0; off < size; off += n) {
            r = pf_read(&s, off, got + off, n);
            ok &= r == (int)(size - off < n ? size - off : n);
        }
        CHECK(ok && !memcmp(got, whole, size), "read %u bytes at a time", (unsigned)n);
    }
    CHECK(pf_read(&s, size, got, 10) == 0 && pf_read(&s, size + 5u, got, 10) == 0, "nothing past its end");
    loads = 0;
    pf_read(&s, 0, got, 256);
    CHECK(loads == 1, "the first 256 bytes load the project only (%d)", loads);
    loads = 0;
    pf_read(&s, 100, got, 1);
    CHECK(loads == 1, "a byte inside a part: that part (%d)", loads);
    memcpy(t, whole + PF_NAME_AT, NAME_LEN);
    t[6] = 0;
    CHECK(!strcmp(t, "MYSONG"), "the project's name at %u: '%s'", (unsigned)PF_NAME_AT, t);

    /* its parts back */
    r = pf_check(whole, size, PF_MAGIC_PROJ, &pp);
    CHECK(r == PF_OK, "the file checks (%d)", r);
    ok = 1;
    for (id = 0; id < PF_NPART; id++)
        ok &= part[id] ? pp.len[id] == plen[id] && pp.p[id] && !memcmp(pp.p[id], part[id], plen[id]) :
                         !pp.p[id] && !pp.len[id];
    CHECK(ok, "its parts: the same bytes, none for the empty scenes");

    /* a part that changed meanwhile; an empty slot */
    changed = 1;
    CHECK(pf_read(&s, 0, got, 100) == -1 && pf_read(&s, size - 2u, got, 2) == -1, "a part changed meanwhile: -1");
    changed = 0;
    {
        uint32_t none[PF_NPART] = {0};
        none[3] = 100;                           /* (a scene without its project: no file) */
        CHECK(pf_size(none) == 0, "no project: no file");
    }

    /* an older project's longest part, and a scene the most a scene may be */
    memset(old_proj, 0x11, sizeof old_proj);
    memcpy(old_proj, &p, 16);
    part[0] = old_proj, plen[0] = PROJ_LOAD_MAX;
    source(&s);
    size = serialise(whole);
    CHECK(pf_read(&s, 0, got, PF_PROJ_MAX) == (int)size && !memcmp(got, whole, size) &&
          pf_check(whole, size, PF_MAGIC_PROJ, &pp) == PF_OK && pp.len[0] == PROJ_LOAD_MAX,
          "a project part of PROJ_LOAD_MAX bytes");
    part[0] = (const uint8_t *)&p, plen[0] = sizeof p;
    size = serialise(whole);

    /* damage */
    CHECK(pf_check(whole, size, PF_MAGIC_PRESET, &pp) == PF_KIND, "a project is not a preset");
    CHECK(pf_check(whole, 0, PF_MAGIC_PROJ, &pp) == PF_KIND && pf_check(whole, 3, PF_MAGIC_PROJ, &pp) == PF_KIND,
          "an empty file: not a project");
    CHECK(pf_check(whole, 10, PF_MAGIC_PROJ, &pp) == PF_DAMAGED, "a head cut short: damaged");
    memcpy(f, whole, size);
    f[9] ^= 1;
    CHECK(proj_check_bytes(f, size) == PF_DAMAGED, "the head's CRC");
    memcpy(f, whole, size);
    f[PF_HEAD + PF_REC + 40] ^= 0x10;
    w32(f + size - 4, proj_crc(f, size - 4));
    CHECK(proj_check_bytes(f, size) == PF_DAMAGED, "a record's CRC (the tail's right)");
    memcpy(f, whole, size);
    f[size - 1] ^= 0x80;
    CHECK(proj_check_bytes(f, size) == PF_DAMAGED, "the tail's CRC");
    CHECK(proj_check_bytes(whole, size - 1) == PF_DAMAGED && proj_check_bytes(whole, size - 300) == PF_DAMAGED,
          "cut short");
    memcpy(f, whole, size);
    memset(f + size, 0, 8);
    w32(f + size + 4, proj_crc(f, size + 4));
    CHECK(proj_check_bytes(f, size + 8) == PF_DAMAGED, "bytes after the records");

    ids[0] = 0, lens[0] = sizeof p, data[0] = (const uint8_t *)&p;
    ids[1] = 1, lens[1] = sizeof(scene_t), data[1] = (const uint8_t *)&sc[0];
    ids[2] = 1, lens[2] = sizeof(scene_t), data[2] = (const uint8_t *)&sc[3];
    n = build(f, PF_MAGIC_PROJ, 1, 3, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "an id twice");
    ids[2] = PF_NPART;
    n = build(f, PF_MAGIC_PROJ, 1, 3, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "an id out of range");
    ids[2] = 2;
    n = build(f, PF_MAGIC_PROJ, 1, 3, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_OK, "(those three, ids 0, 1, 2: sound)");
    n = build(f, PF_MAGIC_PROJ, 1, 2, ids + 1, lens + 1, data + 1, 2);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "no project");
    n = build(f, PF_MAGIC_PROJ, 1, 4, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "a count above the records");
    n = build(f, PF_MAGIC_PROJ, 1, 2, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "a count below them");
    n = build(f, PF_MAGIC_PROJ, 1, 0, ids, lens, data, 0);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "no records");
    lens[1] = 0;
    n = build(f, PF_MAGIC_PROJ, 1, 3, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "an empty part");
    lens[1] = sizeof(scene_t) + 1u;
    data[1] = old_proj;
    n = build(f, PF_MAGIC_PROJ, 1, 3, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "a scene longer than a scene");
    lens[1] = sizeof(scene_t), data[1] = (const uint8_t *)&sc[0];
    n = build(f, PF_MAGIC_PROJ, 2, 3, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_NEWER, "version 2: newer");
    n = build(f, PF_MAGIC_PROJ, 0, 3, ids, lens, data, 3);
    CHECK(proj_check_bytes(f, n) == PF_DAMAGED, "version 0: damaged");

    /* a preset */
    preset_take(&pr, &p, 2);
    name_set(pr.name, "BASS PLUCK");
    pr.brole = 1u + ROLE_OSC;                    /* (its B lane in OSC, FOLLOW A off: decision 53) */
    pr.bfollow = 0;
    CHECK(pr.used == 1u && preset_ok1(&pr), "a preset taken from voice 3");
    memset(pf, 0, sizeof pf);
    pf_preset_make(&pr, pf);
    CHECK(r32(pf) == PF_MAGIC_PRESET && r32(pf + PF_HEAD + PF_REC) == PRESETS_MAGIC && !memcmp(pf + PF_NAME_AT, "BASS PLUCK", 10),
          "its file: CSTV, VP04, its name at %u", (unsigned)PF_NAME_AT);
    memset(&back, 0x5A, sizeof back);
    r = pf_preset_take(pf, PF_PRESET_SIZE, &back);
    CHECK(r == PF_OK && !memcmp(&back, &pr, sizeof pr), "and back, the same bytes (%d)", r);
    CHECK(back.brole == 1u + ROLE_OSC && back.bfollow == 0, "its B lane's ROLE and FOLLOW A with it");
    CHECK(pf_check(pf, PF_PRESET_SIZE, PF_MAGIC_PRESET, &pp) == PF_OK && pp.len[0] == PF_PRESET_LEN, "it checks");
    CHECK(pf_preset_take(whole, size, &back) == PF_KIND, "a project is not a preset");
    CHECK(pf_preset_take(pf, PF_PRESET_SIZE - 1u, &back) == PF_DAMAGED, "cut short");
    memcpy(f, pf, PF_PRESET_SIZE);
    f[100] ^= 4;
    CHECK(pf_preset_take(f, PF_PRESET_SIZE, &back) == PF_DAMAGED, "a byte changed");
    {
        vpreset_t q = pr;
        uint8_t raw[PF_PRESET_LEN];
        ids[0] = 0, lens[0] = PF_PRESET_LEN, data[0] = raw;
        w32(raw, PRESETS_MAGIC + 1u);
        memcpy(raw + 4, &q, sizeof q);
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_NEWER, "a later preset format: newer");
        w32(raw, PRESETS_MAGIC);
        q.used = 0;
        memcpy(raw + 4, &q, sizeof q);
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_DAMAGED, "an unused preset: refused");
        q.used = 1;
        q.from = MX_VOICES;
        memcpy(raw + 4, &q, sizeof q);
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_DAMAGED, "one that makes no sense (from voice 5): refused");
        q.from = 1;
        memcpy(raw + 4, &q, sizeof q);
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_OK && back.from == 1u, "(from voice 2: taken)");
        q.brole = ROLE_N + 1u;
        memcpy(raw + 4, &q, sizeof q);
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_DAMAGED, "a B lane role out of range: refused");
        q.brole = 0;
        q.bfollow = 0;
        memcpy(raw + 4, &q, sizeof q);
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_OK && back.brole == 0, "none (saved before decision 53): taken");
        lens[0] = PF_PRESET_LEN - 4u;
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_DAMAGED, "a record shorter than a preset");
        lens[0] = PF_PRESET_LEN;
        ids[0] = 1;
        n = build(f, PF_MAGIC_PRESET, 1, 1, ids, lens, data, 1);
        CHECK(pf_preset_take(f, n, &back) == PF_DAMAGED, "a preset's record not id 0");
    }

    /* preset_ok1 */
    preset_clear(&back);
    CHECK(preset_ok1(&back) && !back.used && name_blank(back.name), "a cleared preset: unused, blank, sound");
    back = pr;
    back.used = 2;
    CHECK(!preset_ok1(&back), "used 2: no");
    back = pr;
    back.name[0] = 'a';
    CHECK(!preset_ok1(&back), "a name out of the set: no");
    back = pr;
    back.f[3] = NAN;
    CHECK(!preset_ok1(&back), "a value not a number: no");
    back = pr;
    back.eq_g[1] = 31;
    CHECK(!preset_ok1(&back), "an EQ gain past 15 dB: no");
    return done("projfile_test");
}
