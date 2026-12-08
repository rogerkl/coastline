#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""COASTLINE's projects and voice presets as files over USB (app/files.c, app/proj/projfile.c; DESIGN.md decision 48),
through fm1-base's tools/fm1_companion.py, with the host simulator (coastline_host --serve) as the FM-1: what the
PROJECTS page and fm1_companion.py get. Checked: the hello (COASTLINE, "files=projects/1") and the 40 files (names,
kinds, flags, rooms); a project saved on the device read as a file and parsed here (head, records, tail, the name at
28), its parts' lengths looked up once for the whole read and again after a save (files.c io_slot), written into
another slot and read back byte for byte (a write cut short resumed), its scenes stored; damaged, wrong-kind, newer and
too-large files refused with the slot unchanged; writes and deletes refused while playing, reads not; the working
project's own slot replaced (dirty, pusb; a SAVE asks first, then saves); a delete empties a slot; a preset saved on
the device read, written into another, damaged ones refused, deleted.
    test/files_test.py [HOST]          (test/run.sh: after the host build; HOST app/build/host/coastline_host)"""
import struct
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "fm1-base" / "tools"))
C = __import__("fm1_companion")

HOST = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "app" / "build" / "host" / "coastline_host"
B_EDIT, B_SAVE, B_PLAY, B_OCTDN = 4, 7, 10, 12           # (fm1-base plat.h)
EN_PRESET, EN_K1 = 2, 3
PROJ_MAX, PRESET_SIZE, PRESET_LEN = 43708, 268, 240
PJ07, SC07, VP04 = 0x504A3037, 0x53433037, 0x56503034
fails = 0


def check(what, ok, got=""):
    global fails
    print(f"  {'ok  ' if ok else 'FAIL'} {what}" + (f": {got}" if not ok and got != "" else ""))
    fails += not ok


def tap(link, b):
    link.cmd(f"buttons {1 << b}")
    link.run(60)
    link.cmd("buttons 0")
    link.run(120)


def turn(link, e, n):
    link.cmd(f"turn {e} {n}")
    link.run(60)


def expect(link, what, value):
    out = link.cmd(f"expect {what} {value}")
    check(f"expect {what} {value}", bool(out) and out[-1].lstrip().startswith("ok"), out[-1] if out else "")


def refused(what, fn, code="failed"):
    try:
        fn()
    except C.CompanionError as e:
        check(what, e.code == code, f"{e.code}: {e}")
        return
    check(what, False, "taken")


def parse(data, magic=b"CSTP"):
    """a file as the format says (projfile.h): {id: bytes}; raises ValueError where it is not"""
    if data[:4] != magic or len(data) < 20:
        raise ValueError("not this kind")
    ver, count, flags, hcrc = struct.unpack_from("<HHII", data, 4)
    if zlib.crc32(data[:12]) != hcrc or ver != 1 or flags:
        raise ValueError("head")
    parts, at = {}, 16
    for _ in range(count):
        pid, n, c = struct.unpack_from("<HHI", data, at)
        body = data[at + 8:at + 8 + n]
        if zlib.crc32(body) != c or pid in parts or len(body) != n:
            raise ValueError(f"record {pid}")
        parts[pid] = body
        at += 8 + n
    if at != len(data) - 4 or struct.unpack_from("<I", data, at)[0] != zlib.crc32(data[:at]):
        raise ValueError("tail")
    return parts


def make(parts, magic=b"CSTP", version=1, order=None):
    """a file from {id: bytes} (CRCs right)"""
    ids = order if order is not None else sorted(parts)
    head = magic + struct.pack("<HHI", version, len(ids), 0)
    out = bytearray(head + struct.pack("<I", zlib.crc32(head)))
    for pid in ids:
        out += struct.pack("<HHI", pid, len(parts[pid]), zlib.crc32(parts[pid])) + parts[pid]
    return bytes(out + struct.pack("<I", zlib.crc32(out)))


def name_of(data):
    return data[28:40].decode("latin-1").rstrip()


def main():
    out = Path(tempfile.mkdtemp(prefix="coastline-files-"))
    link = C.ServeLink([str(HOST), "--serve", str(out)])
    link.run(600)
    c = C.Client(link, tries=1)

    print("the hello and the files")
    h = c.hello()
    check("COASTLINE", h["name"] == "COASTLINE", h["name"])
    check("the page's tag", h["extras"].get("files") == "projects/1", h["extras"])
    check("files among the services", "files" in h["services"], h["services"])
    fl = c.files()
    check("40 files", len(fl) == 40, len(fl))
    names = [f["name"] for f in fl]
    check("project-1 .. project-8, preset-01 .. preset-32",
          names == [f"project-{k}" for k in range(1, 9)] + [f"preset-{k:02d}" for k in range(1, 33)], names[:10])
    check("kinds", [f["kind"] for f in fl] == ["project"] * 8 + ["preset"] * 32)
    check("read, write and delete", all(f["flags"] == 7 for f in fl), [f["flags"] for f in fl])
    check("rooms", [f["room"] for f in fl] == [PROJ_MAX] * 8 + [PRESET_SIZE] * 32, sorted({f["room"] for f in fl}))
    check("a first start: all empty", all(f["size"] == 0 for f in fl), [f["size"] for f in fl if f["size"]])
    check("an empty slot reads as nothing", c.read(0) == b"")

    print("a project saved on the device, as a file")
    tap(link, B_SAVE)                            # PROJECT, at slot 1
    expect(link, "group", 6)
    tap(link, B_SAVE)                            # saved there
    link.run(300)
    expect(link, "slot0", 1)
    expect(link, "proj", 0)
    expect(link, "fscan", ">-1")                 # (the count from here)
    data = c.read(0)
    expect(link, "fscan", 1)                     # (the parts' lengths looked up once, not at each piece: ~55 ms each on
                                                 # the FM-1, a sum's 64 pieces 3.4 s, past the page's patience)
    check("its size as listed", len(data) == c.files()[0]["size"] and len(data) > 3000, len(data))
    try:
        parts = parse(data)
    except ValueError as e:
        parts = {}
        check("it parses", False, e)
    check("the project first: PJ07", 0 in parts and struct.unpack_from("<I", parts[0])[0] == PJ07)
    check("each scene SC07", all(struct.unpack_from("<I", parts[k])[0] == SC07 for k in parts if k))
    check("the name at 28 is the project's", data[28:40] == parts.get(0, b"")[4:16], name_of(data))
    sc_mask = sum(1 << (k - 1) for k in parts if k)
    check("scenes in it", sc_mask != 0, sc_mask)
    expect(link, "st0", sc_mask)

    print("into slot 2, and back")
    resumed = c.write(1, data, stop_after=1024)  # a cable pulled after a kilobyte
    check("a write cut short: nothing yet", c.files()[1]["size"] == 0)
    resumed = c.write(1, data)
    check("then resumed where it stopped", resumed == 1024, resumed)
    expect(link, "slot1", 1)
    expect(link, "st1", sc_mask)
    check("read back byte for byte", c.read(1) == data)
    expect(link, "pusb", 0)
    expect(link, "dirty", 0)

    print("refused, the slot unchanged")
    bad = bytearray(data)
    bad[16 + 8 + 40] ^= 0x10                     # a byte of the project
    bad[-4:] = struct.pack("<I", zlib.crc32(bytes(bad[:-4])))
    refused("a record's CRC wrong", lambda: c.write(1, bytes(bad)))
    p2 = dict(parts)
    p2[0] = b"XXXX" + parts[0][4:]
    refused("CRCs right, not a project inside", lambda: c.write(1, make(p2)))
    p2 = dict(parts)
    p2[1] = bytes(len(parts[1])) if 1 in parts else b""
    if 1 in parts:
        refused("a scene that makes no sense", lambda: c.write(1, make(p2)))
    refused("a newer version", lambda: c.write(1, make(parts, version=2)))
    refused("a preset's file", lambda: c.write(1, make({0: struct.pack("<I", VP04) + bytes(236)}, b"CSTV")))
    refused("no project", lambda: c.write(1, make({k: v for k, v in parts.items() if k})))
    refused("an empty file", lambda: c.write(1, b""))
    refused("larger than its room", lambda: c.write(1, bytes(PROJ_MAX + 1)))
    check("slot 2 as it was", c.read(1) == data)
    expect(link, "slot1", 1)

    print("while playing")
    tap(link, B_PLAY)
    expect(link, "playing", 1)
    refused("a write: busy", lambda: c.write(2, data), "busy")
    refused("a delete: busy", lambda: c.delete(1), "busy")
    check("a read: yes", c.read(1) == data)
    tap(link, B_PLAY)
    expect(link, "playing", 0)
    check("slot 3 still empty", c.files()[2]["size"] == 0)

    print("the working project's own slot")
    p2 = dict(parts)
    p2[0] = parts[0][:4] + b"USB SONG    " + parts[0][16:]
    other = make(p2)
    c.write(0, other)
    check("slot 1 replaced", c.read(0) == other and name_of(c.read(0)) == "USB SONG")
    expect(link, "dirty", 1)
    expect(link, "pusb", 1)
    tap(link, B_SAVE)                            # PROJECT, slot 1
    tap(link, B_SAVE)                            # OVERWRITE? (not saved)
    link.run(300)
    check("a SAVE asks first: not saved", c.read(0) == other)
    expect(link, "fscan", ">-1")                 # (slot 1's lengths held from that read)
    tap(link, B_SAVE)                            # again: saved
    link.run(300)
    check("again: saved (the working project's name)", c.read(0) == data, name_of(c.read(0)))
    expect(link, "fscan", 1)                     # (the save forgot the lengths read before it)
    expect(link, "pusb", 0)
    expect(link, "dirty", 0)

    print("deleted")
    c.delete(1)
    check("slot 2 empty", c.files()[1]["size"] == 0 and c.read(1) == b"")
    expect(link, "slot1", 0)
    expect(link, "st1", 0)
    c.delete(0)
    expect(link, "slot0", 0)
    expect(link, "pusb", 1)
    expect(link, "dirty", 1)

    print("presets")
    turn(link, EN_PRESET, 1)                     # VOICE PRESETS on EDIT
    expect(link, "vpon", 1)
    turn(link, EN_K1, 3)
    expect(link, "vpsel", 3)
    tap(link, B_SAVE)                            # voice 1 into preset 3
    link.run(200)
    expect(link, "preset2", 1)
    tap(link, B_OCTDN)
    expect(link, "vpon", 0)
    fl = c.files()
    check("preset-03: a file", fl[10]["size"] == PRESET_SIZE and fl[11]["size"] == 0, (fl[10]["size"], fl[11]["size"]))
    pd = c.read(10)
    try:
        pp = parse(pd, b"CSTV")
    except ValueError as e:
        pp = {}
        check("it parses", False, e)
    check("one record of 240: VP04, used", list(pp) == [0] and len(pp[0]) == PRESET_LEN and
          struct.unpack_from("<I", pp[0])[0] == VP04 and pp[0][4 + 12] == 1)
    check("its name at 28", pd[28:40] == pp.get(0, bytes(16))[4:16], name_of(pd))
    c.write(11, pd)
    expect(link, "preset3", 1)
    check("into preset 4, back the same", c.read(11) == pd)
    q = bytearray(pp[0])
    q[4 + 12] = 0                                # unused
    refused("an unused preset", lambda: c.write(12, make({0: bytes(q)}, b"CSTV")))
    q = bytearray(pp[0])
    q[4 + 13] = 9                                # from voice 10
    refused("a preset that makes no sense", lambda: c.write(12, make({0: bytes(q)}, b"CSTV")))
    refused("a project's file", lambda: c.write(12, data))
    expect(link, "preset4", 0)
    c.delete(11)
    expect(link, "preset3", 0)
    check("deleted: empty", c.files()[11]["size"] == 0)
    expect(link, "preset2", 1)

    link.close()
    print(f"files_test: {'all passed' if not fails else f'{fails} FAILED'}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
