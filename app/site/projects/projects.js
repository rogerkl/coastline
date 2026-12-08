// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Roger Klaveness
// The PROJECTS page (index.html beside it; DESIGN.md decision 48): COASTLINE's files over fm1-base's companion services
// (../companion/companion.js), the FM-1 found over Web MIDI or as the emulator in another tab
// (../emu/parts/port_client.js), as the companion page finds it. Each slot and preset: downloaded (named after what it
// holds), uploaded (checked here first; asked before a used one is replaced), deleted (asked). All at once: a zip in
// the companion page's backup format, put back by name.
import { Companion, findCompanions } from "../companion/companion.js";
import { zip, unzip } from "../companion/zip.js";
import { check, crc32, peek, fileName, manifest, restorePlan, FILES_TAG, MANIFEST, NAME_AT, NAME_LEN } from "./projects_lib.js";

const $ = (id) => document.getElementById(id);
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const say = (msg, err = false) => { $("status").textContent = err ? "" : msg; $("alert").textContent = err ? msg : ""; $("statusBox").classList.toggle("err", err); };
const size = (n) => n < 1024 ? `${n} B` : `${(n / 1024).toFixed(1)} KB`;
const p16 = (v) => [v & 0xff, v >>> 8 & 0xff];
const p32 = (v) => [v & 0xff, v >>> 8 & 0xff, v >>> 16 & 0xff, v >>> 24 & 0xff];
const OP_READ = 1;
let dev = null, hello = null, list = [], heads = new Map(), working = false;

async function access() {                       // Web MIDI's ports and the emulator's, side by side (the companion page's)
  const inputs = new Map(), outputs = new Map();
  if (navigator.requestMIDIAccess) {
    try {
      const a = await navigator.requestMIDIAccess({ sysex: true });
      for (const [k, v] of a.inputs) inputs.set(k, v);
      for (const [k, v] of a.outputs) outputs.set(k, v);
    } catch (e) { say("This page needs MIDI with SysEx. Allow it in the browser's site settings, then press Connect again.", true); }
  }
  try {
    const { emuAccess } = await import("../emu/parts/port_client.js");
    const e = emuAccess();
    await new Promise((r) => setTimeout(r, 300));  // (the emulators answer within a moment)
    for (const [k, v] of e.inputs) inputs.set(k, v);
    for (const [k, v] of e.outputs) outputs.set(k, v);
  } catch (e) { /* (no emulator on this site) */ }
  return { inputs, outputs };
}

// a question in a modal dialog (Cancel focused): true if the user chose ok
function ask(title, text, ok) {
  const d = $("ask");
  $("askTitle").textContent = title;
  $("askText").textContent = text;
  $("askOk").textContent = ok;
  d.returnValue = "";
  d.showModal();
  return new Promise((resolve) => d.addEventListener("close", () => {
    const v = d.returnValue;
    d.returnValue = "";
    resolve(v === "ok");
  }, { once: true }));
}

$("connect").onclick = async () => {
  say("Looking for the FM-1…");
  const found = await findCompanions(await access());
  const mine = found.filter((f) => f.hello.name === "COASTLINE");
  if (!found.length) {
    say("No FM-1 answered. Plug it in with a USB data cable, close other apps that use its MIDI, and press Connect again.", true);
    return;
  }
  if (!mine.length) {
    say(`This FM-1 runs ${found[0].hello.name}, not COASTLINE. Its own files are on its site's companion page.`, true);
    return;
  }
  const ok = mine.filter((f) => f.hello.extras.files === FILES_TAG);
  if (!ok.length) {
    say(mine[0].hello.extras.files ? `This page is for another release of COASTLINE (the FM-1 runs ${mine[0].hello.appVersion}). Open the page on the site of that release.` :
      `This COASTLINE (${mine[0].hello.appVersion}) has no projects over USB yet. Install a newer release first.`, true);
    return;
  }
  if (ok.length === 1) return use(ok[0]);
  $("ports").replaceChildren(...ok.map((f) => el("button", { type: "button", className: "plain", onclick: () => use(f) },
    `COASTLINE ${f.hello.appVersion} on ${f.name}`)));
  $("pick").hidden = false;
  say(`${ok.length} FM-1s answered. Pick one.`);
};

async function use(f) {
  $("pick").hidden = true;
  if (dev) dev.close();
  dev = new Companion(f.input, f.output, { timeout: 3000 });   // (a whole project's sum is read and checked from the
                                                               // FM-1's flash in one request: up to ~0.5 s)
  hello = f.hello;
  for (const c of ["projCard", "presetCard", "allCard"]) $(c).hidden = false;
  say(`Connected to COASTLINE ${hello.appVersion} on ${f.name}. Reading what it has…`);
  try { await show(); say(`Connected to COASTLINE ${hello.appVersion} on ${f.name}.`); } catch (e) { say(explain(e), true); }
}

// ---------------------------------------------------------------- the list
async function head(f) {                          // a file's first bytes: its name, its records
  const [st, b] = await dev.fileOp(OP_READ, f.index, [...p32(0), ...p16(NAME_AT + NAME_LEN)]);
  return st ? null : peek(b.subarray(4));
}
async function show() {
  list = await dev.files();
  heads = new Map();
  for (const f of list) if (f.size) heads.set(f.name, await head(f));
  const proj = list.filter((f) => f.kind === "project"), pre = list.filter((f) => f.kind === "preset");
  $("projects").replaceChildren(...proj.map((f, k) => row(f, String(k + 1), `project ${k + 1}`)));
  $("presets").replaceChildren(...pre.map((f, k) => row(f, String(k + 1).padStart(2, "0"), `preset ${k + 1}`)));
  $("downloadAll").disabled = !list.some((f) => f.size);
}
const titleOf = (f) => (heads.get(f.name) || {}).name || "";

function row(f, num, what) {
  const h = heads.get(f.name), title = titleOf(f), isProj = f.kind === "project";
  const label = `${what[0].toUpperCase()}${what.slice(1)}${title ? ` (${title})` : ""}`;
  const input = el("input", { type: "file", accept: isProj ? ".cstp" : ".cstv", onchange: () => upload(f, what, input) });
  const acts = el("div", { className: "row" },
    el("button", { type: "button", className: "plain small", disabled: !f.size, ariaLabel: `Download ${label}`,
                   onclick: () => download(f, what) }, "Download"),
    el("label", { className: "pick small", ariaLabel: `Upload into ${what}` }, "Upload…", input),
    el("button", { type: "button", className: "plain small", disabled: !f.size, ariaLabel: `Delete ${label}`,
                   onclick: () => remove(f, what) }, "Delete"));
  const name = f.size ? el("td", {}, title || "(no name)") : el("td", { className: "empty" }, "empty");
  const cells = [el("th", { scope: "row" }, num), name];
  if (isProj) {
    const scenes = h ? Math.max(h.records - 1, 0) : 0;
    cells.push(el("td", { className: "num" }, f.size ? `${scenes} scene${scenes === 1 ? "" : "s"}, ${size(f.size)}` : ""));
  }
  return el("tr", {}, ...cells, el("td", { className: "acts" }, acts));
}

// -------------------------------------------------------------- the work
const progress = (at, n) => { $("progress").hidden = false; $("progress").value = n ? at / n : 1; };
function explain(e) {
  if (e.code === "busy") return "The FM-1 is playing, switching projects or streaming a backup. Stop it, then try again.";
  if (e.code === "silent") return "The FM-1 stopped answering. Check the cable, then press Connect again.";
  if (e.code === "failed" && /^commit/.test(e.message))
    return "The FM-1 didn't take the file. Its screen says why: a damaged or newer file, or no room left in its store.";
  return e.message;
}
async function busy(what, fn) {
  if (working) return;
  working = true;
  const ctl = document.querySelectorAll("main button, main input");
  for (const b of ctl) b.disabled = true;
  for (const l of document.querySelectorAll("label.pick")) l.classList.add("off");
  try {
    say(what);
    const done = await fn();
    await show();                                 // (the list as the FM-1 has it now, then the word)
    say(done || "Done.");
  } catch (e) {
    say(explain(e), true);
    await show().catch(() => {});
  } finally {
    $("progress").hidden = true;
    working = false;
    for (const b of ctl) b.disabled = false;
    for (const l of document.querySelectorAll("label.pick")) l.classList.remove("off");
    $("downloadAll").disabled = !list.some((f) => f.size);
  }
}
function save(name, data, type = "application/octet-stream") {
  const a = el("a", { href: URL.createObjectURL(new Blob([data], { type })), download: name });
  document.body.append(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 10000);
}
function named(f, data) {                         // a download's file name: what it holds
  let title = titleOf(f);
  try { title = check(data, f.kind).name; } catch (_) { /* (the FM-1's bytes as they are) */ }
  return fileName(f.kind, title, f.name);
}

function download(f, what) {
  busy(`Reading ${what}…`, async () => {
    const data = await dev.read(f.index, progress), name = named(f, data);
    save(name, data);
    return `${what[0].toUpperCase()}${what.slice(1)} downloaded as ${name}.`;
  });
}

async function upload(f, what, input) {
  const file = input.files[0];
  input.value = "";
  if (!file || working) return;
  const data = new Uint8Array(await file.arrayBuffer());
  let c;
  try {
    c = check(data, f.kind);
    if (data.length > f.room) throw new Error(`${file.name} is larger than a ${f.kind} can be.`);
  } catch (e) { say(`${file.name}: ${e.message}`, true); return; }
  const now = titleOf(f), into = `${what}${now ? ` (${now})` : ""}`;
  if (f.size && !await ask(`Replace ${into}?`, `${into[0].toUpperCase()}${into.slice(1)} on the FM-1 becomes ${c.name || "the one"} from ${file.name}. The one there now is gone unless you've downloaded it.`, "Replace"))
    return say("Nothing changed.");
  busy(`Sending ${file.name} into ${what}…`, async () => {
    await dev.write(f.index, data, progress);
    return `${what[0].toUpperCase()}${what.slice(1)} is now ${c.name || file.name}.`;
  });
}

async function remove(f, what) {
  const now = titleOf(f), it = `${what}${now ? ` (${now})` : ""}`;
  if (!await ask(`Delete ${it}?`, `${it[0].toUpperCase()}${it.slice(1)} is emptied on the FM-1. This can't be undone unless you've downloaded it.`, "Delete"))
    return say("Nothing changed.");
  busy(`Deleting ${what}…`, async () => {
    await dev.remove(f.index);
    return `${what[0].toUpperCase()}${what.slice(1)} deleted.`;
  });
}

$("refresh").onclick = () => busy("Reading what the FM-1 has…", async () => "Up to date.");

// every saved project and preset in one zip: files/NAME each, and the companion's description with their titles
$("downloadAll").onclick = () => busy("Downloading all…", async () => {
  const entries = [], files = [], have = list.filter((f) => f.size);
  for (const [k, f] of have.entries()) {
    say(`Reading ${f.name} (${k + 1} of ${have.length})…`);
    const data = await dev.read(f.index, progress);
    let title = titleOf(f);
    try { title = check(data, f.kind).name; } catch (_) { /* (as it is) */ }
    entries.push({ name: `files/${f.name}`, data });
    files.push({ name: f.name, kind: f.kind, data, title });
  }
  const m = manifest(hello, files);
  entries.unshift({ name: MANIFEST, data: new TextEncoder().encode(JSON.stringify(m, null, 2) + "\n") });
  const day = new Date().toISOString().slice(0, 10);
  save(`COASTLINE-projects-${day}.zip`, zip(entries), "application/zip");
  return `Downloaded ${files.length} file${files.length === 1 ? "" : "s"} in COASTLINE-projects-${day}.zip.`;
});

// a zip put back by name: each project and preset in it into its own slot or preset; the others stay
$("zipFile").onchange = async () => {
  const file = $("zipFile").files[0];
  $("zipFile").value = "";
  if (!file || working) return;
  let plan, from = null;
  try {
    const entries = await unzip(new Uint8Array(await file.arrayBuffer()));
    const m = entries.find((e) => e.name === MANIFEST);
    try { from = m ? JSON.parse(new TextDecoder().decode(m.data)) : null; } catch (_) { /* (files only) */ }
    plan = restorePlan(entries, list);
  } catch (e) { say(`${file.name}: not a zip this page can read (${e.message}).`, true); return; }
  if (from && from.name && from.name !== "COASTLINE") { say(`${file.name} is from ${from.name}, not COASTLINE.`, true); return; }
  if (!plan.send.length) {
    $("report").replaceChildren(...plan.skipped.map((r) => el("li", {}, r)));
    $("report").hidden = !plan.skipped.length;
    say(`${file.name} has no COASTLINE projects or presets to put back.`, true);
    return;
  }
  const names = plan.send.map((s) => `${s.file.name}${s.title ? ` (${s.title})` : ""}`);
  if (!await ask(`Put back ${plan.send.length} file${plan.send.length === 1 ? "" : "s"}?`,
    `From ${file.name} into their own slots and presets: ${names.join(", ")}. What's there now is replaced; the others stay as they are.`, "Put back"))
    return say("Nothing changed.");
  busy(`Putting back ${file.name}…`, async () => {
    let sent = 0, same = 0;
    const report = [...plan.skipped];
    for (const [k, s] of plan.send.entries()) {
      say(`Sending ${s.file.name} (${k + 1} of ${plan.send.length})…`);
      const now = await dev.sum(s.file.index);
      if (now.size === s.data.length && now.crc === crc32(s.data)) { same++; continue; }
      try { await dev.write(s.file.index, s.data, progress); sent++; } catch (e) {
        if (e.code === "busy" || e.code === "silent") throw e;
        report.push(`${s.file.name}: ${explain(e)}`);
      }
    }
    $("report").replaceChildren(...report.map((r) => el("li", {}, r)));
    $("report").hidden = !report.length;
    return `Put back from ${file.name}: ${sent} sent, ${same} already the same` + (report.length ? `, ${report.length} not (below).` : ".");
  });
};
