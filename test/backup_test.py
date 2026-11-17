#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""tools/backup_upgrade.py (DESIGN.md decision 33): a backup from before the scenes (version 1: the 19 objects) made
version 2 is the firmware's backup of the same objects with the scenes' 24 absent; a version-2 one stays as it is; a
damaged one or another version is refused. The version-2 backup is the one app/tests/project.txt wrote.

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


v2 = Path(sys.argv[1]).read_bytes()
version, flags, recs = bu.records(v2)
check(version == 2 and [r[0] for r in recs] == bu.V2_IDS, "the firmware's backup: version 2, its 43 objects in order")
check(any(r[1] for r in recs[19:]), "the firmware's backup has scenes (project.txt saved slots)")
v1 = bu.image(1, flags, recs[:19])
up, was = bu.upgrade(v1)
want = bu.image(2, flags, recs[:19] + [(i, b"") for i in bu.V2_IDS[19:]])
check(was == 1 and up == want, "version 1 made version 2: its 19 objects as they were, the scenes' 24 absent")
check(bu.records(up)[0] == 2, "what it makes checks out")
check(bu.upgrade(v2) == (v2, 2), "a version-2 backup stays as it is")
bad = bytearray(v1)
bad[len(bad) // 2] ^= 1
check(refused(bytes(bad)), "a damaged byte: refused")
check(refused(bu.image(3, flags, recs[:19])), "another version: refused")
check(refused(bu.image(1, flags, recs[:18])), "version 1 with other objects: refused")
check(refused(v1[:-5]), "cut short: refused")
print(f"backup: {checks} checks, {'FAILED' if fails else 'all passed'}")
sys.exit(1 if fails else 0)
