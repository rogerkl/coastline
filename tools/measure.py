#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""Reads the 0-Coast recordings of documentation/0coast-measurements.md (tools/coast_rec.py's WAV + JSON).

    python3 measure.py notes TAKE.wav       each note's pitch against equal temperament; the tracking (cents/octave)
    python3 measure.py steps TAKE.wav       a knob stepped through positions in one take (a few seconds at each):
                                            each position's pitch, level, and harmonics (dB re a full-scale sine)
"""
import argparse
import json
import sys
import wave
from pathlib import Path

import numpy as np


def load(path):
    with wave.open(str(path), "rb") as w:
        fs, n, sw, nch = w.getframerate(), w.getnframes(), w.getsampwidth(), w.getnchannels()
        raw = np.frombuffer(w.readframes(n), np.uint8)
    if sw == 3:
        b = raw.reshape(-1, 3)
        x = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        x = np.where(x >= 1 << 23, x - (1 << 24), x) / float(1 << 23)
    elif sw == 2:
        x = raw.view("<i2") / 32768.0
    else:
        raise SystemExit(f"{path}: {8 * sw}-bit WAV not read")
    x = x.reshape(-1, nch)[:, 0]
    js = Path(path).with_suffix(".json")
    meta = json.loads(js.read_text()) if js.exists() else {"events": []}
    return x, fs, meta


def f0_rough(x, fs, lo=20.0, hi=8000.0):
    """the fundamental by autocorrelation (the first strong peak, not the highest: no octave errors down)"""
    x = x - x.mean()
    n = 1 << int(np.ceil(np.log2(2 * len(x))))
    X = np.fft.rfft(x, n)
    ac = np.fft.irfft(np.abs(X) ** 2)[:len(x)]
    ac /= ac[0] + 1e-30
    a, b = int(fs / hi), int(fs / lo)
    seg = ac[a:b]
    pk = [i for i in range(1, len(seg) - 1) if seg[i] > seg[i - 1] and seg[i] >= seg[i + 1]]
    if not pk:
        return 0.0
    best = max(seg[i] for i in pk)
    if best < 0.3:
        return 0.0
    i = next(i for i in pk if seg[i] > 0.85 * best)
    y0, y1, y2 = seg[i - 1], seg[i], seg[i + 1]
    d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2 + 1e-30)
    return fs / (a + i + d)


def f0_fine(x, fs, f0):
    """refined from the strongest of the first eight harmonics' spectral peaks (Hann, parabolic in dB)"""
    w = np.hanning(len(x))
    n = 1 << int(np.ceil(np.log2(8 * len(x))))
    S = np.abs(np.fft.rfft((x - x.mean()) * w, n))
    df = fs / n
    best = (0.0, f0)
    for k in range(1, 9):
        c = int(round(k * f0 / df))
        r = max(2, int(0.03 * k * f0 / df))
        if c + r >= len(S):
            break
        j = c - r + int(np.argmax(S[c - r:c + r]))
        if S[j] > best[0]:
            y0, y1, y2 = np.log(S[j - 1:j + 2] + 1e-30)
            d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2)
            best = (S[j], (j + d) * df / k)
    return best[1]


def note_hz(n):
    return 440.0 * 2.0 ** ((n - 69) / 12.0)


def note_name(n):
    return ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][n % 12] + str(n // 12 - 1)


def cmd_notes(a):
    x, fs, meta = load(a.take)
    ev = meta["events"]
    rows = []
    for on in [e for e in ev if e["on"]]:
        off = next((e for e in ev if not e["on"] and e["note"] == on["note"] and e["at"] > on["at"]), None)
        s = on["at"] + int(a.skip * fs)
        e = off["at"] if off else len(x)
        seg = x[s:e]
        if len(seg) < fs // 10 or np.max(np.abs(seg)) < 1e-3:
            print(f"{note_name(on['note']):>4}: no sound")
            continue
        f = f0_fine(seg, fs, f0_rough(seg, fs))
        rows.append((on["note"], f))
    if not rows:
        return
    n = np.array([r[0] for r in rows], float)
    c = np.array([1200.0 * np.log2(r[1] / note_hz(r[0])) for r in rows])
    k, b = np.polyfit((n - 60.0) / 12.0, c, 1) if len(rows) > 1 else (0.0, c[0])
    for (nn, f), cc in zip(rows, c):
        print(f"{note_name(nn):>4} {note_hz(nn):8.2f} Hz: {f:8.2f} Hz, {cc:+7.1f} c  (off the line {cc - (k * (nn - 60) / 12 + b):+5.1f})")
    print(f"tracking {k:+.1f} cents/octave; at C4 {b:+.1f} cents (the Pitch and Fine knobs' offset)")


def harmonics(x, fs, f0, nh):
    """each harmonic's amplitude (dB re a full-scale sine), and the share of the power that is harmonic"""
    w = np.hanning(len(x))
    n = 1 << int(np.ceil(np.log2(4 * len(x))))
    S = np.abs(np.fft.rfft((x - x.mean()) * w, n)) * 2.0 / w.sum()
    df = fs / n
    h, hp = [], 0.0
    for k in range(1, nh + 1):
        c = int(round(k * f0 / df))
        r = max(3, int(0.02 * f0 / df))
        if c + r >= len(S):
            h.append(-200.0)
            continue
        h.append(20.0 * np.log10(np.max(S[c - r:c + r]) + 1e-12))
        hp += np.sum(S[c - r:c + r] ** 2)
    return np.array(h), hp / (np.sum(S[int(15.0 / df):] ** 2) + 1e-30)


def bands(seg, fs):
    """the frame's spectrum in third-octave bands, 40 Hz to 16 kHz (dB)"""
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1.0 / fs)
    edges = 40.0 * 2.0 ** (np.arange(0, 28) / 3.0)
    return np.array([10.0 * np.log10(np.sum(S[(f >= lo) & (f < hi)]) + 1e-20) for lo, hi in zip(edges, edges[1:])])


def spec_change(a, b, span=30.0):
    """how far two frames' spectra are apart: the mean dB difference over the bands within span dB of the top"""
    m = (a > a.max() - span) | (b > b.max() - span)
    return float(np.mean(np.abs(a[m] - b[m]))) if m.any() else 0.0


def steady_runs(x, fs, min_s, tol_c, tol_db, tol_sp):
    """the stretches where the sound holds still (a knob left at a position): pitch within tol_c cents, the level
    within tol_db, the spectrum's shape within tol_sp dB of the run's start, at least min_s long"""
    hop, win = fs // 20, 4096
    fr = []
    for i in range(0, len(x) - win, hop):
        seg = x[i:i + win]
        r = np.sqrt(np.mean(seg ** 2))
        f = f0_rough(seg, fs) if r > 1e-4 else 0.0
        fr.append((i, f, 20.0 * np.log10(r + 1e-12), bands(seg, fs)))
    runs, s = [], 0
    for j in range(1, len(fr) + 1):
        ok = j < len(fr) and fr[s][1] > 0 and fr[j][1] > 0 and \
            abs(1200.0 * np.log2(fr[j][1] / fr[s][1])) < tol_c and abs(fr[j][2] - fr[s][2]) < tol_db and \
            spec_change(fr[j][3], fr[s][3]) < tol_sp
        if not ok:
            if (j - s) * hop >= min_s * fs and fr[s][1] > 0:
                runs.append((fr[s][0], fr[j - 1][0] + win))
            s = j
    return runs


def cmd_steps(a):
    x, fs, meta = load(a.take)
    runs = steady_runs(x, fs, a.min, a.tol_c, a.tol_db, a.tol_sp)
    print(f"{len(runs)} steady positions" + (f" (expected {a.expect})" if a.expect and a.expect != len(runs) else ""))
    print("  #   at s   len    f0 Hz   rms dB  harm%  " + " ".join(f"{'H' + str(k):>5}" for k in range(1, a.nh + 1)))
    for i, (s, e) in enumerate(runs):
        m = (e - s) // 6
        seg = x[s + m:e - m]
        f0 = f0_fine(seg, fs, f0_rough(seg, fs))
        h, hf = harmonics(seg, fs, f0, a.nh)
        rms = 20.0 * np.log10(np.sqrt(np.mean(seg ** 2)) + 1e-12)
        print(f"{i + 1:3} {s / fs:6.1f} {(e - s) / fs:5.1f} {f0:8.2f} {rms:8.1f} {100 * hf:6.1f}  "
              + " ".join(f"{v:5.0f}" if v > -150 else "    -" for v in h))


def pitch_track(x, fs, hyst=0.1):
    """the pitch at every period of a simple waveform (the triangle): rising zero crossings, with hysteresis at
    hyst x the local amplitude, interpolated between samples. Returns (times, Hz)."""
    W = int(0.05 * fs)
    amp = np.array([np.max(np.abs(x[i:i + W])) for i in range(0, len(x), W)])
    t, below = [], False
    for i in range(1, len(x)):
        h = hyst * amp[i // W]
        if x[i] < -h:
            below = True
        elif below and x[i] > h:
            j = i
            while j > 1 and x[j - 1] > 0:
                j -= 1
            t.append(j - 1 + (-x[j - 1]) / (x[j] - x[j - 1]))
            below = False
    t = np.array(t) / fs
    return 0.5 * (t[1:] + t[:-1]), 1.0 / np.diff(t)


def volts(x, fs, meta):
    """voltage into 1V/OCT read back from the oscillator's pitch: octaves above the pitch before the first note"""
    tt, f = pitch_track(x, fs)
    first = min([e["at"] for e in meta["events"]] or [len(x)]) / fs
    base = np.median(f[(tt > 0.1) & (tt < first - 0.05)])
    return tt, np.log2(f / base), base


def cmd_contour(a):
    x, fs, meta = load(a.take)
    tt, v, base = volts(x, fs, meta)
    ev = meta["events"]
    ons = [e for e in ev if e["on"]]
    print(f"base {base:.2f} Hz; per note: V = octaves above it. rise: 10-90 % of the peak; to peak: from its 5 %;"
          " fall: from the gate's end (or the peak, if later) to 10 % of the level there")
    print("   #     at   peak V  rise ms  to peak ms  at gate end V  fall ms")
    for i, on in enumerate(ons):
        t0 = on["at"] / fs
        off = next((e["at"] / fs for e in ev if not e["on"] and e["at"] > on["at"]), t0)
        t1 = ons[i + 1]["at"] / fs if i + 1 < len(ons) else tt[-1]
        m = (tt >= t0 - 0.02) & (tt < t1)
        ts, vs = tt[m], v[m]
        if len(vs) < 4:
            continue
        k = int(np.argmax(vs))
        pk = vs[k]

        def cross(level, lo, hi, up=True):
            r = range(lo, hi) if up else range(lo, hi)
            for j in r:
                if (vs[j] >= level) if up else (vs[j] <= level):
                    if j == 0:
                        return ts[0]
                    a0, a1 = vs[j - 1], vs[j]
                    return ts[j - 1] + (ts[j] - ts[j - 1]) * (level - a0) / (a1 - a0 + 1e-12)
            return float("nan")
        t5, t10, t90 = cross(0.05 * pk, 0, k + 1), cross(0.1 * pk, 0, k + 1), cross(0.9 * pk, 0, k + 1)
        tg = max(off, ts[k])
        g = int(np.searchsorted(ts, tg))
        vg = vs[min(g, len(vs) - 1)]
        tf = cross(0.1 * vg, g, len(vs), up=False)
        print(f"{i + 1:4} {t0:6.1f} {pk:8.3f} {1000 * (t90 - t10):8.1f} {1000 * (ts[k] - t5):11.1f} {vg:14.3f}"
              f" {1000 * (tf - tg):8.1f}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("notes", help="each note's pitch, and the tracking")
    p.add_argument("take")
    p.add_argument("--skip", type=float, default=0.3, help="seconds after each note-on left out (the onset)")
    p.set_defaults(fn=cmd_notes)
    p = sub.add_parser("steps", help="a knob stepped through positions in one take: each position's spectrum")
    p.add_argument("take")
    p.add_argument("--expect", type=int, help="how many positions there should be")
    p.add_argument("--min", type=float, default=1.5, help="a position is at least this long (s)")
    p.add_argument("--tol-c", type=float, default=15.0, help="pitch steadiness (cents)")
    p.add_argument("--tol-db", type=float, default=1.0, help="level steadiness (dB)")
    p.add_argument("--tol-sp", type=float, default=2.0, help="the spectrum's steadiness (mean dB over the bands)")
    p.add_argument("--nh", type=int, default=12, help="harmonics shown")
    p.set_defaults(fn=cmd_steps)
    p = sub.add_parser("contour", help="an envelope into 1V/OCT, one per note: its times and levels")
    p.add_argument("take")
    p.set_defaults(fn=cmd_contour)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    sys.exit(main())
