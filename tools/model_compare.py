#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""The voice model beside the 0-Coast recordings (documentation/0coast-measurements.md): each take's settings rendered
by tools/model_render.c, and the same analysis on both.

    python3 tools/model_compare.py [--recordings documentation/private/recordings] [--only overtone]

Builds model_render (cc) into build/tools/, then for each take: the spectrum at each knob position, the fundamental
in dB re the Triangle's fundamental and the 2nd to 9th harmonics in dB re the fundamental, real | model; for Dynamics
the one-pole cutoff and the gain fitted at each position. The takes' positions (seconds into each recording) are
written below: a new unit's recordings need their own (tools/measure.py steps finds them). Needs numpy."""
import argparse
import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import measure as m  # noqa: E402

F0_NOTE = 109.78                                   # F#2 on the measured unit (Pitch fully CCW, Fine 12:00)
VOCT = float(np.log2(109.81 / 130.812783))         # the same pitch on the model's 1V/Oct
HOURS = [f"{(7 + h - 1) % 12 + 1}:00" for h in range(11)]
KNOB = [h / 10 for h in range(11)]
NH = 9

# take: (recording, the model's fixed knobs, the knob stepped, [(from s, to s) per hour from 7:00])
TAKES = {
    "overtone": ("overtone-fs2", ["balance=1", "multiply=0"], "overtone",
                 [(1.5, 4.5), (6.5, 9.5), (12.2, 15), (17.2, 20), (22.2, 25.5), (27.2, 30.5), (32.2, 35.5), (37.2, 41),
                  (43.2, 46.5), (48.5, 51.5), (60, 70)]),
    "balance": ("balance-ovt12-fs2", ["overtone=0.5", "multiply=0"], "balance",
                [(t, t + 2.5) for t in (2, 10, 16.5, 21.5, 26, 30.5, 35, 40, 44.5, 55, 60)]),
    "multiply": ("multiply-ovt12-fs2", ["balance=1", "overtone=0.5", "mult_att=0"], "multiply",
                 [(1.5, 5), (7.5, 10.5), (12.5, 16.5), (18.5, 22.5), (24, 28), (30, 34), (35.5, 39), (41, 44.5),
                  (46.5, 50), (52, 55.5), (60, 75)]),
}
# Dynamics: 5:00 down to 9:00 (8:00, 7:00 silent), a source with every harmonic (Overtone at 5:00)
DYN = ("dynamics-spikes-fs2", ["balance=1", "overtone=1", "multiply=0"],
       [(3, 8), (12, 16), (17.5, 22), (23.5, 27.5), (28.5, 32.5), (34, 38), (39, 43), (45, 48.5), (49.5, 53)])


def build():
    out = ROOT / "build" / "tools" / "model_render"
    out.parent.mkdir(parents=True, exist_ok=True)
    dsp = ["voice.c", "slope.c", "contour.c", "dynamics.c", "tune.c"]
    cmd = ["cc", "-O2", "-ffp-contract=off", "-std=c99", "-DPLAT_HOST", "-I" + str(ROOT / "app/dsp"),
           "-I" + str(ROOT / "app/seq"), "-I" + str(ROOT / "fm1-base/include"), "-o", str(out),
           str(ROOT / "tools/model_render.c")] + [str(ROOT / "app/dsp" / f) for f in dsp] + ["-lm"]
    subprocess.run(cmd, check=True)
    return out


def render(exe, wav, args, knob, values, secs=2.0):
    subprocess.run([str(exe), str(wav), f"{VOCT:.6f}", str(secs)] + args +
                   [f"sweep={knob}:" + ",".join(f"{v:.4f}" for v in values)], check=True)
    x, fs, _ = m.load(wav)
    return x, fs


def harm(x, fs, a, b, nh=NH):
    seg = x[int(a * fs):int(b * fs)]
    h, _ = m.harmonics(seg, fs, m.f0_fine(seg, fs, F0_NOTE), nh)
    return h


def spectra(rec, exe, tmp):
    xt, ft, _ = m.load(rec / "triangle-fs2.wav")
    tri_r = harm(xt, ft, 2, 12)
    xm, fm_ = render(exe, tmp / "triangle.wav", ["balance=0"], "balance", [0.0])
    tri_m = harm(xm, fm_, 0.6, 1.9)
    print("TRIANGLE (Balance fully CCW), H2..H9 in dB re H1:")
    print("  real  " + " ".join(f"{v:5.0f}" for v in tri_r[1:] - tri_r[0]))
    print("  model " + " ".join(f"{v:5.0f}" for v in tri_m[1:] - tri_m[0]))
    return tri_r[0], tri_m[0]


def compare(name, rec, exe, tmp, tri_r, tri_m):
    take, args, knob, segs = TAKES[name]
    xr, fr, _ = m.load(rec / f"{take}.wav")
    xm, fm_ = render(exe, tmp / f"{name}.wav", args, knob, KNOB)
    print(f"\n{name.upper()} ({take}; model: {' '.join(args)}): H1 dB re the Triangle's | H2..H9 dB re H1; real || model")
    worst, rms = 0.0, []
    for h, (a, b) in enumerate(segs):
        r = harm(xr, fr, a, b)
        md = harm(xm, fm_, 2.0 * h + 0.6, 2.0 * h + 1.9)
        ra, ma = r - tri_r, md - tri_m              # every harmonic in dB re the Triangle's fundamental
        big = ra > ra.max() - 30                    # those within 30 dB of the position's strongest
        d = np.abs(ra[big] - ma[big])
        worst = max(worst, float(d.max()))
        rms.append(float(np.sqrt(np.mean(d ** 2))))
        print(f"  {HOURS[h]:>5} {ra[0]:6.1f} |" + " ".join(f"{v:4.0f}" for v in r[1:] - r[0]) +
              f"  || {ma[0]:6.1f} |" + " ".join(f"{v:4.0f}" for v in md[1:] - md[0]) + f"   (rms {rms[-1]:.1f} dB)")
    print(f"  H1-H{NH} within 30 dB of each position's strongest, re the Triangle: rms {np.mean(rms):.1f} dB, "
          f"worst {worst:.1f} dB")


def onepole_fit(rel, freqs):
    """the one-pole cutoff (and a fixed pole of the reference, a 'zero') and the gain that fit a relative response"""
    best = None
    for fp in np.geomspace(60, 30000, 160):
        for fz in np.geomspace(1000, 200000, 60):
            base = 10 * np.log10((1 + (freqs / fz) ** 2) / (1 + (freqs / fp) ** 2))
            g = float(np.mean(rel - base))
            e = float(np.sqrt(np.mean((rel - base - g) ** 2)))
            if best is None or e < best[0]:
                best = (e, fp, g)
    return best


def dynamics(rec, exe, tmp):
    take, args, segs = DYN
    ks = [1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128]
    freqs = np.array(ks) * F0_NOTE
    xr, fr, _ = m.load(rec / f"{take}.wav")
    pos = [1.0 - h / 10 for h in range(9)]           # 5:00 down to 9:00
    xm, fm_ = render(exe, tmp / "dynamics.wav", args, "dynamics", pos)

    def resp(x, fs, a, b):
        h = 10 ** (harm(x, fs, a, b, 130) / 10)
        return np.array([10 * np.log10(np.mean(h[max(0, k - 2):k + 1])) for k in ks])
    real = [resp(xr, fr, a, b) for a, b in segs]
    model = [resp(xm, fm_, 2.0 * i + 0.6, 2.0 * i + 1.9) for i in range(len(pos))]
    print(f"\nDYNAMICS ({take}; model: {' '.join(args)}, 9.1 V in): the one-pole cutoff and the gain re 5:00")
    for i in range(1, len(pos)):
        er, fpr, gr = onepole_fit(real[i] - real[0], freqs)
        em, fpm, gm = onepole_fit(model[i] - model[0], freqs)
        hour = f"{(5 - i - 1) % 12 + 1}:00"
        print(f"  {hour:>5}  real {fpr:7.0f} Hz {gr:6.1f} dB (fit {er:.1f})   model {fpm:7.0f} Hz {gm:6.1f} dB (fit {em:.1f})"
              f"   cutoff {100 * (fpm / fpr - 1):+5.0f} %")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--recordings", default=str(ROOT / "documentation/private/recordings"))
    ap.add_argument("--only", choices=list(TAKES) + ["dynamics"])
    a = ap.parse_args()
    rec = Path(a.recordings)
    exe = build()
    tmp = ROOT / "build" / "tools"
    tri_r, tri_m = spectra(rec, exe, tmp)
    for name in TAKES:
        if a.only in (None, name):
            compare(name, rec, exe, tmp, tri_r, tri_m)
    if a.only in (None, "dynamics"):
        dynamics(rec, exe, tmp)


if __name__ == "__main__":
    main()
