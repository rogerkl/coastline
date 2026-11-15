# COASTLINE

COASTLINE turns the M-VAVE FM-1 into four West Coast mono voices, played by eight independent step-sequencer lanes,
with a patch matrix and live Perform and Macro pages. Each voice is inspired by the Make Noise 0-Coast's signal path.

**This is a development build (milestone 2).** It has the four voices and their EDIT pages, the GLO page, and a BENCH
page that measures what the voices cost. Four hard-coded patterns play the voices until the lanes arrive (milestone
3). The matrix, the Perform and Macro pages and saving projects come in later milestones (DESIGN.md, CLAUDE.md).

![The OSC page of voice 1: the tabs, two periods of the Triangle at C2, and the PITCH, FINE and LIN FM knobs](img/screen-osc.png "OSC")

---

## Contents

1. Install
2. The voices
3. The EDIT pages
4. GLO and BENCH
5. Playing it
6. Saving
7. What is not there yet

---

## 1. Install

Build the package with `./build.sh` (app/build/coastline.fwsc) and install it with fm1-base's installer page or
`python3 fm1-base/tools/fm1_install.py app/build/coastline.fwsc`. The installer can put M-VAVE's own firmware back.

To try it without an FM-1, build the host simulator (`./build.sh --host`) or the browser emulator
(`./build.sh --web`).

## 2. The voices

Each of the four voices follows the 0-Coast's path: a triangle-core **oscillator** (Triangle and Square),
**Overtone**, **Multiply**, **Balance** between the fundamental and the overtones, and **Dynamics**, a low-pass gate.
Two function generators shape it: **Slope** (rise and fall, no sustain, can cycle) and **Contour** (Onset, Sustain,
Decay).

What is wired inside each voice, as on the 0-Coast:

- Its pattern's (or the keys') pitch goes to the oscillator, the gate to Contour. Glide smooths the pitch.
- Slope modulates Multiply (through MULT CV) and is blended into the sound at the top of OVERTONE.
- Contour opens Dynamics. The Triangle is the fundamental side of Balance.
- The clock is Random's clock.

Signals are modelled in volts, as on the hardware: Triangle and Square ±5 V, Slope and Contour 0–8 V.

Some ranges and curves are not given in the 0-Coast's manual. They are first guesses for now, to be tuned against
measurements of a real 0-Coast: Slope's and Contour's time ranges, the shape of Overtone and Multiply, and the
low-pass gate's curve.

The four voices start with different sounds: a bass (voice 1), a tracked Slope an octave up in the overtones (2), a
percussive AD (3) and a high pluck (4).

## 3. The EDIT pages

Press **EDIT**. The top bar shows the voice in its colour and the six pages; the middle a graph; the bottom the four
knobs K1–K4.

| Control | Does |
| --- | --- |
| ALGORITHM | Picks the voice (1–4); the page stays |
| EDIT again, or SELECT | The next (or previous) page |
| ENV | Goes to SLOPE; again, CONTOUR; again, SLOPE |
| K1–K4 | The page's four controls. Turned fast, they move 3 or 8 times as far a detent |
| OCT− / OCT+ | Shift the keys an octave (−2 to +2) |

| Page | K1 | K2 | K3 | K4 | Graph |
| --- | --- | --- | --- | --- | --- |
| OSC | PITCH (±36 semitones) | FINE (±100 cents) | LIN FM | – | the Triangle, the note and its frequency |
| TIMBRE | OVERTONE | OVT CV | MULTIPLY | MULT CV (how much Slope moves Multiply) | the sound, scaled to fill |
| SLOPE | RISE | FALL | RESPONSE (log, linear, expo) | MODE | Slope's shape and its live level |
| CONTOUR | ONSET | SUSTAIN | DECAY | RESPONSE (linear to expo) | Contour's shape and its live level |
| OUT | BALANCE | DYNAMICS | LEVEL | PAN | the sound as it is |
| UTIL | MATH CH2 | GLIDE | – | – | Voltage Math's and Random's outputs |

![The SLOPE page of voice 2 in LOCK: a triangle, the interval +12 semitones](img/screen-slope.png "SLOPE in LOCK")

### Slope's MODE

- **ONE-SHOT**: Slope is an envelope (no trigger reaches it in this build).
- **CYCLE**: an LFO. RISE and FALL are times.
- **CAL**: as the 0-Coast after its calibration. Slope sounds the note exactly when RISE is at its minimum, FALL at
  50 % and RESPONSE linear. Moving them detunes it, and FALL reads how far off it is, in cents (about a cent a
  detent).
- **LOCK**: Slope always sounds the note. RISE sets its shape, from a falling saw through a triangle to a rising
  ramp. FALL sets an interval from −24 to +24 semitones, a semitone a detent. RESPONSE only bends the shape.

In CAL and LOCK Slope follows the voice's note. Turn OVERTONE towards the top to hear it in the sound.

![The CONTOUR page: Onset, Decay to Sustain, the hold and the release](img/screen-contour.png "CONTOUR")

## 4. GLO and BENCH

Press **GLO** for the global settings, and **GLO** again (or SELECT) for BENCH.

![The GLO page: the CPU line, and QUALITY, OVERDRIVE, DRIFT and WOODINESS](img/screen-glo.png "GLO")

The top line is the debug line: **CPU** (the platform's load), **PEAK** (the worst block of the last second, in % of
a block's time), **XRUN** (blocks that came too late since power-on). Under it, how long the last block took, in
microseconds, the mean and the cores in use.

| GLO | Does |
| --- | --- |
| K1 QUALITY | Alias control for all voices: NONE, ADAA, 2X (the default), 4X |
| K2 OVERDRIVE | On: LIN FM above 80 % overdrives the FM, and the pitch stops tracking |
| K3 DRIFT | Each voice's pitch wanders a little, slowly, on its own (up to ±6 cents at 100 %) |
| K4 WOODINESS | Dynamics closes slowly, like a vactrol low-pass gate: a tail of up to about a second at 100 % |

| BENCH | Does |
| --- | --- |
| K1 QUALITY | As on GLO |
| K2 VOICES | How many voices are rendered (1–4), to see what each costs |
| K3 WORST CASE | An audio-rate Slope into Lin FM and Overtone, Multiply at the top, on every voice |
| K4 CORES | 1 or 2. With 2, voices 3 and 4 run on the second core. It takes effect at the next start (SAVE first) |
| OCT+ | **AUTO**: every quality with 1 to 4 voices, worst case on, 2 seconds each (about 40 seconds) |

AUTO fills the table at the bottom: peak and mean % of a block, quality down, voices across. The same table goes out
over USB: `python3 fm1-base/tools/fm1_remote.py log`.

How the qualities compare on the host (one voice at 2.5 kHz, Multiply at the top / at half): NONE −17 / −18 dB of
aliasing, ADAA −30 / −39 dB, 2X −54 / −65 dB, 4X −67 / −85 dB, at about 1, 1.1, 2 and 3.5 times the cost of NONE. A
silent voice costs much less: it skips everything after its oscillator.

## 5. Playing it

- **PLAY** starts and stops the four patterns. They step together, in eighths at 120 BPM, but are 8, 5, 7 and 3
  steps long, so they drift against each other.
- **PLAY held + white keys 1–4** turn a voice's pattern off and on (PLAY then leaves the transport alone).
- The **keys** play the selected voice (the last key pressed wins) and take over its pattern while held.
- **MIDI** notes on any channel, from USB, the TRS jack or Bluetooth, play the selected voice the same way.
- **MASTER** sets the volume. Each voice at full level peaks at about −6 dBFS; a soft clipper keeps the four together
  under full scale.

## 6. Saving

**SAVE** keeps all four voices, the GLO and BENCH settings, the keys' octave and which patterns play. SAVE is lit
while something has changed since the last save. (Projects and voice presets come in milestone 6.)

## 7. What is not there yet

The lanes and the clock, the patch matrix, the Perform and Macro pages, projects and presets, MIDI channels 1–4 for
voices 1–4, and the FX page.
