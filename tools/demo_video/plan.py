# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""The DEMO video's plan (tools/demo_video/video.py): the scenes, what is pressed when, and the captions, for the wide
video (1920 x 1080: WIDE) and the tall one (1080 x 1920, for shorts: TALL), the same up to the last scene 1. Times are
in seconds from PLAY. A scene switch happens when lane 1A ends a round (the DEMO's SWITCH is 1A END), so each scene is
asked for in its last round, on HOME; video.py checks every switch where SCENES says it is."""

LEAD = 2.0                      # seconds before PLAY (stopped)
FPS = 30

# (start, scene, rounds, seconds a round of lane 1A): 10, 10, 2 (16 s), 10 rounds, then scene 1 again (its rounds below)
SCENES = [(0.0, 1, 10, 4.0), (40.0, 2, 10, 4.0), (80.0, 3, 2, 16.0), (112.0, 4, 10, 4.0)]
ASKS = [(36.6, 2), (76.6, 3), (108.6, 4), (148.6, 1)]     # a white key tapped on HOME: the scene asked for
KEY = {1: "w12", 2: "w13", 3: "w14", 4: "w15"}            # (the host's names: white keys 13..16, from 0)

# actions: (t, "tap", BUTTON) | (t, "key", KEY) | (t, "hold", BUTTON, KEY, seconds) | (t, "turn", ENCODER, detents) |
# (t, "expect", WHAT, VALUE); buttons, keys and encoders as the host names them (fm1-base host/plat_host.c: w0..w15,
# b0..b10; SELECT, ALGO, PRESET, K1..K4)
A = [
    (0.0, "tap", "PLAY"),
    # scene 1: voice 1's EDIT pages (OSC, TIMBRE, OUT), then ENV's (SLOPE, CONTOUR)
    (6.0, "tap", "EDIT"),
    (12.0, "turn", "SELECT", 1),
    (17.5, "turn", "SELECT", 1),
    (17.7, "expect", "page", "4"),
    (23.0, "tap", "ENV"),
    (23.2, "expect", "group", "8"),
    (23.2, "expect", "page", "2"),
    (28.5, "tap", "ENV"),
    (28.7, "expect", "page", "3"),
    (34.5, "tap", "HOME"),
    # scene 2: its locks, the voices' OUT pages, the lanes
    (42.0, "hold", "HOME", KEY[2], 5.0),
    (47.6, "expect", "lock", "0"),
    (47.6, "tap", "EDIT"),
    (47.7, "expect", "page", "4"),
    (47.8, "turn", "ALGO", 2),
    (52.5, "turn", "ALGO", 2),
    (57.5, "turn", "ALGO", 2),
    (62.5, "tap", "SEQ"),
    (67.0, "key", "b4"),
    (71.5, "key", "b2"),
    (75.5, "tap", "HOME"),
    # scene 3: LANES, LANE, PATCH
    (81.5, "tap", "SEQ"),
    (82.0, "tap", "SEQ"),
    (87.0, "key", "b0"),
    (88.5, "tap", "ARP"),
    (93.5, "tap", "ARP"),
    (97.5, "tap", "ARP"),
    (99.5, "key", "b1"),
    (103.5, "tap", "LFO"),
    (107.5, "tap", "HOME"),
    # scene 4: its locks, 1B's melody, CABLES, FX
    (113.5, "hold", "HOME", KEY[4], 5.0),
    (119.0, "expect", "lock", "0"),
    (119.2, "tap", "SEQ"),
    (119.6, "tap", "SEQ"),
    (125.0, "tap", "LFO"),
    (125.4, "tap", "LFO"),
    (130.0, "tap", "FX"),
    (134.0, "tap", "FX"),
    (137.5, "tap", "FX"),
    (141.0, "tap", "FX"),
    (145.0, "tap", "FX"),
    (148.0, "tap", "HOME"),
]
for t, s in ASKS:
    A.append((t, "key", KEY[s]))

# captions: (t, title, text)
C = [
    (-LEAD, "The DEMO", "Four voices, eight lanes, four scenes, as the emulator plays them. PLAY starts scene 1."),
    (0.0, "Perform", "HOME: the voice's four knobs over its output, the lanes' playheads below, the scenes at the top "
                     "right."),
    (6.0, "EDIT  ·  OSC", "Voice 1, BASS: the triangle core, its note and frequency. SELECT steps through EDIT's "
                           "pages."),
    (12.0, "EDIT  ·  TIMBRE", "Overtone and Multiply, the wavefolder: the sound, scaled to fill."),
    (17.5, "EDIT  ·  OUT", "Balance, Dynamics, level and pan: the voice's sound as it leaves."),
    (23.0, "ENV  ·  SLOPE", "ENV has the voice's envelopes. Slope: its shape, and its level as it moves."),
    (28.5, "ENV  ·  CONTOUR", "ENV again: Contour, the envelope: onset, sustain, decay and response."),
    (34.5, "Perform", "Back on HOME, where white keys 13 to 16 pick the scenes."),
    (36.6, "Scene 2 asked for", "White key 14: S1>2 flashes. SWITCH is 1A END, so it starts when lane 1A ends its round."),
    (40.0, "Scene 2", "Every lane from its first step. Nine locks: BASS's and LOCK OCTAVE's Contour now gated by "
                      "LFO 2's square."),
    (42.0, "The SCENE sheet", "HOME and white key 14 held: scene 2's locks and their values."),
    (47.6, "EDIT  ·  OUT, voice 2", "EDIT is back on OUT, where it was. ALGORITHM steps through the lanes, two "
                                    "detents a voice: LOCK OCTAVE."),
    (52.5, "EDIT  ·  OUT, voice 3", "PERC."),
    (57.5, "EDIT  ·  OUT, voice 4", "PLUCK."),
    (62.5, "SEQ  ·  lane 4A", "PLUCK's notes as a piano roll: five steps in eighths, in random order."),
    (67.0, "SEQ  ·  lane 3A", "Black keys 1 to 8 pick the lane. PERC: five steps in eighths, random too."),
    (71.5, "SEQ  ·  lane 2A", "LOCK OCTAVE: five steps at /16, a bar a step."),
    (75.5, "Perform", "Voice 2's knobs."),
    (76.6, "Scene 3 asked for", "White key 15: S2>3."),
    (80.0, "Scene 3", "Lane 1A at /16, a bar a step, in reverse: a round takes 16 seconds. Seven locks: BASS a "
                      "fifth up, LFO 4 slower."),
    (81.5, "LANES", "The eight lanes' rounds and playheads, each its own length and division."),
    (87.0, "LANES  ·  lane 1A", "Black key 1 picks lane 1A."),
    (88.5, "LANE  ·  TIME", "Lane 1A in scene 3: 8 steps from step 2, a bar a step, in reverse."),
    (93.5, "LANE  ·  PITCH", "Its scale (the global one), root, transpose and octave."),
    (97.5, "LANE  ·  MORE", "Swing, and its offset."),
    (99.5, "LANE  ·  MORE, lane 1B", "1B in OSC: Slope as a second oscillator, following 1A's notes (FOLLOW A)."),
    (103.5, "PATCH", "Voice 1's inputs and cables: LFO 3's sine into 1V/OCT at +0.002, a slight vibrato."),
    (107.5, "Perform", "Voice 1's knobs."),
    (108.6, "Scene 4 asked for", "White key 16: S3>4, at the end of 1A's second 16-second round."),
    (112.0, "Scene 4", "1B leaves FOLLOW A for its own notes, C5 A#4 G#4 F4, a bar each. Sixteen locks reshape BASS, "
                       "PERC and PLUCK."),
    (113.5, "The SCENE sheet", "HOME and white key 16 held: scene 4's sixteen locks, the most a scene holds."),
    (119.2, "SEQ  ·  lane 1B", "The OSC lane's own melody, one note a bar."),
    (125.0, "CABLES", "Every cable of the project, all four voices."),
    (130.0, "FX  ·  LEVEL", "The mixer: each voice's level and meter, its send and its pan."),
    (134.0, "FX  ·  SEND", "What each voice sends to the delay and the reverb."),
    (137.5, "FX  ·  PAN", "LFO 4 pans LOCK OCTAVE."),
    (141.0, "FX  ·  DELAY", "The send's ping-pong delay: its repeats, left and right."),
    (145.0, "FX  ·  REVERB", "The plate reverb after it: its decay to -60 dB."),
    (148.0, "Perform", "Voice 1's knobs, scene 4's locks on them."),
    (148.6, "Scene 1 asked for", "White key 13: S4>1."),
    (152.0, "Scene 1 again", "Scene 4's locked knobs go back to the voices' own values."),
]

# the last scene 1, each video's: its rounds, the fade (picture and sound to nothing), the presses and captions
WIDE = {
    "END": 192.0, "FADE": (172.0, 192.0), "LAST": (152.0, 1, 10, 4.0),
    "A": [(155.0, "tap", "GLO"), (155.4, "tap", "GLO"), (160.0, "tap", "GLO"), (165.0, "tap", "GLO"),
          (170.0, "tap", "SEQ"), (170.4, "tap", "SEQ")],
    "C": [(155.0, "GLO  ·  CLOCK", "120 BPM on the internal clock. SWITCH: 1A END."),
          (160.0, "GLO  ·  LFO", "The four LFOs: each one's wave, where it is, and its rate."),
          (165.0, "GLO  ·  LFO SET", "An LFO's sync, shape and range, and its three waves."),
          (170.0, "LANES", "Ten rounds of scene 1, the last five fading out.")],
}
TALL = {                        # under 3 minutes: 6 rounds, the last 3 fading; no CLOCK (the host's CPU line)
    "END": 176.0, "FADE": (164.0, 176.0), "LAST": (152.0, 1, 6, 4.0),
    "A": [(155.0, "tap", "GLO"), (155.3, "tap", "GLO"), (155.6, "tap", "GLO"), (159.5, "tap", "GLO"),
          (164.0, "tap", "SEQ"), (164.4, "tap", "SEQ")],
    "C": [(155.0, "GLO  ·  LFO", "The four LFOs: each one's wave, where it is, and its rate."),
          (159.5, "GLO  ·  LFO SET", "An LFO's sync, shape and range, and its three waves."),
          (164.0, "LANES", "Back to scene 1.")],
}


def variant(v):
    """the plan for one video (WIDE or TALL): END, FADE, SCENES, A (with the checks of every switch), C"""
    scenes = SCENES + [v["LAST"]]
    a = A + v["A"] + [(v["END"] - 1.0, "expect", "playing", "1")]
    for (t0, s, _, _), (t1, s1, _, _) in zip(scenes, scenes[1:]):
        a += [(t1 - 0.3, "expect", "scene", str(s)), (t1 - 0.3, "expect", "sq", str(s1)),
              (t1 + 0.3, "expect", "scene", str(s1))]
    c = sorted(C + v["C"], key=lambda x: x[0])
    return {"END": v["END"], "FADE": v["FADE"], "SCENES": scenes, "A": a, "C": c}
