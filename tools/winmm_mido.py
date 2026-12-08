#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Roger Klaveness
"""A mido backend over Windows' winmm (ctypes): SysEx in, every message out. For fm1-base's tools on a Windows Python
that has no python-rtmidi wheel. Input keeps SysEx only; its buffers are polled, by a thread of its own when it is
opened with a callback (fm1_install.py's and fm1_companion.py's links: without it they heard no answer);
mido.set_backend('winmm_mido')."""
import ctypes
import threading
import time
from ctypes import wintypes

from mido import ports
from mido.backends._parser_queue import ParserQueue

winmm = ctypes.WinDLL("winmm")
H = ctypes.c_void_p


class MIDIINCAPSW(ctypes.Structure):
    _fields_ = [("wMid", wintypes.WORD), ("wPid", wintypes.WORD), ("vDriverVersion", wintypes.UINT),
                ("szPname", wintypes.WCHAR * 32), ("dwSupport", wintypes.DWORD)]


class MIDIOUTCAPSW(ctypes.Structure):
    _fields_ = [("wMid", wintypes.WORD), ("wPid", wintypes.WORD), ("vDriverVersion", wintypes.UINT),
                ("szPname", wintypes.WCHAR * 32), ("wTechnology", wintypes.WORD), ("wVoices", wintypes.WORD),
                ("wNotes", wintypes.WORD), ("wChannelMask", wintypes.WORD), ("dwSupport", wintypes.DWORD)]


class MIDIHDR(ctypes.Structure):
    pass


MIDIHDR._fields_ = [("lpData", ctypes.c_void_p), ("dwBufferLength", wintypes.DWORD),
                    ("dwBytesRecorded", wintypes.DWORD), ("dwUser", ctypes.c_size_t), ("dwFlags", wintypes.DWORD),
                    ("lpNext", ctypes.POINTER(MIDIHDR)), ("reserved", ctypes.c_size_t), ("dwOffset", wintypes.DWORD),
                    ("dwReserved", ctypes.c_size_t * 8)]
MHDR_DONE = 1
HSZ = ctypes.sizeof(MIDIHDR)

for f, a in [("midiInGetNumDevs", []), ("midiOutGetNumDevs", []),
             ("midiInGetDevCapsW", [ctypes.c_size_t, ctypes.c_void_p, wintypes.UINT]),
             ("midiOutGetDevCapsW", [ctypes.c_size_t, ctypes.c_void_p, wintypes.UINT]),
             ("midiInOpen", [ctypes.POINTER(H), wintypes.UINT, ctypes.c_size_t, ctypes.c_size_t, wintypes.DWORD]),
             ("midiOutOpen", [ctypes.POINTER(H), wintypes.UINT, ctypes.c_size_t, ctypes.c_size_t, wintypes.DWORD]),
             ("midiInPrepareHeader", [H, ctypes.POINTER(MIDIHDR), wintypes.UINT]),
             ("midiInUnprepareHeader", [H, ctypes.POINTER(MIDIHDR), wintypes.UINT]),
             ("midiInAddBuffer", [H, ctypes.POINTER(MIDIHDR), wintypes.UINT]),
             ("midiInStart", [H]), ("midiInStop", [H]), ("midiInReset", [H]), ("midiInClose", [H]),
             ("midiOutPrepareHeader", [H, ctypes.POINTER(MIDIHDR), wintypes.UINT]),
             ("midiOutUnprepareHeader", [H, ctypes.POINTER(MIDIHDR), wintypes.UINT]),
             ("midiOutLongMsg", [H, ctypes.POINTER(MIDIHDR), wintypes.UINT]),
             ("midiOutShortMsg", [H, wintypes.DWORD]), ("midiOutReset", [H]), ("midiOutClose", [H])]:
    getattr(winmm, f).argtypes = a
    getattr(winmm, f).restype = wintypes.UINT


def _names(n, caps, get):
    out = []
    for i in range(n):
        c = caps()
        out.append(c.szPname if get(i, ctypes.byref(c), ctypes.sizeof(c)) == 0 else f"?{i}")
    seen = {}
    named = []
    for x in out:                                # (two of a name: the later ones numbered)
        seen[x] = seen.get(x, 0) + 1
        named.append(x if seen[x] == 1 else f"{x} {seen[x] - 1}")
    return named


def _ins():
    return _names(winmm.midiInGetNumDevs(), MIDIINCAPSW, winmm.midiInGetDevCapsW)


def _outs():
    return _names(winmm.midiOutGetNumDevs(), MIDIOUTCAPSW, winmm.midiOutGetDevCapsW)


def get_devices(**kwargs):
    return ([{"name": n, "is_input": True, "is_output": False} for n in _ins()] +
            [{"name": n, "is_input": False, "is_output": True} for n in _outs()])


def _index(name, names):
    if name is None and names:
        return 0, names[0]
    if name not in names:
        raise OSError(f"unknown port {name!r}")
    return names.index(name), name


class Input(ports.BaseInput):
    _locking = False

    def _open(self, callback=None, **kwargs):
        i, self.name = _index(self.name, _ins())
        h = H()
        r = winmm.midiInOpen(ctypes.byref(h), i, 0, 0, 0)   # (CALLBACK_NULL: SysEx buffers, polled)
        if r:
            raise OSError(f"midiInOpen {self.name!r}: {r}")
        self._h, self._queue, self._bufs = h, ParserQueue(), []
        for _ in range(16):
            b = ctypes.create_string_buffer(4096)
            hd = MIDIHDR()
            hd.lpData = ctypes.cast(b, ctypes.c_void_p)
            hd.dwBufferLength = 4096
            winmm.midiInPrepareHeader(h, ctypes.byref(hd), HSZ)
            winmm.midiInAddBuffer(h, ctypes.byref(hd), HSZ)
            self._bufs.append((b, hd))
        winmm.midiInStart(h)
        self._device_type = "winmm"
        self._cb_stop, self._cb_thread = False, None
        if callback:
            self._cb_thread = threading.Thread(target=self._cb_loop, args=(callback,), daemon=True)
            self._cb_thread.start()

    def _cb_loop(self, callback):                # (the only reader while a callback is set)
        while not self._cb_stop:
            m = self.receive(block=False)
            if m is None:
                time.sleep(0.001)
            else:
                callback(m)

    def _pump(self):
        while self._bufs and self._bufs[0][1].dwFlags & MHDR_DONE:
            b, hd = self._bufs.pop(0)
            if hd.dwBytesRecorded:
                self._queue.put_bytes(b.raw[:hd.dwBytesRecorded])
            hd.dwBytesRecorded = 0
            hd.dwFlags &= ~MHDR_DONE
            winmm.midiInAddBuffer(self._h, ctypes.byref(hd), HSZ)
            self._bufs.append((b, hd))

    def receive(self, block=True):
        while True:
            self._pump()
            m = self._queue.poll()
            if m is not None or not block:
                return m
            time.sleep(0.002)

    def poll(self):
        return self.receive(block=False)

    def _close(self):
        self._cb_stop = True
        if self._cb_thread and self._cb_thread is not threading.current_thread():
            self._cb_thread.join(1.0)
        winmm.midiInStop(self._h)
        winmm.midiInReset(self._h)
        for _, hd in self._bufs:
            winmm.midiInUnprepareHeader(self._h, ctypes.byref(hd), HSZ)
        winmm.midiInClose(self._h)


class Output(ports.BaseOutput):
    _locking = False

    def _open(self, **kwargs):
        i, self.name = _index(self.name, _outs())
        h = H()
        r = winmm.midiOutOpen(ctypes.byref(h), i, 0, 0, 0)
        if r:
            raise OSError(f"midiOutOpen {self.name!r}: {r}")
        self._h = h
        self._device_type = "winmm"

    def send(self, msg):
        d = bytes(msg.bytes())
        if d[0] == 0xF0:
            b = ctypes.create_string_buffer(d, len(d))
            hd = MIDIHDR()
            hd.lpData = ctypes.cast(b, ctypes.c_void_p)
            hd.dwBufferLength = len(d)
            winmm.midiOutPrepareHeader(self._h, ctypes.byref(hd), HSZ)
            winmm.midiOutLongMsg(self._h, ctypes.byref(hd), HSZ)
            t = time.time()
            while not hd.dwFlags & MHDR_DONE and time.time() - t < 2.0:
                time.sleep(0.001)
            while winmm.midiOutUnprepareHeader(self._h, ctypes.byref(hd), HSZ) and time.time() - t < 3.0:
                time.sleep(0.001)
        else:
            w = 0
            for k, x in enumerate(d[:3]):
                w |= x << (8 * k)
            winmm.midiOutShortMsg(self._h, w)

    def _close(self):
        winmm.midiOutReset(self._h)
        winmm.midiOutClose(self._h)
