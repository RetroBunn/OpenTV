#!/usr/bin/env python3
"""Mandarin's front end in Python: Shi (1990) by rule, through TruVoice's synthesizer.

The reference that lang/cmn/port/cmn_front.c is held to, byte for byte, by
tests/cmn_check.py; tools/cmn_ref.py is cmn_text.c's and cmn_num.c's.

Pinyin in, a WAV out.  The elements, how they make up syllables, the transitions, the
tones and the intonation are Bo Shi's thesis, and each is marked with its page.  What is
in the second half, how his twelve parameters become the engine's twenty-two tracks, is
OpenTV's: frequencies and the levels of voiced sounds are his, and bandwidths, noise
levels and the nasal zero are Centigram's own, out of the English engine's frames.

Usage: python tools/cmn_proto.py "ni3hao3. " out.wav [--pitch 0.77] [--tempo 1]
"""
import argparse
import ctypes as C
import math
import os
import re
import struct
import sys
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TABLES = os.path.join(ROOT, 'lang', 'cmn', 'data', 'elements.txt')
ROWS = ('ALF', 'F1', 'F2', 'A2', 'F3', 'A3', 'AHF', 'V')

# ---------------------------------------------------------------------------------------
# Shi's half
# ---------------------------------------------------------------------------------------


class Element:
    def __init__(self, name, rank, rows):
        self.name, self.rank = name, rank
        self.t = {k: r for k, r in zip(ROWS, rows)}      # target, prop, fc, id, ed


def load():
    el = {}
    for ln in open(TABLES, encoding='utf-8'):
        if ln.startswith('#') or not ln.strip():
            continue
        head, *rows = [x.strip() for x in ln.split(';')]
        name, rank = head.split()
        el[name] = Element(name, int(rank), [[float(x) for x in r.split()] for r in rows])
    return el


EL = load()

# Table 4.2.3-1, pp. 107-108: element, share of the final, loudness in steps of 2 dB.
FINALS = {}
for _ln in '''
a    A 4/5 0  A 1/5 -5
o    O3 3/5 0  O3 2/5 -5
e    E2 1 0
er   E6 3/5 0  E7 2/5 0
i    I 1 0
u    U9 1 0
v    V 2/3 0  V1 1/3 0
IP   IP 1 0
IR   IR 2/3 0  IR 1/3 -5
ai   A 5/8 0  I1 2/8 0  I2 1/8 0
ei   E3 1/2 0  I 1/2 0
ao   A4 2/3 0  O1 1/3 0
ou   O6 1/2 0  U2 1/2 0
ua   U5 2/5 0  A 3/5 -2
uo   U3 1/2 0  O7 1/2 0
ve   V3 2/5 0  E1 3/5 0
ia   I 1/4 0  A 3/4 0
ie   I9 2/3 0  E1 1/3 0
iao  I 2/8 0  A4 3/8 0  O1 3/8 0
iou  I3 2/5 0  U1 3/5 0
uai  U6 1/9 0  A 2/9 0  I1 4/9 0  I2 2/9 0
uei  U8 1/5 0  I5 3/5 0  I6 1/5 0
ui   U8 2/6 0  I5 3/6 0  I6 1/6 0
an   A2 11/16 0  N2 5/16 0
ang  A 3/5 0  NG 2/5 0
en   E4 1/2 0  N2 1/2 0
eng  E5 1/2 0  NG 1/2 0
in   I4 3/6 0  N2 2/6 0  N2 1/6 -5
ing  I7 4/8 0  Ng 3/8 0  Ng 1/8 -2
ong  O2 1/4 0  O4 1/4 0  NG 2/4 0
ian  I 3/10 0  A6 4/10 0  N1 3/10 0
iang I 1/5 0  A 2/5 0  NG 2/5 0
uan  U7 2/10 0  A9 5/10 0  N2 3/10 0
uang U7 1/6 0  A 3/6 0  NG 2/6 0
uen  U9 2/4 0  N4 1/4 0  N5 1/4 -2
ueng U7 1/6 0  E5 2/6 0  NG 3/6 0
van  V2 2/7 0  A9 3/7 0  N 2/7 0
vn   V3 3/5 0  N6 1/5 0  N5 1/5 0
iong V1 1/5 0  O5 2/5 0  Ng 2/5 0
'''.strip().splitlines():
    # /uan/ is printed as 2/10, 5/10, 2/10, which is nine tenths; the last is made three.
    _f = _ln.split()
    FINALS[_f[0]] = [(_f[i], eval(_f[i + 1]), int(_f[i + 2])) for i in range(1, len(_f), 3)]
# Not in the thesis's table.  /ng/ as a syllable is in his program, and the others are made
# of what is in it.
FINALS['ng'] = [('NG', 1, 0)]
FINALS['m'] = [('M', 1, 0)]
FINALS['n'] = [('N2', 1, 0)]
FINALS['io'] = [('I', 0.25, 0), ('O3', 0.75, 0)]


def er_coloured(fin):
    """A final with the -r suffix.  The thesis says what it is (p. 64) and has no values.
    Here the end of his /er/ takes the place of an ending that it drives out, and is added
    to what has none.  Provisional."""
    parts = [x for x in FINALS[fin]]
    while len(parts) > 1 and (parts[-1][0] in ('N', 'N1', 'N2', 'N4', 'N5', 'N6', 'I2') or parts[-1][0] == 'I1'):
        parts.pop()
    if len(parts) == 1 and parts[0][0] in ('I', 'I4', 'V', 'IP', 'IR', 'V3'):
        parts.append(('E6', 0.3, 0))
    tot = sum(x[1] for x in parts)
    return [(n, s / tot * 0.65, l) for n, s, l in parts] + [('E7', 0.35, 0)]


for _k, _v in FINALS.items():
    assert abs(sum(x[1] for x in _v) - 1) < 1e-9, _k

# Table 4.2.3-2, p. 110: element, centiseconds, loudness.  "1" is the second variant.
INITIALS = {}
for _ln in '''
b   B0 11 0  B1 1 0
d   D0 10 0  D1 1 0
g   G0 10 0  G1 2 0
g1  G0 10 0  G2 2 0
p   P0 9 0  P1 1 0  P2 8 0
t   T0 8 0  T1 1 0  T2 9 0
t1  T0 8 0  T1 1 0  T3 9 0
k   K0 8 0  K1 4 0  K2 5 0
k1  K0 8 0  K3 4 0  K4 5 0
f   F 13 0
s   S 4 -5  S 14 0
sh  SH 4 -5  SH 11 0
x   X 4 -3  X 15 0
h   H 12 0
h1  H1 12 0
r   R 10 0
z   Z3 8 0  Z4 8 0
z1  Z3 8 0  Z5 6 0
zh  Z0 8 0  Z1 4 0
zh1 Z0 8 0  Z2 5 0
j   J0 6 0  J1 2 0  J2 6 0
c   C0 8 0  C1 3 0  C2 13 0
ch  C3 8 0  C4 5 0  C5 9 0
q   Q0 8 0  Q1 1 0  Q2 15 0
m   M 10 0
m1  M1 10 0
n   N 10 0
n1  N0 10 0
l   L 9 0
l1  L1 9 0
y   Y 7 0
w   W 7 0
'''.strip().splitlines():
    _f = _ln.split()
    INITIALS[_f[0]] = [(_f[i], int(_f[i + 1]), int(_f[i + 2])) for i in range(1, len(_f), 3)]


# Table 5.2.2-1, p. 212: the initials in milliseconds in running speech, Feng's, which is
# six speakers saying words of two syllables in a sentence, closures included.  The table
# above is of syllables said alone, as the thesis says itself (p. 214), and is a third
# longer: right for a syllable alone and not for a word.
RUNNING = dict(l=71, r=74, n=80, m=87, d=89, b=100, g=101, zh=107, f=110, h=112, z=117, j=120, s=123, sh=123,
               x=134, t=134, p=136, k=143, ch=146, c=146, q=148)
# How much shorter those are, all together: 2401 ms against Table 5.2.2-3's 3155.  It is the
# one number for going from syllables alone to speech, and a final's length, which the
# thesis gives only alone, is made shorter by it too.  Svantesson's finals, in a sentence
# and quoted on p. 216, come to the same: 211 ms for a first tone, which is this at the
# prominence of the end of a word.
SHORTER = 2401 / 3155.0


def running(ini):
    """An initial's elements at their length in running speech.  The bursts stay as they
    are (p. 210); the closure and what follows the burst give way together."""
    parts = INITIALS[ini]
    key = ini.rstrip('1')
    if not parts:
        return parts
    if key not in RUNNING:
        return [(n, max(1, rnd(d * SHORTER)), l) for n, d, l in parts]
    keep = sum(d for _n, d, _l in parts if d <= 2)
    give = sum(d for _n, d, _l in parts if d > 2)
    total = rnd(RUNNING[key] / 10)
    out, at, done = [], 0.0, 0
    for n, d, l in parts:
        if d <= 2:
            out.append((n, d, l))
            continue
        at += d * (total - keep) / give
        out.append((n, max(1, rnd(at) - done), l))
        done = rnd(at)
    return out


def split(syl):
    """A Pinyin syllable as an initial and a final: the rules of 6.4 and 6.5."""
    s = syl.lower().replace('ü', 'v').replace('u:', 'v')
    if s in ('m', 'n', 'ng', 'hm', 'hng'):
        return '', {'hm': 'm', 'hng': 'ng'}.get(s, s)
    if s == 'yo':
        return 'y', 'io'
    if s[0] in 'aoe':
        return '', s
    if s[0] == 'y' and s[1] == 'u':
        rest = s[2:]
        return 'YU', {'': 'v', 'e': 've', 'an': 'van', 'n': 'vn'}[rest]
    if s[0] in 'yw':
        med = 'i' if s[0] == 'y' else 'u'
        ini, fin = s[0], s[1:] if s[1] == med else med + s[1:]
    else:
        n = 2 if len(s) > 1 and s[1] == 'h' else 1
        ini, fin = s[:n], s[n:]
    fin = {'iu': 'iou', 'un': 'uen'}.get(fin, fin)
    if ini in ('l', 'n') and fin == 'ue':
        fin = 've'
    if fin == 'i' and ini in ('zh', 'ch', 'sh', 'r'):
        fin = 'IR'
    elif fin == 'i' and ini in ('z', 'c', 's'):
        fin = 'IP'
    if fin[0] == 'u' and ini in ('j', 'q', 'x'):
        fin = {'u': 'v', 'ue': 've', 'uan': 'van', 'uen': 'vn'}[fin]
    if (fin[0] == 'u' or fin == 'ong') and ini in ('g', 'h', 'k', 'n', 't', 'z', 'zh'):
        ini += '1'
    elif ini == 'l' and fin[0] in 'iuv':
        ini = 'l1'
    elif ini == 'm' and fin[0] == 'i':
        ini = 'm1'
    assert ini in INITIALS, (syl, ini)
    assert fin in FINALS, (syl, fin)
    return ini, fin


# The citation register and length, 5.4.1, p. 247, in his logarithmic units of 16 to the
# octave and in centiseconds.  (His program of 1989 has 28, 20 and 28.)
CIT_L, CIT_R, CIT_D = 27.0, 23.0, 28.0


def hertz(x):
    # (5.4.1-3) with the "+0.5" outside: as printed x = 27 is 138 Hz and not his 84.
    return 25.0 * 2 ** ((x + 1) / 16)


def contour(tone, d, r, l):
    """(5.4.1-2) and (5.4.1-3), pp. 244 and 246: values by the frame, the length that has
    voice in it, and the whole length."""
    A, B, Cc, D, E, T = {
        1: (0, 0.81 * r + l, 0, 1.10 * d, d, 0),
        2: (-1.13 * r, 1.50 * r + l, 1 / (3.20 * d), 1.29 * d, 1.14 * d, 5 * d / 28),
        3: (-2.90 * r, 2.90 * r + l, 1 / (5.00 * d), 1.70 * d, 1.62 * d, 25 * d / 28),
        4: (0.50 * r, 0.50 * r + l, 1 / (0.70 * d), d, 0.85 * d, d / 7),
    }[tone]
    return (lambda t: A * math.cos(Cc * math.pi * (min(t, E) - T)) + B), E, D


def half_third(d, r, l):
    """The third tone before any but another third: the fall and not the rise.  The thesis
    has only the whole of it.  Xu (1997), eight men of Beijing in sentences: it falls to
    three quarters of the vowel and stays down (fig. 3), and is the shortest of the four,
    111 ms to the fourth's 115 (table V).  The curve is the thesis's as far as its lowest."""
    f, _E, _D = contour(3, d, r, l)
    T = 25 * d / 28
    D = d * 111 / 115
    return (lambda t: f(min(t, T))), 0.9 * D, D


class Syl:
    def __init__(self, ini, fin, tone):
        self.ini, self.fin, self.tone, self.P, self.k, self.n = ini, fin, tone, 1, 0, 1
        self.er = False


def parse(text):
    """Pinyin with tone numbers into phrases of words of syllables.  A space ends a word,
    and punctuation a phrase."""
    phrases, words, word = [], [], []
    for m in re.finditer(r"([a-zA-ZüÜ:]+)([0-5])|([,;.?!，。？！；])|(\s+)", text):
        if m.group(1):
            t = int(m.group(2)) % 5
            if m.group(1) == 'r':
                if word:
                    word[-1].er = True
                continue
            if m.group(1) == 'xx':
                continue
            try:
                word.append(Syl(*split(m.group(1)), t))
            except (AssertionError, KeyError):
                pass            # a dialect's syllable, or no syllable at all
            continue
        if word:
            words.append(word)
            word = []
        if m.group(3) and words:
            phrases.append((words, m.group(3)))
            words = []
    if word:
        words.append(word)
    if words:
        phrases.append((words, '.'))
    return phrases


def prosody(words):
    """Sandhi (5.5.2) and prominence (5.5.1) in words, and where each is in the phrase."""
    for w in words:
        t = [s.tone for s in w]
        if len(w) in (2, 3) and t[-2:] == [3, 3]:
            w[-2].tone = 2
            if len(w) == 3 and t[0] == 3:
                w[0].tone = 2
        elif len(w) == 4 and t == [3, 3, 3, 3]:
            w[0].tone = w[2].tone = 2
        P = {1: [2], 2: [4, 2], 3: [3, 5, 2]}.get(len(w))
        if P is None:
            P = [3] + [5] * (len(w) - 2) + [2]
        for s, p in zip(w, P):
            s.P = p
    flat = [s for w in words for s in w]
    flat[-1].P = 1
    for k, s in enumerate(flat):
        s.k, s.n = k, len(flat)
    return flat


class Seg:
    def __init__(self, name, dur, lou=0):
        self.e, self.n, self.lou = EL[name], dur, lou
        self.f0 = None
        self.fin = None

    def tgt(self, row):
        v = self.e.t[row][0]
        if row in ('A2', 'A3', 'AHF'):
            v += 2 * self.lou
        elif row == 'ALF':
            v += self.lou
        return v


def rnd(x):
    return int(math.floor(x + 0.5))


def assemble(text, tempo):
    """Segments, each with the pitch at its frames (his units) or None to be filled in."""
    segs = [Seg('Q', 2)]
    phr = parse(text) if isinstance(text, str) else text
    for pi, (words, end) in enumerate(phr):
        flat = prosody(words)
        prev_end = None
        ptone = 1               # for a light syllable with none before it
        for s in flat:
            ini = INITIALS.get(s.ini, [])
            # (5.6.3-1) to (5.6.3-3), p. 275
            # Alone, a syllable is as it was measured, alone.  In anything longer it is not.
            # The prose lengthens the last by a quarter (p. 275) and his program does not.
            alone = s.n == 1
            d = CIT_D * (1 if alone else SHORTER) * tempo * (1.0 - 0.1 * (s.P - 1))
            r = CIT_R * tempo * (1 - 0.15 * (s.P - 1) - 0.2 * s.k / s.n)
            l = CIT_L * (1 + 0.9 * (1 - tempo) + 0.08 * (s.P - 1) - 0.1 * s.k / s.n)
            if s.tone == 3 and s is not flat[-1]:
                f, E, D = half_third(d, r, l)
                ptone = 3
            elif s.tone:
                f, E, D = contour(s.tone, d, r, l)
                ptone = s.tone
            else:
                # 5.4.2, p. 251
                to = (ptone % 4 + 1) * 0.25 * r + l
                frm = prev_end if prev_end is not None else to
                D = d / 2
                f, E = (lambda t, a=frm, b=to, D=D: a + (b - a) * min(t / D, 1)), D
            prev_end = f(D)
            nf = max(4, rnd(D))
            for name, dur, lou in (ini if alone or not ini else running(s.ini)):
                # Wu & Xu 1987: the second half of an aspirated affricate is an /h/ before
                # an open vowel, which is what C2 and C5 are, and before its own high one
                # is its friction made longer.
                if s.fin in ('IP', 'IR'):
                    name = {'C2': 'S', 'C5': 'SH'}.get(name, name)
                q = Seg(name, dur, lou)
                q.start = f(0)
                segs.append(q)
            fin = er_coloured(s.fin) if s.er else FINALS[s.fin]
            if s.ini in ('', 'YU'):
                q = Seg(fin[0][0], 4 if alone else 3, -8 if s.ini == 'YU' else 0)
                q.f0 = [f(0)] * q.n
                segs.append(q)
            at = 0.0
            done = 0
            for i, (name, share, lou) in enumerate(fin):
                at += share
                to_ = nf if i == len(fin) - 1 else rnd(at * nf)
                if to_ <= done:
                    continue
                q = Seg(name, to_ - done, lou)
                q.f0 = [f((j + 0.5) * D / nf) for j in range(done, to_)]
                q.fin = s
                segs.append(q)
                done = to_
            gap = rnd(D - E)
            if gap > 0:
                segs.append(Seg('QQ', gap))
        # Between sentences as long as Centigram's English is silent, 340 ms.  His program
        # has 0.8 and 1.2 seconds (750-770), which is for a list of syllables, and the prose
        # 80 and 120 milliseconds; what is kept of them is that a comma is two thirds of it.
        n = 24 if end in ',;，；' else 36
        if pi == len(phr) - 1:
            n = 8               # nothing comes after it
        segs.append(Seg('QQ', n // 2))
        segs.append(Seg('Q', n - n // 2))
    return segs


def pitches(segs):
    """One pitch a frame: a consonant's goes from the end of one final to the start of the
    next (5.7, p. 282)."""
    out = []
    for q in segs:
        out += q.f0 if q.f0 is not None else [None] * q.n
    known = [i for i, v in enumerate(out) if v is not None]
    for i in range(len(out)):
        if out[i] is None:
            a = max((k for k in known if k < i), default=None)
            b = min((k for k in known if k > i), default=None)
            if a is None or b is None:
                out[i] = out[b if a is None else a]
            else:
                out[i] = out[a] + (out[b] - out[a]) * (i - a) / (b - a)
    return out


def tracks(segs):
    """SYNCON's transitions, 3.3, pp. 85-87: for each frame, the ten parameters."""
    def join(a, b, row):
        """Boundary value, and how long it takes to get to it in a and from it in b."""
        ra, rb = a.e.rank, b.e.rank
        if ra == rb and ra > 31:
            return None
        dom, sub = (a, b) if ra >= rb else (b, a)
        _t, prop, fc, idur, edur = dom.e.t[row]
        bv = sub.tgt(row) * prop + fc
        return (bv, idur, edur) if dom is a else (bv, edur, idur)

    out = []
    for i, q in enumerate(segs):
        L = {r: join(segs[i - 1], q, r) if i else None for r in ROWS}
        R = {r: join(q, segs[i + 1], r) if i + 1 < len(segs) else None for r in ROWS}
        for j in range(q.n):
            t = j + 0.5
            fr = {}
            for row in ROWS:
                tg = q.tgt(row)
                a = b = tg
                if L[row] is not None and L[row][2] > 0:
                    a = L[row][0] + (tg - L[row][0]) * min(1.0, t / L[row][2])
                if R[row] is not None and R[row][1] > 0:
                    b = R[row][0] + (tg - R[row][0]) * min(1.0, (q.n - t) / R[row][1])
                w = 1 - t / q.n
                fr[row] = w * a + (1 - w) * b
            out.append((q, fr))
    return out


# ---------------------------------------------------------------------------------------
# The engine's half
# ---------------------------------------------------------------------------------------
# Tracks: 0 voicing, 1 frication, 2 aspiration, 3-6 the levels of F2 to F5 in frication
# and 8 the unfiltered one; 9-12 F1 to F4; 13-15 bandwidths; 16 nasal zero; 17 pitch.

# What ALF is worth as track 0.  It is the level below the first formant, and there a
# cascade passes the source as it is; 48 is a vowel's, and Centigram's are 54 to 60.
AV = 10

NASAL = {'M', 'M1', 'N', 'N0', 'N1', 'N2', 'N4', 'N5', 'N6', 'Ng', 'NG'}

# What each element that is noise sets: tracks 1, 2, 3, 4, 5, 6 and 8.  Solved for by
# tools/cmn_calibrate.py, so that the power round each formant stands to a vowel's as
# Shi's levels say.  The engine cannot give /sh/ all that he asks for at 1800 Hz, and
# Centigram's own has no more; and the aspiration of a burst is Centigram's.
NOISE = {
    'S':  (72, 0, 32, 58, 73, 73, 50),
    'Z4': (72, 0, 32, 58, 73, 73, 50),
    'C1': (72, 0, 0, 33, 24, 24, 50),
    'C2': (72, 54, 35, 53, 45, 45, 50),
    'SH': (72, 0, 60, 85, 72, 72, 0),
    'Z1': (72, 0, 75, 69, 76, 76, 0),
    'Z2': (72, 0, 60, 59, 62, 62, 0),
    'C4': (72, 0, 41, 30, 31, 31, 0),
    'C5': (72, 54, 0, 52, 35, 35, 0),
    'X':  (72, 0, 54, 52, 61, 61, 0),
    'J1': (72, 0, 12, 28, 35, 35, 0),
    'J2': (72, 0, 0, 49, 49, 49, 0),
    'Q1': (72, 0, 30, 27, 37, 37, 0),
    'Q2': (72, 0, 45, 51, 53, 53, 0),
    'F':  (72, 0, 0, 0, 0, 0, 57),
    'H':  (72, 54, 63, 55, 31, 31, 0),
    'H1': (72, 54, 48, 53, 52, 52, 0),
    'P1': (72, 45, 85, 85, 84, 84, 0),
    'P2': (72, 0, 68, 85, 60, 60, 0),
    'T1': (72, 45, 73, 74, 73, 73, 0),
    'T2': (72, 0, 66, 77, 75, 75, 0),
    'T3': (72, 54, 48, 60, 54, 54, 0),
    'K1': (72, 45, 85, 44, 52, 52, 0),
    'K2': (72, 54, 54, 0, 42, 42, 0),
    'K3': (72, 40, 57, 0, 0, 0, 0),
    'K4': (72, 54, 47, 42, 38, 38, 0),
    'B1': (72, 40, 44, 49, 41, 41, 0),
    'D1': (72, 0, 64, 62, 65, 65, 0),
    'G1': (72, 0, 84, 5, 12, 12, 0),
    'G2': (72, 0, 33, 55, 45, 45, 0),
}
NOISE['Z5'] = NOISE['Z4']
# /sh/ by hand: solved, all of it that the engine can give is above 3 kHz and it is an
# /s/.  This keeps the low edge, at the level of Centigram's own /sh/.
NOISE['SH'] = (72, 0, 64, 85, 68, 62, 0)
S_LIKE = {'S', 'Z4', 'Z5', 'C1'}
SH_LIKE = {'SH', 'Z1', 'Z2', 'C4', 'X', 'J1', 'J2', 'Q1', 'Q2'}


def clamp(v, lo, hi):
    return lo if v < lo else hi if v > hi else v


def bandwidths(kind, f1, f2, f3):
    """Centigram's, by what kind of sound it is and where its formants are."""
    if kind == 'nasal':
        return 160, 150, 200
    if kind == 's':
        return 200, 140, 220
    if kind == 'sh':
        return (200, 110, 270) if f2 < 1800 else (320, 260, 132)
    if kind == 'retro':
        return 200, 110, 120
    if kind == 'asp':
        return 260, 150, 260
    if kind == 'shut':
        return 162, 108, 150
    b1 = 46 if f1 < 300 else 46 + (f1 - 300) * 0.16
    b2 = 80 if f2 < 1400 else 80 + (f2 - 1400) * 0.03
    b3 = clamp(90 + (f3 - 2000) * 0.11, 70, 210)
    return min(b1, 130), b2, b3


def frames(text, pitch=0.77, tempo=1.0):
    segs = assemble(text, tempo)
    f0 = pitches(segs)
    rows = []
    for i, (q, p) in enumerate(tracks(segs)):
        name = q.e.name
        f = [0] * 22
        f[3:7] = [60, 60, 60, 60]
        f[7] = 60
        kind, nz = 'vowel', 14
        voiced = p['V'] >= 32
        if name in NASAL:
            kind, nz = 'nasal', 64
        if name in NOISE:
            f[1], f[2], f[3], f[4], f[5], f[6], f[8] = NOISE[name]
            f[7] = f[6]
            rows3 = ('A2', 'A3', 'AHF')
            now = 10 * math.log10(sum(10 ** (p[k] / 10) for k in rows3))
            own = 10 * math.log10(sum(10 ** (q.e.t[k][0] / 10) for k in rows3))
            step = rnd(now - own)
            f[1] = clamp(f[1] + step, 0, 80) if f[1] + step > 30 else 0
            f[2] = clamp(f[2] + step, 0, 60) if f[2] else 0
            kind = 's' if name in S_LIKE or name == 'F' else 'sh' if name in SH_LIKE else 'asp'
            if name == 'SH':
                kind = 'retro'
            voiced = False
        elif not voiced or p['ALF'] < 8:
            kind, voiced = 'shut', False
        if voiced:
            f[0] = clamp(rnd(p['ALF'] + AV), 0, 63)
        f[9] = clamp(rnd(p['F1'] / 4), 0, 255)
        f[10] = clamp(rnd((p['F2'] - 500) / 8), 0, 255)
        f[11] = clamp(rnd(p['F3'] / 16), 0, 255)
        f[12] = clamp(max(219, f[11] + 20), 0, 255)
        b = bandwidths(kind, p['F1'], p['F2'], p['F3'])
        hz = hertz(f0[i]) * pitch
        f[17] = clamp(rnd(hz / 2), 25, 255) if voiced else 0
        f[18], f[19] = 17, 8
        rows.append([f, list(b), nz, hz])
    # Bandwidths and the nasal zero do not jump: three frames, as Centigram's do.
    n = len(rows)
    for i in range(n):
        f = rows[i][0]
        w = [rows[j] for j in (i - 1, i, i + 1) if 0 <= j < n]
        for k in range(3):
            f[13 + k] = clamp(rnd(sum(x[1][k] for x in w) / len(w) / 2), 22, 204)
        f[16] = rows[i][2] if rows[i][2] == 64 else rnd(sum(x[2] for x in w) / len(w))
    rows += [[[0] * 9 + rows[-1][0][9:17] + [0, 17, 8, 0, 0], None, 14, 0.0] for _ in range(8)]
    return [r[0] for r in rows], [r[3] for r in rows]


# ---------------------------------------------------------------------------------------
class Ev(C.Structure):
    _fields_ = [('type', C.c_int32), ('count', C.c_uint32), ('samples', C.POINTER(C.c_int16)),
                ('mark', C.c_uint32), ('sample_pos', C.c_uint32)]


CB = C.CFUNCTYPE(C.c_int, C.POINTER(Ev), C.c_void_p)
_dll = None


def track21(voice):
    """How track 21 has a voice: TV_V_TRACK, in src/tv_common.h."""
    return voice << 4 if voice < 15 else 0xf0 | (voice - 15)


def speak(fr, hz, voice=0, rate=11025):
    global _dll
    if _dll is None:
        _dll = C.CDLL(os.path.join(ROOT, 'build', 'bin', 'tvtts64.dll' if struct.calcsize('P') == 8 else 'tvtts.dll'))
        _dll.tvtts_create.restype = C.c_void_p
        _dll.tvtts_create.argtypes = [C.c_uint32]
        _dll.tvtts_set_voice.argtypes = [C.c_void_p, C.c_int]
        _dll.tvtts_speak_frames_periods.argtypes = [C.c_void_p, C.c_char_p, C.POINTER(C.c_uint16),
                                                    C.c_uint32, CB, C.c_void_p]
    s = _dll.tvtts_create(rate)
    _dll.tvtts_set_voice(s, voice)
    out = []

    @CB
    def cb(e, _u):
        e = e.contents
        if e.type == 0:
            out.append(C.string_at(e.samples, e.count * 2))
        return 0
    buf = b''.join(bytes([x if k != 21 else x | track21(voice) for k, x in enumerate(f)]) for f in fr)
    per = (C.c_uint16 * len(fr))(*[rnd(rate / h * 256) if f[0] and h > 45 else 0 for f, h in zip(fr, hz)])
    r = _dll.tvtts_speak_frames_periods(s, buf, per, len(fr), cb, None)
    assert r == 0, r
    return b''.join(out)


def say(text, path, pitch=0.77, tempo=1.0, voice=0):
    fr, hz = frames(text, pitch, tempo)
    pcm = speak(fr, hz, voice)
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(11025)
        w.writeframes(pcm)
    return fr, pcm


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('text')
    ap.add_argument('out')
    ap.add_argument('--pitch', type=float, default=0.77)
    ap.add_argument('--tempo', type=float, default=1.0)
    ap.add_argument('--voice', type=int, default=0)
    a = ap.parse_args()
    fr, pcm = say(a.text, a.out, a.pitch, a.tempo, a.voice)
    x = memoryview(pcm).cast('h')
    print(len(fr), 'frames', '%.2f s' % (len(x) / 11025), 'peak', max(abs(v) for v in x))
