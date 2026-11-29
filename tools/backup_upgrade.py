#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""An older COASTLINE backup (version 1, from before the scenes, or 2, before twelve) made into this firmware's
(version 3), so it restores.

    python3 tools/backup_upgrade.py OLD.bak NEW.bak

fm1-base's restore takes its own version and count of objects (app.h APP_BACKUP_VERSION, APP_BACKUP_OBJS), and from
APP_BACKUP_VERSION_MIN (2) an older one holding the list's first objects. Version 2 added the 24 objects of the slots'
scenes 2..4 (DESIGN.md decision 33) after the 19 of version 1, version 3 the 64 of scenes 5..12 (decision 46), so the
old backup's records are kept as they are (checked first) and the new ones follow, absent: a restore leaves those
scenes empty. The projects inside are upgraded by the firmware as they load (proj_upgrade: PJ03..PJ06; an older
project's locks go into its scenes 1..4)."""
import struct
import sys
import zlib
from pathlib import Path

MAGIC = b"CSTL"                                 # app.h APP_BACKUP_MAGIC
V1_IDS = [0, 3, 4] + list(range(5, 21))         # OBJ_SETTINGS, OBJ_PRESETS0/1, OBJ_PROJ0 + 0..15
V2_IDS = V1_IDS + list(range(21, 45))           # and OBJ_SCN0 + 0..23
V3_IDS = V2_IDS + list(range(45, 109))          # and OBJ_SCN5 + 0..63 (app.h APP_BACKUP_OBJS, in order)
IDS = {1: V1_IDS, 2: V2_IDS, 3: V3_IDS}


def records(data):
    """(version, flags, [(id, payload)]): the whole backup checked"""
    if len(data) < 20 or data[:4] != MAGIC:
        raise SystemExit("not a COASTLINE backup (magic CSTL)")
    version, count, flags, hcrc = struct.unpack_from("<HHII", data, 4)
    if zlib.crc32(data[:12]) != hcrc:
        raise SystemExit("the backup's head is damaged")
    out, pos = [], 16
    for _ in range(count):
        if pos + 8 > len(data):
            raise SystemExit("the backup is cut short")
        oid, n, crc = struct.unpack_from("<HHI", data, pos)
        body = data[pos + 8:pos + 8 + n]
        if len(body) != n or zlib.crc32(body) != crc:
            raise SystemExit(f"object {oid} is damaged or cut short")
        out.append((oid, body))
        pos += 8 + n
    if pos + 4 != len(data) or struct.unpack_from("<I", data, pos)[0] != zlib.crc32(data[:pos]):
        raise SystemExit("the backup's CRC does not match")
    return version, flags, out


def image(version, flags, recs):
    head = MAGIC + struct.pack("<HHI", version, len(recs), flags)
    out = bytearray(head + struct.pack("<I", zlib.crc32(head)))
    for oid, body in recs:
        out += struct.pack("<HHI", oid, len(body), zlib.crc32(body)) + body
    out += struct.pack("<I", zlib.crc32(bytes(out)))
    return bytes(out)


def upgrade(data):
    """(an image as version 3, the version it was): a version-3 one as it is"""
    version, flags, recs = records(data)
    if version not in IDS or [r[0] for r in recs] != IDS[version]:
        raise SystemExit(f"version {version} with {len(recs)} objects: not one this tool knows")
    if version == 3:
        return data, 3
    return image(3, flags, recs + [(i, b"") for i in V3_IDS[len(recs):]]), version


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    out, was = upgrade(src.read_bytes())
    records(out)                                # (what it wrote checks out)
    dst.write_bytes(out)
    print(f"{dst}: " + (f"version {was} made version 3 (the new scenes' objects absent)" if was < 3 else
                        "already version 3, copied as it is") + f", {len(out)} bytes")


if __name__ == "__main__":
    sys.exit(main())
