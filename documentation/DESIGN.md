# FM-1 West Coast firmware – feature & UI plan

Nov 15, 2026 · @Roger · Working name: **COASTLINE** (avoid using "0-Coast" in the product name)

## 1. Concept in one paragraph

Four independent mono voices, each a software model of the Make Noise 0-Coast signal path (triangle-core oscillator → Overtone → Multiply → Balance → Dynamics low-pass gate, with Slope and Contour as the two function generators). Notes come from **eight free-running step-sequencer lanes** (A and B per voice), each with its own length, clock division and direction, so polymeter is the default. Every voice keeps the 0-Coast's normalled connections, and a **patch matrix** gives each input jack two extra "cables" with an attenuverter (−1…+1). Any lane CV/gate and any voice output can be a source, so voices can modulate each other. Live play is built around a **Perform page** (Balance, Dynamics, Slope Response, Contour Response by default) plus user-built **Macro pages** where one knob can drive parameters on several voices.

## 2. Notes from the source material

Things worth getting right before UI work, checked against the official manual you attached:

- **Balance normal is the Triangle, not the Square.** The manual's "Overriding Normals" section says Balance normally sets the mix between the fundamental Triangle core and the Overtone path, and that patching the Balance input lets you replace the Triangle (e.g. with the Square). The 0coast.md summary says Square; the plan follows the manual.
- **Voltage Math:** channel 1 is fixed at unity, channel 2 has the attenuverter and is normalled to an offset (so with nothing patched the knob is an offset). Both outputs carry the same sum.
- **Slope tracking is in the manual, briefly.** The program page "7. Calibrate: MIDI\_A & MIDI\_B" covers the internal VCO and an external VCO, and the patch example "East Coast Bass" says it needs the cycling Slope calibrated and points to that page. The step-by-step Slope procedure from the video (EOC → Tempo, MIDI B CV → Time, Cycle on, Rise min, Response linear, Fall until PGM B lights) is not spelled out, so the video is the reference for behaviour.
- **Slope rises 0→8 V then falls, no sustain; Trigger only sees the rising edge.** EOC is high whenever Slope is *not* falling. EON goes high after Onset and low after Decay (measured: when the Contour is back at 0 V).
- **Lin FM overdrives above \~80% and stops tracking**; exponential FM is done by patching to 1V/Oct. Worth modelling, since it is part of the sound.
- **Vari-Response also changes the overall time** of Slope, not only the curve. Relevant to tracking (section 5).
- **1V/Oct is summed, not switched.** MIDI A CV is wired to the oscillator for good and the 1V/Oct jack adds to it
  (manual p. 16, 33). The other normals are switching jacks: a cable replaces them.
- **Slope also feeds Overtone.** Towards Overtone full CW the Slope is blended into the audio path: ring-mod-like
  unless the Slope is tuned to the oscillator (p. 23). A tracked Slope (section 5) is at home here. Measured: it is
  *added* from about 3:00, not multiplied; the ring-mod sound is two unrelated pitches side by side.
- **Measured on a unit** (documentation/0coast-measurements.md, decision 30): Overtone lowers the Triangle into a soft
  clipper (flat-topped at 7:00, a sine by 10:00) and brings in narrow spikes where the Triangle turns, until only the
  spikes are left; Multiply is a sine folder that passes the signal as it is at 7:00; Dynamics is a one-pole low-pass
  (about 190 Hz to 11 kHz) with a gain that is full from the panel's 2:00 mark; Sustain at full holds about 9.1 V,
  above the Onset's 8 V; Vari-Response bends the curve so the rate grows exponentially with the voltage, and the time
  follows from the bend.
- **Fixed wires are not normals.** Triangle and Square → Overtone → Multiply → Balance (OVRTN side) → Dynamics →
  output have no jacks. The normals are MIDI A gate → Contour Gate, Triangle → Balance input (FUND side),
  Slope → Multiply CV, Contour → Dynamics CV, an offset → Balance CV, and an offset → Math Ch 2.
- **The Balance and Dynamics knobs are attenuators** on their CV inputs. Balance CV is normalled to an offset, so the
  Balance knob works as a panel control until a cable goes in, and then scales the cable (p. 34).
- **No Cycle jack:** the 0-Coast's Cycle is a button only. The Slope Cycle input in section 4 is an addition.
- **Contour's Vari-Response is linear ↔ expo** (Slope's is log ↔ linear ↔ expo) and also changes the overall time.
  **Dynamics is transistor-based**, not a vactrol LPG, so any "woodiness" is an addition.

## 3. Hardware we are designing for

From the official manual and the docs of other FM-1 firmwares (check against a unit before freezing the layout):

- 1.54" colour TFT; bottom bar conventionally shows what K1–K4 do.
- Encoders: **K1–K4**, **SELECT**, **PRESETS**, **ALGORITHM**, **MASTER** (volume). Don't rely on encoder push.
- Buttons: PLAY, REC, HOME, SCL, ENV, LFO, EDIT, GLO, SAVE, ARP, SEQ, FX, OCT−, OCT+.
- 27 silicone keys: 16 white, 11 black.
- Conventions shared by several firmwares that are worth keeping so muscle memory carries over: ALGORITHM selects track, SELECT turns pages, pressing a page button again goes to its next page, OCT+ = enter/confirm, OCT− = back, white keys = steps, black keys = track/lane select while a button is held.

## 4. One voice ("coast")

Each of the four voices has the full 0-Coast panel. All values are per voice and stored in the project.

| Block | Panel parameters | Inputs (matrix destinations) | Outputs (matrix sources) |
| --- | --- | --- | --- |
| Oscillator | Pitch (coarse), Fine, Lin FM level | 1V/Oct, Lin FM | Triangle, Square |
| Overtone | Overtone (towards max it blends in Slope), CV attenuator | Overtone CV | – |
| Multiply | Multiply, CV attenuverter | Multiply CV | – |
| Slope | Rise, Fall, Vari-Response, Cycle, Track mode | Trigger, Time, Cycle (an addition: no jack on the hardware) | Slope, EOC |
| Contour | Onset, Sustain, Decay, Vari-Response | Gate, Decay | Contour, EON |
| Balance | Balance (attenuator on Balance CV) | Balance input (audio), Balance CV | – |
| Dynamics | Dynamics (attenuator on Dynamics CV) | Dynamics CV | Dynamic (audio out) |
| Voltage Math | Ch 2 attenuverter / offset | Ch 1, Ch 2 | Sum |
| Random | Probability/scale (optional) | Clock | Random |
| Output (new) | Level, Pan, Glide (A lane) | – | – |
| EQ (new) | Four bands: LOW shelf, LO MID and HI MID bells, HIGH shelf; a gain each, SCL + knob its frequency | – | – |

**Normals per voice (the default patch, editable in the matrix):**

- Lane A CV → 1V/Oct: summed, like MIDI A CV on the hardware; cables add to it (section 7)
- Lane A gate → Contour Gate
- Lane B → Slope (depends on the lane's role, section 6)
- Triangle → Balance input (FUND side)
- Contour → Dynamics CV; Slope → Multiply CV
- Offset → Balance CV (so the Balance knob sets the balance); Offset → Math Ch 2
- Global clock → Random clock

**Fixed wires (not in the matrix):** Triangle and Square → Overtone (+ Slope towards Overtone max) → Multiply →
Balance (OVRTN side) → Dynamics → Output (the Dynamic output, the matrix's DYN source) → a DC blocker (decision 51) →
**EQ** → Level, Pan, FX send → the mix (decision 41).

**The EQ** (decision 41): four bands in series, after the voice's output and before its LEVEL, PAN and SEND, so the
send effect hears it and the voice meters read after it; the DYN source stays before it, so patches sound as without
it. Not in the matrix.

| Band | Kind | Frequency | First at |
| --- | --- | --- | --- |
| LOW | low shelf | 20 Hz – 1 kHz | 100 Hz |
| LO MID | bell, Q 0.9 (about 1.5 octaves) | 50 Hz – 5.1 kHz | 400 Hz |
| HI MID | bell, Q 0.9 | 200 Hz – 16 kHz | 2 kHz |
| HIGH | high shelf | 1 kHz – 19.3 kHz | 8.1 kHz |

Gains −15…+15 dB (0.5 dB a detent; 7–12 o'clock cuts, 12–5 boosts), 0 dB at first; frequencies on a
twelfth-of-an-octave grid from 20 Hz (a step a detent). A flat band is out of the path, and a flat EQ costs nothing.

**Optional character controls (GLO page, global):** analog drift, Lin FM overdrive on/off, LPG "woodiness" (a vactrol-like decay tail on Dynamics: an addition, the hardware's is transistor-based; off by default). **Quality** (alias control, matrix rate) is a GLO setting too (section 12, decision 6).

- **Drift** (0–100 %, off by default): each voice's pitch wanders slowly (below 1 Hz), each voice on its own, up to a
  few cents at 100 %.
- **Woodiness** (0–100 %, off by default): Dynamics opens as fast as before but closes slowly, like a vactrol; at 100 %
  its tail lasts up to about a second. At 0 % Dynamics is exactly as the hardware's.

## 5. Slope as a tracking oscillator

The hardware only tracks 1V/Oct at one calibration point: Cycle on, Rise at minimum, Response linear, Fall around 50%, CV into Time. In software tracking can be exact, so the question is how much of the hardware behaviour to keep. Proposal: a per-voice **Track** setting with three values.

- **Off** — Slope is an envelope/LFO exactly as on the hardware. Time input is a speed CV with no scaling promise.
- **Cal** (faithful) — Time input is 1V/Oct. Rise, Fall and Response act as times, as on the hardware, so moving them away from the calibration point detunes the oscillator by a constant offset; the 1V/Oct scaling stays exact (the hardware's scaling errors are not modelled: section 12, decision 2). Fall at 50% = unison with the lane's note; the screen shows the offset in cents next to Fall so the user can find it again.
- **Lock** (musical) — the period always follows the note. Rise becomes a **skew** (ramp ↔ triangle ↔ saw), Fall becomes a coarse **interval** (−24…+24 semitones) so Slope can sit at a fifth or an octave above the main oscillator, and Response only bends the shape (section 12, decision 8).

When Track is Cal or Lock, the display shows Slope's pitch as a note name, and Cycle is forced on. Turning Track on also offers to set the Lane B role to **OSC** in one step.

In Lock, the interval can be played from the keys: on the SLOPE page, **SCL held + a key** sets Fall to that note's
distance from C4 (C5 = +12, C3 = −12; OCT− twice reaches −24 at C2, OCT+ once +24 at C6), and it stays when the key is
let go (decision 38). Lock's
interval steps; it doesn't glide through the semitones between.

Typical uses that should be one or two presses away: Overtone towards max (Slope is wired into Overtone: a tuned, ring-mod-like timbre with no patching), Slope → Lin FM (tracked FM ratio), Slope → Balance input (second oscillator in the mix), Slope → Multiply CV at audio rate.

## 6. Sequencer: eight lanes

**Lanes:** 1A, 1B, 2A, 2B, 3A, 3B, 4A, 4B. Each lane is a CV + gate sequence, free-running and independent.

**Per-lane settings (ARP button → LANE page):**

- Length 1–64 steps; first step (offset)
- Clock division/multiplication (/16 … ×4, plus triplets)
- Direction: forward, reverse, ping-pong, random, drunk
- Swing; offset (every step later by a note value, decision 28)
- Scale + root (or "follow global"), transpose, octave range
- Glide (A lanes)
- Role (B lanes): **TRIG** (gate → Slope Trigger, CV free), **OSC** (CV → Slope Time with tracking, gate → Slope phase reset (hard sync); with **FOLLOW A** on, the default, Slope tracks lane A's pitch plus B's note as an interval, so an empty B lane is unison: section 12, decision 10), **FREE** (no normals; CV/gate only via matrix). A lane's CV and MOD move only on a step that plays and hold between; but an empty B lane (no step that can play: none gated with a chance above 0, from FIRST, LENGTH of them) is at C3 (0 V, MOD 0) while its gate is down, whatever it played before (another scene's notes, its steps cleared), so FOLLOW A is unison whichever scene came before. An A lane holds its last note (a release keeps its pitch)
- Reset: free / on bar / on another lane's wrap

**Per-step values:** gate on/off, note, gate length (incl. tie), probability, ratchet (1–4), and one extra **MOD** value (0–100%) that appears as its own matrix source ("velocity/accent" for Dynamics, Overtone or Decay). MOD is cheap to add and makes the lanes much more useful as modulation sources, so I would put it in v1.

**Step editing (SEQ):**

- Black keys 1–8 select the lane: by themselves on SEQ, LANES and LANE, with SEQ, ARP or SCL held elsewhere and in keyboard mode (decision 27); the lane's colour shows on the screen.
- 16 white keys = 16 steps of the visible page; SELECT moves between pages of 16 (up to 4 pages). Tap toggles gate.
- Hold a step: K1 note, K2 length, K3 probability, K4 ratchet; PRESETS edits MOD. Holding two steps and turning a knob edits both.
- Set length fast: hold ARP, tap a white key = last step.
- Live/step record: SCL turns the keys into a keyboard for the selected lane; REC records into it at the playhead (live) or advances one step per key when stopped (step record).
- External MIDI plays the voices the same way: each voice's channel (set on GLO; 1, 3, 5, 7 by default) plays its lane A, the next channel its lane B; a held note takes over the lane's CV and gate, and REC records it (section 12, decisions 5 and 49).

**LANES overview page (press SEQ twice):** eight rows, one per lane, each showing its length as a bar with a moving playhead, so polymeter is visible at a glance. On this page white keys 1–8 mute/unmute lanes.

**Clock:** global BPM, MIDI clock in, start/stop/song position. The clock and each lane's wrap pulse are matrix sources.

**Scenes** (decisions 33, 46): a project has twelve scenes, each its own eight lanes (their steps and settings). One
plays; the pages edit the one playing. Scenes are picked with white keys 5–16 on the HOME pages (section 8), and each
can lock some of the voices' parameters (decision 34). The lane mutes are the lanes', the same in every scene, set on
the LANES page.

**Definitions** (milestone 3):

- A step is a 16th note at ×1. Divisions: ×4, ×3, ×2, 16T, ×1, 8T, /2, 4T, /4, /8, /16 (a 64th to a whole note).
- Gate length 5–100 % of the step, or **TIE** (held into the next step, no new gate). Probability 0–100 %, drawn once a
  step (a ratcheted step plays all its parts or none). Ratchet 1–4: the step split evenly, each part with the step's
  length. Swing 50–75 %: every second step later by (swing − 50 %) × 2 steps. MOD 0–100 % is 0–8 V as a source.
- **OFFSET** (LANE MORE, K4): every step of the lane later by a note value (1/64, 1/32T, 1/32, 1/16T, 1/16, 1/8T,
  1/16D, 1/8, … 1/1), shorter than its step (x1: up to 1/16T; at x4 none). Its gates, ratchets, pitch and MOD move
  with it. A shorter DIVISION shortens it. FIRST keeps choosing which steps of the 64 play (no wrap-around).
- **DUPLICATE** (ARP held + OCT+): the steps played (from FIRST, LENGTH of them) copied right after themselves, round
  past step 64, and LENGTH doubled; refused past 64 steps. With LENGTH set back, it makes the wrap-around that FIRST
  doesn't.
- Directions: forward, reverse, ping-pong (the ends once), random, drunk (one step either way, bouncing at the ends).
- Octave: a shift of −3…+3 octaves. Scale **GLOBAL** follows the SCL page's scale and root.
- Live record lands on the nearest step, with the gate length as held (to 5 %). Step record (stopped) writes the step
  under the cursor and moves on; PRESETS moves the cursor (a rest).
- Outside SEQ and LANES the keys play the selected lane even without SCL (section 12, decision 12), and the voice's other lane follows the key unless it plays its own steps (decision 49). A released key's pitch stays until the lane plays a note of its own or another comes (decision 50).

## 7. Patch matrix

### Model

Every input jack of every voice is a destination row with three parts:

- **N (normal):** the hardware's internal connection, shown and switchable. Like a switching jack, it turns **off automatically when slot A gets a source**; the user can turn it back on so the normal and the cable sum. The exception is **1V/Oct**: there lane A's pitch stays on and cables add to it, as the hardware's jack adds to MIDI A CV.
- **Slot A:** source + attenuverter (−1.00…+1.00).
- **Slot B:** source + attenuverter.

The panel knob for that input (e.g. the Multiply CV attenuverter) still scales the sum, as on the hardware. So the matrix is "extra cables", not a replacement for the panel.

### Sources (about 70)

| Group | Sources |
| --- | --- |
| Per voice ×4 | Triangle, Square, Slope, EOC, Contour, EON, Dynamic, Random, Math Sum |
| Per lane ×8 | CV, Gate, MOD, Wrap pulse |
| Global | Clock, MIDI note/velocity/mod wheel/aftertouch (per voice, on its channel: lane A's), Offset (+1 constant), four LFOs (SIN, SQR and an assignable wave each; decision 29) |

Naming on screen, short enough for the small display: `1·SLP`, `2·EOC`, `3·DYN`, `2B·CV`, `4A·GT`, `1A·MOD`, `CLK`.

### Definitions (milestone 4)

- **Destinations**, 15 a voice, normal in brackets: 1V/OCT (lane A's pitch: always on, cables add), LIN FM (audio),
  OVERTONE CV, MULTIPLY CV (Slope), SLOPE TRIG (lane B's gate in TRIG role), SLOPE TIME (lane B in OSC role), SLOPE
  CYCLE, CONTOUR GATE (lane A's gate), CONTOUR DECAY, BALANCE IN (audio; Triangle), BALANCE CV (an offset: the knob
  sets the balance), DYNAMICS CV (Contour), MATH CH1, MATH CH2 (an offset), RANDOM CLOCK (the clock). OSC role's phase
  reset goes with SLOPE TIME's normal (no row of its own). Since decision 31, 18: and the mix's LEVEL, PAN and SEND (no
  normal; the knob is the offset, the cables add, 8 V the knob's whole range: an LFO at 80 % pans hard left to hard
  right), read by the mix every 32 samples; they never close a loop.
- **Sources**, 86: per voice TRI, SQR, SLP, EOC, CON, EON, DYN, RND, MTH; per lane CV, GT, MOD, WRP (a 5 ms pulse as
  the lane's cycle begins); CLK (the 16ths); per voice's MIDI channel (lane A's) NT (1V/Oct from C3), VEL, MW, AT (0–8 V); OFS
  (+8 V: one unit sweeps a knob's range). On screen `1.SLP`, `2B.CV`, `4A.GT`, `M1.VEL`, `CLK`, `OFS` (the fonts have
  no middle dot). Since decision 29, 98: and the four LFOs' SIN, SQR and assignable wave (`LF1.SIN`, `LF1.SQR`,
  `LF1.TRI` by its shape), ±5 V or 0–5 V, read every 32 samples on control rows and every sample on audio rows.
- A row is its normal (when on) plus its cables, each amount (−1.000…+1.000) × the source in volts; the panel's knob
  for that input scales the sum. A cable can be switched off and keeps its source and amount (section 12, decision 15).
  The amount is in thousandths: within ±0.100 K4 moves it by 0.001 a detent (shown with three decimals), beyond by
  0.01 to the next hundredth (decision 35).
- Every cable from a voice's output is one block late (5.8 ms), whatever the patch (decision 13). Lanes, the clock,
  MIDI and the offset are on time. Control rows are read at each lane or clock change and every 32 samples; the audio
  rows (LIN FM, BALANCE IN) a sample each, and so are RANDOM CLOCK's cables, and Random's output is a sample each like
  the other voice outputs: a square into RANDOM CLOCK makes clocked noise at audio rate (decision 37).

### Rules that the UI should make visible

- **Gate destinations** (Contour Gate, Slope Trigger, Slope Cycle, Random Clock) fire above a threshold, so a negative amount means "never fires" unless the source is negative. Show a small gate icon on these rows.
- **Audio destinations** (Lin FM, Balance input) are meant for Triangle, Square, Slope in cycle, Dynamic. Control sources still work there (useful for odd effects), but the source picker lists audio sources first.
- **Feedback** (a voice patched into itself, or a loop across voices) is allowed. Mark the row with a loop icon so it doesn't surprise anyone.

### Screens

- **PATCH (per voice, LFO button):** one row per destination: `MULT CV  N● | A 2·SLP +0.62 | B 1A·MOD −0.30`. K1 row, K2 slot (N/A/B), K3 source (or PRESETS for fast browsing, grouped by voice/lane/global), K4 amount. OCT− clears a slot. ALGORITHM switches voice without leaving the page. On the rows whose input has a knob that scales the cables too (LIN FM, OVT CV, MULT CV, MATH CH2), PATCH shows the knob, draws the cables it silences (at 0) highlighted and says so when one is patched; K4 on the N slot sets that knob, and OCT+ on N switches the normal (decision 25).
- **CABLES (press LFO twice):** a flat list of every active cable in the project, sorted by destination, with on/off per cable. This is how you answer "why is voice 3 wobbling?" quickly.
- **Patch from here:** on any EDIT or ENV page, hold OCT+ while turning a knob → jumps to that parameter's CV row in PATCH with slot A selected. Back with OCT− (on an empty slot; on a slot with a cable OCT− clears it) or EDIT (decision 14; from ENV, back to ENV: decision 39).

## 8. Live control: Perform and Macro pages

### Perform page (HOME)

Fixed, always there, for the selected voice:

- K1 Balance · K2 Dynamics · K3 Slope Response · K4 Contour Response
- ALGORITHM changes voice (1–4); the voice colour frames the page.
- Screen: four large knob arcs with values, the voice's output scope behind them, and a thin strip at the bottom with the eight lane playheads.
- White keys 1–4 turn the voices on and off, 5–16 pick the scenes (decision 46), so the Perform page is also the place
  to arrange live; the lanes mute on the LANES page.

### Macro pages (HOME, then SELECT)

Up to 8 user pages after the Perform page. Each page has a name and four knob slots. Each knob slot has:

- A label (auto from the first target, editable)
- **1–4 targets**, each = voice (1–4 or ALL) + parameter + range (min/max; min > max inverts)
- Mode **ABS** (knob position maps into each target's range; targets jump on first move) or **REL** (turning adds to each target's current value, scaled by its range; no jumps). REL is the safer default for live use.

That covers "one page for voices 1 and 2": e.g. K1 = Balance on 1 and 2, K2 = Dynamics 1, K3 = Dynamics 2, K4 = Multiply on ALL, range 20–70%.

**Setting up a macro (no menu diving):**

1. On a Macro page, hold the knob slot's key (white key 1–4 while holding HOME) → the slot enters LEARN and flashes.
2. Go to any EDIT or ENV page or PATCH amount and turn a knob → that parameter is added as a target with its current value as min and the turned-to value as max.
3. Press HOME to return; the slot is ready. Hold the slot key + OCT− to remove the last target, + K1–K4 to fine-tune range on the MACRO EDIT sheet.

Matrix amounts (attenuverters) are valid macro targets, so a knob can "fade in a cable" live.

**Definitions** (milestone 5):

- HOME: the Perform page, then Macro 1–8 (HOME again or SELECT: the next). HOME acts when released, unless it was held
  for a key.
- HOME + white key 1–4 on a Macro page, **tapped** (released within 0.4 s, no knob turned): LEARN on or off for that
  slot. **Held**: the MACRO EDIT sheet while held: K1 picks a target, K2 its MIN, K3 its MAX, K4 its VOICE (1–4, ALL); PRESETS the slot's ABS/REL; OCT− removes
  the target (decision 16).
- During a LEARN every parameter turned (an EDIT knob but MODE, a Perform knob, PATCH's K4 on a cable) adds a target, up
  to four, its value before as MIN and after as MAX; turning it again moves its MAX (decision 17). The top bar of every
  page shows the learning slot; HOME returns to its Macro page and ends the learn.
- ABS: the slot keeps a position 0–1; turning moves it and sets each target to MIN + position × (MAX − MIN): they jump on
  the first move. REL, the default: each detent adds 1 % of each target's range (MAX − MIN, so MIN > MAX turns it the
  other way); a target inside its range stays in it, one outside walks in without a jump. A cable's amount is in
  thousandths (decision 35), so it moves by whole thousandths, one at least a detent. Knobs accelerate as elsewhere. Switching a slot from REL
  to ABS starts its position at the targets' mean place in their ranges.
- ALL applies a target to the same parameter (or row and slot) on every voice.
- Labels and page names are automatic in v1 ("BAL 1+2", "MULT ALL", "C3 DYN CV" for a cable, PATCH's row names; "MACRO 1"…"MACRO 8";
  decision 18).
- On every HOME page white keys 1–4 turn the voices on and off and 5–16 pick the scenes (decisions 19, 46); the keys
  play there only in keyboard mode. A muted voice is silent in the mix but runs on: its outputs still reach the matrix.
  The keys' lights there: a voice's key glows while it plays; the playing scene's key blinks, a scene asked for is lit
  until it starts, the other scenes with anything in them glow dim, the empty ones are dark.

### Scenes (decisions 33, 34 and 46)

Twelve scenes a project, each its own eight lanes (section 6) and up to 16 **locks**: parameters it holds at its own
values while it plays. The voices keep one sound for all scenes; a scene changes only what it locks.

- **White keys 5–16** on the HOME pages (keyboard mode off) pick scene 1–12. Stopped, at once. Playing, the scene is
  asked for (the top bar flashes `S1>3`, `S3>11`) and starts as **SWITCH** says (GLO CLOCK, K3, the project's): **BAR** (the
  default: at the next bar line, 4 beats from PLAY, every lane from its FIRST step), **STEP** (each lane at its own next
  step, where it is: its place wrapped into the new length), **1A END** (when lane 1A starts its cycle again, every
  lane from FIRST). The playing scene's key takes a request back. A note held across a restart ends there; the new
  step's gate comes a moment later (a fresh gate). SWITCH also times a project loaded while playing (section 10,
  decision 40).
- The **Perform and Macro pages** show the twelve scenes as a row of keys (the playing one lit, the used ones marked);
  every page's top bar shows the playing scene (`S2`, `S12`) where its tabs leave room. On HOME the keys' lights show
  them too: the playing scene's key blinks, one asked for is lit, the used ones glow dim.
- **SAVE held + white key 5–16** (HOME pages): the playing scene, its lanes and locks, copied into that scene (an empty
  one copied over a used one empties it).
- **Locks.** Anything a macro can learn can be locked: an EDIT or Perform knob (not MODE), a cable's amount in PATCH,
  an FX or LFO knob. **HOME + white key 5–16, tapped**: LOCK learn for that scene (the top bar flashes `LOCK S2`;
  another scene than the playing one is asked for, and the learn acts once it plays). Every parameter then turned is
  locked in the scene at the turned-to value (up to 16: `LOCK FULL`); HOME ends it. **Held**: the SCENE sheet while
  held: the scene's locks, K1 the lock, K4 its value, OCT− removes it.
- **Turning a knob** in the playing scene: a locked one changes the scene's value, any other the project's (every
  scene hears it). A locked knob shows the scene's number by its arc (EDIT, Perform, FX, LFO).
- **On a switch** the old scene's locked parameters go back to their own values and the new scene's locks apply, gliding
  as a project load does (the frame applies them as the render reports the switch: at most a frame later). A preset
  loaded or a voice copied changes the voice's own sound; the playing scene's locks on it stay on.
- A later idea: a macro that morphs from the own values toward a scene's locks.

## 9. Navigation map

| Control | Role |
| --- | --- |
| HOME | Perform page; SELECT to Macro pages. White 1–4 = voices on/off, 5–16 = scenes; hold HOME + white 1–4 = macro slot learn (Macro pages), HOME + white 5–16 = scene locks |
| EDIT | Voice pages (SELECT or EDIT again: the next): OSC · TIMBRE (Overtone/Multiply) · OUT (Balance/Dynamics/Level/Pan) · EQ (the four bands; decision 41) · UTIL (Math/Random/Glide); back on the page it showed last (decision 39) |
| ENV | The voice's envelopes, SLOPE · CONTOUR, on ENV only (decision 39): back on the page it showed last; again (or SELECT) toggles them |
| LFO | PATCH (per voice); press twice = CABLES |
| SEQ | Step edit for the selected lane; press twice = LANES overview |
| ARP | LANE settings (length, division, direction, role, scale) |
| SCL | Keys play the selected lane (keyboard mode), scale select; held on SLOPE in LOCK, the keys set the interval (decision 38); held on EQ, K1–K4 set the bands' frequencies (decision 41) |
| GLO | Tempo, MIDI channels/clock, character settings, quality, display, CPU debug line; the four LFOs (LFO, LFO SET; decision 29); the USB port: a computer or USB headphones (USB; decision 54) |
| FX | Mixer: level, pan and send for the four voices; the send effect (section 12, decision 4) |
| SAVE | Save project; hold = quick save; held + black key = lane copy, + white 5–16 on HOME = scene copy |
| PLAY / REC | Transport; REC records into the selected lane |
| ALGORITHM | Select the lane 1A, 1B, 2A … 4B; the voice is always the selected lane's (two detents a voice; decision 27) |
| SELECT | Pages within the current section |
| PRESETS | Browse lists (sources, voice presets, projects) |
| OCT+ / OCT− | Confirm/enter · back/clear; OCT+ held on EDIT or ENV = patch from here |
| Black keys 1–8 | Select lane 1A…4B: by themselves on SEQ, LANES and LANE (not in keyboard mode), with SEQ/ARP/SCL held anywhere (decision 27) |

**The LFOs** (GLO, between CLOCK and MIDI; decision 29), after Xaoc Batumi:

- **MODE** (PRESETS on the LFO page): FREE (four independent LFOs), QUAD (LFO 1 the master, 2–4 at 90°, 180°, 270°),
  PHASE (2–4 shifted by their own amount), DIVIDE (2–4 at a division of the master: 2, 3, 4, 5, 6, 8, 12, 16, 24, 32,
  their cycles starting on the master's).
- **LFO page**, Batumi's four sliders: FREE K1–K4 the rates; QUAD K1 the rate, K2–K4 the levels; PHASE K1 the rate,
  K2–K4 the phase shifts; DIVIDE K1 the rate, K2–K4 the divisions. Four panels: each LFO's assignable wave and where
  it is.
- **LFO SET page**: K1 the LFO, K2 SYNC (FREE: 0.01–100 Hz; CLOCK: a division of the clock, 8 bars … 1/32 with
  dotted and triplets, its phase locked to the clock's position, so it restarts with PLAY and follows MIDI clock),
  K3 SHAPE of the assignable output (RAMP, SAW, TRI, TRAP), K4 RANGE (±5 V or 0–5 V). In QUAD, PHASE and DIVIDE only
  LFO 1's SYNC counts.
- Their settings are the project's; their knobs can be learned into macros. No LFO inputs on PATCH yet.

**The voice pages' knobs** (section 12, decisions 9, 39 and 41; EDIT: OSC, TIMBRE, OUT, EQ, UTIL; ENV: SLOPE, CONTOUR):

| Page | K1 | K2 | K3 | K4 | Graph |
| --- | --- | --- | --- | --- | --- |
| OSC | Pitch | Fine | Lin FM | – | the Triangle, live; note and Hz |
| TIMBRE | Overtone | Overtone CV | Multiply | Multiply CV | the output, live, scaled to fill |
| SLOPE | Rise (Lock: skew) | Fall (Cal: cents off; Lock: interval) | Response | Mode | the Slope's shape, its live level |
| CONTOUR | Onset | Sustain | Decay | Response | the Contour's shape, its live level |
| OUT | Balance | Dynamics | Level | Pan | the output, live |
| EQ | LOW gain | LO MID gain | HI MID gain | HIGH gain | the response, a numbered mark at each band |
| EQ, SCL held | LOW Hz | LO MID Hz | HI MID Hz | HIGH Hz | (the knob row shows the frequencies; SCL + K1/K2 set no scale or root there) |
| UTIL | Math CH 2 | Glide | – | – | Math's and Random's outputs |

SLOPE's **Mode** is one knob for Cycle and Track: ONE-SHOT, CYCLE, CAL, LOCK (Cal and Lock always cycle).

**FX** (milestone 7, decisions 4 and 24): FX, then FX again or SELECT, goes through five pages:

| Page | K1 | K2 | K3 | K4 | Graph |
| --- | --- | --- | --- | --- | --- |
| LEVEL | voice 1's level | voice 2's | voice 3's | voice 4's | four strips: level and meter, send, pan |
| SEND | voice 1's send | … | … | … | the same |
| PAN | voice 1's pan | … | … | … | the same |
| DELAY | TIME (PRESETS: SYNC or FREE) | FEEDBACK | TONE | LEVEL | the repeats, left and right |
| REVERB | DECAY | TONE | FROM DELAY | LEVEL | the decay, RT60 |

- The send is mono, after the voice's level and mute. LEVEL and PAN are the OUT page's.
- The **delay** is a stereo ping-pong of up to 1 s. Its time is a division of the clock (1/32 … 1/2, dotted and
  triplet) or free (10 ms – 1 s); a time change glides like tape. TONE darkens the repeats.
- The **reverb** is a plate. FROM DELAY feeds the delay's repeats into it.
- Both run at half rate (22 kHz) and cost nothing while nothing is sent (the sends at 0, or their voices silent) and
  their tails have died away.
- The FX settings belong to the project, the sends to the voices (so voice presets keep them). Every FX knob can be
  learned into a macro.

## 10. Saving

- **Project** = 4 voices + matrix + 12 scenes of 8 lanes + macro pages + tempo. A handful of slots, plus import/export
  over USB.
- **Voice presets** (panel settings of one voice, optionally its patch rows and its B lane's role and FOLLOW A: decision 53) can be loaded into any voice and copied between voices (EDIT, hold SAVE + ALGORITHM to pick the target voice).
- **Lane patterns:** copy/paste a lane to another lane (handy for B lanes that mirror A).
- **Init project** = four voices in the 0-Coast default sound with factory normals only, lanes at 16 steps.

Definitions (milestone 6):

- A **project** is the four voices (panels and names), the matrix, the twelve scenes (each its eight lanes and its
  locks; the lanes' mutes), the playing scene and SWITCH, the macro pages, the tempo, the global scale and root,
  OVERDRIVE, DRIFT and WOODINESS, and the voice mutes (decisions 20, 33, 34, 46). The **unit**
  keeps the rest: QUALITY, the CPU's clock, the MIDI channels and clock source, the keys' octave and keyboard mode, the pages, and
  which slot is current. The unit settings are saved with every project save and load.
- **8 project slots** and **32 voice presets**. Names are 12 characters from ` A–Z 0–9 -+/&.#'!?`: K2 moves the cursor,
  K3 changes the character. Macro labels and page names stay automatic (decision 18).
- **SAVE tapped**: the PROJECT page (the working project's name, the 8 slots, then INIT and DEMO). There SAVE again
  saves into the selected slot (another used slot: SAVE once more to overwrite), OCT+ loads it (with unsaved changes:
  OCT+ once more; playing, as SWITCH says: below), OCT− goes back. INIT and DEMO load as a project with no slot; an
  empty slot loads nothing.
- **Example projects** (decision 36): a slot that has never been saved holds the firmware's example for it, if it has
  one (slot 1: SLOPE SYNC; slot 2: BOILING). It lists and loads like a saved project, and saving into the slot replaces
  it for good (from another project, SAVE once more, as for any used slot). Nothing of an example is in the flash: a
  backup leaves it out, and it shows again in a slot left empty. The first start plays the DEMO in the first slot with
  nothing in it (slot 3), so a quick save never replaces an example. Examples are made as the DEMO is: `tools/demo_from_backup.py BACKUP
  --slot N --example S` (app/proj/exampleS_data.h, listed in app/proj/examples.h).
- **SAVE held** (0.6 s): quick save into the current slot (none: the PROJECT page asks for one). **SAVE held +
  ALGORITHM** on EDIT or ENV: copy the selected voice (panel, name, patch rows; its B lane's role and FOLLOW A, scene by
  scene: decision 53) into the voice turned to, on release. **SAVE
  held + black key 1–8**: copy the selected lane (its steps and settings; the target keeps its role, FOLLOW and mute)
  into that lane.
- **PRESETS turned on an EDIT or ENV page**: the VOICE PRESETS sheet (the voice's name, INIT, the 32 presets): OCT+ loads the
  selected one into the voice with its patch rows (PATCH on, as the sheet starts; K4 left turns PATCH off: the panel and
  name only, the voice's cables stay; decision 32), SAVE stores the voice in it (a used one: SAVE once more); OCT−,
  EDIT or ENV closes it. A preset keeps its voice's patch rows; loaded into another voice, the sources that
  were the voice's own (its outputs, its lanes, its MIDI channel) become the new voice's, the others stay. It keeps its
  B lane's role and FOLLOW A too, which a load with PATCH sets (decision 53).
- Saving works while playing: the flash is erased in short windows, the sound running between them (decision 21). **Loading while playing**
  (decision 40): the project is asked for and starts as the playing project's **SWITCH** says, as a scene does: at the
  next **BAR** or when its lane **1A ENDs** its cycle, every lane from FIRST of the new project's scene and its sound
  (panels, cables, tempo, LFOs, FX) in the same block; meanwhile the playing project plays on, and the top bar flashes
  `LOAD 3` (`LOAD INIT`, `LOAD DEMO`). At **STEP**, and stopped, it loads at once between two blocks: the panels glide
  to the new values and the lanes take their new steps from the next step, where they are. Another OCT+ replaces the
  request, STOP lands it at once, and no scene can be asked for meanwhile (it starts on its own). Its unsaved changes
  are asked about before the request; changes made while it waits go with the playing project. The slot the next start
  loads changes when it lands, and is saved once the clock stops (decision 21: no flash written while it plays).
- **DEMO** is a project made on the instrument (or in the browser emulator), saved, backed up ("Save backup"), and
  turned into data by `tools/demo_from_backup.py BACKUP --slot N` (app/proj/demo_data.h, named DEMO). It loads only if
  it fits the current project format (or one the firmware upgrades); else the coded demo, which is also the host
  scripts' fixture ("demo shipped" gives a script the real one). It starts on scene 1, whichever scene was playing
  when it was saved (that scene's locked knobs at their own values); its SWITCH is as saved.
- **Formats:** a project from before the matrix's mix rows (PJ03; presets VP02) is upgraded as it loads, the new rows
  empty (decision 31); one from before the scenes (PJ04, PJ03) loads with scene 1 playing, its lanes as they were,
  scenes 2–4 empty, SWITCH at the bar and no locks (decision 33); one from before the EQ (PJ05 and older; presets VP03
  and older) loads with the EQ flat at its default frequencies (decision 41); one from before twelve scenes (PJ06 and
  older, its scenes' lanes LN01) loads with its four scenes' locks moved into those scenes and scenes 5–12 empty
  (decision 46): slots, presets, the DEMO, the examples and older backups. A slot is written whole in the new format
  when saved. A voice preset keeps its EQ on the knobs' grids (half a dB,
  a semitone: a macro's value between is rounded when the preset is saved), so 16 still fit a store object.
- **The store** (decisions 33, 46): a slot is the project (PJ07) and one object for each scene that has anything in it
  (SC07: its lanes and locks). A scene whose lanes are as a fresh scene's (mutes aside) and that has no locks is empty
  and takes no room. Scene 1's object is where a slot's lanes were, scenes 2–4's where they were, scenes 5–12 are 64
  more. The slots' 104 objects share a pool of 65 flash sectors (fm1-base's `APP_STORE_POOL`), whose first 32 held
  the slots before, so saved projects are read where they are. A save writes the project and the used scenes that
  changed since the slot was loaded or saved (another slot: all of them), so a save takes no longer than before for
  one scene changed (decision 21: the sound plays on); it erases the slot's objects of scenes now empty. It first checks the
  pool has room for what it writes: if not, `STORE FULL / NOTHING SAVED`, nothing is written or erased, and the
  project stays unsaved. PROJECT shows the room left in scenes (`ROOM: 23 SCENES`; a project saved into a new slot
  takes one more). Room comes back by emptying scenes (an empty scene copied over a used one) or saving a smaller
  project over a slot, or emptying a slot over USB (decision 48); the FM-1 itself has no slot delete.
- **USB, one at a time** (decision 48): each slot (as saved, with its scenes) and each voice preset is a file
  (`project-1`…`project-8`, `preset-01`…`preset-32`) through fm1-base's companion services, read at any time,
  replaced or emptied while stopped. The site's PROJECTS page (`projects/`) downloads them named after what they hold
  (`SONG.cstp`, `BASS PLUCK.cstv`), sends one back into any slot or preset, and keeps them all in one zip;
  `fm1-base/tools/fm1_companion.py get` / `put` does the same from a script.
- **USB, all at once**: fm1-base's backup and restore, all or nothing: every project slot with its scenes, the presets and the unit
  settings (decision 22; `fm1-base/tools/fm1_backup.py --magic CSTL`). The backup is version 3 (scenes 5–12's objects
  after version 2's); a version-2 backup restores as it is, its scenes 5–12 empty, and `tools/backup_upgrade.py OLD
  NEW` makes a version-1 backup (from before the scenes) or a version-2 one version 3, the scenes it had not empty.

## 11. Scope

**v1 (playable):** 4 voices with normals, Slope tracking (Off/Cal/Lock), 8 lanes with length/division/direction/role, per-step gate/note/length/probability/MOD, ratchets, swing, drunk direction, PATCH + CABLES (with on/off per cable), Perform page, Macro pages with learn, projects and voice presets, voice and lane copy, MIDI clock in, MIDI notes playing voices 1–4, FX mixer page (the send effect once four voices' CPU is measured).

**v1.1:** lane reset rules.

**Later:** a morph toward a scene's locks, MIDI into the B lanes (the 0-Coast's MIDI B idea), motion recording of macros, song/chain of lane patterns.

**Risk to check early:** CPU. Four wavefolders with alias control plus four audio-rate Slopes and audio-rate matrix paths may not fit. Prototype one voice and measure. The matrix runs at audio rate for audio destinations only and at control rate elsewhere (invisible to the user). Four voices are fixed (decision 6): if they don't fit, the GLO quality setting lowers alias control and matrix rate first. Measured on the FM-1: they fit at 2X on two cores (decision 42).

## 12. Open questions: decided

Decided Nov 15, 2026. Do not reopen them.

1. **Normals:** faithful per jack. A switching-jack normal turns off when slot A gets a source and can be turned back on to sum. 1V/Oct is summed: lane A's pitch stays and cables add (section 7).
2. **Slope Track:** Off, Cal and Lock. Cal models the offset only: Rise, Fall and Response act as times and detune by a constant amount; the 1V/Oct scaling stays exact (no invented scaling errors).
3. **Per-step MOD:** in v1.
4. **FX:** a mixer page (level, pan, send per voice) and one shared stereo send (delay and reverb) that costs no CPU when off. Built after four voices' CPU is known; which delay and reverb is decided then (SM-87's MIDIVerb model is MIT-licensed and could be reused).
5. **MIDI:** MIDI channels 1–4 play voices 1–4 in v1, the way the keys do in SCL keyboard mode: a held note takes over lane A's CV and gate, and REC records it. Revised by decision 49: lane B on the voice's channel + 1, the defaults 1, 3, 5, 7.
6. **Voice count:** fixed at 4. If the CPU is short, the GLO quality setting (alias control, matrix rate) gives first.
7. **Slope → Overtone** (from the manual, p. 23): modelled as a fixed wire, as on the hardware. Towards Overtone max, the Slope is blended into the audio path.
8. **Slope Lock knobs:** Rise = skew (ramp ↔ triangle ↔ saw), Fall = interval (−24…+24 semitones), Response bends the shape only (section 5 had Rise/Fall as the skew and Fall as the interval at once).
9. **SLOPE page, K4 = Mode:** ONE-SHOT → CYCLE → CAL → LOCK, one knob for Cycle and Track (the page has four knobs and five controls; Cal and Lock always cycle).
10. **OSC role, FOLLOW A:** a switch per B lane, on by default: Slope tracks lane A's pitch plus B's note as an interval. Off: B's own notes (section 6). An empty B lane is at C3 whatever it played before (a scene's notes do not carry into an empty lane of the next).
11. **Ratchets, swing, drunk direction** are in v1 (milestone 3), not v1.1; lane reset rules stay in v1.1.
12. **Keys:** outside SEQ and LANES (and the HOME pages: decision 19) they play the selected lane even without SCL; SCL makes them play on SEQ and LANES too. Revised by decision 49: the voice's other lane follows the key.
13. **Cables from a voice's output are one block late** (5.8 ms), loop or not: identical on one or two cores, no ordering rules. Lanes, the clock, MIDI and the offset are on time.
14. **OCT− after "patch from here":** clears a slot that has a cable; on an empty slot it goes back to the EDIT page (EDIT does too).
15. **Cables on/off** (CABLES and PATCH) is in v1 (milestone 4), not v1.1.
16. **Macro slot gesture:** HOME + white key 1–4 tapped toggles LEARN; held, the MACRO EDIT sheet (K1 target, K2 MIN, K3 MAX, K4 VOICE, PRESETS ABS/REL, OCT− removes the target).
17. **Learn adds a target for every parameter turned** (up to four; the same one again moves its MAX).
18. **Labels and page names are automatic** in v1; a text editor comes with projects.
19. **White keys on every HOME page mute** (1–8 lanes, 9–12 voices), as the Perform page's; they play there only in keyboard mode. Revised by decision 46: 1–4 the voices, 5–16 the scenes; the lanes mute on LANES.
20. **A project keeps its sound:** besides section 10's list, the global scale and root, OVERDRIVE, DRIFT, WOODINESS and the voice mutes. The unit keeps QUALITY, the CPU's clock, MIDI and clock settings, the keys and the pages.
21. **Saving while playing is allowed:** the sound pauses for the flash erase (two objects a project), the lanes carry on. Since 2026-11-29 the sound doesn't pause: the store erases a sector in windows of about 1 ms with the sound running between them (fm1-base `FM1B_ERASE_SLICED`), where it was one window of 17 ms with the sound silenced (three blocks lost: heard at every save while playing, and when a project loaded while playing landed, as the unit settings are saved then). A flash part that can't suspend an erase still takes one window and pauses the sound; the USB log counts those (`erases that held the sound`). Measured on an FM-1, an erase's slice holds the interrupts 1.03 ms and a page's program 1.67 ms (256 bytes) to 1.93 ms (8 to 32 bytes: a program costs the same whatever its bytes, so programming in smaller pieces wouldn't help); a heavy render (more than about two thirds of a block) can't absorb that when it lands just before it. So the app's saves pace the windows: one that would run into the next block waits until that block's render is done (fm1-base's flash window hook, `FM1_FLASH_ENTER`), and a save while playing takes a little longer. A page still holds more than the heaviest renders leave (the DEMO at 4X: 0.7 ms after each render), so a project loaded while playing (decision 40) saves the unit settings (the slot the next start loads) once the clock stops, not when it lands: switching projects never writes the flash while playing, at any quality. A SAVE while playing at 4X in a heavy project can still click: accepted (2X is the default, decision 42); a page's program suspended in slices, as the erase is, would be fm1-base's to add.
22. **Import/export over USB** is fm1-base's whole backup and restore (every project, the presets, the unit settings); single projects later if wanted (they came with decision 48: a slot or a preset as a file). Version 3 since decision 46 (a version-2 backup still restores).
23. **Voice copy and lane copy are in v1** (milestone 6): SAVE held + ALGORITHM on EDIT, SAVE held + black key 1–8.
24. **The send effect is built before the device measurement** (milestone 7), kept cheap, measured by BENCH (AUTO's "4 + FX" runs) when the FM-1 comes: my own plate reverb (Dattorro's topology, float with 16-bit lines), and a 1 s ping-pong delay, both at half rate (22 kHz). Not SM-87's MIDIVerb programs: continuous knobs that macros can learn.
25. **PATCH shows and sets the inputs' own knobs** (LIN FM, OVT CV, MULT CV, MATH CH2: they scale the cables, and three start at 0, so a cable there was silent with no sign of why): K4 on the N slot sets the knob, OCT+ on N switches the normal; the hardware's behaviour stays.
26. **Solo** (SEQ, LANES and LANE): the selected lane's black key tapped again solos that lane's voice (the others silent in the mix, still running for the matrix); `SOLO Vn` on every page until tapped off; not saved.
27. **Lanes and ALGORITHM:** on SEQ, LANES and LANE alike a black key picks a lane by itself (unless in keyboard mode, where SEQ, ARP or SCL held picks, as on every other page); on LANE the white keys still play. ALGORITHM steps through the lanes 1A, 1B, 2A … 4B and the voice is always the selected lane's (two detents a voice; off the SEQ and LANE pages it says which lane). One selection, so the keys, the EDIT pages and SEQ always agree. Replaces "lane follows: last used A or B", and the short-lived "ALGORITHM picks only the voice" (the keys then played a lane of another voice than EDIT showed).
28. **Lane OFFSET and DUPLICATE:** OFFSET on LANE MORE's K4, in note values shorter than a step (the step grid moves, so nothing is lost or doubled); DUPLICATE with ARP held + OCT+. FIRST stays as it is (no wrap-around), DUPLICATE covers that.
29. **Four global LFOs** after Xaoc Batumi (FREE, QUAD, PHASE, DIVIDE; SIN, SQR and an assignable wave each, ±5 V or 0–5 V), each FREE or locked to the clock, set on GLO (they are global, not a voice's), patchable into every input; no LFO inputs for now, macros can move their knobs.
30. **The voice follows a measured 0-Coast** (documentation/0coast-measurements.md, 2026-11-16): the time laws, the curves, Sustain, Dynamics, Balance, Overtone and Multiply as the unit measured (tables in app/dsp/tune.c), with these choices: **Pitch stays ±36 semitones** round the note (the unit's goes up from the note, about six octaves); **Overtone follows the hardware** (the clipped Triangle, the spikes, the Slope added), not the earlier "3rd harmonic, then 2nd"; **Sustain goes above the Onset's peak** (about 9.1 V at full) and **a gate from high up overshoots** the peak, as measured; the **Slope's Response keeps linear at the middle** of the UI's knob (LOG ↔ LIN ↔ EXP), each side mapped to the measured range (the unit's linear mark is at 10:00); **saved projects keep their knob positions** (no format change: they sound as a 0-Coast does at those positions).
31. **The mix's LEVEL, PAN and SEND are matrix rows** (after RANDOM CLOCK), so an LFO can pan a voice: no normal, the knob is the offset and the cables add (8 V sweeps the knob's whole range, as everywhere: PAN's −1…+1 takes ±4 V, so an LFO's ±5 V at 80 % pans hard left to hard right), clamped to the knob's range; a mute or solo still silences the voice and SEND stays after LEVEL. The mix reads them every 32 samples and ramps between (a voice's output as source one block late, decision 13); they don't feed the voice, so they never close a loop. PATCH shows their knobs as decision 25's rows (K4 on N sets it; the knob doesn't silence the cables), EDIT's LEVEL and PAN patch from here, the mixer pages mark where a patched voice is now. Projects become PJ04 and presets VP03; the older ones upgrade as they load.
32. **A voice preset loads with its patch rows** (PATCH on when the unit starts): a preset is the whole voice, and loading half of it was the surprise. K4 turns PATCH off for the panel and name only (the voice keeps its cables) until it is turned on again or the unit restarts; the choice isn't saved.
33. **Scenes**: four a project (twelve since decision 46, on white keys 5–16), each its own eight lanes, on white keys 13–16 of the HOME pages (free there: 1–8 mute the lanes, 9–12 the voices). Stopped, a key switches at once; playing, the scene is asked for and starts as the project's **SWITCH** says (GLO CLOCK, K3): at the next **BAR** (the default; every lane from FIRST), at each lane's next **STEP** (where it is), or when lane **1A ENDs** its cycle (every lane from FIRST). The pages edit the playing scene; SAVE held + white 13–16 copies it into another. **Mutes carry over**: a lane mute is that lane's in every scene. Saved: the store's projects become a pool (five objects a slot), projects PJ05 (the older ones load with scenes 2–4 empty), backups version 2 (`tools/backup_upgrade.py` for older ones). This replaces section 8's earlier idea of two voice snapshots with a morph.
34. **Scene locks**, not whole voice snapshots: each voice has one sound for every scene, and a scene locks only the parameters chosen (up to 16; anything a macro can learn), learned as a macro is (HOME + the scene's white key tapped, 5–16 since decision 46; held, the SCENE sheet: K1 the lock, K4 its value, OCT− removes it). Since decision 46 a scene's locks are saved in its own object, not in the project. Turning a locked knob changes the scene's value, any other the project's; a switch puts the old scene's own values back and applies the new one's. One project save keeps it all.
35. **Fine cable amounts**: a cable's amount has thousandths (−1.000…+1.000), so small amounts are exact: an LFO (±5 V) into 1V/OCT moves ±6 cents a thousandth, a slight vibrato, where a hundredth was ±60 cents. K4 moves it by 0.001 a detent within ±0.100 and by 0.01 beyond (to the next hundredth); no extra control. Shown with three decimals when it has thousandths (`+0.004`), two when not (`+0.62`). Macros and scene locks keep a cable's amount in % (to a tenth) and move it the same way. The thousandths sit in the cable's byte that held only its on/off, so projects and presets keep their formats and load as they were.
36. **Example projects** in the slots, besides the DEMO: a slot never saved holds the firmware's example for it (slot 1: SLOPE SYNC, a Slope in LOCK hard-synced by its square, and clocked noise; slot 2: BOILING, three Slopes in LOCK under linear FM), listed and loaded like a saved one; saving into the slot replaces it, and nothing of it is written until then (loaded, it is the current slot but not saved, so its first save writes the project and its scenes). The first start plays the DEMO in the first slot with nothing in it, not an example's, so a quick save never replaces one. The host scripts' fixture has no examples; "demo shipped" gives them the shipped ones.
37. **Random a sample each**: RANDOM CLOCK's cables are read a sample each, as the audio rows are, and Random's output is a buffer like the other voice outputs (one block late as a source, decision 13), so a voice's square clocks it at audio rate: the 0-Coast's clocked noise, its colour following the square's pitch. Before, Random reached the cables once a block (at most 172 new values a second) and its clock was read every 32 samples. The clock's normal is cut at as before. About 256 compares a voice a block, and 12 KB of buffers.
38. **Lock's interval from the keys**: on the SLOPE page with MODE at LOCK, SCL held turns every key (white and black) into the interval, the note's distance from C4 (C5 = +12, C3 = −12: the keys, F3–G5, give −7…+19 at their octave 0, and OCT−/+ the rest of −24…+24, −24 at C2 two octaves down, +24 at C6 one up; a note beyond does nothing; C4 rather than C3, which left −24 out of the keys' reach), latched, as a turn of FALL (macro learn and scene locks take it). Meanwhile black keys 1–8 pick no lane there (SEQ or ARP held still do), and SCL's release doesn't toggle keyboard mode. The interval's key is lit while SCL is held, and the page shows `SCL + KEYS`. Lock's interval no longer glides with the panel's smoothing (it ran through every semitone between, a chirp); Cal and Off still glide.
39. **SLOPE and CONTOUR on ENV only**: EDIT has OSC, TIMBRE, OUT and UTIL, ENV the voice's envelopes, SLOPE and CONTOUR; each button keeps its own page (EDIT's in the settings' page, ENV's in env_page), so going from one to the other and back shows the page left, where before ENV moved EDIT's page. ENV no longer goes straight to SLOPE: it shows the one it showed last, as EDIT does, and again (or SELECT) toggles them; EDIT again or SELECT turns EDIT's four. Both are voice pages alike: PRESETS, SAVE held + ALGORITHM, OCT+ held + a knob (OCT− back on the empty slot returns to the button it came from), EDIT or ENV closing the VOICE PRESETS sheet. Settings saved with SLOPE or CONTOUR as EDIT's page start on ENV at that page, EDIT on OSC.
40. **A project loaded while playing starts as the playing project's SWITCH says**, as a scene does: at the next BAR or when its lane 1A ENDs its cycle, every lane from FIRST of the new project's scene, its whole sound in the same block (the render plays the project read for it until the pages take it over, a frame later); at STEP at once, the lanes where they are, as before. Before, every load was at once with the lanes where they were, so lanes of another length or division arrived out of step with each other (HEAD's 1A and 2A a step apart after BOILING, in step after STOP and PLAY). The playing project's SWITCH, not the new one's: it is the one being played. Meanwhile the old project plays on (the top bar flashes `LOAD 3`), another OCT+ replaces the request, STOP lands it at once, no scene can be asked for, and the slot the next start loads changes when it lands. A switch takes the new project's global scale for the steps after it (lane_sw_t).
41. **An EQ on each voice**, on a new EDIT page between OUT and UTIL: a LOW shelf (20 Hz–1 kHz), two bells, LO MID (50 Hz–5.1 kHz) and HI MID (200 Hz–16 kHz) at a fixed, broad Q of 0.9, and a HIGH shelf (1–19.3 kHz); K1–K4 the gains, −15…+15 dB (0.5 dB a detent, centred: 7–12 o'clock cuts, 12–5 boosts), **SCL held + K1–K4 the frequencies** (a twelfth of an octave a detent; the knob row shows them, and SCL + K1/K2 set no scale or root there). After the voice's output, before LEVEL, PAN and SEND; the matrix's DYN source stays before it, and it has no row of its own (not in the matrix). Its values are panel parameters (VP_EQ_G1…G4, VP_EQ_F1…F4, after the others, whose numbers stay): they glide, macros learn them, scenes lock them, presets and voice copies carry them. The DSP: four biquads (the Audio EQ Cookbook's formulas), gliding on their own every 32 samples; a flat band is out of the path. Projects become PJ06 (3,552 bytes); presets VP04, their panel packed (the EQ in 8 bytes, on the knobs' grids) so 16 still fit a 3,840-byte store object; the older ones load flat. BENCH's worst case runs every band.
42. **Two cores, always** (the FM-1 measured, 2026-11-28): the second core renders voices 3 and 4 from power-on, and there is no CORES setting any more (the unit's old value is ignored; BENCH's K4 now picks its view: AUTO's TABLE, a PROFILE of the render's parts in µs a block, and a CPU probe of what an operation costs on the core). BENCH shows the cores in use: one only when the second core was given up (cpu2_fallback: it misread a job, was late, faulted, did not answer, or is barred until power-off), with the reason. QUALITY stays at 2X by default, and 4X stays for lighter projects: BENCH's AUTO with the worst case on four voices peaked at 90 % of a block at 2X and 116 % at 4X with the DEMO loaded, 70 % and 82 % with a project made from INIT (NONE 68 and 56 %, ADAA 74 and 62 %). That worst case left a voice whose gate was shut on its light path, so it now holds every gate open: the DEMO's figures are the true ones (its voices all sound), the INIT project's had one voice sounding. Fitted, core 1 spends about 23 % of a block on its own parts and each sounding voice about 22 % (NONE), 24 % (ADAA), 34 % (2X), 47 % (4X).
43. **The send effect runs a block behind, on the second core** (2026-11-28, from BENCH's PROFILE on the FM-1: core 1 ran the delay and the plate, 791 µs a block, after every voice, while core 2 sat idle a third of the block): it works on the last block's send in two passes, bit-exact as one: the delay pass (the send down to the effects' rate, the delay) runs on core 1 at the block's start when that shortens the block (core 2 then busier: chosen each block from the last one's times, the samples the same either way), else on core 2 before its plate pass, which follows its voices 3 and 4; then mixes them onto the returns; core 1 mixes voices 1 and 2 before it waits for core 2, and adds them; on one core it runs in the same place, so the sound does not depend on the cores. The delay's repeats are read a block nearer while its feedback goes round its whole time, so every repeat is exactly where it was; the plate starts 5.8 ms later (an added pre-delay, agreed). At 2X the cores then share the DEMO's load about evenly. Measured with it, decision 44 and the voice's loop in three passes (bit-exact, about 10 to 16 % cheaper a voice): AUTO's peaks with four voices sounding went from 68, 74, 91 and 116 % to 55, 59, 77 and 99 % (NONE, ADAA, 2X, 4X), the second core now the one the first waits for. Sharing the effect between the cores (its delay pass where it ends the block sooner) and mixing voices 1 and 2 before the wait took the peaks at 396 MHz (decision 45) from 49, 54, 70 and 91 % to 46, 49, 67 and 89 %, with one or two voices as before; then three bit-exact changes to the voice (Multiply's scale a constant from gain 1, Slope's, Contour's and the gate's set-ups not worked out again for the same inputs, its control pass in two loops) to 42, 46, 63 and 84 %.
44. **A cable at amount 0 counts as none** in the matrix's sums and cuts (and in the mix's rows): it no longer cuts its voice's block every 32 samples or costs its source's evaluation. A macro or a scene that raises its amount brings it back from the next block. (The DEMO had two, LFO 4 into voices 1 and 2's GATE.)
45. **The CPU at 396 MHz is a setting, off by default** (GLO CLOCK, K4: CPU 360 MHZ / 396 MHZ; the unit's): fm1-base raises the clock at power-on when the saved settings ask (APP_CPU_396), so it takes effect at the next start once saved, and the page says so until then. 396 MHz is past JieLi's rating for mass production, so it is the player's choice; fm1-base starts at 360 after a start that failed and in safe mode. About 9 % less time for everything: measured with the DEMO, AUTO's peaks with four voices sounding 49, 54, 70 and 91 % (NONE, ADAA, 2X, 4X) against 55, 58, 77 and 100 % at 360. BENCH's CORES line shows the clock running.
46. **Twelve scenes, on HOME's white keys 5–16, the voices on 1–4** (2026-11-29): the lane mutes leave the HOME pages (they stay on SEQ's LANES page, every scene's as before), the voices' on/off moves from keys 9–12 to 1–4, and the keys freed give scenes 5–12 (HOME + white 1–4 on a Macro page stays the macro slots). On HOME the keys light up: a voice's key glows while it plays; the playing scene's key blinks (250 ms on, 250 off), a scene asked for is lit until it starts, the other scenes with anything in them glow dim, the empty ones are dark. The top bar shows `S1`…`S12` (`S3>11`, `LOCK S12`), the Perform and Macro pages a row of twelve. A scene keeps its own locks: the scene object (`scene_t`, SC07: its eight lanes and locks, 3,336 bytes) replaces the lanes object, and the project (PJ07, 3,024 bytes) no longer holds them. **Only scenes with anything in them are stored** (empty: lanes as a fresh scene's, mutes aside, and no locks), as the slots' 104 objects can't all fit the pool's 65 sectors: a save writes the project and the used scenes that changed, erases the objects of scenes now empty, and first checks the pool's room; short of it, `STORE FULL`, nothing written. PROJECT shows the room left in scenes. Older projects (PJ06 and before) load with their four scenes' locks in those scenes and 5–12 empty, and are written whole in the new layout at the next save; the DEMO and the examples load that way (their data as they were). Backups become version 3 (the 64 new objects appended; a version-2 one restores as it is). RAM: the twelve scenes (40 KB) live in the pool; a project asked for while playing (decision 40) holds only the scene it starts on, its others read in once it lands; the EDIT graphs' rings are 16-bit. Not included: deleting a slot (saving a smaller project over it frees its room; over USB since decision 48).
47. **The FM-1 starts stopped** (2026-11-29): PLAY starts the lanes. Before, the clock ran from power-on, so the project played through the splash at fm1-base's starting MASTER level (half; the pot is read once the main loop runs, about half a second later) and through the start's own pauses (Bluetooth's radio set-up), then dropped to the pot's level. With an external clock, MIDI's transport starts it as before.
48. **Single projects and voice presets over USB, on a page of COASTLINE's own** (2026-12-03; adds to decision 22): fm1-base's companion services (`companion = true`, its `APP_FILES` hooks: app/files.c) give a computer 40 files: `project-1`…`project-8`, a slot as saved, and `preset-01`…`preset-32`. Their names never change, so a zip goes back by name. **Saved slots and presets only**: the working project goes into a slot with SAVE first; a slot never saved reads as empty (slots 1–2 show their example on the FM-1, and nothing of it is in a file). Read at any time; **written or emptied only while stopped**, no project asked for (decision 40) and no backup streaming (status busy, "stop first"). **The formats** (app/proj/projfile.h; little-endian, after fm1-base's backup file): a head (`CSTP` a project, `CSTV` a preset; u16 version 1, u16 records, u32 flags, the CRC-32 of those 12 bytes), records (u16 id, u16 length, CRC-32, the bytes) and a tail (the CRC-32 of all before it). A project's records are its store objects as saved: id 0 the project, 1 + k scene k's when it has anything in it (PJ07 and SC07 today; a slot not saved since an older format gives that format, which a load upgrades as from the flash), at most 43,708 bytes. A preset's one record is u32 its format (VP04) and the 236-byte preset. The name is at byte 28 in both. **A write** comes into XDATA1's first 11 sectors (0xE5000, 45,056 bytes: no RAM for a project), erased as the data reaches them; at its commit the FM-1 checks the bytes' CRC again, then the file as a load checks a slot (the project and every scene, older formats upgraded), then the store's room for it (decision 46's rule); only then it writes the slot's objects, emptying first those the file leaves out. Refused: `FILE DAMAGED`, `NEWER FORMAT`, `NOT A PROJECT` / `NOT A PRESET`, `STORE FULL` (with `PROJECT 4`: nothing changed). A preset replaces the one there. **A delete** empties the slot (decision 46 had none) or the preset. The top bar says what came or went (`RECEIVED` / `PROJECT 3 SONG`, `DELETED` / `PRESET 07`) and PROJECT's list follows. **The working project's own slot** replaced or emptied: the project stays as it is, marked changed (`*`), and a SAVE into the slot (a quick save too: it opens PROJECT) asks `OVERWRITE?` first. **The page**, `projects/` on the site (app/site/projects, copied in by the release's site job beside fm1-base's companion page, whose companion.js and zip.js it uses): connects over Web MIDI or to the emulator in another tab, checks the FM-1 runs COASTLINE with the tag `files=projects/1`, lists the slots (name, scenes, size) and presets (name), downloads one named after what it holds (`SONG.cstp`, `BASS PLUCK.cstv`), checks a file before it sends it (kind, CRCs, version) into the row chosen, asks before replacing a used one and before a delete, and keeps everything saved in one zip in the companion page's backup format (each file's title in its description). A zip goes back by name, skipping the files already the same and never emptying a slot. The whole backup (settings included) stays on the backup page. RAM: none more (the companion's answers ~0.6 KB of pool; a 3,840-byte scratch in the pool is lent to the backup's restore in place of its own buffer).
49. **The keys play the whole voice; lane B has its own MIDI channel** (2026-12-05; revises decisions 5 and 12): a voice's sound needs both lanes (A's gate opens Contour, B's triggers Slope in TRIG or resets it in OSC), so a key playing one lane alone left the sound without its Slope (A selected) or silent (B selected). **A key** plays the selected lane as before (its note and gate; REC records into it only), and **the voice's other lane follows it unless that lane plays its own steps**: the clock running, the lane not muted, and a step in it that can play (decision 10's rule). Stopped, muted or empty, it follows. It takes the key's note and gate, except with **B in OSC with FOLLOW A**, where B's notes are intervals and A's pitches: then the other lane takes only the gate (A selected: B keeps its interval, so Slope sits at the key plus it, synced each key; B selected: A keeps its pitch, and the key's note is B's interval; revised by decision 52: A takes the key's note then too). The lanes' sources in the matrix (`1A·GT`, `1B·CV` …) show the same. **MIDI** plays the lanes separately, as the sequencer does: a voice's channel its lane A (and NT, VEL, MW and AT, its sources, as before), **the next channel its lane B** (note on and off only; none for a voice on 16 or OFF); a note on B's channel doesn't make A follow. Channels may overlap (voice 1 on 1, its B on 2, voice 2 on 2): a note there plays both lanes, as two voices on one channel always did. REC records MIDI on B's channel into lane B (while playing; step record stays the selected lane's). GLO MIDI's knobs show `1+2`; **the defaults are 1, 3, 5, 7** (1 + 2 … 7 + 8), and settings saved before this (their new flag 0) with exactly the old defaults 1, 2, 3, 4 move to them once (seq/midich.h); channels set otherwise are kept.
50. **A released note keeps its pitch** (2026-12-05): when a key (or a MIDI note) is let go, its lane's pitch stays the note's **until the lane plays a note of its own** (its gate rises or its CV moves: a step, a scene's or project's first, an empty B lane's return to C3) **or another key or note comes**; before, it went back to the lane's last note at once, which a long release (Contour's Decay, WOODINESS, the delay) made heard. It holds for a lane that followed a key with its note too (decision 49), and whatever the lane's role: with B in OSC and FOLLOW A, the interval the last key on B set stays (since decision 52 a key sets B's interval only while A plays its own steps; MIDI on B's channel does). A lane whose gate is up from its own step when the key is let go plays its own note at once. The matrix's lane sources show the same CV.
51. **A DC blocker on each voice's audio** (2026-12-05): a one-pole high-pass at 5 Hz (−3 dB; −0.26 dB at 20 Hz, nothing above) after the voice's output and before its EQ, LEVEL, PAN and SEND (app/dsp/dcblock.h). The FM-1's analogue outputs block DC with their capacitors, but USB audio carries it: a Slope (0–8 V) into BAL IN reached a recording as an offset larger than the sound (in the simulator, 1.4 times its AC level; after, none). DYN, the matrix's source, stays before it and DC-coupled, a CV as before. Always on: it costs a multiply-add a sample a voice.
52. **A key on a FOLLOW A lane B plays the voice's pitch** (2026-12-06; revises decision 49): with lane B selected in OSC with FOLLOW A, a key went to B as an interval (its distance from C3) while A kept its pitch, so the oscillator stood still, Slope moved by the key's interval, and decision 50 kept that interval after the release. Now, while lane A follows the key (it plays no steps of its own), **the key's note is A's and B takes only its gate**, its interval its own (its steps', C3 when empty), as with A selected: both selections sound the same. While A plays its own steps, a key on B is still B's note, its interval (A has nothing to take). **MIDI on B's channel and B's steps stay intervals.** REC still records into the selected lane: a key recorded into B is its interval from C3. A pitch kept after a release (decision 50) is dropped when B's role changes between a pitch (TRIG, FREE, OSC without FOLLOW A) and an interval (OSC with FOLLOW A), so a note kept in TRIG doesn't become an interval.
53. **A voice preset carries its B lane's ROLE and FOLLOW A** (2026-12-09; adds to decision 32): a voice built on its B lane in OSC (Slope in CAL or LOCK, synced) sounded wrong loaded into a project whose B lane was in TRIG, since a preset kept only the panel, the name and the patch rows; the role decides Slope's normals as the cables do. **SAVE** on the VOICE PRESETS sheet keeps the voice's B lane role and FOLLOW A as the playing scene has them; **a load with PATCH on** sets them on the voice's B lane (PATCH off leaves the lane, as the cables) in **every scene with anything in it and the ones playing or about to** (asked for, a switch armed), not the other empty ones: they stay as INIT has them (TRIG, FOLLOW A on) and unstored, where all twelve would make each a stored scene and fill the store. **INIT** carries TRIG with FOLLOW A on; **a preset saved before** has none and leaves the lane alone. **A voice copy** (SAVE held + ALGORITHM) does the same into the target's B lane, each scene's from the source's B lane in that scene. Not carried: B's notes (the interval under FOLLOW A), A's glide, the steps the lane sources in the cables read. Format: the preset's last two bytes, padding until now (zero in every preset saved), so presets stay VP04 and their files 240 bytes; an older firmware loads a newer preset without the role.
54. **USB headphones, on GLO's USB page** (2026-12-10): a seventh GLO page, **USB**, K1 **PORT**: **COMPUTER** (the default, and every start: not saved) or **HEADPHONES**, which makes the USB port a host (fm1-base's usb_host). USB audio 1.0 headphones there (powered by a USB-C adapter or hub with its own supply: the FM-1 gives the port none) play the output **after MASTER**, resampled to 48 kHz as for a computer, 16-bit stereo, a packet each millisecond, and **the speaker and the jack are muted** while they play; they come back when the headphones are unplugged or PORT goes back to COMPUTER. The FM-1 sets the headphones to 48 kHz, unmutes them and sets their own volume to 0 dB (or their maximum, if lower), so MASTER alone sets the level. Not supported: devices without 16-bit stereo at 48 kHz, asynchronous (feedback) endpoints, USB audio 2.0 only, low speed (the page says NOT SUPPORTED, and whether the device answered at all). A USB MIDI device there plays as a computer's MIDI does. No computer meanwhile: no USB MIDI, audio, Projects page or backup with one. The page shows the state (LOOKING, PLAYING and the device's name, NOT SUPPORTED, LOST) and, for testing, the stream's counters. Platform work COASTLINE carries until upstream takes it: `patches/bsp/felucca-bsp-usb-audio-host.patch` (FELUCCA_USB_HOST_AUDIO: the audio descriptor parser, control requests with an OUT data stage, host EP4 isochronous OUT fed from the USB audio input's ring) and `patches/fm1-base-usb-audio-host.patch` (`usb_host_audio` in fm1.toml, plat_usb_host_audio, the mute, the simulator's `usbh plug NAME headphones`); the workflows apply both. On the user's FM-1 with their JBL TUNE 310C USB-C (2026-12-10): it plays clean, a packet every millisecond with none missed, the clocks 3 ppm apart; the speaker and jack muted, MASTER the level, unplugging and PORT back to COMPUTER as above. A save misses about 14 packets (the flash write stops everything, the speaker's sound too): accepted.

## 13. Firmwares worth studying for flow

- **Melodee** — clean conventions: ALGORITHM picks track, SELECT pages, OCT+/OCT− confirm/back, black keys pick tracks while SEQ is held, K1–K4 for step pitch/length/velocity.
- **Hortator** — steps on the 16 white keys with per-track length/division/swing, hold-step + knob for probability/ratchet/accent.
- **Felucca** (and Felucca-based forks) — a small mod matrix and "quick layers" (hold a button for shortcuts on keys and knobs).
- **KARMA**, **Groove OS** — four/eight-track grooveboxes with per-track loop lengths; good for the LANES overview.
- **LOOM-8**, **X0X**, **CHOPPAH** — per the library list, more Charles Vestal / sequencer-centred designs to skim.
