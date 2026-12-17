#!/usr/bin/env python3
"""How much each voice's noise is turned down in Mandarin: zh_quieter, in tvtts_cmn.c.

The noise levels of cmn_calibrate.py are for Peter, and were listened to in Peter.  The
engine gives each voice its own formants and its own amount of noise, and Mandarin's noise,
which is in other places than English's, comes out louder in some of the others than the
same speaker's English does.  So this says sentences in both languages in every voice, at
its own pitch, and measures noise against vowels: A-weighted, the loudest half of each,
which 10 ms are noise being known from the frames.

    cut = how much louder than the same speaker's English it is, but no more than it is
          louder than Peter's is than Peter's English, and nothing if it is not

A breath after a stop has no counterpart in English that is as strong, and is held to
Peter's margin alone.  The tracks are in decibels, but each formant of noise has a ceiling
and some voices are over it, where turning a track down does nothing at first; so it is not
the difference that goes in the table but the least cut that makes it, looked for.

    python tools/cmn_voices.py            the table
    python tools/cmn_voices.py after      the same, measured with the table on

Needs numpy, and the library built for the width of the Python.
"""
import ctypes as C
import os
import re
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cmn_proto as P   # noqa: E402
import cmn_ref as R     # noqa: E402

ENGLISH = ['She sees seven cheap shoes.', 'The sea is so shallow in summer.', 'Such a short speech.',
           'He said such a wish was foolish.', 'The church is across the street.', 'Put six fish sticks in a dish.',
           'Change the cash at the station.', 'A tall cat took a piece of cheese.']
MANDARIN = ['今天天气很好，我们一起去公园吧。', '这是四十七号，请坐，谢谢。', '小西写信给校长。', '他在超市买了菜和茶。',
            '七只山羊吃草。', '妈妈说四是四，十是十。', '春天的花很香。', '出租车司机很客气。']
NAMES = ('Peter Sidney Eddie Douglas Biff Amos Melvin Alex Wanda Julia Frank '
         'Kit Harry Johnny Rita Timmy Wendy').split()
KINDS = ('s', 'sh', 'x', 'asp')
CLASS = {}
for _k, _v in (('s', 'S Z4 Z5 C1'), ('sh', 'SH Z1 Z2 C4'), ('x', 'X J1 J2 Q1 Q2'),
               ('asp', 'C2 C5 H H1 P2 T2 T3 K2 K4')):
    CLASS.update({e: _k for e in _v.split()})
FS, FR, W = 11025, 110, 220

DLL = C.CDLL(os.path.join(P.ROOT, 'build', 'bin', 'tvtts64.dll' if struct.calcsize('P') == 8 else 'tvtts.dll'))


class Frame(C.Structure):
    _fields_ = [('type', C.c_int32), ('frame', C.c_uint32), ('tracks', C.POINTER(C.c_uint8)),
                ('phoneme', C.c_uint32), ('stress', C.c_uint32)]


FRAME = C.CFUNCTYPE(C.c_int, C.POINTER(Frame), C.c_void_p)
DLL.tvtts_create.restype = C.c_void_p
DLL.tvtts_create.argtypes = [C.c_uint32]
DLL.tvtts_destroy.argtypes = [C.c_void_p]
DLL.tvtts_set_voice.argtypes = [C.c_void_p, C.c_int]
DLL.tvtts_set_pitch.argtypes = [C.c_void_p, C.c_int]
DLL.tvtts_voice_pitch.argtypes = [C.c_int]
DLL.tvtts_phonemes_to_frames.argtypes = [C.c_void_p, C.c_char_p, FRAME, C.c_void_p]
DLL.tvtts_text_to_phonemes.argtypes = [C.c_void_p, C.c_char_p, C.c_char_p, C.c_uint32]
DLL.tvtts_speak_frames.argtypes = [C.c_void_p, C.c_char_p, C.c_uint32, P.CB, C.c_void_p]


def weights():
    f2 = np.maximum(np.fft.rfftfreq(W, 1 / FS), 1) ** 2
    a = 20 * np.log10(12194 ** 2 * f2 ** 2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) *
                                             (f2 + 12194 ** 2)) + 1e-12)
    return 10 ** (a / 10)


AW = weights()


def energies(pcm, n):
    x = np.frombuffer(pcm, np.int16).astype(float)
    out = []
    for i in range(n):
        a = x[max(0, (i + 12) * FR - 55):(i + 12) * FR + 165]
        a = np.pad(a, (0, W - len(a))) if len(a) < W else a
        out.append((np.abs(np.fft.rfft(a * np.hanning(W))) ** 2 * AW).sum())
    return out


def english(v):
    noise, vowel = {k: [] for k in KINDS}, []
    for text in ENGLISH:
        s = DLL.tvtts_create(FS)
        DLL.tvtts_set_voice(s, v)
        DLL.tvtts_set_pitch(s, DLL.tvtts_voice_pitch(v))
        ph = C.create_string_buffer(400)
        DLL.tvtts_text_to_phonemes(s, text.encode(), ph, 400)
        fr, at = [], {}

        @FRAME
        def cb(e, _u):
            e = e.contents
            if e.type == 3:
                fr.append(bytes(e.tracks[i] for i in range(22)))
            elif e.type == 4:
                at[e.frame] = chr(e.phoneme)
            return 0
        assert DLL.tvtts_phonemes_to_frames(s, ph.value, cb, None) == 0
        pcm = []

        @P.CB
        def snd(e, _u):
            e = e.contents
            if e.type == 0:
                pcm.append(C.string_at(e.samples, e.count * 2))
            return 0
        assert DLL.tvtts_speak_frames(s, b''.join(f[:21] + bytes([P.track21(v)]) for f in fr), len(fr), snd, None) == 0
        DLL.tvtts_destroy(s)
        name = ''
        for i, e in enumerate(energies(b''.join(pcm), len(fr))):
            f, name = fr[i], at.get(i, name)
            if f[0] >= 40 and not f[1]:
                vowel.append(e)
            elif not f[0] and f[1] and name in 'sSC':
                noise['s' if name == 's' else 'sh'].append(e)
            elif not f[0] and f[2] and not f[1]:
                noise['asp'].append(e)
    noise['x'] = noise['sh']
    return noise, vowel


def mandarin(v, cut):
    noise, vowel = {k: [] for k in KINDS}, []
    for text in MANDARIN:
        ph = R.phrases(R.analyse(text))
        names = [q.e.name for q, _p in P.tracks(P.assemble(ph, 1.0))]
        fr, hz = P.frames(ph, DLL.tvtts_voice_pitch(v) * .77 / 85)
        for n, f in zip(names, fr):
            c = cut.get((v, CLASS.get(n)), 0)
            f[1], f[2] = max(0, f[1] - c), max(0, f[2] - c)
        pcm = P.speak(fr, [max(h, 50) if h else h for h in hz], v)
        for i, e in enumerate(energies(pcm, len(fr))):
            n, f = names[i] if i < len(names) else '', fr[i]
            if f[0] >= 40:
                vowel.append(e)
            elif n in CLASS and (f[1] or f[2]):
                noise[CLASS[n]].append(e)
    return noise, vowel


def top(a):
    return 10 * np.log10(np.mean(np.sort(a)[len(a) // 2:]) + 1e-9)


def level(noise, vowel):
    return {k: top(noise[k]) - top(vowel) for k in KINDS}


MOST = 24


def needed(v, kind, want):
    """The least that has to come off a kind of noise for it to be no louder than `want`."""
    for c in range(1, MOST + 1):
        if level(*mandarin(v, {(v, kind): c}))[kind] <= want + 0.3:
            return c
    return MOST


def table():
    """What the C has now."""
    src = open(os.path.join(P.ROOT, 'lang', 'cmn', 'port', 'tvtts_cmn.c'), encoding='utf-8').read()
    m = re.search(r'zh_quieter\[\]\[4\] = \{(.*?)\n\};', src, re.S)
    return {(v, k): int(x) for v, row in enumerate(re.findall(r'\{\s*([\d, ]+)\}', m.group(1)))
            for k, x in zip(KINDS, row.split(','))}


def main():
    after = 'after' in sys.argv
    cut = table() if after else {}
    every = range(len(NAMES))
    e = [level(*english(v)) for v in every]
    m = [level(*mandarin(v, cut)) for v in every]
    over = [{k: m[v][k] - e[v][k] for k in KINDS} for v in every]
    print('louder than the same speaker in English, dB, and beside Peter\'s margin')
    for v, n in enumerate(NAMES):
        print('%-8s' % n, '  '.join('%s %+5.1f (%+5.1f)' % (k, over[v][k], over[v][k] - over[0][k]) for k in KINDS))
    if after:
        return
    print('\n    /*             s sh  x  breath */')
    for v, n in enumerate(NAMES):
        row = []
        for k in KINDS:
            beside = over[v][k] - over[0][k]
            drop = max(0.0, beside if k == 'asp' else min(over[v][k], beside)) if v else 0.0
            row.append(needed(v, k, m[v][k] - drop) if drop > 0.5 else 0)
        print('    /* %-8s */ { %s },' % (n, ', '.join(map(str, row))))


if __name__ == '__main__':
    main()
