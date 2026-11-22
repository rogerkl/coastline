# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""The DEMO video's plans (tools/demo_video/video.py): the scenes, what is pressed when, and the captions, for the wide
video (1920 x 1080: WIDE) and the tall one (1080 x 1920, for shorts: TALL, as published on 2026-11-18). Times are in
seconds from PLAY. A DEMO scene switch happens when lane 1A ends a round (its SWITCH is 1A END), so each scene is
asked for in its last round, on HOME; video.py checks every switch and project load where the plan's SCENES says.

The wide one: the DEMO, then the two examples. Its pace: a page or caption stays at least 4.5 s, and HOME stays on
screen around each switch: from the ask (about 6 s before) to 7 s after, so a scene's change is seen and heard before
the next page. One voice's pages (BASS's), one voice switch (to LOCK OCTAVE), no return to scene 1: as scene 4 ends a
round, PROJECT loads SLOPE SYNC, played bar by bar on its SLOPE and TIMBRE pages (only the pages its changes need),
then BOILING, fading out."""

FPS = 30
KEY = {1: "w12", 2: "w13", 3: "w14", 4: "w15"}            # (the host's names: white keys 13..16, from 0)

# actions: (t, "tap", BUTTON) | (t, "key", KEY) | (t, "hold", BUTTON, KEY, seconds) | (t, "turn", ENCODER, detents) |
# (t, "turn", ENCODER, detents, seconds between) | (t, "spin", ENCODER, detents: all at once, read in one frame) |
# (t, "expect", WHAT, VALUE); buttons, keys and encoders as the host names them (fm1-base host/plat_host.c: w0..w15,
# b0..b10; SELECT, ALGO, PRESET, K1..K4). SCENES: (start, scene, rounds, seconds a round, what a round is called, the
# slot loaded there or None: a scene switch); the tall plan's (start, scene, rounds of lane 1A, seconds a round).
# ASKS: a white key tapped on HOME (t, the scene asked for). PROJECTS: (t, the line under the title). Captions: (t,
# title, text). LEAD: seconds before PLAY (stopped). A press with SELECT at once (GLO, ENV, EDIT) is 0.01 s after a
# whole second: just after a frame's shot, so the page between is never in a frame.


def scl_key(bar, key, fall):
    """Lock's interval from the keys (decision 38): SCL held, the key down on the bar line, 0.4 s; FALL then (x 1000)"""
    return [(bar - 0.18, "hold", "SEL", key, 0.4), (bar + 0.5, "expect", "v0p8", str(fall))]


def knob(t, enc, steps):
    """a knob turned `steps` as the firmware counts them (ui/common.c enc_speed: 3 or more detents at once x8, 2 x3, one
    40 ms or more after the last x1): spins first, then single detents 90 ms apart, all the same way"""
    s, m, a = (1 if steps > 0 else -1), abs(steps), []
    if m >= 24:
        a.append((t, "spin", enc, s * (m // 8)))
        t, m = t + 0.06, m % 8
    while m >= 6:
        a.append((t, "spin", enc, 2 * s))
        t, m = t + 0.06, m - 6
    for _ in range(m):
        a.append((t, "turn", enc, s))
        t += 0.09
    return a

# ---- the wide video ----

BOIL, B95 = 296.0, 240.0 / 95.0                 # BOILING's load, its bar (95 BPM)
WIDE = {
    "LEAD": 3.0, "END": BOIL + 8 * B95, "FADE": (BOIL + 4 * B95, BOIL + 8 * B95),
    # the DEMO: 10 rounds (40 s), 8 (32 s), 3 of 16 s (48 s), 16 (64 s); SLOPE SYNC (slot 1) from 184: 40 bars of
    # scene 1, 16 of scene 2; BOILING (slot 2, 95 BPM) from 296: 4 bars, then 4 more fading out
    "SCENES": [(0.0, 1, 10, 4.0, "round", None), (40.0, 2, 8, 4.0, "round", None), (72.0, 3, 3, 16.0, "round", None),
               (120.0, 4, 16, 4.0, "round", None), (184.0, 1, 40, 2.0, "bar", 0), (264.0, 2, 16, 2.0, "bar", None),
               (BOIL, 1, 8, B95, "bar", 1)],
    "ASKS": [(36.6, 2), (68.6, 3), (116.6, 4), (262.5, 2)],
    "PROJECTS": [(-3.0, "DEMO  ·  120 BPM  ·  four voices, eight lanes, four scenes"),
                 (184.0, "SLOPE SYNC  ·  120 BPM  ·  example 1: hard sync with Slope in LOCK"),
                 (296.0, "BOILING  ·  95 BPM  ·  example 2")],
    "A": [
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
        (34.0, "tap", "HOME"),
        # scene 2: its locks; EDIT back on OUT, one voice switch (to voice 2); its lane
        (47.0, "hold", "HOME", KEY[2], 5.5),
        (53.0, "expect", "lock", "0"),
        (53.0, "tap", "EDIT"),
        (53.2, "expect", "page", "4"),
        (55.0, "turn", "ALGO", 2),
        (55.5, "expect", "voice", "1"),
        (60.0, "tap", "SEQ"),
        (66.5, "tap", "HOME"),
        # scene 3: LANES, LANE (1A, then 1B), PATCH
        (79.0, "tap", "SEQ"),
        (79.4, "tap", "SEQ"),
        (82.5, "key", "b0"),
        (85.5, "tap", "ARP"),
        (91.0, "tap", "ARP"),
        (96.0, "tap", "ARP"),
        (100.5, "key", "b1"),
        (106.5, "tap", "LFO"),
        (114.0, "tap", "HOME"),
        # scene 4: its locks, 1B's melody, CABLES, FX, GLO; HOME to the end
        (127.0, "hold", "HOME", KEY[4], 5.5),
        (133.0, "expect", "lock", "0"),
        (133.0, "tap", "SEQ"),
        (133.4, "tap", "SEQ"),
        (139.0, "tap", "LFO"),
        (139.4, "tap", "LFO"),
        (144.5, "tap", "FX"),
        (150.0, "tap", "FX"),
        (154.5, "tap", "FX"),
        (159.0, "tap", "FX"),
        (164.0, "tap", "FX"),
        # GLO and SELECT two detents at once, from GLOBAL straight to LFO: no GLOBAL or CLOCK (the host's CPU line)
        # even for a frame (just after a frame's shot: 169.01)
        (169.01, "tap", "GLO"),
        (169.01, "spin", "SELECT", 2),
        (169.2, "expect", "group", "1"),
        (169.2, "expect", "page", "2"),
        (175.2, "expect", "page", "3"),
        (175.0, "tap", "GLO"),
        # the DEMO's end: PROJECT, SLOPE SYNC loaded as scene 4's 16th round ends (OCT+ twice: the DEMO has changes)
        (179.5, "tap", "SAVE"),
        (179.7, "expect", "group", "6"),
        (181.0, "turn", "K1", -2),
        (181.5, "expect", "psel", "0"),
        (182.5, "tap", "OCT+"),
        (182.7, "expect", "proj", "-1"),
        (183.93, "tap", "OCT+"),
        # SLOPE SYNC, a bar 2 s from 184 (the bars below: from the load). ENV's SLOPE (from CONTOUR, SELECT at once)
        (185.01, "tap", "ENV"),
        (185.01, "spin", "SELECT", 1),
        (185.2, "expect", "group", "8"),
        (185.2, "expect", "page", "2"),
        (185.2, "expect", "voice", "0"),
        (185.2, "expect", "v0mode", "3"),
        (185.2, "expect", "v0p8", "500"),
        # bars 4..15: the interval from the keys (octave 0: F2 -7 .. G4 +19): E3 +4, F3 +5 (2 bars each, twice), C4
        # +12 (4)
        (191.0, "expect", "octave", "0"),
    ] + scl_key(192.0, "w6", 583) + scl_key(196.0, "w7", 604) + scl_key(200.0, "w6", 583) + scl_key(204.0, "w7", 604)
      + scl_key(208.0, "w11", 750) + [
        # bars 16..19: -24, FALL turned fast to its end
    ] + knob(215.97, "K2", -40) + [
        (216.5, "expect", "v0p8", "0"),
        # bars 20..27 on TIMBRE (EDIT was on OUT: SELECT back at once): MULTIPLY 100, 66, 45 (1, 1, 2 bars), twice
        (220.01, "tap", "EDIT"),
        (220.01, "spin", "SELECT", -1),
        (220.2, "expect", "page", "1"),
    ] + knob(223.97, "K3", 56) + [(224.5, "expect", "v0p5", "1000")]
      + knob(225.97, "K3", -34) + [(226.5, "expect", "v0p5", "660")]
      + knob(227.97, "K3", -21) + [(228.7, "expect", "v0p5", "450")]
      + knob(231.97, "K3", 56) + [(232.5, "expect", "v0p5", "1000")]
      + knob(233.97, "K3", -34) + [(234.5, "expect", "v0p5", "660")]
      + knob(235.97, "K3", -21) + [(236.7, "expect", "v0p5", "450")]
    # bars 28..31: OVERTONE 0 and 100, half a bar each
      + [x for k in range(8) for x in knob(239.97 + k, "K1", 104 if k % 2 else -104)
         + [(240.5 + k, "expect", "v0p3", "1000" if k % 2 else "0")]] + [
        # bars 32..35: OVERTONE 47; on SLOPE, RISE (Lock's skew) 0 to 50 % over the four bars
    ] + knob(247.97, "K1", -53) + [
        (248.6, "expect", "v0p3", "470"),
        (249.01, "tap", "ENV"),
        (249.2, "expect", "page", "2"),
        (249.4, "turn", "K1", 100, 0.06),
        (255.6, "expect", "v0p7", "500"),
        # bars 36..39: +24, FALL turned fast to its other end
    ] + knob(255.97, "K2", 48) + [
        (256.5, "expect", "v0p8", "1000"),
        # scene 2 (asked on HOME in bar 38: SWITCH BAR, at bar 40): 4 bars, then MODE CAL and LOCK (2 bars each,
        # twice), LOCK on
        (259.51, "tap", "HOME"),
        (270.01, "tap", "ENV"),
        (270.2, "expect", "page", "2"),
        (271.97, "turn", "K4", -1),
        (272.3, "expect", "v0mode", "2"),
        (275.97, "turn", "K4", 1),
        (276.3, "expect", "v0mode", "3"),
        (279.97, "turn", "K4", -1),
        (280.3, "expect", "v0mode", "2"),
        (283.97, "turn", "K4", 1),
        (284.3, "expect", "v0mode", "3"),
        # at bar 56, BOILING (slot 2; OCT+ twice: SLOPE SYNC has changes); HOME, fading out
        (291.51, "tap", "SAVE"),
        (291.7, "expect", "psel", "0"),
        (292.5, "turn", "K1", 1),
        (292.8, "expect", "psel", "1"),
        (294.0, "tap", "OCT+"),
        (294.2, "expect", "proj", "0"),
        (295.93, "tap", "OCT+"),
        (296.5, "expect", "bpm", "950"),
        (297.51, "tap", "HOME"),
    ],
    "C": [
        (-3.0, "The DEMO", "Four voices, eight lanes, four scenes, as the emulator plays them. PLAY starts scene 1."),
        (0.0, "Perform", "HOME: the voice's four knobs over its output, the lanes' playheads below, the scenes at the "
                         "top right."),
        (6.0, "EDIT  ·  OSC", "Voice 1, BASS: the triangle core, its note and frequency. SELECT steps through EDIT's "
                               "pages."),
        (12.0, "EDIT  ·  TIMBRE", "Overtone and Multiply, the wavefolder: the sound, scaled to fill."),
        (17.5, "EDIT  ·  OUT", "Balance, Dynamics, level and pan: the voice's sound as it leaves."),
        (23.0, "ENV  ·  SLOPE", "ENV has the voice's envelopes. Slope: its shape, and its level as it moves."),
        (28.5, "ENV  ·  CONTOUR", "ENV again: Contour, the envelope: onset, sustain, decay and response."),
        (34.0, "Scene 2 asked for", "Back on HOME, where white keys 13 to 16 pick the scenes. White key 14: S1>2 "
                                    "flashes, and scene 2 starts when lane 1A ends its round (SWITCH: 1A\u00a0END)."),
        (40.0, "Scene 2", "Every lane from its first step. Nine locks: BASS's and LOCK OCTAVE's Contour now gated by "
                          "LFO 2's square."),
        (47.0, "The SCENE sheet", "HOME and white key 14 held: scene 2's locks and their values."),
        (53.0, "EDIT  ·  OUT", "EDIT is back on OUT, where it was. ALGORITHM steps through the lanes, two detents a "
                               "voice: voice 2, LOCK OCTAVE."),
        (60.0, "SEQ  ·  lane 2A", "LOCK OCTAVE's notes as a piano roll: five steps at /16, a bar a step."),
        (66.5, "Scene 3 asked for", "Back on HOME: white key 15, S2>3."),
        (72.0, "Scene 3", "Lane 1A at /16, a bar a step, in reverse: a round takes 16 seconds. Seven locks: BASS a "
                          "fifth up, LFO 4 slower."),
        (79.0, "LANES", "The eight lanes' rounds and playheads, each its own length and division. Black keys 1 to 8 "
                        "pick the lane: 1A."),
        (85.5, "LANE  ·  TIME", "Lane 1A in scene 3: 8 steps from step 2, a bar a step, in reverse."),
        (91.0, "LANE  ·  PITCH", "Its scale (the global one), root, transpose and octave."),
        (96.0, "LANE  ·  MORE", "Swing, and its offset."),
        (100.5, "LANE  ·  MORE, lane 1B", "Black key 2: lane 1B, in OSC: Slope as a second oscillator, following "
                                          "1A's notes (FOLLOW A)."),
        (106.5, "PATCH", "Voice 1's inputs and cables: LFO 3's sine into 1V/OCT at +0.002, a slight vibrato."),
        (114.0, "Scene 4 asked for", "Back on HOME: white key 16, S3>4, at the end of 1A's third 16-second round."),
        (120.0, "Scene 4", "1B leaves FOLLOW A for its own notes, C5 A#4 G#4 F4, a bar each. Sixteen locks reshape "
                           "BASS, PERC and PLUCK."),
        (127.0, "The SCENE sheet", "HOME and white key 16 held: scene 4's sixteen locks, the most a scene holds."),
        (133.0, "SEQ  ·  lane 1B", "The OSC lane's own melody, one note a bar."),
        (139.0, "CABLES", "Every cable of the project, all four voices."),
        (144.5, "FX  ·  LEVEL", "The mixer: each voice's level and meter, its send and its pan."),
        (150.0, "FX  ·  SEND", "What each voice sends to the delay and the reverb."),
        (154.5, "FX  ·  PAN", "LFO 4 pans LOCK OCTAVE."),
        (159.0, "FX  ·  DELAY", "The send's ping-pong delay: its repeats, left and right."),
        (164.0, "FX  ·  REVERB", "The plate reverb after it: its decay to -60 dB."),
        (169.0, "GLO  ·  LFO", "GLO, and SELECT to its LFO page: the four LFOs, each one's wave, where it is, and its "
                               "rate."),
        (175.0, "GLO  ·  LFO SET", "An LFO's sync, shape and range, and its three waves."),
        (179.5, "PROJECT", "SAVE opens the projects; slots 1 and 2 hold the examples. OCT+ loads SLOPE SYNC as scene "
                           "4's round ends: twice, as the DEMO has unsaved changes."),
        (184.0, "SLOPE SYNC", "Example 1, in slot 1: voice 1's Slope in LOCK, restarted by the oscillator's square and "
                              "heard through BALANCE IN: hard sync."),
        (185.0, "ENV  ·  SLOPE", "In LOCK, FALL is the interval from the oscillator, -24 to +24 semitones: 0 here. "
                                 "SCL held, a key sets it: C3 is 0."),
        (192.0, "Interval +4 and +5", "SCL held and E3, then F3: two bars each, twice."),
        (208.0, "Interval +12", "SCL held and C4: an octave above the oscillator."),
        (216.0, "Interval -24", "FALL turned fast to its end: two octaves below."),
        (220.0, "EDIT  ·  TIMBRE", "EDIT, and SELECT to TIMBRE: Overtone, and Multiply, the wavefolder."),
        (224.0, "TIMBRE  ·  MULTIPLY", "100 %, 66 %, 45 %: a bar, a bar, two bars, twice."),
        (240.0, "TIMBRE  ·  OVERTONE", "0 % and 100 %, half a bar each."),
        (248.0, "ENV  ·  SLOPE  ·  RISE", "Overtone back to 47 %. In LOCK, RISE is the skew: from a ramp (0 %) to a "
                                          "triangle (50 %) over four bars."),
        (256.0, "Interval +24", "FALL turned fast to its other end: two octaves above."),
        (259.5, "Scene 2 asked for", "HOME and white key 14. SLOPE SYNC's SWITCH is BAR: scene 2 starts at the next "
                                     "bar."),
        (264.0, "Scene 2", "Lanes 1A and 1B in eighths instead of sixteenths, lane 4A eight steps."),
        (270.0, "ENV  ·  SLOPE  ·  MODE", "MODE between CAL and LOCK, two bars each. In CAL, FALL detunes in cents "
                                          "instead (-8848 here); in LOCK, +24 again."),
        (291.5, "PROJECT", "OCT+ loads slot 2, the second example: twice, as SLOPE SYNC has unsaved changes."),
        (296.0, "BOILING", "Example 2, at 95 BPM: voices 2 to 4's Slopes in LOCK; voice 4's Random, clocked by its "
                           "square, into its LIN FM."),
    ],
}

# ---- the tall video (as published: kept so it can be made again) ----

# (start, scene, rounds, seconds a round of lane 1A): 10, 10, 2 (16 s), 10 rounds, then scene 1 again (6 rounds)
_T_SCENES = [(0.0, 1, 10, 4.0), (40.0, 2, 10, 4.0), (80.0, 3, 2, 16.0), (112.0, 4, 10, 4.0)]
_T_A = [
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
    # the last scene 1: the LFOs, LANES
    (155.0, "tap", "GLO"),
    (155.3, "tap", "GLO"),
    (155.6, "tap", "GLO"),
    (159.5, "tap", "GLO"),
    (164.0, "tap", "SEQ"),
    (164.4, "tap", "SEQ"),
]
_T_C = [
    (-2.0, "The DEMO", "Four voices, eight lanes, four scenes, as the emulator plays them. PLAY starts scene 1."),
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
    (155.0, "GLO  ·  LFO", "The four LFOs: each one's wave, where it is, and its rate."),
    (159.5, "GLO  ·  LFO SET", "An LFO's sync, shape and range, and its three waves."),
    (164.0, "LANES", "Back to scene 1."),
]
TALL = {                        # under 3 minutes: the last scene 1 6 rounds, the last 3 fading; no CLOCK (the CPU line)
    "LEAD": 2.0, "END": 176.0, "FADE": (164.0, 176.0),
    "SCENES": _T_SCENES + [(152.0, 1, 6, 4.0)],
    "ASKS": [(36.6, 2), (76.6, 3), (108.6, 4), (148.6, 1)],
    "A": _T_A, "C": _T_C,
}


DEMO_LINE = "DEMO  ·  120 BPM  ·  four voices, eight lanes, four scenes"


def variant(v):
    """one video's plan (WIDE or TALL): LEAD, END, FADE, SCENES (each as WIDE's), ASKS, PROJECTS, A (with the asks and
    the checks of every switch and load), C"""
    scenes = [tuple(x) + ("round", None)[len(x) - 4:] for x in v["SCENES"]]
    a = v["A"] + [(t, "key", KEY[s]) for t, s in v["ASKS"]] + [(v["END"] - 1.0, "expect", "playing", "1")]
    proj = -1                                    # (the DEMO: no slot)
    for (t0, s, *_), (t1, s1, _, _, _, slot) in zip(scenes, scenes[1:]):
        if slot is None:
            a += [(t1 - 0.3, "expect", "scene", str(s)), (t1 - 0.3, "expect", "sq", str(s1))]
        else:
            a += [(t1 - 0.3, "expect", "proj", str(proj)), (t1 + 0.3, "expect", "proj", str(slot))]
            proj = slot
        a.append((t1 + 0.3, "expect", "scene", str(s1)))
    return {"LEAD": v["LEAD"], "END": v["END"], "FADE": v["FADE"], "SCENES": scenes, "ASKS": v["ASKS"],
            "PROJECTS": v.get("PROJECTS", [(-v["LEAD"], DEMO_LINE)]), "A": a, "C": sorted(v["C"], key=lambda x: x[0])}
