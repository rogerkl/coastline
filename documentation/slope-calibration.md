# How the 0-Coast's Slope tracks pitch

Reference for the Slope's Track modes (DESIGN.md section 5).

## What the hardware does

The 0-Coast's Slope is a rise/fall function generator. With Cycle on it loops, and at short times it is an
audio-rate oscillator. It does not track 1V/Oct like the VCO: it can be calibrated to track only at one setting
of its controls.

The calibration (from Make Noise's video on the 0-Coast program pages; the manual names the "Calibrate: MIDI_A &
MIDI_B" page but does not spell out the Slope procedure):

1. Patch EOC → TEMPO input, and MIDI B CV → Slope TIME input.
2. Cycle on. Rise at minimum. Vari-Response at linear.
3. Turn Fall until the PGM B button is lit solid (the firmware has found a usable period), then press PGM B.
4. It calibrates the internal VCO first, then the Slope. It takes a long time; touch nothing until it exits the
   program page by itself.

So the calibrated point is **Cycle on, Rise = min, Response = linear, Fall ≈ 50%, pitch CV into TIME.** The
manual's "East Coast Bass" patch depends on it.

## Other behaviour that matters for the model (from the manual)

- Slope goes 0 V → 8 V (Rise) then straight back to 0 V (Fall). No sustain.
- TRIGGER responds to the rising edge only; gate length is ignored.
- EOC is high whenever Slope is not in its Fall portion.
- TIME scales both Rise and Fall equally.
- Vari-Response (log ↔ linear ↔ expo) also changes the overall time, not only the curve.

## What this means for the firmware

- **Cal:** at the calibration point, a lane's note into TIME gives exactly that pitch. Away from it (Fall, Rise,
  Response moved), the knobs change the period as times, as on the hardware, so the Slope detunes by a constant
  offset; the 1V/Oct scaling stays exact (the hardware's scaling errors are not modelled: DESIGN.md section 12,
  decision 2). The Fall control's offset from the unison point is shown in cents.
- **Lock:** the period always follows the note; Rise sets the skew, Fall the interval (−24…+24 semitones), and
  Response only the shape.
- **Off:** TIME is a speed control with no pitch scaling.

Test: in Lock and at Cal's calibration point, the measured period of the Slope output over C1–C6 is within
±1 cent of the note.
