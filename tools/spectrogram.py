#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""Spectrograms of WAV files (the host simulator's renders, recordings): one PNG beside each, time across, frequency up
(linear, 0 to Nyquist), 90 dB of range. Aliasing shows as lines that fall while the harmonics rise.

    python3 tools/spectrogram.py app/build/host/*.wav
"""
import sys
import wave

import numpy as np
from PIL import Image


def read(path):
    with wave.open(path, "rb") as w:
        n, ch, width, rate = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
        raw = w.readframes(n)
    if width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        x = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        x = np.where(x >= 1 << 23, x - (1 << 24), x) / float(1 << 23)
    elif width == 2:
        x = np.frombuffer(raw, dtype="<i2") / 32768.0
    else:
        x = np.frombuffer(raw, dtype="<i4") / float(1 << 31)
    return x.reshape(-1, ch).mean(axis=1), rate


def spectrogram(x, size=2048, hop=256, height=512, rng=90.0):
    win = np.blackman(size)
    frames = [x[i:i + size] * win for i in range(0, len(x) - size, hop)]
    if not frames:
        return None
    s = np.abs(np.fft.rfft(np.array(frames), axis=1)) + 1e-12
    db = 20.0 * np.log10(s / s.max())
    img = np.clip((db + rng) / rng, 0.0, 1.0)
    img = img[:, np.linspace(0, img.shape[1] - 1, height).astype(int)].T[::-1]
    return Image.fromarray((img * 255.0).astype(np.uint8), "L")


for path in sys.argv[1:]:
    x, rate = read(path)
    im = spectrogram(x)
    if im is None:
        print(f"{path}: too short")
        continue
    out = path.rsplit(".", 1)[0] + "-spectrogram.png"
    im.save(out)
    print(f"{out}: {len(x) / rate:.1f} s, {rate} Hz")
