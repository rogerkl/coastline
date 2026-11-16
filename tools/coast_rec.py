#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""Records a 0-Coast (or any synth) while playing it MIDI notes: one take for documentation/0coast-measurements.md.

    python coast_rec.py OUT.wav --secs 10 [--hold 45] [--notes 24,36,48 --gate 1.0 --gap 0.4 | --every 4] [--vel 100]
                        [--midi "ESI M4U XT"] [--audio Focusrite] [--ch 1] [--rate 48000]

--hold keeps one note on for the whole take (with Sustain fully clockwise, a drone); --notes plays the notes one after
another, each --gate seconds long with --gap between (or one starting every --every seconds, over and over, for
--secs). Writes OUT.wav (mono, 24-bit) and OUT.json (the settings and
each MIDI event's position in the recording, in samples; give or take a few ms of interface latency). Needs numpy and
sounddevice; MIDI goes through winmm on Windows (no package) or a raw ALSA port on Linux (/dev/snd/midiC*D*, by
--midi as a path). On WSL run it with a Windows Python: WSL cannot reach USB audio or MIDI. Stops every note on
exit, also on an error or ctrl-C. Creating OUT.stop (next to OUT.wav) ends the take early."""
import argparse
import json
import sys
import time
import wave
from pathlib import Path

import numpy as np
import sounddevice as sd


class Midi:
    def __init__(self, name):
        self.f = self.h = None
        if sys.platform == "win32":
            import ctypes
            import ctypes.wintypes as wt

            class Caps(ctypes.Structure):
                _fields_ = [("wMid", wt.WORD), ("wPid", wt.WORD), ("vDriverVersion", wt.UINT),
                            ("szPname", wt.WCHAR * 32), ("wTechnology", wt.WORD), ("wVoices", wt.WORD),
                            ("wNotes", wt.WORD), ("wChannelMask", wt.WORD), ("dwSupport", wt.DWORD)]
            self.mm = ctypes.WinDLL("winmm")
            names = []
            for i in range(self.mm.midiOutGetNumDevs()):
                c = Caps()
                self.mm.midiOutGetDevCapsW(i, ctypes.byref(c), ctypes.sizeof(c))
                names.append(c.szPname)
            hits = [i for i, n in enumerate(names) if n == name] or [i for i, n in enumerate(names) if name in n]
            if not hits:
                raise SystemExit(f"no MIDI output '{name}': {names}")
            self.name = names[hits[0]]
            self.h = wt.HANDLE()
            r = self.mm.midiOutOpen(ctypes.byref(self.h), hits[0], 0, 0, 0)
            if r:
                raise SystemExit(f"MIDI output '{self.name}' won't open (error {r}: another program has it?)")
        else:
            self.name = name
            self.f = open(name, "wb", buffering=0)

    def send(self, st, d1, d2):
        if self.h is not None:
            self.mm.midiOutShortMsg(self.h, st | (d1 << 8) | (d2 << 16))
        else:
            self.f.write(bytes((st, d1, d2)))

    def close(self):
        for ch in range(16):
            self.send(0xB0 | ch, 123, 0)
        if self.h is not None:
            self.mm.midiOutClose(self.h)
        else:
            self.f.close()


def audio_device(name, api):
    apis = sd.query_hostapis()
    for i, d in enumerate(sd.query_devices()):
        if d["max_input_channels"] > 0 and name in d["name"] and api in apis[d["hostapi"]]["name"]:
            return i, d["name"], apis[d["hostapi"]]["name"]
    raise SystemExit(f"no input '{name}' on {api}:\n{sd.query_devices()}")


def write_wav24(path, x, fs):
    q = (np.clip(x, -1.0, 1.0 - 2.0 ** -23) * 2.0 ** 23).astype("<i4")
    b = q.view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(3)
        w.setframerate(fs)
        w.writeframes(b)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out")
    ap.add_argument("--secs", type=float, default=0.0, help="the take's length (default: the notes' and 1 s)")
    ap.add_argument("--hold", type=int, help="one note held for the whole take")
    ap.add_argument("--notes", help="notes one after another, e.g. 24,36,48")
    ap.add_argument("--gate", type=float, default=1.0)
    ap.add_argument("--gap", type=float, default=0.4)
    ap.add_argument("--every", type=float, help="with --notes: start a note every so many seconds, for --secs")
    ap.add_argument("--vel", type=int, default=100)
    ap.add_argument("--pre", type=float, default=0.5, help="silence before the first note (s)")
    ap.add_argument("--midi", default="ESI M4U XT")
    ap.add_argument("--audio", default="Focusrite")
    ap.add_argument("--api", default="WASAPI" if sys.platform == "win32" else "")
    ap.add_argument("--ch", type=int, default=1, help="the interface's input, from 1")
    ap.add_argument("--rate", type=int, default=48000)
    a = ap.parse_args()

    plan = []                                           # (time from the start, status, note, velocity)
    if a.hold is not None:
        plan.append((a.pre, 0x90, a.hold, a.vel))
    t = a.pre
    notes = [int(v) for v in a.notes.split(",")] if a.notes else []
    if a.every and notes:
        notes = [notes[i % len(notes)] for i in range(int((a.secs - a.pre - a.gate) // a.every) + 1)]
    for n in notes:
        plan += [(t, 0x90, n, a.vel), (t + a.gate, 0x80, n, 0)]
        t += a.every or (a.gate + a.gap)
    secs = a.secs or (t + 1.0)
    if a.hold is not None:
        plan.append((secs - 0.05, 0x80, a.hold, 0))
    plan.sort(key=lambda e: e[0])

    dev, dname, aname = audio_device(a.audio, a.api)
    blocks, first = [], []

    def cb(indata, frames, ti, status):
        if not first:
            first.append(ti.inputBufferAdcTime)
        blocks.append(indata[:, a.ch - 1].copy())

    stop = Path(a.out).with_suffix(".stop")
    stop.unlink(missing_ok=True)
    seen = [0.0, False]

    def stopped():                                      # looked at every 50 ms (the file may be on a network share)
        now = time.perf_counter()
        if now - seen[0] > 0.05:
            seen[:] = [now, stop.exists()]
        return seen[1]

    midi = Midi(a.midi)
    events = []
    try:
        with sd.InputStream(device=dev, samplerate=a.rate, channels=max(2, a.ch), dtype="float32", callback=cb) as st:
            while not first:
                time.sleep(0.001)
            t0 = time.perf_counter()
            for at, s, n, v in plan:
                while time.perf_counter() - t0 < at and not stopped():
                    time.sleep(0.0005)
                if stopped():
                    break
                midi.send(s, n, v)
                events.append({"at": round((st.time - first[0]) * a.rate), "on": s == 0x90, "note": n, "vel": v})
            while time.perf_counter() - t0 < secs and not stopped():
                time.sleep(0.01)
    finally:
        midi.close()
        stop.unlink(missing_ok=True)
    x = np.concatenate(blocks)[:round(secs * a.rate)]
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    write_wav24(out, x, a.rate)
    meta = {"rate": a.rate, "audio": f"{dname} ({aname}) input {a.ch}", "midi": midi.name, "events": events,
            "args": vars(a), "made": time.strftime("%Y-%m-%d %H:%M:%S")}
    out.with_suffix(".json").write_text(json.dumps(meta, indent=1))
    pk = float(np.max(np.abs(x))) if len(x) else 0.0
    print(f"{out.name}: {len(x) / a.rate:.1f} s, peak {20 * np.log10(pk + 1e-12):.1f} dBFS"
          + ("  CLIPPED: turn the 0-Coast's Level down" if pk > 0.99 else ""))


if __name__ == "__main__":
    main()
