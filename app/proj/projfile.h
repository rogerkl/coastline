/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* A project slot or a voice preset as a file (DESIGN.md decision 48): what the USB companion's reads give and its
 * writes take (app/files.c), what the PROJECTS page downloads and uploads. Little-endian, after fm1-base's backup file:
 *   head     "CSTP" (a project) or "CSTV" (a preset), u16 version (1), u16 records, u32 flags (0), u32 CRC-32 of the
 *            12 bytes before it
 *   records  u16 id, u16 length, u32 CRC-32 of the bytes, the bytes. A project: id 0 its project object, 1 + k its
 *            scene k's (a scene with nothing in it has none), in that order. A preset: id 0, u32 its format
 *            (PRESETS_MAGIC) and its vpreset_t
 *   tail     u32 CRC-32 of everything before it
 * The objects are as stored: an older format among them (a slot not saved since) is upgraded as it loads, as from the
 * flash. Pure: a project's parts come from a callback, a file to check is bytes in place. */
#pragma once
#include <stdint.h>
#include "project.h"

#define PF_MAGIC_PROJ 0x50545343u               /* "CSTP" */
#define PF_MAGIC_PRESET 0x56545343u             /* "CSTV" */
#define PF_VERSION 1u
#define PF_HEAD 16u
#define PF_REC 8u
#define PF_TAIL 4u
#define PF_NPART (1u + NSCENES)                 /* a project's parts: the project, its scenes */
#define PF_NAME_AT (PF_HEAD + PF_REC + 4u)      /* a file's name (NAME_LEN): the project's, after its magic; the
                                                 * preset's, after its format */
#define PF_PART_MAX PROJ_LOAD_MAX               /* the longest part (a project of an older format) */
#define PF_PROJ_MAX (PF_HEAD + PF_NPART * PF_REC + PROJ_LOAD_MAX + NSCENES * (uint32_t)sizeof(scene_t) + PF_TAIL)
#define PF_PRESET_LEN (4u + (uint32_t)sizeof(vpreset_t))
#define PF_PRESET_SIZE (PF_HEAD + PF_REC + PF_PRESET_LEN + PF_TAIL)

enum { PF_OK, PF_KIND, PF_NEWER, PF_DAMAGED };  /* a check: sound; not this kind; a newer format; damaged */

uint32_t pf_crc(uint32_t c, const void *d, uint32_t n);   /* zlib's crc32(c, d, n): c 0 to start, or the one before */
uint32_t pf_part_max(uint32_t id);              /* the longest part id of a project may be */

/* A project's file made from its parts: their lengths (len[id], 0 none; part 0 the project), each part's bytes from
 * load (into buf, its length; <0 none). buf (PF_PART_MAX) is the caller's: load may leave it as it is when it holds
 * that part already */
typedef int (*pf_load_fn)(void *ctx, uint32_t id, uint8_t *dst, uint32_t max);
typedef struct {
    uint32_t len[PF_NPART];
    pf_load_fn load;
    void *ctx;
    uint8_t *buf;
} pf_src_t;

uint32_t pf_size(const uint32_t *len);          /* the file's size; 0 without a project (the slot is empty) */
/* n bytes of the file at off (fewer at its end): how many; -1 a part was not as len said (it changed meanwhile). The
 * records' CRCs from the parts as they load; the tail's from all of them (a pass when the bytes asked reach it) */
int pf_read(const pf_src_t *s, uint32_t off, uint8_t *dst, uint32_t n);

typedef struct {                                /* a project file's parts, in place */
    const uint8_t *p[PF_NPART];                 /* (0: none) */
    uint32_t len[PF_NPART];
} pf_parts_t;

/* the file f (size bytes) of this kind (PF_MAGIC_*): its head, records and tail whole, each id once (a project's
 * project there, a preset's one record of PF_PRESET_LEN), each part no longer than it may be. PF_OK and its parts in
 * out; else PF_KIND (another file), PF_NEWER (a later version), PF_DAMAGED */
int pf_check(const uint8_t *f, uint32_t size, uint32_t magic, pf_parts_t *out);
void pf_preset_make(const vpreset_t *p, uint8_t *out);    /* a preset's file (PF_PRESET_SIZE bytes) */
int pf_preset_take(const uint8_t *f, uint32_t size, vpreset_t *out);   /* PF_*: PF_OK a used preset that makes sense */
