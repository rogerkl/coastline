# COASTLINE

![An illustration of COASTLINE as a cream desktop synthesizer with wooden cheeks and a small colour screen, on a desk by a window to the sea, modular synthesizers with patch cables behind it](app/docs/img/coastline-gemini.webp)

*COASTLINE as a desktop unit might look: an illustration, made with an image generator. It runs on the M-VAVE FM-1,
which looks different.*

A firmware for the M-VAVE FM-1: **four West Coast mono voices**, played by **eight polymetric step-sequencer lanes**,
with a **patch matrix** and live **Perform** and **Macro** pages. Each voice is inspired by the Make Noise 0-Coast's
signal path, and its laws are tuned to measurements of a real one. It is built on
[fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0, a git submodule here) and felucca-bsp.

**Status: runs on the FM-1** (since 2026-11-28), on both its cores, as well as in fm1-base's host simulator and
browser emulator.

- **[The site](https://rogerkl.github.io/coastline/)**: the [installer](https://rogerkl.github.io/coastline/install/)
  (Chrome or Edge, the FM-1 by USB), the [emulator](https://rogerkl.github.io/coastline/emu/), the
  [manual](https://rogerkl.github.io/coastline/manual/) ([app/docs/MANUAL.md](app/docs/MANUAL.md) here) and
  [projects and presets](https://rogerkl.github.io/coastline/projects/): the FM-1's projects and voice presets as files
  on your computer, one at a time or all in a zip.
- **[Releases](https://github.com/rogerkl/coastline/releases)**: the firmware packages, built and signed on GitHub.

## What it does

- **The voices**: a triangle-core oscillator, Overtone, Multiply (a wavefolder), Balance between the fundamental and
  the overtones, and Dynamics, a low-pass gate; Slope (an envelope, LFO or second oscillator) and Contour (an
  envelope); a four-band EQ each. QUALITY sets the oversampling: NONE, ADAA, 2X (the default) or 4X.
- **The lanes**: two a voice, up to 64 steps each, each with its own length, division, direction and swing, so they
  drift against each other and meet again. Lane A plays the voice; lane B triggers Slope, plays it as a second
  oscillator following A, or runs free. Keyboard mode, step and live recording, MIDI notes and MIDI clock in.
- **The patch matrix**: any voice's outputs, the lanes, the clock, MIDI and four LFOs into each voice input, the
  normals as on the original, and the mix's level, pan and send as rows too.
- **Perform and Macro**: HOME's Perform page plays the voice's knobs live; eight Macro pages of four knobs, each
  driving up to four parameters, cable amounts or FX knobs it learns.
- **Scenes**: twelve a project, each its own eight lanes and up to sixteen parameter locks, switched at the bar, the
  step or the end of lane 1A.
- **FX**: a mixer, and a send to a ping-pong delay into a plate reverb.
- **Projects**: eight slots, two of them holding examples until saved over, the DEMO, 32 voice presets; each slot and
  preset as a file over USB, and a whole backup. MIDI over USB and Bluetooth.

**The manual**, [app/docs/MANUAL.md](app/docs/MANUAL.md) (also on the [site](https://rogerkl.github.io/coastline/manual/)),
has the controls and the pages. [documentation/DESIGN.md](documentation/DESIGN.md) is the design, with the decisions
made along the way.

COASTLINE is MPL-2.0 ([LICENSING.md](LICENSING.md)).

## Other firmwares

COASTLINE keeps its projects, voice presets and settings in the FM-1's flash, in the area where fm1-base firmwares
keep their own data. **It can't read another firmware's projects or samples**, and when it saves it may write over
another firmware's data there, just as another firmware may write over COASTLINE's. Before you switch to another
firmware, save a backup of COASTLINE's projects (the site's [backup page](https://rogerkl.github.io/coastline/backup/),
with the FM-1 connected by USB), and back up the other firmware's data the way it offers; restore it when you come
back. Sending COASTLINE a project or preset over USB also writes the first 44 KB of the flash's spare area above the
update's staging (fm1-base's XDATA1, 0xE5000), where a file waits until it has all come and checked out.

## Layout

| | |
|---|---|
| `app/` | The firmware: `app.c` (glue, render, pages), `app.h` (contract, store map), `files.c` (projects and presets over USB), `fm1.toml` |
| `app/dsp/` | One voice: oscillator, overtone, multiply, slope, contour, balance, dynamics, the EQ |
| `app/seq/` | Lanes, clock, scales, scenes |
| `app/patch/` | The matrix: sources, destinations, normals |
| `app/macro/`, `app/lfo/`, `app/fx/` | The macros, the four LFOs, the mixer, delay and reverb |
| `app/proj/` | Projects, voice presets, the DEMO and the examples (made from backups by `tools/demo_from_backup.py`); `projfile.c` their files |
| `app/ui/` | The pages; `expect.c` the host scripts' checks |
| `app/bench/` | BENCH's CPU probe |
| `app/tests/` | Scripts for the host simulator (`screens.txt` makes the manual's pictures) |
| `app/docs/` | The manual, `MANUAL.md`, and its pictures (`img/`) |
| `app/site/` | The site's front page, `landing.md` (fm1-base's `tools/make_site.py` makes the site), and the projects and presets page, `projects/` |
| `test/` | C unit tests for every DSP block, the sequencer, the matrix and the store; `run.sh` runs them all, then the scripts |
| `tools/` | The video of the DEMO (`demo_video/`), backups into the DEMO's data, the measurement tools for the 0-Coast |
| `documentation/` | `DESIGN.md`, the 0-Coast's measurements and the Slope's calibration |
| `patches/bsp/` | felucca-bsp's change (fm1-base's `bsp/`), until it is in felucca-bsp: USB audio at 48 kHz on the host's clock |

## Building and testing

    git clone --recursive https://github.com/rogerkl/coastline.git
    cd coastline
    for p in patches/bsp/*.patch; do git -C fm1-base/bsp apply "../../$p"; done   # (below)
    ./build.sh --host                       # host simulator: app/build/host
    app/build/host/coastline_host app/tests/basic.txt app/build/host
    ./build.sh --web                        # browser emulator: app/build/emu (Emscripten)
    ./build.sh                              # device package: app/build/coastline.fwsc (JieLi toolchain + AC79 SDK)
    test/run.sh                             # unit tests, then the simulator scripts

The Python tools want Pillow, numpy and mido (a `.venv`, or `PYTHON=...`). Releases are built on GitHub by the shared
FM-1 builder (`.github/workflows/release.yml`), from a `v*` tag.

`patches/bsp/felucca-bsp-uac-48k-host-clock.patch` (SM-87's, the same file) changes felucca-bsp's `chip/usb.c`, and
`app.h` turns it on with `FELUCCA_UAC_HOST_CLOCK` and `FM1B_UAC_48K`. The FM-1 is recorded over USB at 44.1 or 48 kHz
on the computer's or phone's clock. At its own crystal's 44,117.6 Hz, an Android phone's recordings clicked. At the
host's 44.1 kHz every tenth packet is 45 frames, and the phone's own audio path (its camera apps) took 44 of them: a
click pair every 10 ms. At 48 kHz every packet is 48 frames. felucca-bsp did the host's clock at 44.1 kHz only; the
patch adds 48 kHz, and its tests (`tests/uac_test.c`, `tests/run_usb_host_tests.sh`) check it. `app.h` also sets
`FM1B_UAC_DEEP`, which keeps a whole block more in the USB ring (5.8 ms more latency). The ring is filled when a render
ends, and COASTLINE's renders take longer than the ring held. On the host's clock, the loop then learned the ring's
running dry as a clock difference, and held tones warbled: a 3.3 Hz pitch sawtooth, 33 cents peak to peak.

## Credits

Built on fm1-base and felucca-bsp, from Felucca by Leo Kuroshita (Hügelton Instruments). The voices follow the Make
Noise 0-Coast's signal path; the LFOs follow Xaoc Devices' Batumi.

M-VAVE and FM-1 are trademarks of their owners. Make Noise and 0-Coast are trademarks of Make Noise. COASTLINE is not
affiliated with either.
