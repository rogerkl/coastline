#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""fm1-base's USB-MIDI tools (fm1_remote.py, fm1_install.py, ...) from WSL, which cannot see the FM-1's USB-MIDI
port: run with a Windows Python that has mido (python-rtmidi has no wheel for Python 3.14 and does not build), and
tools/winmm_mido.py as mido's backend. From WSL:

  cd /mnt/c/Users/$USER
  WINPY=/mnt/c/Users/$USER/AppData/Local/coastline-measure/venv/Scripts/python.exe   # (a venv with mido)
  $WINPY "$(wslpath -w tools/fm1_win.py)" fm1_remote --port "COASTLINE FM-1" log
  $WINPY "$(wslpath -w tools/fm1_win.py)" fm1_install app/build/coastline.fwsc --port "COASTLINE FM-1"

The first argument names the tool in fm1-base/tools; the rest go to it. Paths among them may be WSL paths
(/home/...): they are turned into Windows ones. On Windows itself, run it with any Python that has mido."""
import os
import runpy
import sys

import mido

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, "..", "fm1-base", "tools")


def win_path(a):
    """a WSL path given to a Windows Python: \\\\wsl.localhost\\DISTRO\\... (WSL_DISTRO_NAME, else Ubuntu)"""
    if os.name == "nt" and a.startswith("/") and not a.startswith("//"):
        distro = os.environ.get("WSL_DISTRO_NAME", "Ubuntu")
        return "\\\\wsl.localhost\\" + distro + a.replace("/", "\\")
    return a


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    sys.path.insert(0, HERE)                     # (winmm_mido)
    sys.path.insert(0, TOOLS)                    # (fm1ports and the tool's own imports)
    mido.set_backend("winmm_mido")
    tool = sys.argv[1].removesuffix(".py")
    sys.argv = [os.path.join(TOOLS, tool + ".py")] + [win_path(a) for a in sys.argv[2:]]
    runpy.run_path(sys.argv[0], run_name="__main__")


if __name__ == "__main__":
    main()
