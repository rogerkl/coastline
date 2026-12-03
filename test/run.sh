#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
# COASTLINE's host tests: the DSP's float discipline, the C unit tests, then the app's scripts in fm1-base's host
# simulator.
#   test/run.sh            (from anywhere; Python with Pillow and numpy: .venv, or PYTHON=...)
set -e
cd "$(dirname "$0")/.."
PY="${PYTHON:-}"
[ -n "$PY" ] || { [ -x .venv/bin/python ] && PY="$(pwd)/.venv/bin/python"; } || true
[ -n "$PY" ] || PY=python3
CC="${CC:-cc}"
mkdir -p build/test

# no double in the DSP: no promotion to double, no conversion from it (the device build checks the image as well)
$CC -fsyntax-only -std=c99 -Wall -Wextra -Wdouble-promotion -Wfloat-conversion -Werror -DPLAT_HOST \
    -Ifm1-base/include app/dsp/*.c app/seq/*.c app/patch/*.c app/macro/*.c app/proj/*.c app/fx/*.c app/lfo/*.c

# the unit tests: test/NAME_test.c with the sources in test/NAME_test.deps (the device has no fused multiply-add)
CFLAGS="-O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wno-unused-function -DPLAT_HOST -Iapp/dsp -Iapp/seq -Iapp/patch -Iapp/macro -Iapp/proj -Iapp/fx -Iapp/lfo -Ifm1-base/include"
for t in test/*_test.c; do
    n=$(basename "$t" .c)
    extra=""
    [ -f "test/$n.deps" ] && extra=$(cat "test/$n.deps")
    $CC $CFLAGS -o "build/test/$n" "$t" $extra -lm
    "build/test/$n"
done

# the host simulator and the scripts
(cd fm1-base && "$PY" tools/build.py ../app --host >../build/test/host_build.log 2>&1) || { cat build/test/host_build.log; exit 1; }
# the projects and presets over USB script (decision 48): its files are this build's, read from the simulator
"$PY" -I test/gen_files_test.py
for s in app/tests/*.txt; do
    [ "$(basename "$s")" = screens.txt ] && continue      # the manual's screenshots, not a test
    out=$(app/build/host/coastline_host "$s" app/build/host 2>&1) || { echo "$out" | grep -E "FAIL|fail" ; echo "FAILED: $s"; exit 1; }
    echo "$out" | grep -q "EXPECTATIONS FAILED" && { echo "$out" | grep -E "FAIL"; echo "FAILED: $s"; exit 1; }
    echo "$(basename "$s"): $(echo "$out" | tail -1)"
done
# a backup from before the scenes made this firmware's (tools/backup_upgrade.py), against project.txt's backup
"$PY" test/backup_test.py app/build/host/coastline.bak
# the projects and presets as files over USB, through fm1-base's tools/fm1_companion.py (decision 48)
"$PY" -I test/files_test.py
# the PROJECTS page's file checks, on the files gen_files_test.py kept (node, when there is one)
if command -v node >/dev/null 2>&1; then node test/projects_page_test.mjs; else echo "projects_page_test: no node, skipped"; fi
echo "test/run.sh: all passed"
