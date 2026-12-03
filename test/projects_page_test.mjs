// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Roger Klaveness
// The PROJECTS page's files (app/site/projects/projects_lib.js; DESIGN.md decision 48), on a project and a preset this
// firmware made (test/gen_files_test.py keeps them in build/test/files): read and named as the page does; each kind of
// damage refused as the FM-1 refuses it (the head's, a record's and the tail's CRC, cut short, a newer version or
// preset format, the other kind, no project, an unused preset); a zip of them in the companion's backup format (its
// description, the titles) put back by name, an empty one left out, a stranger or a damaged one reported.
//   node test/projects_page_test.mjs [DIR]     (test/run.sh, when node is there)
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { check, crc32, peek, fileName, slotOf, manifest, restorePlan, MANIFEST, FileProblem }
  from "../app/site/projects/projects_lib.js";
import { zip, unzip } from "../fm1-base/web/companion/zip.js";

const dir = process.argv[2] || "build/test/files";
let fails = 0, checks = 0;
const ok = (what, cond, got = "") => { checks++; if (!cond) { fails++; console.log(`FAIL ${what}${got !== "" ? `: ${got}` : ""}`); } };
const problem = (fn) => { try { fn(); return "none"; } catch (e) { return e instanceof FileProblem ? e.code : `other: ${e.message}`; } };
const le32 = (v) => [v & 0xff, v >>> 8 & 0xff, v >>> 16 & 0xff, v >>> 24 & 0xff];
function make(tag, parts, version = 1, count = parts.length) {   // a file from [[id, bytes]] (its CRCs right)
  const head = [...new TextEncoder().encode(tag), version & 0xff, version >> 8, count & 0xff, count >> 8, 0, 0, 0, 0];
  const out = [...head, ...le32(crc32(Uint8Array.from(head)))];
  for (const [id, b] of parts) out.push(id & 0xff, id >> 8, b.length & 0xff, b.length >> 8, ...le32(crc32(b)), ...b);
  return Uint8Array.from([...out, ...le32(crc32(Uint8Array.from(out)))]);
}
const retail = (b) => { const c = Uint8Array.from(b); c.set(le32(crc32(c.subarray(0, c.length - 4))), c.length - 4); return c; };

const proj = new Uint8Array(readFileSync(join(dir, "fixture.cstp")));
const pre = new Uint8Array(readFileSync(join(dir, "fixture.cstv")));

ok("zlib's CRC-32", crc32(new TextEncoder().encode("123456789")) === 0xCBF43926);
const p = check(proj, "project");
ok("the project: read", p.kind === "project" && p.version === 1 && p.parts.has(0) && p.name.length > 0, JSON.stringify(p.name));
ok("its scenes", p.scenes.length >= 1 && p.scenes.every((k) => k >= 1 && k <= 12), p.scenes);
ok("peek: the same name and records", peek(proj.subarray(0, 40)).name === p.name && peek(proj).records === p.parts.size);
const v = check(pre, "preset");
ok("the preset: read", v.kind === "preset" && v.parts.get(0).length === 240, v.parts.get(0)?.length);
ok("either kind when none is asked", check(proj).kind === "project" && check(pre).kind === "preset");

ok("a preset is not a project", problem(() => check(pre, "project")) === "kind");
ok("a project is not a preset", problem(() => check(proj, "preset")) === "kind");
ok("nothing", problem(() => check(new Uint8Array(0), "project")) === "kind");
let b = Uint8Array.from(proj); b[9] ^= 1;
ok("the head's CRC", problem(() => check(b)) === "damaged");
b = Uint8Array.from(proj); b[16 + 8 + 50] ^= 4;
ok("a record's CRC (the tail right)", problem(() => check(retail(b))) === "damaged");
b = Uint8Array.from(proj); b[b.length - 1] ^= 0x80;
ok("the tail's CRC", problem(() => check(b)) === "damaged");
ok("cut short", problem(() => check(proj.subarray(0, proj.length - 10))) === "damaged");
ok("a newer version", problem(() => check(make("CSTP", [...p.parts], 2))) === "newer");
ok("no project", problem(() => check(make("CSTP", [...p.parts].filter(([id]) => id)))) === "damaged");
ok("an id twice", problem(() => check(make("CSTP", [...p.parts, [1, p.parts.get(0)], [1, p.parts.get(0)]]))) === "damaged");
ok("an id out of range", problem(() => check(make("CSTP", [...p.parts, [13, p.parts.get(0)]]))) === "damaged");
ok("a count past the records", problem(() => check(make("CSTP", [...p.parts], 1, p.parts.size + 1))) === "damaged");
ok("rebuilt the same: sound", problem(() => check(make("CSTP", [...p.parts]))) === "none");
const vp = Uint8Array.from(v.parts.get(0));
vp[0] = 0x35;                                    // VP05
ok("a newer preset format", problem(() => check(make("CSTV", [[0, vp]]))) === "newer");
const unused = Uint8Array.from(v.parts.get(0)); unused[16] = 0;
ok("an unused preset", problem(() => check(make("CSTV", [[0, unused]]))) === "damaged");
ok("a preset of another length", problem(() => check(make("CSTV", [[0, v.parts.get(0).subarray(0, 200)]]))) === "damaged");

ok("named after it", fileName("project", "MYSONG", "project-3") === "MYSONG.cstp");
ok("a preset's", fileName("preset", "BASS PLUCK", "preset-07") === "BASS PLUCK.cstv");
ok("no name: the FM-1's", fileName("project", "  ", "project-3") === "project-3.cstp");
ok("signs a file name can't have", fileName("project", "A/B:C", "x") === "A_B_C.cstp", fileName("project", "A/B:C", "x"));
ok("which file is which", JSON.stringify([slotOf("project-3"), slotOf("preset-07"), slotOf("preset-33"), slotOf("project-9")]) ===
  JSON.stringify([{ kind: "project", n: 3 }, { kind: "preset", n: 7 }, null, null]));

// all at once: the zip and back
const list = [...Array(8)].map((_, k) => ({ index: k, name: `project-${k + 1}`, kind: "project", size: 0, room: 43708 }))
  .concat([...Array(32)].map((_, k) => ({ index: 8 + k, name: `preset-${String(k + 1).padStart(2, "0")}`, kind: "preset", size: 0, room: 268 })));
const files = [{ name: "project-2", kind: "project", data: proj, title: p.name }, { name: "preset-05", kind: "preset", data: pre, title: v.name }];
const m = manifest({ identity: "FM-1_4000", name: "COASTLINE", appVersion: "0.1" }, files, new Date(0));
ok("the description: the companion's backup, with titles", m.format === "fm1-companion-backup" && m.version === 1 &&
  m.name === "COASTLINE" && m.files[0].title === p.name && m.files[1].size === 268 && m.made === "1970-01-01T00:00:00.000Z");
const z = zip([{ name: MANIFEST, data: new TextEncoder().encode(JSON.stringify(m)) },
  ...files.map((f) => ({ name: `files/${f.name}`, data: f.data })), { name: "files/project-4", data: new Uint8Array(0) },
  { name: "files/settings", data: proj }, { name: "files/preset-06", data: proj }]);
const back = await unzip(z);
const plan = restorePlan(back, list);
ok("put back by name", plan.send.length === 2 && plan.send[0].file.name === "project-2" && plan.send[1].file.index === 12 &&
  plan.send[0].title === p.name && plan.send[0].data.length === proj.length, plan.send.map((s) => s.file.name));
ok("an empty one left out, a stranger and the wrong kind reported", plan.skipped.length === 2 &&
  /settings/.test(plan.skipped[0]) && /preset-06/.test(plan.skipped[1]), plan.skipped);

console.log(`projects_page_test: ${checks} checks, ${fails ? `${fails} FAILED` : "all passed"}`);
process.exit(fails ? 1 : 0);
