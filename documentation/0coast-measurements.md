# Measuring a 0-Coast for the voice model

The 0-Coast's manual gives no time ranges and doesn't say how Overtone builds its overtones, so the voice's constants
(`app/dsp/tune.h`) start as guesses. This is how to measure a real unit so the guesses can be replaced. The unit tests
check the laws (tracking, which stage comes first, what grows with what), not these numbers, so retuning is editing
`tune.h` and checking by ear.

## Set-up

- Line out (Level below 3 o'clock: it clips above about 80 %) into an audio interface, recorded as 24-bit WAV.
- Knob positions by clock face: 7:00 is fully counter-clockwise, 5:00 fully clockwise.
- Name each file after what it holds, e.g. `slope-rise-0900-fall-0700-lin.wav`, and keep the files in
  `documentation/private/recordings/` (not published).
- **The drone**: Voltage MATH output → DYNAMICS CV, MATH CH 2 attenuverter fully clockwise, nothing in CH 1 or CH 2.
  This holds the low-pass gate open.
- **Voltages as pitch**: most interfaces can't record slow voltages, so patch the voltage into 1V/OCT and record the
  oscillator. Use the Triangle (Balance fully counter-clockwise, Multiply fully counter-clockwise) at a low base pitch
  (about 30 Hz). The pitch then follows the voltage, 1 octave a volt, and the analysis reads the voltage back from it.

## What to record

| # | Patch and settings | Record | Sets in tune.h |
| --- | --- | --- | --- |
| 1 | Drone; Slope → 1V/OCT; Cycle on; Response linear; Rise = Fall at 7, 9, 11, 1, 3, 5 o'clock | 10 s each (the slowest: count Slope's LED over 60 s instead) | `SLOPE_T_MIN`, `SLOPE_T_MAX`, the knob law |
| 2 | As 1, Rise = Fall at 12:00, Response at log (fully CCW), 10:00, linear, 2:00, expo (fully CW) | 10 s each | `SLOPE_CURVE`, `SLOPE_EXPO_TIME`, `SLOPE_LOG_TIME` |
| 3 | As 1, Cycle off; MIDI B gate → Slope TRIGGER (or tap PGM B with a clock patched to TRIGGER); a trigger during the rise and one during the fall | 10 s | that a trigger is ignored while rising and restarts the rise while falling |
| 4 | Drone; Contour → 1V/OCT; MIDI notes with gates of 0.1 s and 1 s; Onset and Decay at 7, 9, 12, 3 o'clock (Sustain 12:00) | each | `ONSET_T_*`, `DECAY_T_*` |
| 5 | As 4, Onset and Decay at 12:00; Sustain at 7, 10, 12, 3, 5 o'clock; Response at linear, 12:00, expo | each | `CONTOUR_CURVE`, `CONTOUR_EXPO_TIME`, the Sustain level's law |
| 6 | As 4, Onset at 3 o'clock, a 20 ms gate, Sustain at 12:00 | 5 s | that the Onset runs to the top whatever the gate's length |
| 7 | Drone; EON → 1V/OCT; Contour as in 5 with a 1 s gate | 5 s | when EON falls: at the end of the decay to Sustain, or back at 0 V (the model says 0 V) |
| 8 | Drone at A2 (110 Hz) by MIDI; Balance fully CW; Multiply fully CCW; Slope Cycle off; Overtone at 7, 8, 9, 10, 11, 12, 1, 2, 3, 4, 5 o'clock | 3 s each | `OVT_ODD_END`, `OVT_EVEN_AT`, `OVT_SLOPE_AT`, and whether the fundamental is in the Overtone path |
| 9 | As 8, Overtone at 5 o'clock, Slope cycling at audio rate (Rise and Fall about 9:00) | 3 s | how the Slope is blended in at the top (added or multiplied) |
| 10 | As 8, Overtone at 12:00; Multiply at 7, 9, 11, 1, 3, 5 o'clock; Multiply CV attenuverter at 12:00 | 3 s each | `MULT_GAIN`, the folder's shape |
| 11 | As 8, Overtone at 12:00, Multiply at 12:00; Balance at 7, 9, 12, 3, 5 o'clock | 3 s each | the Balance law (now linear) |
| 12 | MIDI notes held (Contour Sustain fully CW, Onset min) instead of the drone, Dynamics at 7, 9, 11, 1, 3, 5 o'clock; Balance at 12:00, Multiply at 12:00 | 3 s each | `LPG_FC_MIN`, `LPG_FC_SPAN`, `LPG_GAIN_EXP` |
| 13 | Drone at A2; Slope cycling at audio rate → LIN FM; the LIN FM level at 25, 50, 75, 90, 100 % | 5 s each | `LINFM_DRIVE_AT`, `LINFM_POS_DRIVE`, `LINFM_NEG_DRIVE` (how far the pitch drifts) |
| 14 | A DC voltmeter on MATH out, nothing in CH 1 or CH 2, the attenuverter fully CW and fully CCW | the two readings | `MATH_OFFSET_V` |
| 15 | After the Slope calibration (slope-calibration.md): MIDI B CV → TIME, Slope heard through Overtone fully CW; notes C1 to C6; then Fall moved a little either way | 3 s each | how Cal behaves away from its point |

## After recording

`tools/coast_rec.py` makes a take: it plays the MIDI notes and records the interface at once (WAV and a JSON with
the notes' times; run it with a Windows Python on WSL, which can't reach USB audio or MIDI). A knob is stepped by hand
during one take, a few seconds at each position. `tools/measure.py` reads them: `notes` (pitch and tracking), `steps`
(each steady position's pitch, level and harmonics), `contour` (an envelope read back from the pitch). The results
below replace `tune.h`'s numbers, with a line in `tune.h` saying where each number came from.

## Results: the first unit (2026-11-16)

Recorded with `tools/coast_rec.py` (MIDI from an ESI M4U XT, line out into a Focusrite at 48 kHz) and read with
`tools/measure.py`; the takes are in `documentation/private/recordings/`. Knob positions are set by hand (give or take
a quarter of an hour). Unless said otherwise: a held F#2 (MIDI note 42, about 110 Hz: Pitch fully CCW, Fine 12:00),
Onset fully CCW, Sustain and Dynamics fully CW, Slope Cycle off.

- **MIDI tracking** (`tracking-current`): C1 to C6 within +-20 cents of a straight line, slope +2.8 cents/octave; the
  ends bow sharp (C1 +13, C6 +19 cents).
- **Pitch knob** (`pitch-knob-c4`, C4 held): one-sided, upwards from the MIDI note. Above the note: 7:00 +2.9
  (Fine at 12:00), 8:00 +4.8, about 9:00 +14.5, 10:00 +22.3, 11:00 +30.9, 12:00 +41.9, 1:00 +55.1 semitones; by
  2:00 the pitch is above 10 kHz, by 3:00 above the audio band. The calibration point (manual) is Pitch fully CCW,
  Fine at 10:00. The firmware's Pitch is +-36 semitones round the note (DESIGN.md): a question for the design.
- **Triangle** (`triangle-fs2`, Balance fully CCW): a clean triangle; its odd harmonics are a steady 3.5 dB below an
  ideal triangle's (H3 -23, H5 -31.5, H7 -37.4, H9 -41.7, H11 -45.3 dB re H1), even harmonics 43-60 dB down.
  The fundamental at -10.6 dBFS (the level reference for the takes below).
- **Dynamics** (`dynamics-spikes-fs2`: Balance CW, Overtone 5:00, Multiply CCW, a source with every harmonic; and
  `dynamics-triangle-fs2`, Balance CCW, which agrees within 0.5 dB down to 11:00, so the circuit does not depend on
  its input's level): a **one-pole** low-pass (fits within 0.1-0.3 dB; a two-pole fits 1-2 dB worse) and a gain.
  Cutoff / gain below the cutoff, re fully CW: 5:00 about 12 kHz / 0, 4:00 3.2 kHz / 0, 3:00 1.4 kHz / 0, 2:00
  960 Hz / -0.9, 1:00 640 Hz / -3.2, 12:00 450 Hz / -5.2, 11:00 370 Hz / -7.3, 10:00 260 Hz / -11.2, 9:00 190 Hz /
  -18.4 dB; silent at 8:00 and 7:00. The panel has a mark at 2:00: the level is full from there up, and above it
  only the top end opens. As a law of the knob k (0 at 7:00, 1 at 5:00): the gain about (k - 0.13) / 0.6, full from
  0.73; the cutoff about half an octave per 0.1 of k from 9:00 to 2:00, then faster (1.2 and 1.9 octaves for the
  last two steps). The model (two poles, 20 Hz to 20 kHz, gain c^1.5) is darker and quieter half way.
  (`dynamics-bal-ccw-fs2`, the first try, had Sustain below full and Balance at 10:00: not used.)
- **Balance** (`balance-ovt12-fs2`, Overtone 12:00, Multiply CCW): fully CW is the Overtone side only. Every position
  is a mix of the two ends (fit within 1 %): FUND/OVRTN at 7:00 1/0, 8:00 .75/.21, 9:00 .61/.34, 10:00 .50/.43,
  11:00 .39/.54, 12:00 .28/.62, 1:00 .20/.69, 2:00 .05/.82, 3:00 0/.94, 4-5:00 0/1. Nearly linear, the equal mix at
  about 10:30, all Overtone from about 3:00; a dip of about 1 dB half way.
- **Overtone** (`overtone-fs2`, Balance CW, Multiply CCW, Slope idle): not "3rd harmonic, then 2nd". 7:00: a
  triangle with flattened tops (fundamental -15 dBFS, H3 -22 dB re H1); to 10:00 it rounds towards a sine (H3 -33,
  H5 -67 dB re H1 at 10:00). From 11:00 the shape is a triangle again, with a narrow spike at its peak and a
  negative one at its trough; the triangle shrinks and the spikes grow (fundamental -17 dBFS at 10:00, -19 at 11:00,
  -21 at 12:00, -25 at 1:00, -34 at 3:00, -38 at 4:00 and 5:00). At 4:00-5:00 only the spikes are left: a flat
  spectrum, odd harmonics about -38 dBFS, even about -44, out past H10. The 2nd harmonic never leads.
- **Slope into Overtone** (`overtone-slope-cycling-fs2`, as above, Slope cycling at 227 Hz: Rise and Fall 9:00,
  Response at its linear mark, about 10:00 on the panel): the Slope comes in from about 3:00 (-41 dBFS) to 5:00
  (-31 dBFS) and is **added**: the spikes stay as they were, and there are no strong sum or difference tones. A faint
  leak at every setting (side tones 30-40 dB below the fundamental).
- **Multiply** (`multiply-ovt12-fs2`, Overtone 12:00, Balance CW): a folder. 7:00 leaves the Overtone signal as it
  is; 8:00 rounds it towards a sine (all harmonics 30+ dB down); from 9:00 it folds, and the strongest harmonic climbs
  by odd numbers: H3 leads at 11:00 (the fundamental 40 dB down), H5 at 1:00, H5-H7 at 2:00, H7 at 3:00, H7-H9 at
  4:00, H9 at 5:00. The level stays about the same from 9:00 on (-17 dBFS rms). So the folds go up to about 9 at full
  CW, roughly linear in the knob from 9:00 (the model's sine folder reaches 1 + 6 = 7).
- **Slope times** (`slope-rise-fall7-direct`, `slope-rise-slow-fall7-direct`: Slope OUT straight into the
  interface's input 2, gain at minimum; Cycle on, Fall fully CCW, Response at the linear mark; the interface blocks
  DC, so slow stages are read from the falls' edges): Rise at 7:00 0.83 ms, 8:00 1.06 ms, 9:00 2.0 ms, 10:00 4.4 ms,
  11:00 10.3 ms, 12:00 30.6 ms, 1:00 99 ms, 2:00 287 ms, 3:00 746 ms, 4:00 1.79 s, 5:00 5.18 s. Fall fully CCW is
  0.83 ms too. Very nearly 0.75 ms + 0.1 ms x 2.95^(10 k) (k the knob, 0 to 1): a floor, then about x3 an hour. The
  model's 0.2 ms to 20 s is 4 times too fast at the bottom and 4 times too slow at the top.
- **Slope Vari-Response** (`slope-response-rf11-direct`, as above, Rise and Fall at about 11:00): the linear mark is at
  about 10:00 on the panel, not at 12:00. The response changes the time a lot, rise and fall alike (the rise stays
  35 % of the cycle): the cycle at 7:00 145 ms, 8:00 90, 9:00 49.5, 10:00 (linear) 27.1, 11:00 19.7, 12:00 14.9,
  1:00 10.9, 2:00 8.5, 3:00 6.1, 4:00 5.0, 5:00 4.7 ms; so re linear x5.4 at full log, x0.17 at full expo (the
  model: x1.0 and x0.5). The shapes: log at 7:00-9:00 (the rise fast first, then slow), straight at 10:00, expo from
  11:00 with the corners rounding more and more towards 5:00.
- **Contour, how it is read** (`contour-*-c1`): CONTOUR OUT into 1V/OCT, MATH OUT into DYNAMICS CV (CH 2
  attenuverter fully CW: the drone), Balance fully CCW; C1 notes from MIDI (the lowest: a C0 plays as a C1, 39.0 Hz),
  the voltage read back from the pitch (one reading a period). Above about 9.2 V the pitch passes 22 kHz and can't be
  read. The JSON's event times are about 138 ms early on this set-up (WASAPI's input time): the analysis takes the
  envelope's own start, not the MIDI event.
- **Contour Onset** (`contour-onset-c1`: Sustain fully CW, Decay fully CCW, Response fully CCW, a 1 s gate): the 10-90 %
  rise at 7:00 5 ms or less (one pitch period), 8:00 9 ms, 9:00 17, 10:00 49, 11:00 112, 12:00 254, 1:00 460, 2:00 665,
  3:00 1030, 4:00 2220, 5:00 3870 ms (the whole onset about 1/0.8 of these). The onset peaks at about 8.1 V and always
  runs to the top: with the 1 s gate the long ones still reached it (at 1.2, 2.6 and 4.6 s). The model: 1 ms to 10 s.
- **Contour Sustain** (`contour-sustain-c1`: Onset and Decay fully CCW, a 2 s gate): the level held at 7:00 0 V,
  8:00 0.52, 9:00 1.62, 10:00 2.40, 11:00 2.86, 12:00 3.30, 1:00 3.97, 2:00 4.64, 3:00 5.61, 4:00 7.43, 5:00 about 9.1 V
  (at the edge of what can be read). So fully CW holds **above** the onset's 8.1 V peak (after the onset the voltage
  climbs on to the Sustain level); about 0.6 V an hour from 9:00 to 2:00, steeper at both ends. The release with Decay
  fully CCW is fast (through half way about 10 ms after the gate ends).
- **Contour Decay** (`contour-decay-c1`: Sustain fully CCW, Onset fully CCW, Response fully CCW, a 0.2 s gate, a note
  every 8 s): linear from the peak to 0 V; the whole decay at 7:00 too fast to read (under about 12 ms), 8:00 12 ms,
  9:00 128 ms, 10:00 470 ms, 11:00 1.19 s, 12:00 2.17 s, 1:00 3.92 s, 2:00 6.40 s, 3:00 9.96 s, 4:00 22 s (from the
  slope; the next note came first), 5:00 44 s (`contour-decay-max-c1`: one note, a straight line from 8.1 V to 0 V). The model: 5 ms to 20 s. A new note during a decay
  starts the onset from where the voltage is, and if that is above about 4 V the peak overshoots 8.1 V by about half
  the excess (from 5.1 V: 8.7 V; from 7.3 V: 9.8 V).
- **Contour Vari-Response** (`contour-response-c1`: Onset and Decay at about 12:00, Sustain fully CCW, a short gate):
  fully CCW is linear (the fall's t50/t90 0.54, a straight line's is 0.56). Turning it CW makes both stages much
  faster and more curved; the whole decay at 7:00 1.94 s, 8:00 1.65, 9:00 1.13, 10:00 0.83, 11:00 0.67, 12:00 0.53,
  1:00 0.44, 2:00 0.37, 3:00 0.32, 4:00 and 5:00 0.26 s (x0.14 at full expo; the onset about x0.07, 236 ms to about
  17 ms, coarse: few pitch periods). The fall's t50/t90 goes 0.54, 0.50, 0.41, 0.33, 0.26, 0.20, 0.16, 0.12, 0.09,
  0.05, 0.05: at full expo half the fall takes a twentieth of the time to 10 %, more curved than an RC discharge
  (0.30). The onset the other way: slow at first, then fast (its t50/tpeak 0.44 at 7:00 to 0.96 at 5:00). The model:
  x0.5 at full expo.
- **EON** (`contour-eon-c1`: EON OUT into 1V/OCT; Onset, Decay and Sustain at about 12:00, Response fully CCW, 3 s
  gates): high at about 8.3 V; up 262 ms after the gate starts (the onset's end), down 884 ms after the gate ends,
  which is when the release from the Sustain level (3.3 V at 12:00, falling at the 12:00 Decay's 3.7 V/s) reaches
  0 V. So EON falls back at 0 V, as the model has it. The release from Sustain runs at the Decay's rate (volts a
  second), not in the Decay's time.

## What the model takes (DESIGN.md decision 30)

The tables are in `app/dsp/tune.c`, named in `app/dsp/tune.h` with the take each comes from. `tools/model_compare.py`
renders the model with each take's settings (`tools/model_render.c`) and puts the two side by side; on 2026-11-16:

- **Slope and Contour times**: the measured values, one a clock hour (Onset at 7:00 and Decay at 7:00 and 8:00, too
  fast for the pitch method, filled in at 2, 6 and 12 ms).
- **Vari-Response**: one law for both function generators, which fits both what was measured: the rate grows as
  e^(B V / 8 V), so a curved stage takes (1 - e^-B) / B of the linear one's time. The Contour's B per hour from its
  fall's t50/t90 also gives its measured time factors within about 3 %; the Slope's B from its time factors. At audio
  rate the curve is limited (|B| at most ln of the stage's length in samples), so a stage of a few samples keeps its
  band-limited corners.
- **Sustain**: the measured levels, 9.1 V at full; the climb above 8 V and the release from it at the Decay's rate at
  the top. The retrigger overshoot: 8 V + half of the start above 4.2 V.
- **Dynamics**: a one-pole low-pass and a gain as tables of c = knob x CV / 8 V (with the Sustain's 9.1 V behind the
  takes, c = 1.14 x the knob). Beside the take: the cutoff within 0-12 % and the gain within 0.2 dB at every position.
- **Balance**: the two weights as measured; within 0.5 dB rms.
- **Overtone**: the Triangle at a level that falls with the knob, a soft clipper (+0.46 / -0.50 of the Triangle), spikes
  where the Triangle turns (a jump of 0.97 decaying in 0.15 ms where it turns down, 0.52 in 0.09 ms where it turns
  up), the Slope added from 3:00 (0.03, 0.06, 0.10 at 3, 4, 5 o'clock), a low-pass (two one-poles at 8.5 kHz: the
  fitted one-pole at 6 kHz in the measured band). Fitted to each hour's spectrum: within 1.1 dB rms, the worst
  harmonic 2.8 dB off.
- **Multiply**: a sine folder whose full scale is the clipper's, a little off centre (0.1), the gain per hour fitted
  (0 to 10.7). Within 5 dB rms; the real one keeps more of the fundamental at 3:00-5:00 (12-19 dB), which no simple
  folder tried (sine, triangle, a dry mix) reproduced.
- **The Fundamental** (Balance's FUND side): 36 % sine, the rest Triangle, as its harmonics measured.
- **Not measured, still guesses**: Lin FM, the Math offset, Fine's range, glide. Pitch keeps the firmware's +-36
  semitones (decision 30).

Folding as deep as the real Multiply aliases more at high pitches: at 2.5 kHz with Multiply at the top, 2x quality
leaves about -33 dB (the model before: -54 dB), as the fold's strong 9th harmonic (22.5 kHz) sits in the decimator's
transition band; at 220 Hz about -52 dB. On the host the voice costs about 1.2 times what it did at 2x.
