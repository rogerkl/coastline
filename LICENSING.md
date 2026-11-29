# Licensing

**COASTLINE is MPL-2.0** (the full text is in `LICENSE`), file by file: its source files carry an
`SPDX-License-Identifier: MPL-2.0` header. If you change one of them and distribute it, publish your change to that
file under MPL-2.0. Files of your own that you combine with COASTLINE may use any licence.

| What | Licence | Where |
| --- | --- | --- |
| COASTLINE's code, tools, tests and documentation | MPL-2.0, Copyright (C) 2026 Roger Klaveness | `app/`, `tools/`, `test/`, `documentation/`, `README.md`, `CLAUDE.md` |
| The two illustrations of a COASTLINE desktop unit, made with Google's Gemini image model from Roger Klaveness's prompt (brand marks on the modules behind it painted out) | MPL-2.0, as the rest | `app/docs/img/coastline-gemini.webp`, `coastline-gemini-2.webp` |
| fm1-base, the platform COASTLINE is built on | MPL-2.0 (its `LICENSING.md` lists its parts' origins) | `fm1-base/`, a git submodule |
| felucca-bsp, fm1-base's board support | MPL-2.0 | `fm1-base/bsp/`, a git submodule of fm1-base |

## What a firmware package holds

A firmware package (`coastline.fwsc`, `coastline-X.Y.fwsc`) is built from COASTLINE, fm1-base and felucca-bsp, which
are all MPL-2.0, with these parts under the Apache License 2.0 (`fm1-base/LICENSES/Apache-2.0.txt`):

- Three files from JieLi's AC79 SDK, which every FM-1 package needs: `uboot.boot`, `cfg_tool.bin` and
  `eq_cfg_hw.bin`, Copyright (c) Zhuhai Jieli Technology Co., Ltd. The build reads them from an SDK checkout, and they
  are never in this repository.
- Bluetooth MIDI runs on fm1-base's own Bluetooth stack (`ble_stack = "own"`), so none of JieLi's binary Bluetooth
  or WiFi libraries are in it (the build checks this). That stack's radio start-up and calibration, and a few parts
  of its Bluetooth shim, repeat JieLi's AC79 SDK and M-VAVE's stock firmware under Apache-2.0; fm1-base's
  `LICENSING.md` lists them, and each file's header says which parts.

The browser emulator's screen reader voice, eSpeak NG, is GPL-3.0-or-later. It is a separate program that the
emulator's page loads, and it is not part of COASTLINE.

## Not in this repository

COASTLINE's voices are inspired by the Make Noise 0-Coast, whose manual is Make Noise's, under their copyright.
[documentation/manuals.md](documentation/manuals.md) says where to find it and the FM-1's, and which of their sections
the design follows. COASTLINE's own documents describe the behaviour in their own words; the measurements in
`documentation/0coast-measurements.md` are of the author's own 0-Coast.

Make Noise and 0-Coast are trademarks of Make Noise, and M-VAVE and FM-1 of their owners. COASTLINE is not affiliated
with either.
