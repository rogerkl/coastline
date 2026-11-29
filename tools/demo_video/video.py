#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""A video of the DEMO playing (30 fps, with its sound): the FM-1's panel with the firmware's own screen and lights
(after fm1-base web/fm1panel.js's drawing and the emulator's screen), the scenes and the round of lane 1A, a caption for
each page, and what is pressed. Wide (1920 x 1080): the title, what is pressed and the panel (its screen at 1x) down
the left, the scenes and the captions beside it; the DEMO, then the examples SLOPE SYNC and BOILING. --tall (1080 x 1920, for shorts, under 3 minutes): the panel the video's width,
the rest above and below it; with --screen, the screen at 3x above a smaller panel. What it shows and when is
tools/demo_video/plan.py (WIDE, TALL); where, LAYOUTS below.

    ./build.sh --host
    python3 tools/demo_video/video.py [--tall [--screen]] [--out FILE.mp4] [--work DIR] [--no-run] [--still T ...]

It writes the host script (a frame and the lights every 1/30 s, the plan's presses between), runs the host simulator
on it (app/build/host/coastline_host: the firmware and the shipped DEMO, "demo shipped"), stops on a failed check (each
scene switch where the plan has it), then draws the frames and joins them with the sound in ffmpeg: the sound faded
over the plan's FADE and raised to -1 dBFS at its peak. --no-run draws from the last run's frames (a caption changed);
--still T draws the frames at those times (seconds from PLAY) as PNGs in the work directory, and no video.
Needs Pillow, numpy and ffmpeg. Work files and the video in app/build/video (wide) or app/build/video-tall."""
import argparse
import math
import multiprocessing
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import plan as P  # noqa: E402

HOST = ROOT / "app/build/host/coastline_host"
FONTS = ROOT / "fm1-base/assets/fonts"
FPS = P.FPS
LEAD = END = FADE = SCENES = ASKS = PROJECTS = A = C = None  # the video's plan (use())
NF = 0


# ---- the host script ----

def ms_of(t):
    return int(round((t + LEAD) * 1000))


def actions():
    """the plan as host commands (ms from the recording's start, order, line, its duration in ms); the presses
    (from, to, control) and the detents (ms, encoder, +-1) for the drawing"""
    cmds, press, turns = [], [], []
    for o, a in enumerate(A):
        t, kind = ms_of(a[0]), a[1]
        if kind == "tap":
            cmds += [(t, o, f"press {a[2]}", 2), (t + 120, o, f"release {a[2]}", 2)]
            press.append((t, t + 120, a[2]))
        elif kind == "key":
            cmds += [(t, o, f"key {a[2]} down", 2), (t + 150, o, f"key {a[2]} up", 2)]
            press.append((t, t + 150, a[2]))
        elif kind == "hold":
            d = int(a[4] * 1000)
            cmds += [(t, o, f"press {a[2]}", 2), (t + 150, o, f"key {a[3]} down", 2),
                     (t + 150 + d, o, f"key {a[3]} up", 2), (t + 250 + d, o, f"release {a[2]}", 2)]
            press += [(t, t + 250 + d, a[2]), (t + 150, t + 150 + d, a[3])]
        elif kind == "turn":
            s, gap = (1 if a[3] > 0 else -1), int(round(a[4] * 1000)) if len(a) > 4 else 90
            for i in range(abs(a[3])):                 # (slow detents: 40 ms or more apart, no acceleration)
                cmds.append((t + gap * i, o, f"turn {a[2]} {s} 1", 1))
                turns.append((t + gap * i, a[2], s))
        elif kind == "spin":                       # (the host's spin: at once, no acceleration)
            cmds.append((t, o, f"spin {a[2]} {a[3]}", 1))
            turns += [(t, a[2], 1 if a[3] > 0 else -1)] * abs(a[3])
        elif kind == "expect":
            cmds.append((t, o, f"expect {a[2]} {a[3]}", 0))
        else:
            raise SystemExit(f"plan: no action {kind}")
    cmds.sort()
    return cmds, press, turns


def host_script(cmds):
    L = ["wait 300", "demo shipped", "wait 30", "expect playing 0", "tap SAVE", "turn K1 9",
         "expect psel 9", "tap OCT+", "expect proj -1", "tap OCT-", "tap HOME", "wait 2500", "expect scene 1",
         "expect playing 0", "expect voice 0", "wav video.wav"]   # (stopped, as every start (decision 47): the DEMO at
                                                                  # once, decision 40)
    now, i = 0, 0

    def frames_until(limit):
        nonlocal now, i
        while i < NF and int(round(i * 1000 / FPS)) < limit:
            due = int(round(i * 1000 / FPS))
            if due > now:
                L.append(f"wait {due - now}")
                now = due
            L.extend([f"shot f{i:05d}.png", "leds"])
            i += 1
    for at, _, line, dur in cmds:
        frames_until(at)
        if at > now:
            L.append(f"wait {at - now}")
            now = at
        L.append(line)
        now += dur
    frames_until(1 << 40)
    L.append("wavstop")
    return "\n".join(L) + "\n"


def run_host(work):
    frames = work / "frames"
    frames.mkdir(parents=True, exist_ok=True)
    for f in frames.glob("f*.png"):
        f.unlink()
    cmds, _, _ = actions()
    (work / "video.txt").write_text(host_script(cmds))
    if not HOST.exists():
        raise SystemExit(f"no {HOST}: ./build.sh --host first")
    r = subprocess.run([str(HOST), str(work / "video.txt"), str(frames)], cwd=ROOT, capture_output=True, text=True)
    (work / "host.log").write_text(r.stdout + r.stderr)
    fails = [l for l in r.stdout.splitlines() if "FAIL" in l]
    if r.returncode or fails:
        raise SystemExit("the host run failed (host.log):\n" + "\n".join(fails or r.stdout.splitlines()[-5:]))
    print(f"host: {NF} frames, every check passed")


# ---- the picture ----

def font(weight, size):
    return ImageFont.truetype(str(FONTS / f"BarlowSemiCondensed-{weight}.ttf"), size)


BG, INK, INK2, ACC = (14, 15, 17), (232, 232, 234), (150, 155, 162), (246, 141, 57)
SS = 2                                          # the panel's controls drawn at twice, then reduced
# the layouts: the frame (W, H); the big screen (x, y, size, its frame's margin; None: none); the panel's scale (its
# viewBox is 1000 x 640) and place; the title and the line under it (x, y, anchor, size); what is pressed (x, y,
# height, size; x None: centred); the scenes (x, y, box, gap, the label's size, the digits', the round "right" of the
# boxes, "below" them centred or "under" them from the left; x None: centred); the caption (x, y, width, centred, the
# title's size, the text's, its first line, its line height, its most lines). The wide panel at 1.2: its screen (200
# units) the emulator's 240 pixels, one to one.
LAYOUTS = {
    "wide": dict(W=1920, H=1080, big=None, PS=1.2, PX=56, PY=266, head=(60, 44, "lt", 64), sub=(62, 120, "lt", 26),
                 chip=(60, 192, 46, 27), scenes=(1324, 298, 60, 12, 28, 34, "under"),
                 cap=(1324, 444, 540, False, 46, 31, 66, 42, 6)),
    "tall": dict(W=1080, H=1920, big=None, PS=1.0, PX=40, PY=590, head=(540, 290, "mt", 92),
                 sub=(540, 402, "mt", 34), chip=(None, 500, 52, 31), scenes=(None, 1290, 76, 16, 32, 42, "below"),
                 cap=(60, 1460, 960, True, 56, 38, 78, 50, 4)),
    "tall-screen": dict(W=1080, H=1920, big=(180, 248, 720, 14), PS=0.72, PX=180, PY=1064, head=(540, 96, "mt", 72),
                        sub=(540, 176, "mt", 30), chip=(None, 1004, 46, 29),
                        scenes=(None, 1553, 70, 12, 30, 40, "right"), cap=(60, 1655, 960, True, 52, 34, 68, 46, 4)),
}
LAY = LAYOUTS["wide"]
W, H, PS, PX, PY = LAY["W"], LAY["H"], LAY["PS"], LAY["PX"], LAY["PY"]
BODY, TRAY, KEY_W, KEY_B, KNOB, BTNC, LABEL = "#3a3d42", "#26282c", "#d9dadc", "#c9cacd", "#1f2124", "#2e3135", "#e8e8ea"
LIT, LIT_INK, LIT_W, LIT_B = "#f28a5a", "#2a140a", "#f6b48e", "#4cc3b6"
DIM, DIM_W, DIM_B = "#6e4636", "#e8c9b6", "#8ac6bf"
KNOBS = {"MASTER": (105, 100, 24), "SELECT": (215, 100, 24), "PRESET": (105, 205, 24), "ALGO": (215, 205, 24),
         "K1": (610, 100, 22), "K2": (714, 100, 22), "K3": (818, 100, 22), "K4": (922, 100, 22)}
KLABEL = {"MASTER": "MASTER", "SELECT": "SELECT", "PRESET": "PRESETS", "ALGO": "ALGORITHM", "K1": "KNOB1",
          "K2": "KNOB2", "K3": "KNOB3", "K4": "KNOB4"}
ROW1, ROW2 = ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"], ["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]
BTNS = {b: (582 + i * 63, 174, 54, 48) for i, b in enumerate(ROW1)}
BTNS.update({b: (582 + i * 63, 236, 54, 48) for i, b in enumerate(ROW2)})
BTNS["OCT-"], BTNS["OCT+"] = (72, 268, 82, 38), (170, 268, 82, 38)
KX0, KY0, KBW, KBH = 36, 340, 928, 270
PITCH = (KBW - 24) / 16
KW = PITCH * 0.78
WHITE = [(KX0 + 12 + i * PITCH + (PITCH - KW) / 2, KY0 + KBH * 0.43, KW, KBH * 0.52) for i in range(16)]
BLACK = [(KX0 + 12 + (a + 1) * PITCH - KW / 2, KY0 + KBH * 0.06, KW, KBH * 0.33)
         for a in (0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14)]
BEZEL = (300, 44, 236, 236)
SCREEN = (318, 62, 200)                         # the screen over the bezel, as the emulator places it


def use(layout):
    """the video's plan (the tall ones: plan.TALL) and layout"""
    global LEAD, END, FADE, SCENES, ASKS, PROJECTS, A, C, NF, LAY, W, H, PS, PX, PY
    v = P.variant(P.WIDE if layout == "wide" else P.TALL)
    LEAD, END, FADE, SCENES, ASKS, A, C = v["LEAD"], v["END"], v["FADE"], v["SCENES"], v["ASKS"], v["A"], v["C"]
    PROJECTS = v["PROJECTS"]
    NF = int(round((END + LEAD) * FPS))
    LAY = LAYOUTS[layout]
    W, H, PS, PX, PY = LAY["W"], LAY["H"], LAY["PS"], LAY["PX"], LAY["PY"]


def sc(v):                                       # viewBox units to the supersampled panel's pixels
    return v * PS * SS


def reduce(im):
    return im.resize((im.width // SS, im.height // SS), Image.LANCZOS)


def panel_base():
    im = Image.new("RGBA", (round(sc(1000)), round(sc(640))), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)

    def rr(x, y, w, h, r, fill):
        d.rounded_rectangle([sc(x), sc(y), sc(x + w), sc(y + h)], radius=sc(r), fill=fill)
    rr(4, 4, 992, 632, 44, BODY)
    for k, (x, y, r) in KNOBS.items():
        d.ellipse([sc(x - r - 5), sc(y - r - 5), sc(x + r + 5), sc(y + r + 5)], fill=TRAY)
        d.text((sc(x), sc(y - r - 12)), KLABEL[k], font=font("SemiBold", round(sc(17))), fill=LABEL, anchor="ms")
    rr(58, 258, 210, 58, 14, TRAY)
    rr(*BEZEL, 26, "#111214")
    rr(568, 160, 400, 140, 18, TRAY)
    rr(KX0, KY0, KBW, KBH, 18, TRAY)
    return reduce(im)


SPR = {}


def sprite(key, box, draw):
    """a control's look over its box (viewBox units, padded), drawn at SS and reduced: (image, its place)"""
    if key not in SPR:
        x, y, w, h = box
        pad = 12
        x0, y0 = math.floor(sc(x - pad) / SS) * SS, math.floor(sc(y - pad) / SS) * SS
        im = Image.new("RGBA", (math.ceil(sc(w + 2 * pad) / SS) * SS + SS, math.ceil(sc(h + 2 * pad) / SS) * SS + SS),
                       (0, 0, 0, 0))
        draw(ImageDraw.Draw(im), x0, y0)
        SPR[key] = (reduce(im), (x0 // SS, y0 // SS))
    return SPR[key]


def button_sprite(b, state, pressed):
    x, y, w, h = BTNS[b]
    fill, ink = {"lit": LIT, "dim": DIM}.get(state, BTNC), LIT_INK if state == "lit" else LABEL

    def draw(d, x0, y0):
        d.rounded_rectangle([sc(x) - x0, sc(y) - y0, sc(x + w) - x0, sc(y + h) - y0], radius=sc(9), fill=fill,
                            outline="#ffffff" if pressed else "#4a4d52", width=round(sc(3.5 if pressed else 1.5)))
        cx = sc(x + w / 2) - x0
        if b == "PLAY":
            f = font("SemiBold", round(sc(12)))
            d.text((cx, sc(y + h / 2 - 1) - y0), "PLAY", font=f, fill=ink, anchor="ms")
            d.text((cx, sc(y + h / 2 + 12) - y0), "STOP", font=f, fill=ink, anchor="ms")
        else:
            d.text((cx, sc(y + h / 2 + 5) - y0), b, font=font("SemiBold", round(sc(15))), fill=ink, anchor="ms")
    return sprite(("b", b, state, pressed), (x, y, w, h), draw)


def key_sprite(kind, i, state, pressed):
    x, y, w, h = (WHITE if kind == "w" else BLACK)[i]
    fill = {"lit": LIT_W if kind == "w" else LIT_B, "dim": DIM_W if kind == "w" else DIM_B}.get(
        state, KEY_W if kind == "w" else KEY_B)

    def draw(d, x0, y0):
        d.rounded_rectangle([sc(x) - x0, sc(y) - y0, sc(x + w) - x0, sc(y + h) - y0], radius=sc(w / 2), fill=fill,
                            outline="#ffffff" if pressed else None, width=round(sc(4)) if pressed else 0)
        if pressed:                              # a finger on it
            cx, cy, r = sc(x + w / 2) - x0, sc(y + h * (0.72 if kind == "w" else 0.6)) - y0, sc(9)
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill="#202226")
    return sprite(("k", kind, i, state, pressed), (x, y, w, h), draw)


def knob_sprite(k, angle, active):
    x, y, r = KNOBS[k]

    def draw(d, x0, y0):
        cx, cy = sc(x) - x0, sc(y) - y0
        if active:
            q = sc(r + 9)
            d.ellipse([cx - q, cy - q, cx + q, cy + q], outline=ACC, width=round(sc(3)))
        q = sc(r)
        d.ellipse([cx - q, cy - q, cx + q, cy + q], fill=KNOB, outline="#44474c", width=round(sc(2)))
        a = math.radians(angle)
        ends = [(cx + math.sin(a) * sc(r - v), cy - math.cos(a) * sc(r - v)) for v in (5, 15)]
        d.line(ends, fill=LABEL, width=round(sc(3)))
        for px, py in ends:
            q = sc(1.5)
            d.ellipse([px - q, py - q, px + q, py + q], fill=LABEL)
    return sprite(("n", k, angle % 360, active), (x - r - 10, y - r - 10, 2 * r + 20, 2 * r + 20), draw)


def wrap(s, f, width):
    """s in lines of at most width (a no-break space keeps two words on one)"""
    out, line = [], ""
    for w in (w for w in s.split(" ") if w):
        t = (line + " " + w).strip()
        if f.getlength(t) <= width:
            line = t
        else:
            out.append(line)
            line = w
    return out + [line]


class Video:
    def __init__(self, work):
        self.work = work
        self.leds = []
        for line in (work / "host.log").read_text().splitlines():
            if line.startswith("  leds: buttons"):
                a, b = line[len("  leds: buttons"):].split("|")
                p = b.split()
                self.leds.append((set(a.split()), p[1], p[3]))
        if len(self.leds) != NF:
            raise SystemExit(f"host.log has {len(self.leds)} frames' lights, the plan {NF}: run it again")
        _, self.press, self.turns = actions()
        self.f_chip = font("SemiBold", LAY["chip"][3])
        _, _, self.box, self.gap, fl, fd, self.round_at = LAY["scenes"]
        self.f_round, self.f_scene = font("Medium", fl), font("Bold", fd)
        panel = panel_base()
        self.bases = [(t, self.base_image(line, panel)) for t, line in PROJECTS]   # one a project: its line
        self.empty = Image.new("RGBA", panel.size, (0, 0, 0, 0))
        self.caps = {}

    @staticmethod
    def base_image(line, panel):
        """what doesn't move: the title, the project's line under it, the panel"""
        im = Image.new("RGB", (W, H), BG)
        d = ImageDraw.Draw(im)
        if LAY["big"]:
            x, y, n, m = LAY["big"]
            d.rounded_rectangle([x - m, y - m, x + n + m, y + n + m], radius=m + 6, fill=(6, 6, 7),
                                outline=(40, 42, 46), width=2)
        x, y, anchor, n = LAY["head"]
        d.text((x, y), "COASTLINE", font=font("Bold", n), fill=INK, anchor=anchor)
        x, y, anchor, n = LAY["sub"]
        d.text((x, y), line, font=font("Medium", n), fill=INK2, anchor=anchor)
        im.paste(panel, (PX, PY), panel)
        return im

    def caption(self, i):
        if i not in self.caps:
            _, _, w, centred, ft, fx, first, lh, most = LAY["cap"]
            f_text = font("Medium", fx)
            im = Image.new("RGBA", (w, first + lh * most + 20), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            x, anchor = (w // 2, "mt") if centred else (0, "lt")
            d.text((x, 0), C[i][1], font=font("Bold", ft), fill=INK, anchor=anchor)
            lines = wrap(C[i][2], f_text, w)
            if len(lines) > most:
                raise SystemExit(f"plan: the caption at {C[i][0]} s takes {len(lines)} lines, the layout {most}")
            for k, line in enumerate(lines):
                d.text((x, first + k * lh), line, font=f_text, fill=INK2, anchor=anchor)
            self.caps[i] = im
        return self.caps[i]

    def chip(self, ms):
        """what is pressed, in words: while it is and 0.7 s after"""
        names = []
        for a, b, c in self.press:
            if a <= ms < b + 700:
                if c[0] == "w" and c[1:].isdigit():
                    names.append(f"white key {int(c[1:]) + 1}")
                elif c[0] == "b" and c[1:].isdigit():
                    n = int(c[1:])
                    names.append(f"black key {n + 1}" + (f"  (lane {n // 2 + 1}{'AB'[n % 2]})" if n < 8 else ""))
                else:
                    names.append({"SEL": "SCL"}.get(c, c))
        last = {}
        for t, e, s in self.turns:
            if t <= ms < t + 700:
                last[e] = s
        names += [f"{KLABEL[e]} turned {'right' if s > 0 else 'left'}" for e, s in last.items()]
        return "  +  ".join(dict.fromkeys(names))

    def scenes(self, d, t, ms):
        """the four scenes (the playing one filled, the one asked for flashing as on the screen: 300 ms) and the round"""
        cur = max((s for s in SCENES if s[0] <= t), default=SCENES[0], key=lambda s: s[0])
        asked = next((s for ta, s in ASKS if ta <= t < min((x[0] for x in SCENES if x[0] > ta), default=1e9)), 0)
        bw, gap = self.box, self.gap
        label_w = self.f_round.getlength("SCENE") + 24
        boxes = label_w + 4 * bw + 3 * gap
        x0, y0 = LAY["scenes"][:2]
        if x0 is None:                           # centred: the label and the boxes, with the longest round beside them
            x0 = (W - boxes - (22 + self.f_round.getlength("round 10 of 10   ·   scene 4 next")
                               if self.round_at == "right" else 0)) / 2
        d.text((x0, y0 + bw / 2), "SCENE", font=self.f_round, fill=INK2, anchor="lm")
        for k in range(4):
            x = x0 + label_w + k * (bw + gap)
            box = [x, y0, x + bw, y0 + bw]
            if k + 1 == cur[1]:
                d.rounded_rectangle(box, radius=10, fill=ACC)
                ink = (30, 18, 8)
            elif k + 1 == asked and (ms // 300) % 2 == 0:
                d.rounded_rectangle(box, radius=10, outline=INK, width=4)
                ink = INK
            else:
                d.rounded_rectangle(box, radius=10, outline=(70, 73, 78), width=2)
                ink = INK2
            d.text((x + bw / 2, y0 + bw / 2 + 1), str(k + 1), font=self.f_scene, fill=ink, anchor="mm")
        if t >= 0:
            r = min(cur[2], int((t - cur[0]) // cur[3]) + 1)
            txt = f"{cur[4]} {r} of {cur[2]}" + (f"   ·   scene {asked} next" if asked else "")
        else:
            txt = "stopped"
        if self.round_at == "below":
            d.text((x0 + boxes / 2, y0 + bw + 22), txt, font=self.f_round, fill=INK2, anchor="mt")
        elif self.round_at == "under":
            d.text((x0, y0 + bw + 20), txt, font=self.f_round, fill=INK2, anchor="lt")
        else:
            d.text((x0 + boxes + 22, y0 + bw / 2), txt, font=self.f_round, fill=INK2, anchor="lm")

    def frame(self, i):
        ms = int(round(i * 1000 / FPS))
        t = ms / 1000 - LEAD
        im = max((b for b in self.bases if b[0] <= t), default=self.bases[0], key=lambda b: b[0])[1].copy()
        scr = Image.open(self.work / f"frames/f{i:05d}.png").convert("RGB")
        if LAY["big"]:                           # (a whole number of times: its pixels square; else smoothed down)
            x, y, n, _ = LAY["big"]
            big = scr.resize((-(-n // 240) * 240,) * 2, Image.NEAREST)
            im.paste(big if big.width == n else big.resize((n, n), Image.LANCZOS), (x, y))
        # the panel: the screen over its bezel, the lights, what is pressed, the knobs
        n = round(SCREEN[2] * PS)
        im.paste(scr.resize((n, n), Image.LANCZOS), (PX + round(SCREEN[0] * PS), PY + round(SCREEN[1] * PS)))
        lit, white, black = self.leds[i]
        held = {c for a, b, c in self.press if a <= ms < b}
        layer = self.empty.copy()
        for b in BTNS:
            layer.alpha_composite(*button_sprite(b, "lit" if b in lit else "", b in held))
        for kind, s, lst in (("w", white, WHITE), ("b", black, BLACK)):
            for k in range(len(lst)):
                layer.alpha_composite(*key_sprite(kind, k, {"#": "lit", "+": "dim"}.get(s[k], ""), f"{kind}{k}" in held))
        for k in KNOBS:
            n = sum(s for tt, e, s in self.turns if e == k and tt <= ms)
            active = any(e == k and tt <= ms < tt + 350 for tt, e, s in self.turns)
            layer.alpha_composite(*knob_sprite(k, (n * 18) % 360, active))
        im.paste(layer, (PX, PY), layer)
        d = ImageDraw.Draw(im)
        self.scenes(d, t, ms)
        # the caption, fading in over a quarter second; what is pressed
        ci = max([k for k in range(len(C)) if C[k][0] <= t + 1e-6], default=0)
        cap = self.caption(ci)
        a = min(1.0, (t - C[ci][0]) / 0.25) if ci else 1.0
        if a < 1.0:
            cap = cap.copy()
            cap.putalpha(cap.getchannel("A").point(lambda v: int(v * a)))
        im.paste(cap, LAY["cap"][:2], cap)
        chip = self.chip(ms)
        if chip:
            cw = self.f_chip.getlength(chip) + 36 + LAY["chip"][2] * 0.45   # (room for the round end)
            x, y, h, _ = LAY["chip"]
            x = (W - cw) / 2 if x is None else x
            d.rounded_rectangle([x, y, x + cw, y + h], radius=h / 2, fill=(38, 40, 44))
            d.ellipse([x + 14, y + h / 2 - 7, x + 28, y + h / 2 + 7], fill=LIT)
            d.text((x + 36, y + h / 2), chip, font=self.f_chip, fill=INK, anchor="lm")
        if t > FADE[0]:                          # the end: to black
            g = max(0.0, 1.0 - (t - FADE[0]) / (FADE[1] - FADE[0]))
            im = Image.eval(im, lambda v: int(v * g))
        return im


V = None


def _frame_bytes(i):
    return V.frame(i).tobytes()


def sound(work, out):
    """the run's sound: faded over FADE (0 to -60 dB, then nothing), its peak raised to -1 dBFS"""
    w = wave.open(str(work / "frames/video.wav"))
    rate, n = w.getframerate(), w.getnframes()
    x = np.frombuffer(w.readframes(n), dtype=np.int16).reshape(-1, 2).astype(np.float32)
    t = np.arange(n) / rate - LEAD
    p = np.clip((t - FADE[0]) / (FADE[1] - FADE[0]), 0.0, 1.0)
    x *= np.where(p >= 1.0, 0.0, 10.0 ** (-3.0 * p))[:, None]
    peak = float(np.abs(x).max()) or 1.0
    y = np.clip(np.round(x * (10.0 ** (-1.0 / 20.0) * 32767.0 / peak)), -32768, 32767).astype(np.int16)
    o = wave.open(str(out), "wb")
    o.setnchannels(2)
    o.setsampwidth(2)
    o.setframerate(rate)
    o.writeframes(y.tobytes())
    o.close()
    print(f"sound: its peak {20 * math.log10(peak / 32767):.1f} dBFS raised to -1 dBFS")


def main():
    global V
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tall", action="store_true", help="1080 x 1920, for shorts")
    ap.add_argument("--screen", action="store_true", help="(--tall) a large screen above a smaller panel")
    ap.add_argument("--work", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--no-run", action="store_true")
    ap.add_argument("--still", type=float, nargs="+")
    a = ap.parse_args()
    if a.screen and not a.tall:
        raise SystemExit("--screen is for --tall")
    layout = "tall-screen" if a.screen else "tall" if a.tall else "wide"
    use(layout)
    work = (a.work or ROOT / ("app/build/video-tall" if a.tall else "app/build/video")).resolve()
    out = (a.out or work / f"coastline-demo{'' if layout == 'wide' else '-' + layout}.mp4").resolve()
    if not a.no_run:
        run_host(work)
    V = Video(work)
    if a.still:
        for s in a.still:
            p = work / f"still-{layout}-{s:g}.png"
            V.frame(int(round((s + LEAD) * FPS))).save(p)
            print(p)
        return
    sound(work, work / "sound.wav")
    ff = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
                           "-framerate", str(FPS), "-i", "-", "-i", str(work / "sound.wav"), "-c:v", "libx264",
                           "-preset", "medium", "-crf", "16", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "256k",
                           "-ar", "48000", "-shortest", "-movflags", "+faststart", str(out)], stdin=subprocess.PIPE)
    with multiprocessing.get_context("fork").Pool() as pool:
        for i, b in enumerate(pool.imap(_frame_bytes, range(NF), chunksize=8)):
            ff.stdin.write(b)
            if i % 600 == 0:
                print(f"frame {i} of {NF}", flush=True)
    ff.stdin.close()
    if ff.wait():
        raise SystemExit("ffmpeg failed")
    print(out)


if __name__ == "__main__":
    main()
