# COASTLINE — FM-1 firmware (working name)

Four mono voices modelled on the Make Noise 0-Coast signal path, played by eight independent step-sequencer
lanes, with a per-input patch matrix and live Perform/Macro pages. Runs on the M-VAVE FM-1.

## Source of truth

- `documentation/DESIGN.md` is the feature and UI spec. It decides behaviour. If code and spec disagree, or the
  spec is silent or ambiguous, stop and ask instead of guessing. Section 12 ("Open questions") lists the decisions
  already made; do not reopen them.
- `documentation/slope-calibration.md`: how the hardware Slope tracks pitch (reference for Track = Cal).
- `documentation/manuals.md`: where the 0-Coast manual is. The manual itself is not in the repository; the
  local copy is in `documentation/private/` (git-ignored).

## Layout (same as SM-87)

| Path | What |
| --- | --- |
| `fm1-base/` | Platform, git submodule (MPL-2.0). Do not edit; if the platform needs a change, put a patch in `patches/` and tell me |
| `app/` | The firmware: `app.c` (glue, render, pages), `app.h` (contract, store map), `fm1.toml` |
| `app/dsp/` | One voice: oscillator, overtone, multiply, slope, contour, balance, dynamics, math, random |
| `app/seq/` | Lanes, clock, scales |
| `app/patch/` | Matrix: sources, destinations, normals |
| `app/ui/` | Pages: perform, macro, edit, patch, cables, seq, lanes, lane, glo |
| `app/tests/` | Host simulator scripts |
| `test/` | C unit tests (`test/run.sh` runs all) |
| `build.sh` | fm1-base's `tools/build.py` on `app/` |

Start from fm1-base's `template/` (copy it to `app/`), and use `../sm-87` as the reference for how a full
firmware is organised: build.sh, test/run.sh, the workflows, `fm1.toml`, the store map.

## Build and test

    git submodule update --init --recursive
    ./build.sh --host                       # host simulator: app/build/host
    app/build/host/coastline_host app/tests/basic.txt app/build/host
    ./build.sh --web                        # browser emulator: app/build/emu
    ./build.sh                              # device package: app/build/coastline.fwsc (JieLi toolchain + AC79 SDK)
    test/run.sh                             # unit tests, then the simulator scripts

Python tools in `.venv` (Pillow, numpy, mido), as in SM-87.

## Hardware and platform limits

- Audio: 44,117.6 Hz (not 44.1 kHz: 0.7 cents apart; use `COAST_FS` in `app/dsp/coast.h`), `APP_BLOCK` frames per `app_render` call (template: 256 = 5.8 ms). UI in `app_frame` (~60/s).
  Never draw or touch flash in the render; never do DSP in the frame.
- CPU: 360 MHz, single-precision FPU only. No `double` anywhere: no double literals (`0.5f`, not `0.5`), no
  `sin`/`exp`/`pow` (use `sinf`/`expf`/`powf` or tables). The build flags a soft-double routine in the image.
- Second core available (`cpu2 = true`, fm1-base `docs/SECOND-CORE.md`): the render must also work on one core.
- Measure with `plat_cpu_pct` and `plat_xruns`, and the render's own time from `plat_ticks24` for the peak (fm1-base
  has no `plat_cpu_peak_pct`); show them on a debug line on the GLO page.
- Memory: 96 KB `.data`/`.bss`, 336 KB pool for big buffers (fm1-base README, "What each costs").
- Controls: K1–K4, SELECT, PRESETS, ALGORITHM, MASTER; buttons PLAY, REC, HOME, SCL, ENV, LFO, EDIT, GLO, SAVE,
  ARP, SEQ, FX, OCT−, OCT+; 27 keys (16 white, 11 black). Do not rely on encoder push.

## DSP rules

- Model behaviour, not circuits. Signals inside a voice are floats in "volts" (1.0f = 1 V) so the spec's numbers
  (Slope 0–8 V, 1V/Oct) map directly.
- The wavefolder (Multiply) and Overtone need alias control (oversampling or polyBLAMP-style); measure its cost
  before choosing.
- Matrix: audio-rate for audio destinations (Lin FM, Balance input), block-rate (or a few times per block) for
  the rest, unless measurements say otherwise. Feedback paths get a one-block delay.
- Parameter changes from the UI are smoothed in the render (no zipper noise).

## Working rules

- Milestones in this order. Do not start the next before the current one runs in the host simulator with tests:
  1. One voice, hard-coded notes, CPU measured on the device (report the number). No FM-1 yet: the BENCH page's
     AUTO run gives the number when the hardware arrives.
  2. Four voices with normals; voice EDIT pages.
  3. Lanes A/B, clock, SEQ and LANES pages; keyboard mode (SCL) and MIDI notes playing voices 1–4.
  4. Patch matrix, PATCH and CABLES pages.
  5. Perform page, Macro pages with learn.
  6. Saving: projects, voice presets.
  7. FX: mixer page and the shared send (delay and reverb), chosen from the four voices' CPU numbers.
- Plan first for each milestone (files, data structures, what the tests check), then implement.
- Every DSP block gets a unit test in `test/` (e.g. Slope period vs 1V/Oct in Lock mode; Contour stages; EOC/EON
  timing). Every page gets a simulator script in `app/tests/`.
- Keep `app/docs/MANUAL.md` in step with what is implemented.
- Licence: MPL-2.0, like SM-87. Do not copy code from GPL firmwares (Felucca, Melodee, KARMA, ...): read them for
  ideas only.
- Do not use "0-Coast" or "Make Noise" in the firmware's name, USB names or screens. "Inspired by" in the
  manual is fine.
