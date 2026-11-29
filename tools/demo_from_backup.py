#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""COASTLINE's DEMO project from a backup (DESIGN.md section 10): a project saved in a slot, on an FM-1 or in the
browser emulator ("Save backup"), becomes the firmware's DEMO (the first start and PROJECT's DEMO entry).

    python3 tools/demo_from_backup.py BACKUP.bak [--slot 1] [--name DEMO] [--out app/proj/demo_data.h]
    python3 tools/demo_from_backup.py BACKUP.bak --slot 1 --example 1      (app/proj/example1_data.h)

With --example N it makes slot N's example instead (DESIGN.md decision 36: a slot never saved holds it; app/proj/examples.h
lists them): its arrays EXN_PROJ, EXN_LANES, EXN_SCENE2..12, its name the project's own unless --name.

The backup (fm1-base tools/fm1_backup.py's format, magic CSTL, version 1, 2 or 3) is checked whole. The slot's objects
(app.h): the project OBJ_PROJ0 + 2 x (slot - 1) and scene 1 the next; scenes 2..4 OBJ_SCN0 + 3 x (slot - 1) + 0..2
(version 2 on); scenes 5..12 OBJ_SCN5 + 8 x (slot - 1) + 0..7 (version 3). A project saved by this firmware is PJ07
and its scenes scene_t (SC07: lanes and locks); one saved before decision 46 and not since is PJ06 (or PJ05..PJ03)
with its scenes' lanes (LN01), which the firmware upgrades as it loads (proj_upgrade, scene_upgrade). The project is
renamed (--name), and they are written as C data as they were saved (a scene absent, or with no step that plays,
left out: the firmware's empty scene; scene 1 must play). The firmware loads it only if it is its format (or one it
upgrades) and still makes sense (proj_ok, scene_ok); else the coded demo (app.c open_demo). It starts on scene 1,
whichever scene was playing when it was saved (app.c open_data). After a change of the project's format with no
upgrade: save it again in the new firmware, back it up, and run this again."""
import argparse
import struct
import sys
import zlib
from pathlib import Path

MAGIC = b"CSTL"                                 # app.h APP_BACKUP_MAGIC
OBJ_PROJ0 = 5                                   # app.h: OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_PRESETS0, OBJ_PRESETS1, ..
OBJ_SCN0 = OBJ_PROJ0 + 16                       # app.h: scenes 2..4, three a slot
OBJ_SCN5 = OBJ_SCN0 + 24                        # app.h: scenes 5..12, eight a slot (decision 46)
NSCENES = 12
PROJ_MAGICS = {0x504A3037: "PJ07", 0x504A3036: "PJ06", 0x504A3035: "PJ05", 0x504A3034: "PJ04",
               0x504A3033: "PJ03"}              # PROJ_MAGIC, and the formats proj_upgrade takes
SCENE_MAGIC, SCENE_SIZE = 0x53433037, 3336      # "SC07": scene_t (magic, 8 lanes, the locks)
LANES_MAGIC, LANES_SIZE = 0x4C4E3031, 3204      # "LN01": lanes_store_t, a scene before decision 46 (magic, 8 lanes)
LANE_SIZE, STEPS, STEP_SIZE = 400, 64, 6        # seq/lane.h: lane_t (its 64 steps first), step_t (flags at byte 1)
NAME_AT, NAME_LEN, VNAME_AT = 4, 12, 16         # proj_t: magic, name[12], vname[4][12]
VMUTE_AT = {"PJ07": 553, "PJ06": 553, "PJ05": 425, "PJ04": 425, "PJ03": 425}   # proj_t.vmute (after the four panels,
                                                # the tempo, the scale, character: PJ06's panels 32 bytes longer, decision
                                                # 41)
NAMES = set(" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+/&.#'!?")


def objects(data):
    """the backup's objects, id -> payload (CRCs checked)"""
    if len(data) < 20 or data[:4] != MAGIC:
        raise SystemExit("not a COASTLINE backup (magic CSTL)")
    version, count, flags, hcrc = struct.unpack_from("<HHII", data, 4)
    if zlib.crc32(data[:12]) != hcrc:
        raise SystemExit("the backup's head is damaged")
    out, pos = {}, 16
    for _ in range(count):
        oid, n, crc = struct.unpack_from("<HHI", data, pos)
        body = data[pos + 8:pos + 8 + n]
        if len(body) != n or zlib.crc32(body) != crc:
            raise SystemExit(f"object {oid} is damaged or cut short")
        out[oid] = body
        pos += 8 + n
    if struct.unpack_from("<I", data, pos)[0] != zlib.crc32(data[:pos]):
        raise SystemExit("the backup's CRC does not match")
    return out


def scene_obj(slot, k):
    """slot's (1..8) scene k (0..11): its object (app.c scn_obj)"""
    s = slot - 1
    return OBJ_PROJ0 + 2 * s + 1 if k == 0 else OBJ_SCN0 + 3 * s + k - 1 if k < 4 else OBJ_SCN5 + 8 * s + k - 4


def plays(lanes):
    """a scene with a step that plays (a gate) in one of its eight lanes"""
    return any(lanes[4 + i * LANE_SIZE + k * STEP_SIZE + 1] & 1 for i in range(8) for k in range(STEPS))


def c_array(name, body):
    rows = [", ".join(f"0x{b:02X}" for b in body[i:i + 16]) for i in range(0, len(body), 16)]
    return (f"static const uint8_t {name}[{len(body)}u] = {{\n    " + ",\n    ".join(rows) + "};\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("backup")
    ap.add_argument("--slot", type=int, default=1, help="the project's slot, 1..8")
    ap.add_argument("--name", help="its name (12 characters at most): DEMO, an example its own")
    ap.add_argument("--example", type=int, help="slot N's example (1..8) instead of the DEMO")
    ap.add_argument("--unmute", action="store_true", help="the voices' mutes (HOME) off in the DEMO")
    ap.add_argument("--out", help="the header (app/proj/demo_data.h, example<N>_data.h)")
    a = ap.parse_args()
    if a.example is not None and not 1 <= a.example <= 8:
        raise SystemExit("--example: a slot, 1..8")
    pre = f"EX{a.example}_" if a.example else "DEMO_"
    out = a.out or str(Path(__file__).resolve().parent.parent / "app" / "proj" /
                       (f"example{a.example}_data.h" if a.example else "demo_data.h"))
    objs = objects(Path(a.backup).read_bytes())
    proj = bytearray(objs.get(OBJ_PROJ0 + 2 * (a.slot - 1), b""))
    if not proj:
        raise SystemExit(f"slot {a.slot} holds no project in this backup")
    if struct.unpack_from("<I", proj)[0] not in PROJ_MAGICS:
        raise SystemExit("the slot's project is another format than this firmware's (save it again, back it up again)")
    fmt = PROJ_MAGICS[struct.unpack_from("<I", proj)[0]]
    smagic, ssize = (SCENE_MAGIC, SCENE_SIZE) if fmt == "PJ07" else (LANES_MAGIC, LANES_SIZE)
    scenes = [objs.get(scene_obj(a.slot, k), b"") for k in range(NSCENES if fmt == "PJ07" else 4)]
    for k, sc in enumerate(scenes):
        if sc and (len(sc) != ssize or struct.unpack_from("<I", sc)[0] != smagic):
            raise SystemExit(f"the slot's scene {k + 1} is another format than its {fmt} project's")
    lanes = scenes[0]
    if not lanes or not plays(lanes):
        raise SystemExit("the slot's scene 1 has no step that plays (the project starts on it)")
    scenes = [sc if sc and plays(sc) else b"" for sc in scenes[1:]]
    while scenes and not scenes[-1]:
        scenes.pop()
    extra = ""
    if scenes:
        refs = [f"{pre}SCENE{k + 2}" if sc else "0" for k, sc in enumerate(scenes)]
        extra = (f"\n#define {pre}SCENES 1\n"
                 + "".join(c_array(f"{pre}SCENE{k + 2}", sc) + "\n" for k, sc in enumerate(scenes) if sc)
                 + f"static const uint8_t *const {pre}SCENE[{len(scenes)}] = {{{', '.join(refs)}}};\n"
                 + f"static const uint32_t {pre}SCENE_LEN[{len(scenes)}] = "
                 + f"{{{', '.join(f'{len(sc)}u' for sc in scenes)}}};\n")
    was = proj[NAME_AT:NAME_AT + NAME_LEN].decode("ascii").rstrip()
    name = (a.name or ("DEMO" if not a.example else was)).upper()[:NAME_LEN].ljust(NAME_LEN)
    if not set(name) <= NAMES:
        raise SystemExit("the name may have only ' A-Z 0-9 -+/&.#'!?'")
    proj[NAME_AT:NAME_AT + NAME_LEN] = name.encode("ascii")
    if a.unmute:
        proj[VMUTE_AT[fmt]] = 0
    voices = [proj[VNAME_AT + 12 * v:VNAME_AT + 12 * v + 12].decode("ascii").rstrip() or "-" for v in range(4)]
    what = (f"Slot {a.example}'s example project (DESIGN.md decision 36)" if a.example else
            "The DEMO project (DESIGN.md section 10)")
    takes = ("app.c open_example\n * takes them (app/proj/examples.h) if they are this format or one it upgrades, "
             "and make sense; else the\n * slot is empty. Do not edit: run the tool again. */\n" if a.example else
             "app.c open_demo\n * takes them if they are this format or one it upgrades, and make sense; "
             "else the coded demo. Do not\n * edit: run the tool again. */\n")
    Path(out).write_text(
        "/* SPDX-License-Identifier: MPL-2.0\n * Copyright (C) 2026 Roger Klaveness */\n"
        f"/* {what}, made by tools/demo_from_backup.py from {Path(a.backup).name}, slot "
        f"{a.slot}\n * (\"{was}\", named {name.rstrip()}; its voices {', '.join(voices)}): proj_t and scene 1 as "
        f"they were saved\n * ({fmt}, {'scene_t' if fmt == 'PJ07' else 'lanes_store_t'}), and its scenes 2..12 "
        f"that have a step that plays ({pre}SCENES). {takes}"
        "#pragma once\n#include <stdint.h>\n\n"
        + c_array(f"{pre}PROJ", proj) + "\n" + c_array(f"{pre}LANES", lanes) + extra)
    print(f"{out}: slot {a.slot} \"{was}\" as {name.rstrip()} ({len(proj)} + {len(lanes)} bytes; scenes besides 1: "
          f"{', '.join(str(k + 2) for k, sc in enumerate(scenes) if sc) or 'none'}); voices {', '.join(voices)}")


if __name__ == "__main__":
    sys.exit(main())
