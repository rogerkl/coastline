#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""The decimators' halfband filters (app/dsp/os.h): minimax by Lawson's reweighted least squares, numpy only.

A halfband's response is H(w) = 0.5 + sum_i 2 a_i cos((2i - 1) w), and H(w) + H(pi - w) = 1, so fitting the passband
to 1 also puts the stopband (mirrored about a quarter of the rate) at the same error.

    python3 tools/halfband.py            # prints both filters' coefficients and their error
"""
import numpy as np


def design(m, fp, iters=200):
    """m coefficients a_1..a_m (taps 4m - 1), passband edge fp in cycles per sample -> (a, error in dB)"""
    w = np.linspace(0.0, 2.0 * np.pi * fp, 800)
    a_mat = 2.0 * np.cos(np.outer(w, 2 * np.arange(1, m + 1) - 1))
    target = 0.5 * np.ones_like(w)
    weight = np.ones_like(w)
    for _ in range(iters):
        sw = np.sqrt(weight)
        a = np.linalg.lstsq(a_mat * sw[:, None], target * sw, rcond=None)[0]
        err = np.abs(a_mat @ a - target)
        weight = weight * err
        weight /= weight.sum()
    return a, 20.0 * np.log10(np.abs(a_mat @ a - target).max())


FS = 44117.647
for name, m, fp in [("HB39: 2x -> 1x, passband 18 kHz", 10, 18000.0 / (2 * FS)),
                    ("HB11: 4x -> 2x, passband 18 kHz", 3, 18000.0 / (4 * FS))]:
    a, err = design(m, fp)
    print(f"{name}: {4 * m - 1} taps, error {err:.1f} dB")
    print("    " + ", ".join(f"{x:.9e}f" for x in a))
