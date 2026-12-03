// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Roger Klaveness
// COASTLINE's project and voice preset files (app/proj/projfile.h, DESIGN.md decision 48) for the PROJECTS page:
// checked as the FM-1 checks them before anything is sent, named after what they hold, and a zip of them all in
// fm1-base's companion backup format (the companion page puts it back too). Pure: test/projects_page_test.mjs imports
// it as the page does.
//   A file: head "CSTP" (a project) or "CSTV" (a preset), u16 version, u16 records, u32 flags, u32 CRC-32 of those 12
//   bytes; records u16 id, u16 length, u32 CRC-32, the bytes (a project: id 0 its project, 1 + k its scene k; a preset:
//   id 0, u32 VP04 and the preset); a tail u32 CRC-32 of everything before. Little-endian.

export const KIND_TAG = { project: "CSTP", preset: "CSTV" };
export const EXT = { project: "cstp", preset: "cstv" };
export const VERSION = 1;
export const HEAD = 16, REC = 8, TAIL = 4, NAME_AT = 28, NAME_LEN = 12, NSCENES = 12, NPROJ = 8, NPRESETS = 32;
export const PRESET_LEN = 240, VP04 = 0x56503034;
export const MANIFEST = "fm1-companion.json";   // (fm1-base web/companion: its backups' description, files/NAME beside it)
export const FILES_TAG = "projects/1";          // the FM-1's "files" tag (app.h APP_COMPANION_EXTRAS): this page's files

const TABLE = new Uint32Array(256).map((_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});
export function crc32(b, c = 0) {                // zlib's
  c = ~c >>> 0;
  for (let i = 0; i < b.length; i++) c = TABLE[(c ^ b[i]) & 0xff] ^ (c >>> 8);
  return ~c >>> 0;
}
const u16 = (b, o) => b[o] | b[o + 1] << 8;
const u32 = (b, o) => (b[o] | b[o + 1] << 8 | b[o + 2] << 16 | b[o + 3] << 24) >>> 0;
const tag = (b) => b.length >= 4 ? String.fromCharCode(b[0], b[1], b[2], b[3]) : "";

export class FileProblem extends Error {         // code: "kind" (another kind of file), "newer", "damaged"
  constructor(code, msg) { super(msg); this.code = code; }
}

// a name as the FM-1 keeps it (12 characters, padded with spaces): its text
export function nameText(b, at = NAME_AT) {
  if (b.length < at + NAME_LEN) return "";
  return String.fromCharCode(...b.subarray(at, at + NAME_LEN)).replace(/[^\x20-\x7e]/g, "?").trimEnd();
}

// what a file's first bytes say (40 are enough): its kind (null: not one of these), records, name
export function peek(b) {
  const t = tag(b);
  const kind = t === KIND_TAG.project ? "project" : t === KIND_TAG.preset ? "preset" : null;
  return { kind, records: b.length >= 8 ? u16(b, 6) : 0, name: kind ? nameText(b) : "" };
}

// a whole file checked as the FM-1 checks its form (the project's own sense it checks itself): { kind, version,
// parts: Map id -> bytes, name, scenes: [scene numbers, 1-based] }; want "project" / "preset" / undefined (either).
// Throws a FileProblem
export function check(b, want) {
  const { kind } = peek(b);
  if (!kind || (want && kind !== want))
    throw new FileProblem("kind", want === "preset" ? "This is not a COASTLINE voice preset file (.cstv)." :
      want === "project" ? "This is not a COASTLINE project file (.cstp)." : "This is not a COASTLINE project or preset file.");
  const bad = (why) => new FileProblem("damaged", `The file is damaged (${why}).`);
  if (b.length < HEAD + TAIL || crc32(b.subarray(0, 12)) !== u32(b, 12)) throw bad("its head");
  const version = u16(b, 4), count = u16(b, 6), last = b.length - TAIL;
  if (version > VERSION)
    throw new FileProblem("newer", "A newer COASTLINE saved this file. Update the FM-1 and use the page of its release.");
  if (!version || !count || count > (kind === "project" ? 1 + NSCENES : 1)) throw bad("its head");
  if (crc32(b.subarray(0, last)) !== u32(b, last)) throw bad("its end");
  const parts = new Map();
  let at = HEAD;
  for (let r = 0; r < count; r++) {
    if (last - at < REC) throw bad("cut short");
    const id = u16(b, at), len = u16(b, at + 2);
    if (id > (kind === "project" ? NSCENES : 0) || parts.has(id) || !len || len > last - at - REC) throw bad(`record ${r + 1}`);
    const body = b.subarray(at + REC, at + REC + len);
    if (crc32(body) !== u32(b, at + 4)) throw bad(`record ${r + 1}`);
    parts.set(id, body);
    at += REC + len;
  }
  if (at !== last || !parts.has(0)) throw bad(at !== last ? "its length" : "no project in it");
  if (kind === "preset") {
    const p = parts.get(0);
    if (p.length !== PRESET_LEN || u32(p, 0) !== VP04) {
      if (p.length >= 4 && u32(p, 0) !== VP04)
        throw new FileProblem("newer", "A newer COASTLINE saved this preset. Update the FM-1 and use the page of its release.");
      throw bad("its preset");
    }
    if (p[4 + NAME_LEN] !== 1) throw bad("an unused preset");
  }
  return { kind, version, parts, name: nameText(b),
           scenes: [...parts.keys()].filter((id) => id > 0).sort((x, y) => x - y) };
}

// a download's file name: what it holds ("MYSONG.cstp"), or the FM-1's name for it when it has none
export function fileName(kind, name, fallback) {
  const clean = (name || "").replace(/[\\/:*?"<>|\x00-\x1f]+/g, "_").replace(/^[.\s]+|[.\s]+$/g, "");
  return `${clean || fallback}.${EXT[kind]}`;
}

// the FM-1's files: which is which (project-1 .. project-8, preset-01 .. preset-32)
export function slotOf(fileNameOnFm1) {
  let m = /^project-([1-8])$/.exec(fileNameOnFm1);
  if (m) return { kind: "project", n: +m[1] };
  m = /^preset-(\d\d)$/.exec(fileNameOnFm1);
  if (m && +m[1] >= 1 && +m[1] <= NPRESETS) return { kind: "preset", n: +m[1] };
  return null;
}

// "Download all": the zip's description (fm1-base's companion backup, version 1; a title each: what it holds)
export function manifest(hello, files, made = new Date()) {
  return { format: "fm1-companion-backup", version: 1, identity: hello.identity, name: hello.name,
           appVersion: hello.appVersion, made: made.toISOString(),
           files: files.map((f) => ({ name: f.name, kind: f.kind, size: f.data.length, title: f.title || "" })) };
}

// a zip put back: for each of its files/NAME, the FM-1's file it goes into, checked; { send: [{ file, data, title }],
// skipped: [reason] }. Empty ones are left out (a zip never empties a slot)
export function restorePlan(entries, list) {
  const send = [], skipped = [];
  for (const e of entries) {
    if (!e.name.startsWith("files/") || e.name.length <= 6) continue;
    const name = e.name.slice(6), f = list.find((x) => x.name === name), s = slotOf(name);
    if (!f || !s) { skipped.push(`${name}: not one of COASTLINE's files, skipped.`); continue; }
    if (!e.data.length) continue;
    try {
      const c = check(e.data, s.kind);
      if (e.data.length > f.room) throw new FileProblem("damaged", "too large");
      send.push({ file: f, data: e.data, title: c.name });
    } catch (x) {
      skipped.push(`${name}: ${x.message} Skipped.`);
    }
  }
  return { send, skipped };
}
