#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""tools/backup_upgrade.py (DESIGN.md decisions 33, 46): an older backup (version 1: the 19 objects; version 2: 43)
made version 3 is the firmware's backup of the same objects with the new ones absent; a version-3 one stays as it is;
a damaged one or another version is refused. The version-3 backup is the one app/tests/project.txt wrote.

    python3 test/backup_test.py app/build/host/coastline.bak      (test/run.sh)"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import backup_upgrade as bu  # noqa: E402

fails = checks = 0


def check(ok, what):
    global fails, checks
    checks += 1
    if not ok:
        fails += 1
        print("FAIL", what)


def refused(data):
    try:
        bu.upgrade(data)
    except SystemExit:
        return True
    return False


v3 = Path(sys.argv[1]).read_bytes()
version, flags, recs = bu.records(v3)
check(version == 3 and [r[0] for r in recs] == bu.V3_IDS, "the firmware's backup: version 3, its 107 objects in order")
check(any(r[1] for r in recs[3:19]), "the firmware's backup has projects (project.txt saved slots)")
# (the older backups' scene objects given contents of their own: the tool keeps them as they are)
recs = recs[:19] + [(i, bytes([i]) * (8 + i)) for i in bu.V3_IDS[19:]]
v1 = bu.image(1, flags, recs[:19])
up, was = bu.upgrade(v1)
want = bu.image(3, flags, recs[:19] + [(i, b"") for i in bu.V3_IDS[19:]])
check(was == 1 and up == want, "version 1 made version 3: its 19 objects as they were, the scenes' 88 absent")
v2 = bu.image(2, flags, recs[:43])
up2, was2 = bu.upgrade(v2)
want2 = bu.image(3, flags, recs[:43] + [(i, b"") for i in bu.V3_IDS[43:]])
check(was2 == 2 and up2 == want2, "version 2 made version 3: its 43 objects as they were, scenes 5..12's 64 absent")
check(bu.records(up)[0] == 3 and bu.records(up2)[0] == 3, "what it makes checks out")
check(bu.upgrade(v3) == (v3, 3), "a version-3 backup stays as it is")
bad = bytearray(v1)
bad[len(bad) // 2] ^= 1
check(refused(bytes(bad)), "a damaged byte: refused")
check(refused(bu.image(4, flags, recs[:19])), "another version: refused")
check(refused(bu.image(1, flags, recs[:18])), "version 1 with other objects: refused")
check(refused(bu.image(2, flags, recs[:19])), "version 2 with version 1's objects: refused")
check(refused(v1[:-5]), "cut short: refused")
print(f"backup: {checks} checks, {'FAILED' if fails else 'all passed'}")
sys.exit(1 if fails else 0)
