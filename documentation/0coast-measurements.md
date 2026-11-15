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

An analysis script (`tools/measure.py`, numpy) comes with the recordings. It reads pitch from the 1V/OCT recordings,
which gives times and curves, and spectra from the others. Its results replace `tune.h`'s numbers, with a line in
`tune.h` saying where each number came from.
