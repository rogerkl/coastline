# COASTLINE

COASTLINE turns the M-VAVE FM-1 into four West Coast mono voices, played by eight independent step-sequencer lanes,
with a patch matrix and live Perform and Macro pages. Each voice is inspired by the Make Noise 0-Coast's signal path.

**This is a development build (milestone 1).** It has one voice, played by a hard-coded pattern, the keys and MIDI,
and two temporary pages: VOICE to set the voice and BENCH to measure what it costs. The lanes, the four voices, the
matrix and the Perform and Macro pages come in later milestones (DESIGN.md, CLAUDE.md).

![The VOICE page: the voice's parameters in a list, the selected one lit, the pattern on](img/screen-voice.png "VOICE")

---

## Contents

1. Install
2. The voice
3. The VOICE page
4. The BENCH page
5. Playing it
6. Saving
7. What is not there yet

---

## 1. Install

Build the package with `./build.sh` (app/build/coastline.fwsc) and install it with fm1-base's installer page or
`python3 fm1-base/tools/fm1_install.py app/build/coastline.fwsc`. The installer can put M-VAVE's own firmware back.

To try it without an FM-1, build the host simulator (`./build.sh --host`) or the browser emulator
(`./build.sh --web`).

## 2. The voice

One voice follows the 0-Coast's path: a triangle-core **oscillator** (Triangle and Square), **Overtone**, **Multiply**,
**Balance** between the fundamental and the overtones, and **Dynamics**, a low-pass gate. Two function generators
shape it: **Slope** (rise and fall, no sustain, can cycle) and **Contour** (Onset, Sustain, Decay).

What is wired inside the voice, as on the 0-Coast:

- The pattern's (or key's) pitch goes to the oscillator, its gate to Contour.
- Slope modulates Multiply (through MULTIPLY CV) and is blended into the audio at the top of OVERTONE.
- Contour opens Dynamics. The Triangle is the fundamental side of Balance.

Signals are modelled in volts, as on the hardware: Triangle and Square ±5 V, Slope and Contour 0–8 V.

Some ranges and curves are not given in the 0-Coast's manual. They are first guesses for now, to be tuned against
measurements of a real 0-Coast: Slope's and Contour's time ranges, the shape of Overtone and Multiply, and the
low-pass gate's curve.

### Slope as an oscillator: TRACK

TRACK sets how Slope follows pitch. In this build, Slope follows the note that is playing whenever TRACK is not OFF.

- **OFF**: Slope is an envelope or LFO. RISE and FALL are times.
- **CAL**: as the 0-Coast after its calibration. Slope sounds the note exactly when RISE is at its minimum, FALL at
  50 % and SLOPE RESPONSE linear. Moving them detunes it: FALL then reads how far off it is, in cents.
- **LOCK**: Slope always sounds the note. RISE sets its shape, from a falling saw through a triangle to a rising
  ramp. FALL sets an interval from −24 to +24 semitones, so Slope can sit a fifth or an octave above the oscillator.
  SLOPE RESPONSE only bends the shape.

CAL and LOCK keep Slope cycling. Turn OVERTONE to the top to hear a tracked Slope in the sound with no patching.

![The VOICE page with TRACK at LOCK: RISE reads as a skew, FALL as an interval](img/screen-lock.png "TRACK at LOCK")

## 3. The VOICE page

Press **EDIT**. Every parameter of the voice is in one list.

| Control | Does |
| --- | --- |
| SELECT | Picks a row |
| K1 | Sets the row's value |
| K2 | Sets it finely (with TRACK at CAL, FALL moves about 2 cents a step) |
| OCT− / OCT+ | Shift the keys an octave (−2 to +2) |

| Row | What |
| --- | --- |
| PITCH, FINE | The oscillator's pitch: ±36 semitones, ±100 cents |
| LIN FM | Lin FM input level. Above 80 % the FM bus overdrives and the pitch stops tracking (with LIN FM OVERDRIVE on) |
| OVERTONE | The overtone, from odd through even to Slope blended in at the top |
| OVERTONE CV | Overtone's CV attenuator (no CV in this build) |
| MULTIPLY, MULTIPLY CV | The wavefolder, and how much Slope moves it (−100 % to +100 %) |
| RISE, FALL, SLOPE RESPONSE | Slope: times (or skew and interval in LOCK), and log, linear or expo |
| CYCLE, TRACK | Slope cycles; how it follows pitch (above) |
| ONSET, SUSTAIN, DECAY, CONTOUR RESPONSE | Contour: linear to expo; expo is also faster |
| BALANCE | Fundamental (0 %) to Overtone path (100 %) |
| DYNAMICS | How far Contour opens the low-pass gate |
| MATH CH2 | Voltage Math's offset (no patching in this build) |
| LEVEL, PAN | The voice's output |
| LIN FM OVERDRIVE | On: Lin FM above 80 % overdrives (global) |

## 4. The BENCH page

Press **GLO**. The top line is the debug line: **CPU** (the platform's load), **PEAK** (the worst block of the last
second, in % of a block's time), **XRUN** (blocks that came too late since power-on). Under it, how long the last
block took to render, in microseconds, and the mean.

| Control | Does |
| --- | --- |
| K1 QUALITY | Alias control: NONE, ADAA, 2X, 4X oversampling (2X is the default) |
| K2 COPIES | Render the voice 1 to 4 times, as four voices would cost |
| K3 WORST CASE | An audio-rate Slope into Lin FM and Overtone, Multiply at the top |
| K4 CORES | 1 or 2. With 2, copies 3 and 4 run on the second core. It takes effect at the next start (SAVE first) |
| OCT+ | **AUTO**: measures every quality with 1 to 4 copies, worst case on, 2 seconds each (about 40 seconds) |

AUTO fills the table at the bottom: peak and mean % of a block, quality down, copies across. The same table goes out
over USB: `python3 fm1-base/tools/fm1_remote.py log`.

![The BENCH page: the debug line, the four settings, and AUTO's table](img/screen-bench.png "BENCH")

How the qualities compare on the host (2.5 kHz, Multiply at the top / at half): NONE −17 / −18 dB of aliasing, ADAA
−30 / −39 dB, 2X −54 / −65 dB, 4X −67 / −85 dB, at about 1, 1.1, 2 and 3.5 times the cost of NONE.

## 5. Playing it

- **PLAY** starts and stops the pattern: eight eighths at 120 BPM, around C2 and C3.
- The **keys** play the voice (the last key pressed wins). They take over from the pattern while held.
- **MIDI** notes on any channel, from USB, the TRS jack or Bluetooth, play it the same way.
- **MASTER** sets the volume.

## 6. Saving

**SAVE** keeps the voice's settings, the BENCH settings, the keys' octave and whether the pattern plays. SAVE is lit
while something has changed since the last save.

## 7. What is not there yet

The lanes and the clock, four voices, the patch matrix, the Perform and Macro pages, projects and presets, and the
FX page. The GLO page's character settings beyond Lin FM overdrive, and the four-voice mix's limiter.
