#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""Writes app/tests/files.txt: projects and voice presets written and deleted over USB (DESIGN.md decision 48,
app/files.c), as the PROJECTS page sends them, and what the FM-1 says and shows. The files come from the host
simulator (coastline_host --serve: the scripts' fixture saved into slot 1, voice 1 into preset 3, read back through
fm1-base's tools/fm1_companion.py), so they are this firmware's format; the frames are the companion's (cmd 0x61).

  test/gen_files_test.py [HOST]      (test/run.sh does it, after the host build)
"""
import struct
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "fm1-base" / "tools"))
C = __import__("fm1_companion")
HOST = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "app" / "build" / "host" / "coastline_host"
OUT = ROOT / "app" / "tests" / "files.txt"
B_SAVE, B_OCTDN = 7, 12
EN_PRESET, EN_K1 = 2, 3
FILES = 0x61


def hx(b):
    return " ".join(f"{x:02X}" for x in b)


def tap(link, b):
    link.cmd(f"buttons {1 << b}")
    link.run(60)
    link.cmd("buttons 0")
    link.run(120)


def fetch():
    """the fixture's project and a preset, as files"""
    link = C.ServeLink([str(HOST), "--serve", tempfile.mkdtemp(prefix="coastline-gen-")])
    link.run(600)
    c = C.Client(link, tries=1)
    tap(link, B_SAVE)
    tap(link, B_SAVE)
    link.run(300)
    link.cmd(f"turn {EN_PRESET} 1")
    link.cmd(f"turn {EN_K1} 3")
    link.run(60)
    tap(link, B_SAVE)
    link.run(200)
    tap(link, B_OCTDN)
    proj, preset = c.read(0), c.read(10)
    link.close()
    if len(proj) < 1000 or len(preset) != 268:
        sys.exit(f"gen_files_test: no project or preset from the simulator ({len(proj)}, {len(preset)} bytes)")
    return proj, preset


def parts_of(data):
    count = struct.unpack_from("<H", data, 6)[0]
    parts, at = {}, 16
    for _ in range(count):
        pid, n, _c = struct.unpack_from("<HHI", data, at)
        parts[pid] = data[at + 8:at + 8 + n]
        at += 8 + n
    return parts


def make(parts, magic=b"CSTP", version=1):
    head = magic + struct.pack("<HHI", version, len(parts), 0)
    out = bytearray(head + struct.pack("<I", zlib.crc32(head)))
    for pid in sorted(parts):
        out += struct.pack("<HHI", pid, len(parts[pid]), zlib.crc32(parts[pid])) + parts[pid]
    return bytes(out + struct.pack("<I", zlib.crc32(out)))


def renamed(data, name):
    p = parts_of(data)
    p[0] = p[0][:4] + name.ljust(12).encode() + p[0][16:]
    return make(p)


def frame(op, i, body=b""):
    return hx(C.INST.frame(FILES, struct.pack("<BH", op, i) + body))


def write(i, data):
    """the frames that write file i: begin, the data 512 bytes at a time, commit"""
    out = [f"sysex {frame(3, i, struct.pack('<II', len(data), zlib.crc32(data)))}"]
    for off in range(0, len(data), 512):
        out.append(f"sysex {frame(4, i, struct.pack('<I', off) + data[off:off + 512])}")
    out.append(f"sysex {frame(5, i)}")
    out.append("wait 50")
    return out


def main():
    proj, preset = fetch()
    keep = ROOT / "build" / "test" / "files"     # (for test/projects_page_test.mjs: the page's checks on real files)
    keep.mkdir(parents=True, exist_ok=True)
    (keep / "fixture.cstp").write_bytes(proj)
    (keep / "fixture.cstv").write_bytes(preset)
    song = renamed(proj, "USB SONG")
    bad = bytearray(song)
    bad[16 + 8 + 40] ^= 0x10
    bad[-4:] = struct.pack("<I", zlib.crc32(bytes(bad[:-4])))
    newer = make(parts_of(proj), version=2)
    pname = preset[28:40].decode().rstrip()
    L = [
        "# COASTLINE, projects and voice presets over USB (DESIGN.md decision 48; app/files.c): what the FM-1 says and",
        "# shows when a computer writes or deletes a slot or a preset (the PROJECTS page, fm1_companion.py). WRITTEN BY",
        "# test/gen_files_test.py (test/run.sh): the files are the scripts' fixture saved into slot 1 and voice 1 into",
        "# preset 3, read from the simulator; the frames are fm1-base's companion's (docs/COMPANION.md, cmd 0x61: begin,",
        "# data, commit; delete). pusb: the working project's slot changed over USB since it was loaded or saved.",
        "#   app/build/host/coastline_host app/tests/files.txt app/build/host",
        "wait 600",
        "listen",
        "# the working project into slot 1, voice 1 into preset 3 (as the files were made)",
        "tap SAVE",
        "tap SAVE",
        "wait 300",
        "expect slot0 1",
        "turn PRESET 1",
        "turn K1 3",
        "tap SAVE",
        "wait 200",
        "tap OCT-",
        "expect preset2 1",
        "said SAVED",
        "# the project, named USB SONG, into slot 3: said, listed, its scene stored; the working project as it was",
        *write(2, song),
        "said RECEIVED PROJECT 3 USB SONG",
        "expect slot2 1",
        "expect st2 1",
        "expect dirty 0",
        "expect pusb 0",
        "tap SAVE",
        "turn K1 2",
        "expect psel 2",
        "wait 300",
        "shot files-project.png",
        "tap OCT-",
        "# refused, slot 4 still empty: a byte of the project changed (its record's CRC), a preset's file, a newer version",
        *write(3, bytes(bad)),
        "said FILE DAMAGED PROJECT 4",
        *write(3, preset),
        "said NOT A PROJECT PROJECT 4",
        *write(3, newer),
        "said NEWER FORMAT PROJECT 4",
        "expect slot3 0",
        "# the store full: nothing changed",
        "room 0",
        *write(3, song),
        "said STORE FULL PROJECT 4",
        "expect slot3 0",
        "room -1",
        "# slot 3 emptied",
        f"sysex {frame(6, 2)}",
        "wait 50",
        "said DELETED PROJECT 3",
        "expect slot2 0",
        "expect st2 0",
        "# the working project's own slot replaced: the project stays as it is, changed (*); a quick save asks first",
        "# (PROJECT, OVERWRITE?), SAVE again saves it",
        *write(0, song),
        "said RECEIVED PROJECT 1 USB SONG",
        "expect dirty 1",
        "expect pusb 1",
        "expect pch0 68",
        "press SAVE",
        "wait 700",
        "release SAVE",
        "wait 100",
        "said OVERWRITE? SAVE AGAIN",
        "expect group 6",
        "expect psel 0",
        "expect pusb 1",
        "tap SAVE",
        "wait 300",
        "said SAVED",
        "expect pusb 0",
        "expect dirty 0",
        "# while playing: a write and a delete refused (status 1, busy), nothing changed",
        "tap PLAY",
        "expect playing 1",
        "sysex_out",
        f"sysex {frame(3, 4, struct.pack('<II', len(song), zlib.crc32(song)))}",
        f"expect_sysex {hx(C.INST.frame(FILES, bytes([3, 1]) + struct.pack('<H', 4)))}",
        f"sysex {frame(6, 0)}",
        f"expect_sysex {hx(C.INST.frame(FILES, bytes([6, 1]) + struct.pack('<H', 0)))}",
        "expect slot0 1",
        "tap PLAY",
        "expect playing 0",
        f"# a preset into preset 5 ({pname}), then emptied",
        *write(8 + 4, preset),
        f"said RECEIVED PRESET 05 {pname}",
        "expect preset4 1",
        *write(8 + 5, song[:268]),
        "said NOT A PRESET PRESET 06",
        "expect preset5 0",
        f"sysex {frame(6, 8 + 4)}",
        "wait 50",
        "said DELETED PRESET 05",
        "expect preset4 0",
        "expect preset2 1",
    ]
    OUT.write_text("\n".join(L) + "\n")
    print(f"gen_files_test: {OUT.relative_to(ROOT)} ({len(L)} lines)")


if __name__ == "__main__":
    main()
