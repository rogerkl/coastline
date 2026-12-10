# COASTLINE

COASTLINE turns the M-VAVE FM-1 into four West Coast mono voices, played by eight independent step-sequencer lanes,
with a patch matrix and live Perform and Macro pages. Each voice is inspired by the Make Noise 0-Coast's signal path.

**This is a development build (milestone 7).** It has the four voices with an EQ each and their EDIT and ENV pages, the eight lanes with the
SEQ, LANES and LANE pages, keyboard mode and recording, MIDI clock in and MIDI notes, the patch matrix with the PATCH and
CABLES pages, the Perform page and eight Macro pages with learn, twelve scenes a project (with scene locks), projects and
voice presets (with names, voice and lane copy, and a backup over USB), the FX mixer with a shared delay and plate reverb, and GLO with a BENCH page that measures
what it all costs. It runs on the FM-1 on both its cores; at QUALITY 2X, the default, the DEMO peaks at about 77 % of a block
(section 9).

![The OSC page of voice 1: the tabs, two periods of the Triangle at C2, and the PITCH, FINE and LIN FM knobs](img/screen-osc.png "OSC")

---

## Contents

1. Install
2. The voices
3. The lanes
4. The voice pages: EDIT and ENV
5. SEQ, LANES and LANE
6. The keys, SCL and REC
7. The patch matrix: PATCH and CABLES
8. HOME: Perform, Macro and scenes
9. GLO
10. Projects and presets
11. FX: the mixer, the delay and the reverb
12. What is not there yet

---

## 1. Install

Install it from the [site](https://rogerkl.github.io/coastline/)'s installer page in Chrome or Edge, with the FM-1
connected by USB, or download the package from the
[releases](https://github.com/rogerkl/coastline/releases) and install it with
`python3 fm1-base/tools/fm1_install.py coastline-X.Y.fwsc`. The installer can put M-VAVE's own firmware back.

To try it without an FM-1, open the site's [emulator](https://rogerkl.github.io/coastline/emu/). From the source
([github.com/rogerkl/coastline](https://github.com/rogerkl/coastline)), `./build.sh` builds the package
(app/build/coastline.fwsc), `./build.sh --host` the host simulator and `./build.sh --web` the browser emulator.

## 2. The voices

Each of the four voices follows the 0-Coast's path: a triangle-core **oscillator** (Triangle and Square),
**Overtone**, **Multiply**, **Balance** between the fundamental and the overtones, and **Dynamics**, a low-pass gate.
Two function generators shape it: **Slope** (rise and fall, no sustain, can cycle) and **Contour** (Onset, Sustain,
Decay).

What is wired inside each voice, as on the 0-Coast:

- Lane A's pitch goes to the oscillator, its gate to Contour. Glide smooths the pitch.
- Lane B reaches Slope by its role (section 3).
- Slope modulates Multiply (through MULT CV) and is blended into the sound at the top of OVERTONE.
- Contour opens Dynamics. The Triangle is the fundamental side of Balance.
- The clock (16ths) is Random's clock.

After the voice's output comes a DC blocker (a high-pass at 5 Hz, so a Slope into BAL IN doesn't push the sound off
centre), then its **EQ** (section 4), LEVEL, PAN and the FX send. Cables from the voice's DYN output take the sound
before both, offset and all.

Signals are modelled in volts, as on the hardware: Triangle and Square ±5 V, Slope and Contour 0–8 V.

The ranges and curves come from measuring a real 0-Coast (documentation/0coast-measurements.md), so a knob at the same
position does what it does there:

- **Slope**: a stage from 0.8 ms (fully counter-clockwise) to 5 s (fully clockwise), about three times longer each
  clock hour from 10:00. RESPONSE bends the curve and changes the time with it: full log is about 5 times slower than
  linear, full expo about 6 times faster (the knob shows LOG, LIN and EXP; LIN is in its middle).
- **Contour**: ONSET from about 2 ms to 5 s, DECAY from about 6 ms to 44 s (2 s at 12:00); the Onset always runs to the
  top, whatever the gate. SUSTAIN at full holds about 9.1 V, above the Onset's 8 V, so after the Onset the voltage
  climbs on to it. RESPONSE from linear (fully counter-clockwise) to expo makes both stages much faster and more curved
  (the decay falls fast and then crawls). A note played while the voltage is still high sends the Onset past 8 V.
- **Overtone**: from 7:00 to 10:00 the Triangle is rounded into a sine; then it gets quieter and narrow spikes grow
  where it turns, until at 4:00–5:00 only the spikes are left (a thin, buzzy, bright sound that Multiply makes rich).
  From 3:00 the Slope is added to the sound.
- **Multiply**: fully counter-clockwise passes the sound as it is, a little further rounds it into a sine, then it folds:
  the strongest overtone climbs (the 3rd at 11:00, the 9th at full).
- **Balance**: the even mix is a little before the middle; from 3:00 it is all Overtone.
- **Dynamics**: a one-pole low-pass gate, about 190 Hz to 11 kHz. The level is full from the 0-Coast's 2:00 mark (about
  80 % of the knob with the Contour at its top); above that only the brightness grows.

The four voices start with different sounds: a bass (voice 1), a tracked Slope an octave up in the overtones (2), a
percussive AD (3) and a high pluck (4).

## 3. The lanes

Each voice has two lanes, **A** and **B** (1A, 1B … 4B): eight in all. A lane is a sequence of up to 64 steps that runs
on its own: its own length, division, direction and swing, so lanes of different lengths drift against each other
(polymeter). They all run from one clock, so they meet again exactly.

- **Lane A** plays the voice: its notes are the pitch, its gates open Contour.
- **Lane B** reaches Slope by its **ROLE**:
  - **TRIG**: its gates trigger Slope.
  - **OSC**: Slope follows pitch. With **FOLLOW A** on (the default), Slope tracks lane A's note plus B's note as an
    interval (C3 is unison, so an empty B lane just tracks the voice, whatever scene came before). Off, B's own
    notes. B's gates reset Slope's phase (hard sync).
  - **FREE**: nothing; the lane reaches the voices only through cables (section 7).

A step has a gate, a note, a length (5–100 % of the step, or **TIE**: held into the next step, no new attack), a
probability, a ratchet (1–4 repeats in the step) and a **MOD** value (0–100 %, a modulation source later). A step is a
16th note at ×1; divisions go from ×4 (64ths) to /16 (whole notes), with triplets. MOD is a source in the patch matrix. A lane's CV and MOD move only on a step
that plays, and hold until the next one. An empty B lane (no step that can play) is the exception: it sits at C3 (MOD
0) between gates, so the notes of another scene, or steps you have cleared, do not stay in it. An A lane keeps its
last note, so a release keeps its pitch. Notes are quantised to the lane's scale (or the global one), then transposed and shifted by octaves.

At the first start, each A lane plays a short pattern in eighths (8, 5, 7 and 3 steps). The B lanes are empty; 2B is
in OSC role, so voice 2's Slope tracks its melody.

A project has **twelve scenes**, each its own eight lanes; one plays, and the SEQ, LANES and LANE pages edit it. White
keys 5–16 on the HOME pages switch between them (section 8).

## 4. The voice pages: EDIT and ENV

The selected voice has seven pages on two buttons:
- **EDIT**: OSC, TIMBRE, OUT, EQ and UTIL.
- **ENV**: SLOPE and CONTOUR, the voice's two envelopes.

The top bar shows the voice in its colour and the button's pages, the middle a graph, the bottom the four knobs K1–K4.
Each button keeps its own page: going from one to the other and back brings you back to the page you left.

| Control | Does |
| --- | --- |
| ALGORITHM | Steps through the lanes 1A, 1B, 2A … 4B, and the voice is always the lane's: two detents a voice (section 5) |
| EDIT | EDIT's page as you left it; again, or SELECT, the next (or previous) of OSC, TIMBRE, OUT, EQ, UTIL |
| ENV | ENV's page as you left it (SLOPE at first); again, or SELECT, the other of SLOPE and CONTOUR |
| K1–K4 | The page's four controls. Turned fast, they move 3 or 8 times as far a detent |
| PRESETS | The VOICE PRESETS sheet (section 10) |
| SAVE held + ALGORITHM | Copies the voice into the voice turned to, on release, its lane B's role and FOLLOW A too (section 10) |

The voice's name, if it has one, is at the top right of the graph.

| Button | Page | K1 | K2 | K3 | K4 | Graph |
| --- | --- | --- | --- | --- | --- | --- |
| EDIT | OSC | PITCH (±36 semitones) | FINE (±100 cents) | LIN FM | – | the Triangle, the note and its frequency |
| EDIT | TIMBRE | OVERTONE | OVT CV | MULTIPLY | MULT CV (how much Slope moves Multiply) | the sound, scaled to fill |
| EDIT | OUT | BALANCE | DYNAMICS | LEVEL | PAN | the sound as it is |
| EDIT | EQ | LOW | LO MID | HI MID | HIGH (the bands' gains; SCL held: their frequencies) | the EQ's response |
| EDIT | UTIL | MATH CH2 | GLIDE | – | – | Voltage Math's and Random's outputs |
| ENV | SLOPE | RISE | FALL | RESPONSE (log, linear, expo) | MODE | Slope's shape and its live level |
| ENV | CONTOUR | ONSET | SUSTAIN | DECAY | RESPONSE (linear to expo) | Contour's shape and its live level |

![The SLOPE page of voice 2 in LOCK: a triangle, the interval +12 semitones](img/screen-slope.png "SLOPE in LOCK")

### Slope's MODE

- **ONE-SHOT**: Slope is an envelope, triggered by lane B (TRIG role).
- **CYCLE**: an LFO. RISE and FALL are times.
- **CAL**: as the 0-Coast after its calibration. Slope sounds the note on its Time input (lane B in OSC role) exactly
  when RISE is at its minimum, FALL at 50 % and RESPONSE linear. Moving them detunes it, and FALL reads how far off it
  is, in cents (about a cent a detent).
- **LOCK**: Slope always sounds the note. RISE sets its shape, from a falling saw through a triangle to a rising
  ramp. FALL sets an interval from −24 to +24 semitones, a semitone a detent, and it steps from one to the next.
  RESPONSE only bends the shape.

**Playing the interval** (LOCK): hold **SCL** on the SLOPE page and press keys. Each key sets FALL to its note's
distance from C4 (white key 5): C4 is 0, G4 +7, C5 +12, F3 (the lowest key) −7. OCT− / OCT+ reach the rest of
−24…+24: −24 is C2, two octaves down, and +24 is C6, one octave up. The interval stays when you let go, and the keys
don't play the lane meanwhile. The page shows `SCL + KEYS`, and while SCL
is held the key of the interval lights up. Triggered from its own square (`SQR` into SLP TRIG), a LOCK Slope sounds
like a hard-synced oscillator, so this plays sync sweeps over the sequence (the example SLOPE SYNC, section 10).

Turning MODE to CAL or LOCK while the voice's B lane is not in OSC role offers it: press **OCT+** within 4 seconds.
Turn OVERTONE towards the top to hear a tracked Slope in the sound.

### The EQ

Four bands shape the voice's sound on its way to the mix (and to the FX send). The voice's DYN output in the patch
matrix is before the EQ, and the EQ has no inputs of its own there.

| Band | Kind | Frequency | At first |
| --- | --- | --- | --- |
| LOW (K1) | low shelf: everything below | 20 Hz – 1 kHz | 100 Hz |
| LO MID (K2) | bell, about 1.5 octaves wide | 50 Hz – 5.1 kHz | 400 Hz |
| HI MID (K3) | bell, about 1.5 octaves wide | 200 Hz – 16 kHz | 2 kHz |
| HIGH (K4) | high shelf: everything above | 1 kHz – 19.3 kHz | 8.1 kHz |

- **K1–K4** set the gains from −15 to +15 dB, 0.5 dB a detent: 12 o'clock is 0 dB, left of it cuts, right of it boosts.
  The EQ starts flat, and a flat band costs nothing.
- **SCL held + K1–K4** set the frequencies, a twelfth of an octave a detent (faster when turned quickly). While SCL is
  held the knobs show the frequencies; SCL + K1/K2 don't change the scale or root here, and SCL's release doesn't
  toggle keyboard mode.
- The graph shows the response from 20 Hz to 20 kHz, with a numbered mark at each band (grey while flat).
- Macros learn the gains and the frequencies (SCL held while learning), scenes lock them, and voice presets and voice
  copies carry them. A preset keeps a gain to half a dB and a frequency to a semitone.

![The EQ page: the DEMO's LOCK OCTAVE, LOW −6 dB at 151 Hz, LO MID +3 dB at 806 Hz, HI MID +3 dB at 1.8 kHz, HIGH −3 dB at 7.7 kHz](img/screen-eq.png "The EQ")

## 5. SEQ, LANES and LANE

### SEQ

Press **SEQ**: the selected lane's steps, 16 at a time, as a small piano roll. Each gated step is a bar at its note's
height (dimmer when it may not play); a tie joins it to the next; ratchets show as ticks; MOD is a bar underneath; the
playhead's column is lit; dots mark steps past the lane's end.

![SEQ: lane 1A's eight steps as a piano roll](img/screen-seq.png "SEQ")

| Control | Does |
| --- | --- |
| White key, tapped | The step's gate on or off |
| White key, held | K1 NOTE (in the lane's scale), K2 LENGTH (5–100 %, then TIE), K3 PROBABILITY, K4 RATCHET, PRESETS MOD. Hold two to set both |
| Black keys 1–8 | The lane: 1A, 1B, 2A … 4B. The selected lane's key again: **solo** its voice (below) |
| SELECT | The page of 16 (up to 4) |
| SEQ again | LANES |

![SEQ with a step held: its note, length, probability, ratchet and MOD](img/screen-seq-held.png "A step held")

### LANES

Eight rows, one a lane: its cycle as a bar (as long as the lane takes, so lanes of different lengths show it), its
moving playhead, and its division. **White keys 1–8** mute and unmute the lanes (in every scene); **black keys 1–8**
pick one.

![LANES: the eight lanes' cycles and playheads](img/screen-lanes.png "LANES")

**Solo.** On SEQ, LANES or LANE, tap the selected lane's black key once more:
- Only that lane's voice is heard. Its other lane keeps playing, so its Slope and modulation stay as they are.
- The other voices are silent in the mix but keep running, so cables from them still work.
- The top bar says `SOLO V2` on every page, and the voice's two black keys blink.
- Tapping again switches it off. On another lane's key, the first tap picks the lane and the second moves the solo to
  its voice.
- A solo isn't saved.

### LANE

Press **ARP** for the selected lane's settings; ARP again (or SELECT) for the next page. As on SEQ and LANES, the
**black keys 1–8 pick the lane** by themselves (and the selected lane's key again solos its voice); the white keys
play it.

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| TIME | LENGTH (1–64) | FIRST step | DIVISION (×4 … /16, triplets) | DIRECTION (forward, reverse, ping-pong, random, drunk) |
| PITCH | SCALE (GLOBAL, or one of 13) | ROOT | TRANSPOSE (±24) | OCTAVE (±3) |
| MORE | SWING (50–75 %) | ROLE (B lanes) | FOLLOW A (OSC role) | OFFSET (0, 1/64 … shorter than a step) |

PITCH also shows the global scale and root, lit when the lane follows them (SCALE at GLOBAL). They are set with
**SCL held**: K1 the scale, K2 the root (section 6), and kept with the project.

Shortcuts: **ARP held + a white key** ends the lane at that step. **ARP held + OCT+** duplicates the lane: the steps it
plays (from FIRST, LENGTH of them) are copied right after themselves and LENGTH doubles (8 steps become 16; refused past
64). Set LENGTH back and the copy is still there, so moving FIRST then wraps round. **SEQ, ARP or SCL held + a black
key** picks a lane from any page, and in keyboard mode, where the black keys play. Held this way, SEQ and ARP don't
change the page.

**OFFSET** moves every step of the lane later by a note value: 1/64, 1/32T, 1/32, 1/16T, 1/16, 1/8T, 1/16D, 1/8 and so
on, always shorter than the lane's step (at x1, a 16th step, up to 1/16T; at x4 there is none). The gates, ratchets,
pitch and MOD move together. If DIVISION makes the step shorter, OFFSET shortens with it. Against another lane it makes
flams and pushes.

**Lanes and voices.** One thing is selected: a lane, and with it its voice (2B: voice 2). The EDIT, PATCH, Perform and
FX pages show that voice, and the keys play that lane. **ALGORITHM** steps through the lanes, 1A, 1B, 2A … 4B (two
detents a voice); where the page doesn't show the lane, it says which (`LANE 1B  VOICE 1`). The black keys pick a lane
directly.

![LANE's MORE page for lane 2B: swing, role OSC, FOLLOW A](img/screen-lane.png "LANE")

## 6. The keys, SCL and REC

- On the EDIT, ENV, PATCH, GLO and FX pages the keys **play the selected lane**, and on LANE the white keys do: a held key
  takes over its pitch and gate (the lane runs on underneath). OCT− / OCT+ shift the keys an octave.
- **The voice's other lane plays along**, so a key sounds the whole voice: lane A's gate opens Contour, lane B's
  triggers Slope (TRIG) or resets it (OSC). It takes the key's note and gate, unless it is playing its own steps (the
  lanes running, the lane not muted, and steps in it), when it carries on with them. With lane B in OSC with
  FOLLOW A, B's notes are intervals, so the key's note goes to lane A whichever of the two is selected, and B takes
  only the gate: Slope stays at the key plus B's own interval (from its steps; unison when it has none). While lane A
  plays its own steps, a key on B sets B's interval instead. MIDI on B's channel always sets the interval.
- **A released key keeps its pitch** (on both lanes, if the other one took its note), so a long release doesn't jump
  back to the lane's last note. It stays until the lane plays a note of its own or you play another. MIDI notes do the
  same.
- On SEQ and LANES the white keys are steps and lane mutes; on the HOME pages keys 1–4 turn the voices on and off and
  5–16 pick the scenes (section 8). **SCL** (tapped) turns **keyboard mode** on (lit), so they play there too; tap
  again for off.
- **SCL held**: K1 sets the global scale, K2 its root (lanes with scale GLOBAL follow them). On the SLOPE page in
  LOCK, the keys set Slope's interval instead (section 4); black keys 1–8 then pick no lane (SEQ or ARP held do). On
  the EQ page, K1–K4 set the bands' frequencies instead (section 4).
- **REC** arms recording (lit). Notes from the keys (into the selected lane only), or MIDI on a lane's channel (the
  voice's channel for its A lane, the next one for its B lane), are written into the lane:
  - while playing, on the nearest step, with the gate as long as the note was held;
  - while stopped (step record), at the cursor (shown on SEQ), which then moves on. PRESETS moves the cursor, for a
    rest.
- **PLAY** starts the lanes from the start, or stops them. The FM-1 starts stopped: press PLAY to hear the project.
- **SAVE held + black key 1–8** copies the selected lane into that lane (section 10).

## 7. The patch matrix: PATCH and CABLES

Every input of every voice is a row with its **normal** (the 0-Coast's internal connection, switchable) and two
**cables**, A and B: each a source and an amount from −1.000 to +1.000. So are the voice's place in the mix, its LEVEL,
PAN and SEND (below). A row is its normal (when on) plus its cables;
the panel's knob for that input still scales the sum, as on the hardware. A cable in slot A turns the normal off, as
plugging into a switching jack does (except 1V/OCT, where the lane's pitch stays and cables add to it); you can turn the
normal back on so the two sum.

| Row | Normal |
| --- | --- |
| 1V/OCT | lane A's pitch (always on) |
| LIN FM | – (audio rate) |
| OVT CV | – |
| MULT CV | Slope |
| SLP TRIG | lane B's gate (TRIG role) |
| SLP TIME | lane B (OSC role, with its phase reset) |
| SLP CYCLE | – |
| CNT GATE | lane A's gate |
| CNT DECAY | – |
| BAL IN | the Triangle (audio rate) |
| BAL CV | an offset (so the knob sets the balance) |
| DYN CV | Contour |
| MATH CH1, MATH CH2 | –, an offset |
| RND CLOCK | the clock (cables: audio rate) |
| LEVEL, PAN, SEND | – (the mix's: the knob is the offset) |

**LEVEL, PAN and SEND** move the voice in the mix (FX's pages; LEVEL and PAN are also on EDIT's OUT page). Their knob
sets where the voice sits, and the cables add to it: 8 V moves a knob through its whole range, as everywhere, so PAN
goes hard left to hard right with ±4 V. **An LFO (±5 V) at +0.80 pans the voice from side to side**; at +1.00 it rests
a moment at each side. LEVEL from a lane's gate with the knob at 0 lets the voice through only while the gate is high;
SEND from a lane's gate throws those notes into the delay. A mute or solo still silences the voice, and the send stays
after the level. The mix reads them every 32 samples; they never make a loop.

**Sources**, 98:
- each voice's TRI, SQR, SLP, EOC, CON, EON, DYN, RND, MTH (`1.SLP`);
- each lane's CV, GT, MOD and WRP, a 5 ms pulse as its cycle begins (`2B.CV`);
- CLK (16ths);
- on each voice's MIDI channel (its A lane's) NT, VEL, MW (mod wheel) and AT (aftertouch) (`M1.VEL`);
- OFS, a steady +8 V;
- the four LFOs' SIN, SQR and assignable wave, named by its shape (`LF1.SIN`, `LF1.SQR`, `LF1.TRI`; GLO's LFO pages).
  They come after OFS; PRESETS jumps to them. They are read every sample on LIN FM and BAL IN, and every 32 samples
  elsewhere.

Cables from a voice's output are one block (5.8 ms) late, whatever the patch, so loops between voices (a voice into
itself too) are allowed and behave the same on one core or two. Lanes, the clock, MIDI and the offset are on time.
LIN FM, BAL IN and RND CLOCK's cables are read a sample at a time; the other rows at every lane or clock change and
every 32 samples.

**Clocked noise**, the 0-Coast trick: the voice's own `SQR` into RND CLOCK, and its `RND` into BAL IN (BALANCE towards
FUND). Random takes a new value on every rising edge of the square, so the noise's colour follows the voice's pitch:
low notes crackle, high ones hiss. A Slope in LOCK clocks it as well (`SLP` into RND CLOCK): then lane B's note and
FALL's interval set the colour, apart from the voice's pitch. The example project SLOPE SYNC does this on voice 4
(section 10).

### PATCH

Press **LFO**: the selected voice's rows (the selected lane's voice; ALGORITHM moves through the lanes).

![PATCH: voice 3's rows, LIN FM from its own Triangle marked as a loop, MULT CV from 1.RND](img/screen-patch.png "PATCH")

| Control | Does |
| --- | --- |
| K1 (or SELECT) | The row |
| K2 | The slot: N, A, B |
| K3 | The slot's source (on LIN FM and BAL IN the audio sources come first: TRI, SQR, SLP, DYN of each voice) |
| PRESETS | The source a group at a time (a voice's outputs, a voice's lanes, the clock and offset, MIDI) |
| K4 | The amount: 0.01 a detent, and 0.001 between −0.100 and +0.100 (below). On N: the input's own knob on LIN FM, OVT CV, MULT CV, MATH CH2, LEVEL, PAN and SEND (below); on the other rows, the normal on or off |
| OCT− | Clears the slot |
| OCT+ | Switches the slot's cable off and on (it keeps its source and amount); on N, the normal |
| LFO again | CABLES |

A small pulse marks the rows that take a gate (above 2 V; a negative amount from a positive source never fires them).
An **@** marks a row whose cables close a loop through the voices.

**Fine amounts.** Between −0.100 and +0.100, K4 moves the amount by 0.001 a detent, and the amount shows three
decimals (`LF1.SIN +0.004`). Further out it moves by 0.01, as before. That is for small, exact amounts, above all on
1V/OCT, where 1 V is an octave. **For a slight vibrato**, put an LFO (±5 V) on 1V/OCT at about +0.002 to +0.004: each
0.001 is ±5 mV, about ±6 cents. Turned fast, K4 still moves 3 or 8 times as far, so crossing the fine zone takes
about 25 quick detents. Macros and scene locks on a cable move in the same steps.

![PATCH: the DEMO's LFO 3 sine into 1V/OCT at +0.002, a slight vibrato](img/screen-patch-fine.png "PATCH")

**The inputs with a knob.** On LIN FM, OVT CV, MULT CV and MATH CH2, the input's knob (on the voice pages: OSC's LIN
FM, TIMBRE's OVT CV and MULT CV, UTIL's MATH CH2) scales everything that comes in, cables too, as on the 0-Coast.
- LIN FM, OVT CV and MATH CH2 start at 0 %, so a cable there is silent until the knob is turned up.
- PATCH shows the knob under the rows (`KNOB 0%: THE CABLES ARE SILENT`), draws the silenced cables highlighted, and says
  so when you patch into a closed input.
- **K4 on the row's N slot** sets the knob without leaving PATCH.

LEVEL, PAN and SEND show their knob the same way, and K4 on N sets it; there the knob is where the cables start from,
not a scale, so it never silences them. With a cable on, PATCH shows where the voice is now as well
(`KNOB R20 NOW L30`).

![PATCH: 1.TRI into LIN FM, silent until the LIN FM knob is turned up](img/screen-patch-knob.png "LIN FM's knob")

### CABLES

Every cable in the project, by voice and row, so you can see at once why voice 3 wobbles. SELECT or K1 picks one, K4
sets its amount, OCT+ switches it off and on; LFO goes back to PATCH at that cable.

![CABLES: the project's two cables](img/screen-cables.png "CABLES")

### Patch from here

On an EDIT or ENV page, hold **OCT+** and turn a knob: PATCH opens at that knob's input, slot A (PITCH and FINE → 1V/OCT,
MULTIPLY → MULT CV, RISE and FALL → SLP TIME, MODE → SLP CYCLE, BALANCE → BAL CV, DYNAMICS → DYN CV, LEVEL → LEVEL,
PAN → PAN, and so on; a knob with no input says so). On the empty slot OCT− goes back to the page you came from; EDIT or ENV do too. OCT− and OCT+ alone on
the EDIT, ENV, SEQ and LANE pages shift the keys' octave when released.

## 8. HOME: Perform, Macro and scenes

Press **HOME**: the Perform page; HOME again (or SELECT) for MACRO 1 to 8, then Perform again. HOME acts when released,
unless it was held for a key.

On every HOME page **white keys 1–4 turn the voices on and off**: a voice's key glows while it plays. A muted voice is
silent in the mix but keeps running, so its outputs still reach the patch. **White keys 5–16 are the scenes** 1–12
(below): the playing scene's key blinks, a scene asked for is lit until it starts, the other scenes with anything in
them glow dim, and the empty ones are dark. The lanes mute on the LANES page (SEQ twice). In keyboard mode (SCL) the
keys play instead.

### Perform

The selected voice (ALGORITHM), its colour framing the page, over its output: four large knobs, as the EDIT pages step
them, and the eight lanes' playheads at the bottom (a dim lane is muted). The squares at the top left are the voices'
mutes; at the top right, the twelve scenes (the playing one white, the ones with anything in them grey, one asked for
flashing).

| K1 | K2 | K3 | K4 |
| --- | --- | --- | --- |
| BALANCE | DYNAMICS | SLOPE RESPONSE | CONTOUR RESPONSE |

![Perform: voice 2's four knobs over its output, the lanes' playheads](img/screen-perform.png "Perform")

### Macro 1–8

Each page has four slots, turned by K1–K4. A slot drives up to four **targets**: a voice's parameter (any knob on the
voice pages but MODE, a Perform knob, or its LEVEL, SEND or PAN on FX), a cable's amount, or an FX knob (`REV DEC`), each
with a range from **MIN** to **MAX** (MIN above MAX turns it the other way), on one voice or **ALL** four (an FX knob
has no voice). The page lists the targets of the slot turned last; under each
knob are its name (made from its targets: `BAL 1+2`, `MULT ALL`, `C3 DYN CV` for a cable, a `+` when there are other
targets), REL or ABS, and where it is.

- **REL** (the default): each detent moves every target by 1 % of its range (cable amounts by 0.001 at least). A target inside its range stays inside it; one outside walks in, never jumping. The knob shows the targets'
  mean place in their ranges.
- **ABS**: the slot has a position from 0 to 100 %, and every target is set to MIN + position × (MAX − MIN); they jump
  to it on the first move.

![MACRO 1: K1 moves Balance on voices 1 and 2, K2 Multiply on voice 1](img/screen-macro.png "MACRO")

**Learn.** On a Macro page, hold HOME and **tap** white key 1–4: that slot learns (`LEARN M1 K2` flashes at the top of
every page; tap again for off). Then turn knobs anywhere: on the EDIT and ENV pages, on Perform, on FX, or K4 on a cable in
PATCH. Each
parameter turned becomes a target, on the voice it was turned on, with its value before as MIN and after as MAX;
turning it again moves its MAX. Four at most (`LEARN FULL`). Press **HOME** to come back to the slot's page; the learn
is done.

**The MACRO EDIT sheet.** On a Macro page, hold HOME and **hold** white key 1–4: the slot's targets, while the key is
held (a key released within 0.4 s with no knob turned is a tap: learn).

| Control | Does |
| --- | --- |
| K1 | The target |
| K2 | Its MIN |
| K3 | Its MAX |
| K4 | Its VOICE: 1–4, ALL |
| PRESETS | ABS (right) or REL (left); ABS starts where the targets are |
| OCT− | Removes the target |

![MACRO EDIT: K1's two targets, the first selected](img/screen-macro-sheet.png "MACRO EDIT")

### Scenes

A project has twelve scenes. Each has its own eight lanes (their steps and settings) and up to 16 **locks**: knobs it
holds at its own values while it plays. Everything else is the project's, the same in every scene: the voices' sounds,
the patch, the macros, the LFOs, the FX, the tempo, and the mutes (a lane muted is muted in every scene).

**White keys 5–16** on a HOME page pick scene 1–12. Stopped, the scene changes at once. Playing, it is asked for (the
top bar flashes `S1>3`, `S3>11`; its key is lit) and starts as **SWITCH** says (GLO, CLOCK page, K3; saved with the project):

| SWITCH | The scene starts |
| --- | --- |
| BAR (the default) | At the next bar line (4 beats from PLAY); every lane from its first step |
| STEP | At each lane's own next step, where the lane is (wrapped into its new length) |
| 1A END | When lane 1A starts its cycle again; every lane from its first step |

The playing scene's key takes a request back. SWITCH also says when a project loaded while playing starts (PROJECT,
below). The SEQ, LANES and LANE pages edit the playing scene, and every page's top
bar shows it (`S2`) where its tabs leave room. A new project's scenes 2–12 are empty (16 empty steps a lane), and so are
scenes 5–12 of a project saved before there were twelve (its four keep their lanes and locks).

**SAVE held + white key 5–16** (on a HOME page) copies the playing scene, its lanes and its locks, into that scene: a
quick way to make a variation. Copying an empty scene over one empties it.

![Perform with the scenes at the top right: the DEMO plays scene 1, scene 2 asked for](img/screen-scenes.png "Scenes")

**Scene locks.** Each voice has one sound for every scene; a scene changes only what it locks. Anything a macro can
learn can be locked: a knob on the EDIT and ENV pages (but MODE), on Perform, on FX or on the LFO page, or K4 on a cable in
PATCH.

- Hold HOME and **tap** a scene's white key (5–16): LOCK learn for that scene (`LOCK S2` flashes at the top of every page; tap
  again for off). If it is not the playing scene, it is asked for, and the learn starts when it plays. Every knob then
  turned is locked in the scene at the value it was turned to (16 at most: `LOCK FULL`). Press **HOME** to end it.
- In the playing scene, turning a locked knob changes the scene's value; any other knob changes the project, so every
  scene hears it. A locked knob has the scene's number by its arc.
- When the scene stops playing, its locked knobs go back to their own values; the next scene's locks apply. They glide
  there, as on a project load.
- Loading a voice preset or copying a voice changes the voice's own sound; the playing scene's locks on it stay on.

**The SCENE sheet.** Hold HOME and **hold** a scene's white key (5–16): that scene's locks, while the key is held.

| Control | Does |
| --- | --- |
| K1 | The lock |
| K4 | Its value (a cable's in the steps K4 has in PATCH: 0.001 between −0.100 and +0.100) |
| OCT− | Removes the lock (in the playing scene, the knob goes back to its own value) |

![The SCENE sheet: the DEMO's scene 2, nine locks; the first two switch voice 1's CONTOUR GATE from its lane to LFO 2](img/screen-scene-sheet.png "SCENE")

## 9. GLO

Press **GLO**; GLO again (or SELECT) for the next page: GLOBAL, CLOCK, LFO, LFO SET, MIDI, BENCH, USB. The top line on GLOBAL, CLOCK, MIDI, BENCH and USB is the debug line:
**CPU** (the platform's load), **PEAK** (the worst block of the last second, in % of a block's time), **XRUN** (blocks
that came too late since power-on), then the last block's render time and the cores in use. After a save, **SAVE** at the
right is how long the flash took (the sound plays on meanwhile).

OVERDRIVE, DRIFT, WOODINESS, the BPM and SWITCH belong to the project; QUALITY, the CPU, the clock's source, the MIDI
channels and the BENCH settings to the unit (section 10). USB's PORT is not saved: every start is COMPUTER.

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| GLOBAL | QUALITY: alias control, NONE, ADAA, 2X (default), 4X | OVERDRIVE: Lin FM above 80 % overdrives | DRIFT: each voice's pitch wanders (up to ±6 cents) | WOODINESS: Dynamics closes slowly, like a vactrol (up to about a second) |
| CLOCK | BPM (20–300) | SOURCE: INT, or MIDI clock in (tempo and start/stop/continue/song position from MIDI) | SWITCH: when a scene, or a project loaded while playing, starts: BAR, STEP or 1A END (section 8) | CPU: 360 MHZ (default) or 396 MHZ, from the next start once saved |
| MIDI | Voice 1's channel (1–16, OFF; default 1): its lane A, and the next channel its lane B (`1+2`) | Voice 2's (default 3) | Voice 3's (5) | Voice 4's (7) |
| BENCH | QUALITY | VOICES rendered (1–4) | WORST CASE on them: OFF, ON, ON + FX (every send full, the longest delay and plate); each voice's gate held open | VIEW: TABLE, PROFILE, CPU, VOICE |
| USB | PORT: COMPUTER (default) or HEADPHONES (below) | | | |

![GLO's CLOCK page: playing at 120 BPM on the internal clock](img/screen-clock.png "CLOCK")

**QUALITY on the FM-1**: 2X fits the DEMO with room to spare; 4X is at the edge with all four voices sounding, and
fits lighter projects. A voice costs most while it sounds; with its gate shut it runs a light path. AUTO measured
these peaks with the DEMO, in % of a block (over 100 % the sound breaks up), its worst case holding every voice's gate
open:

| QUALITY | 1 voice | 2 voices | 4 voices |
| --- | --- | --- | --- |
| NONE | 31 | 47 | 55 |
| ADAA | 33 | 52 | 59 |
| 2X | 43 | 71 | 77 |
| 4X | 55 | 94 | 99 |

At 4X, watch PEAK and XRUN on the debug line: if XRUN climbs while playing, go back to 2X.

**CPU** (CLOCK, K4) runs the FM-1's processor at 396 MHz instead of 360: everything takes about 9 % less time. With
the DEMO and four voices sounding, AUTO's peaks become NONE 42, ADAA 46, 2X 63 and 4X 84 % (the table above was taken
at 360 MHz before later work on the effect and the voices, worth another 7 or 8 points). It is past the chip maker's rating for mass production, so it is off unless you choose it.
It takes effect when the FM-1 starts: turn it, save (any project save keeps the unit's settings), then switch the FM-1
off and on; until then the page says so, and BENCH's CORES line shows the clock running. If a start fails, the next
one is at 360 MHz again.

On BENCH, **OCT+** runs **AUTO**: every quality with 1 to 4 voices, worst case on, then 4 voices with the FX, 2 seconds
each (about 50 seconds), into the **TABLE** view.

**K4** picks what the bottom of BENCH shows:
- **TABLE**: AUTO's results, peak / mean % of a block.
- **PROFILE**: where the render's time goes, in µs a block (of 5,802), the mean over the last second. Each voice's
  MATRIX (its inputs from the cables), VOICE (the voice itself) and EQ, then SEQ (the lanes, the clock, the LFOs),
  MIX (both cores' share: each mixes its own two voices), FX (the delay and the plate: the plate on the second core
  after voices 3 and 4, the delay on whichever core finishes the block sooner with it) and OUT; WAIT is core 1
  waiting for the second core to finish.
- **CPU**: what one operation costs on the FM-1's core, in cycles, measured as the view opens: a float add, multiply
  and divide, a load, loads and stores in a row, a spill (a value stored and read back), a call, and a run of adds from
  the flash the first time (FLASH COLD), from the flash again (FLASH) and from RAM. It shows 0 in the emulator.
- **VOICE**: the top line splits the voices' own time (the four together, µs a block): SET (each call's set-up), CTL
  (Slope, Contour, the pitch and Multiply's gain), AUD (the oscillator, Overtone, Multiply and Balance, at the
  quality's rate), LPG (the low-pass gate) and SIL (silent voices). Below, each piece of the voice's loop timed on its
  own as the view opens, in cycles a call: SLOPE, CONTOUR, LIN FM, MULT (Multiply's gain), OSC BL (the band-limited
  oscillator), BLTRI, OVT, FOLD and SINE (each once per 2X step), HB39 (2X's halfband), LPG, EQ 4 (all four bands, a
  sample) and VOICE 2X (a whole voice, gate open, a sample). Zeros in the emulator.

The table, the profile and both probes also come over USB with `tools/fm1_remote.py log`. Voices 3 and 4 run on the second core, beside 1 and 2, so the columns for 2, 3 and 4 voices
come out alike. BENCH's **CORES** line shows the cores in use: always 2, or 1 when the second core failed since
power-on, with why (MISREAD, LATE, BARRED, FAULT, NO ANSWER). The FM-1 then carries on with one core until it is
switched off.

### The LFOs

Four global LFOs, after Xaoc Batumi, patched on PATCH like any source. Their settings are the project's. Their rates,
levels and phases can be learned into macros.

**MODE** (PRESETS on the LFO page):
- FREE: four independent LFOs.
- QUAD: LFO 1 is the master; 2–4 follow it at 90°, 180° and 270°.
- PHASE: LFO 1 is the master; 2–4 are shifted by their own amount.
- DIVIDE: 2–4 run at a division of the master (2, 3, 4, 5, 6, 8, 12, 16, 24 or 32), each cycle starting on one of
  the master's.

**LFO** page: the four knobs are Batumi's sliders, and what they do depends on the mode.

| MODE | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| FREE | LFO 1's rate | LFO 2's rate | LFO 3's rate | LFO 4's rate |
| QUAD | the rate | LFO 2's level | LFO 3's level | LFO 4's level |
| PHASE | the rate | LFO 2's phase shift | LFO 3's | LFO 4's |
| DIVIDE | the rate | LFO 2's division | LFO 3's | LFO 4's |

Four panels show each LFO's assignable wave and where it is, and its rate.

![GLO's LFO page in QUAD, LFO 2 at 60 %](img/screen-lfo.png "LFO")

**LFO SET** page: K1 picks the LFO.
- K2 **SYNC**: FREE runs at 0.01–100 Hz. CLOCK runs at a division of the clock: 8, 4, 2 or 1 bars, 1/2D, 1/2, 1/4D,
  1/2T, 1/4, 1/8D, 1/4T, 1/8, 1/16D, 1/8T, 1/16, 1/16T, 1/32. On the clock its phase is the clock's position, so it
  restarts with PLAY, stays on the beat and follows MIDI clock; while stopped it runs on at the tempo.
- K3 **SHAPE**: the assignable wave, RAMP, SAW, TRI or TRAPEZOID.
- K4 **RANGE**: ±5 V or 0–5 V (0–5 V suits inputs whose knob sets a base, such as OVT CV).

In QUAD, PHASE and DIVIDE only LFO 1's SYNC counts. The page shows the LFO's three waves as PATCH lists them.

![GLO's LFO SET page: LFO 1 on the clock, its three waves](img/screen-lfoset.png "LFO SET")

### USB headphones

On the **USB** page, K1 **PORT** says what the USB port is for:
- **COMPUTER** (every start): a computer or phone, for MIDI, USB audio, the Projects page, backups and updates.
- **HEADPHONES**: the FM-1 drives the port itself. USB headphones (or a USB headset or USB DAC) plugged in play COASTLINE,
  at **MASTER**, and the speaker and the headphone jack go quiet. Unplug them and the speaker plays again. No computer can
  use the port meanwhile: turn PORT back to COMPUTER for that.

What you need:
- **Power for the headphones.** The FM-1 gives its USB port no power: plug the headphones in through a USB-C adapter or
  hub that has its own power supply.
- **USB audio headphones that take 16-bit stereo at 48 kHz**, as most USB-C headphones and headsets do. The FM-1 sets
  them to 48 kHz, unmutes them and turns their own volume to 0 dB (their full volume), so MASTER sets the level: turn
  MASTER down before you plug them in.
- Not supported: headphones that take only 44.1 kHz or 24-bit, asynchronous ones (most USB audio 2.0 DACs), and
  low-speed devices.

The page shows what the port is doing: **LOOKING** (nothing plugged in yet), **PLAYING** and the headphones' name,
**NOT SUPPORTED** (with why: NO ANSWER, check their power; or no 16-bit stereo at 48 kHz), or **LOST**. A USB MIDI
keyboard plugged in there plays the voices as a computer's MIDI would (**MIDI DEVICE**).

Under the debug line, numbers for testing: **PKT** the 1 ms packets sent, **MISS** packets that could not go in time (a
save stops everything for a moment), **DRY** packets the sound ran out for, **FILL** the sound waiting (in 48 kHz
frames), **TRIM** how far the FM-1's clock and the port's differ (ppm), **REF** what the headphones refused (1 the rate, 2
unmuting, 4 the volume). **FN STILL**: the port's frame counter stood still (the packets then follow the port alone).
It fills a table (peak and mean % of a block) that also goes out over USB: `python3 fm1-base/tools/fm1_remote.py log`.

How the qualities compare on the host (one voice at 2.5 kHz, all Overtone path, Multiply at the top / at half): NONE
−2 / −17 dB of aliasing, ADAA −15 / −26 dB, 2X −33 / −33 dB, 4X −40 / −42 dB, at about 1, 1.1, 2 and 3.5 times the
cost of NONE. That is the worst case: Multiply at the top folds as deep as a 0-Coast's, and at 2.5 kHz its strong 9th
harmonic sits right at the top of the audio band. At 220 Hz, 2X is about −52 dB. A silent voice costs much less: it
skips everything after its oscillator.

## 10. Projects and presets

A **project** is everything that makes the sound:
- the four voices, with their names;
- the patch, the twelve scenes (each its eight lanes and locks; the lanes' mutes), which scene plays and SWITCH, the
  macro pages and the voice mutes;
- the BPM, the global scale and root, OVERDRIVE, DRIFT and WOODINESS.

The **unit** keeps the rest: QUALITY, the CPU's clock, the MIDI channels and clock source, the keys' octave and keyboard mode,
the pages, and which slot is current. Its settings are saved with every project save and load.

There are **8 project slots**. Some come with an **example project**:
- slot 1 holds **SLOPE SYNC**: voice 1's Slope in LOCK, hard-synced by its square; voice 4's noise, clocked by its
  Slope; a second scene.
- slot 2 holds **BOILING**: voices 2–4's Slopes in LOCK under linear FM: voice 2's from voice 1's triangle, voice 3's
  from its own Slope, voice 4's from its noise (its Random clocked by its square).

An example is there until you save into its slot, which replaces it for good (from another project, SAVE once more, as
for any used slot); loaded, it is the current slot, not yet saved. The first start plays DEMO, in the first slot with
nothing in it (slot 3), not yet saved, so a quick save never replaces an example. SAVE is lit while the project (or a
unit setting) has changed since it was saved.

| Gesture | Does |
| --- | --- |
| SAVE tapped | The PROJECT page |
| SAVE held (0.6 s), released | Quick save into the current slot (with none, PROJECT asks for one) |
| SAVE held + ALGORITHM, on EDIT or ENV | Copies the selected voice (panel, name, patch rows, and its lane B's ROLE and FOLLOW A in each scene that has anything in it or is playing) into the voice turned to, on release |
| SAVE held + black key 1–8 | Copies the selected lane (steps and settings) into that lane; it keeps its role, FOLLOW and mute |
| SAVE held + white key 5–16, on HOME | Copies the playing scene (lanes and locks) into that scene (section 8) |

A save works while playing: the sound and the lanes carry on (the flash is erased a millisecond at a time, the sound
running in between). At QUALITY 4X in a busy project a save while playing can still click: the flash's writes don't fit
beside the voices there (at 2X, the default, they do). It writes only what changed since the slot was loaded or saved
(the project's settings, a scene).

**The store's room.** Only scenes with anything in them are saved: a scene whose lanes are as a new one's (16 empty
steps; the mutes don't count) and that has no locks takes no room. The FM-1 has room for about 64 saved parts in all,
the slots' projects and scenes together, so eight slots of twelve full scenes don't all fit. PROJECT shows the room left
(`ROOM: 59 SCENES`; a project saved into a new slot takes one more). A save that doesn't fit says **STORE FULL /
NOTHING SAVED** and writes nothing: the project stays as it is, unsaved. To make room, empty scenes you don't need
(copy an empty scene over them: SAVE held + its key) and save, or save a smaller project over a slot (its extra scenes
are erased).

**Loading while playing** follows the playing project's SWITCH, as a scene does. At **BAR** the new project starts at
the next bar line, and at **1A END** when the playing project's lane 1A starts its cycle again: every lane from its
first step, in step with each other, and the new sound with them. Until then the playing project plays on, and the top
bar flashes `LOAD 3` (`LOAD INIT`, `LOAD DEMO`). At **STEP** it loads at once: the knobs glide to the new values and the
lanes go on from their next step, where they are. Stopped, it loads at once. While a project waits, OCT+ on another
entry asks for that one instead, STOP loads it at once, and the scene keys ask for nothing (it starts on its own
scene). Changes made while it waits are lost with the playing project. The FM-1 remembers it as the project to start
with once you stop (so the switch never touches the flash while playing): switched off before that, it starts with
the one before.

### PROJECT

The working project's name, the store's room (above), the 8 slots (the current one marked `<`; an example shows as a
saved project), then **INIT** (a new project: four voices at the 0-Coast default sound, the normals only, eight empty
lanes of 16 steps) and **DEMO**.

![PROJECT: DEMO saved in slot 1, room left for 59 scenes](img/screen-project.png "PROJECT")

| Control | Does |
| --- | --- |
| K1, SELECT or PRESETS | The entry |
| K2 | The name's cursor |
| K3 | The character under it: space, A–Z, 0–9, `- + / & . # ' ! ?` |
| SAVE | Saves into the slot and goes back. Another slot that is used asks first: SAVE once more to overwrite |
| OCT+ | Loads the entry. With unsaved changes it asks first: OCT+ once more. INIT and DEMO load with no slot current. Playing, it starts as SWITCH says (above) |
| OCT− | Back to the page before |

### Voice presets

On an EDIT or ENV page, turn **PRESETS**: the VOICE PRESETS sheet for the selected voice: its name, INIT and **32 presets**.
A preset keeps the voice's panel, name and patch rows, and its lane B's ROLE and FOLLOW A (as the playing scene has
them): a sound built on lane B in OSC, with Slope in CAL or LOCK, needs them to sound the same in another project.

![VOICE PRESETS: voice 1, BASS, in preset 1](img/screen-presets.png "VOICE PRESETS")

| Control | Does |
| --- | --- |
| K1 or PRESETS | The preset |
| K2, K3 | The voice's name: the cursor, the character |
| K4 | PATCH on or off. On (the default): loading brings the preset's patch rows and lane B's ROLE and FOLLOW A too. Off: only the panel and name, the voice keeps its cables and its lane B's role |
| OCT+ | Loads the preset into the voice (ALGORITHM picks the voice) |
| SAVE | Stores the voice in the preset (a used one asks first: SAVE once more) |
| OCT−, EDIT or ENV | Closes the sheet |

Patch rows loaded into another voice follow it: a cable from the preset's own voice (its outputs, its lanes, its MIDI
channel) comes from the new voice's; cables from other voices, the clock and the offset stay as they were.

Lane B's ROLE and FOLLOW A are set in every scene that has anything in it and in the scene playing. The other empty
scenes keep TRIG with FOLLOW A on, as a new project has them: when you start one, check lane B's role there (or copy
a scene into it first: SAVE held + its key on HOME). INIT (with PATCH on) sets TRIG with FOLLOW A on. A preset saved
with an older firmware has no role and leaves lane B as it is.

A preset doesn't keep the lanes' steps or their other settings, so a sound can still depend on the project it came from:

- lane B's notes: with FOLLOW A, the interval Slope sits at (an empty lane B is unison);
- lane A's GLIDE;
- what the lane sources in its cables (`1A.CV`, `1B.MOD` …) read: the new project's steps.

### Projects and presets over USB

One project or voice preset at a time goes to a file on the computer and back, from the site's
[Projects and presets](https://rogerkl.github.io/coastline/projects/) page in Chrome or Edge (with the FM-1 connected by
USB, or the emulator open in another tab). Press **Connect**: the page lists the eight slots (each project's name, the
scenes it holds and its size) and the 32 voice presets.

- **Download** saves a slot or a preset as a file named after what it holds: `SONG.cstp` for a project, `BASS
  PLUCK.cstv` for a preset. A project file holds the project and every scene with anything in it, as saved.
- **Upload…** sends a file into the row you pick: any project into any slot, any preset into any preset. The page
  checks the file first, and asks before it replaces a slot or preset that isn't empty.
- **Delete** empties a slot or a preset, after asking. An emptied slot 1 or 2 shows its example again.
- **Download all** keeps every saved project and preset in one zip; **Upload a zip** puts each back into the slot or
  preset it came from, skips the ones already the same, and leaves the others as they are.

What the FM-1 does:
- It reads files at any time, but takes them only while it's stopped (no project waiting to start, no backup under
  way). The page says so: stop, then try again.
- It keeps a project only once the whole file has come and checked out: the file, every scene in it, and the store's
  room for it all. The slot stays as it was until then. If a transfer stops partway, send the same file again.
- Its top bar says what came or went: `RECEIVED` / `PROJECT 3 SONG`, `DELETED` / `PRESET 07`. A file it can't use
  changes nothing, and it says why: `FILE DAMAGED`, `NEWER FORMAT` (made by a later COASTLINE), `NOT A PROJECT` /
  `NOT A PRESET`, or `STORE FULL`.
- Only saved slots are files: save the project you're working on into a slot first. A slot never saved is empty, even
  when it shows its example.
- If you replace or empty the slot of the project you're working on, the FM-1 keeps that project as it is and marks it
  changed (`*`). SAVE into the slot then asks `OVERWRITE?` first. A quick save (SAVE held) opens PROJECT and asks the
  same.

From a script, fm1-base's `tools/fm1_companion.py` does the same (the files are `project-1`…`project-8` and
`preset-01`…`preset-32`):

    python3 fm1-base/tools/fm1_companion.py ls
    python3 fm1-base/tools/fm1_companion.py get project-3 SONG.cstp
    python3 fm1-base/tools/fm1_companion.py put SONG.cstp project-5

### Backup over USB

Every project slot, the presets and the unit's settings go to a file and back, all or nothing, with fm1-base's
`tools/fm1_backup.py` (or its backup web page):

    python3 fm1-base/tools/fm1_backup.py backup coastline.bak --magic CSTL
    python3 fm1-base/tools/fm1_backup.py restore coastline.bak

A backup takes what is saved (the working project's unsaved changes are not in it). Projects, presets and backups
from before LEVEL, PAN and SEND were patch rows load as they were, those rows empty; projects from before the scenes
load with scenes 2–4 empty; projects and presets from before the EQ load with it flat; projects from before twelve
scenes load with scenes 5–12 empty. A project is kept in the new form the next time it is saved.

A backup made before twelve scenes (version 2) restores as it is. One made before the scenes (version 1) is refused:
turn it into this firmware's first, then restore that file:

    python3 tools/backup_upgrade.py coastline-old.bak coastline-new.bak

A restore asks on the FM-1 first (SEL yes, HOME no), is refused while playing (STOP FIRST), and replaces everything. An
example project that was never saved is not in a backup; a slot the restore leaves empty shows its example again.

## 11. FX: the mixer, the delay and the reverb

Press **FX**; FX again (or SELECT) for the next page. The send is mono and comes after the voice's level and mute (a
muted voice sends nothing). Its effect is a stereo **ping-pong delay** that feeds a **plate reverb**. Both run at half
the FM-1's rate, so the repeats are a little dark, like tape. While nothing is sent and the tails have died away they
cost nothing. The effect runs on the FM-1's second core, one block (5.8 ms) behind the voices: the delay's repeats still
come exactly on time, and the plate starts 5.8 ms after the sound, like a short pre-delay. The FX settings are the project's; the sends are the voices' (voice presets keep them). Every FX knob can
be learned into a macro.

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| LEVEL | Voice 1's level | Voice 2's | Voice 3's | Voice 4's |
| SEND | Voice 1's send | Voice 2's | Voice 3's | Voice 4's |
| PAN | Voice 1's pan | Voice 2's | Voice 3's | Voice 4's |
| DELAY | TIME | FEEDBACK (up to 95 %) | TONE (dark to bright) | LEVEL (its return) |
| REVERB | DECAY (RT60 0.3–15 s) | TONE (damping) | FROM DELAY (the repeats into the plate) | LEVEL (its return) |

LEVEL and PAN are the same as the OUT page's. On LEVEL, SEND and PAN four strips show each voice's level (the white
line) with its meter, its send and its pan. A voice whose LEVEL, PAN or SEND has a cable (PATCH) also shows where the
cables have it now, in its colour: a tick beside the level, a bar under the send, a mark under the pan.

![FX LEVEL: the four voices' levels and meters, sends and pans](img/screen-mixer.png "FX LEVEL")

**DELAY**: **PRESETS** switches TIME between **SYNC** and **FREE**.
- SYNC: a division of the clock, a detent at a time: 1/32, 1/16T, 1/16, 1/8T, 1/16D, 1/8, 1/4T, 1/8D, 1/4, 1/2T, 1/4D,
  1/2. It follows the tempo, MIDI clock too.
- FREE: 10 ms to 1 s.
- The longest time is 1 s; a longer division says MAX.
- When the time changes, the repeats glide to it like tape (the pitch bends, at most from half to one and a half).

The graph shows the repeats: left above the line, right below, each FEEDBACK times the one before. Every repeat comes
0.9 ms after its beat (the rate converters); the repeats are exactly the time apart.

![FX DELAY: 1/8 dotted at 120 BPM, the repeats left and right](img/screen-delay.png "FX DELAY")

**REVERB**: the graph shows the plate's decay to −60 dB over 8 seconds, and its RT60.

![FX REVERB: DECAY, TONE, FROM DELAY and LEVEL](img/screen-reverb.png "FX REVERB")

On the FM-1 the delay and the plate together cost about half of a voice at 2X (760 µs a block at 360 MHz), shared
between the two cores.

### Recording over USB

Connected by USB, the FM-1 is also an audio input for the computer or phone: its stereo output, 16-bit. Record it as
you would any other input. It goes at 44.1 or 48 kHz, whichever the computer or phone asks for, and in time with the
computer's or phone's clock rather than its own (44,117.6 Hz), so a long recording stays clean and in tune. If a
phone records it with clicks at 44.1 kHz, set the app to 48 kHz: some phones take only 44 of the 45 frames the FM-1
sends in some milliseconds at 44.1 kHz. Each voice's DC blocker keeps an offset (a Slope into BAL IN, say) out of the
recording, as the analogue outputs' capacitors do.

## 12. What is not there yet

Lane reset rules (v1.1).
