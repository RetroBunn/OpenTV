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


# How long sounds are in a sentence, and where the pitch goes, measured: speech.txt, which
# says on whom.  A length is the sum of what each of these adds to its logarithm:
#
#   an initial: its own; its kind after a vowel, n or ng; its kind before o, i, u, v, y;
#       how many syllables are left in the phrase; its place in the word, from the front and
#       from the back, and whether it is the phrase's last; the same for its tone; the tone
#       after and the tone before
#   a final: its own; the kind of its initial, and the kind of the next, by how the final
#       ends; whether it is the phrase's first, and how many are left; and the rest as above
#
# and the pitch, at seven points of the final, is the sum of what its tone is after the one
# before, before the one after, and so near the end; of how far along the phrase it is; of its
# place in the word; and of whether its initial has voice.
KINDS = {k: i for i, l in enumerate(('y w', 'b d g', 'p t k', 'zh z j', 'ch c q', 'f s sh x h', 'm n', 'l r')) for k in l.split()}
MEASURED = os.path.join(ROOT, 'lang', 'cmn', 'data', 'speech.txt')
POINTS = 7
SHAPES = {'initial.before': (8, 3), 'initial.medial': (8, 5), 'initial.word': (3, 3, 2), 'initial.tone': (5, 2),
          'final.initial': (8, 3), 'final.after': (9, 3), 'final.place': (2, 4), 'final.word': (3, 3, 2),
          'final.tone': (5, 2), 'pitch.before': (5, 6, POINTS), 'pitch.after': (5, 6, POINTS),
          'pitch.end': (5, 4, POINTS), 'pitch.start': (16, POINTS), 'pitch.word': (3, 3, POINTS),
          'pitch.voiced': (2, 5, POINTS)}


def measured():
    out = {}
    for ln in open(MEASURED, encoding='utf-8'):
        if not ln.startswith('#'):
            k, *v = ln.split()
            v = [int(x) for x in v]
            for n in reversed(SHAPES.get(k, (0,))[1:]):
                v = [v[i:i + n] for i in range(0, len(v), n)]
            out[k] = v
    return out


M = measured()


def kind_of(ini):
    return KINDS.get(ini.rstrip('1'), 0)


def voiced(ini):
    return ini.rstrip('1') in ('', 'YU', 'y', 'w', 'm', 'n', 'l', 'r')


def coda_of(fin, er=False):
    return 0 if er else 2 if fin.endswith('ng') else 1 if fin.endswith('n') or fin == 'm' else 0


def medial_of(fin):
    """What an initial goes into: o for whatever is open, then i, u, v, and y for the high
    vowels that are the whole of a final."""
    return 4 if fin in ('i', 'in', 'ing', 'v', 'vn') else 'iuv'.find(fin[0]) + 1 if len(fin) > 1 else 0


def lengths(s, before, after, k, left):
    """An initial and a final in centiseconds.  `before` and `after` are the syllables beside
    it in the phrase or None, `k` is how many are before it and `left` after."""
    ki, last = kind_of(s.ini), left == 0
    ta, tb = after.tone if after else 5, before.tone if before else 5
    a, b = min(s.at, 2), min(s.of - 1 - s.at, 2)
    place = min(left, 3)
    i = M['initial.mean'][0] + M['initial.base'][INI_IX[s.ini]] + M['initial.before'][ki][coda_of(before.fin, before.er) if before else 0] + \
        M['initial.medial'][ki][medial_of(s.fin)] + M['initial.place'][place] + M['initial.word'][a][b][last] + \
        M['initial.tone'][s.tone][last] + M['initial.next'][ta] + M['initial.last'][tb]
    c = coda_of(s.fin, s.er)
    f = M['final.mean'][0] + M['final.base'][FIN_IX[s.fin]] + (M['final.er'][0] if s.er else 0) + \
        M['final.initial'][ki][c] + M['final.after'][kind_of(after.ini) if after else 8][c] + \
        M['final.place'][k == 0][place] + M['final.word'][a][b][last] + M['final.tone'][s.tone][last] + \
        M['final.next'][ta] + M['final.last'][tb]
    return 100 * math.exp(i / 1000.0) if ki else 0.0, 100 * math.exp(f / 1000.0)


def spread(parts, n):
    """An initial's elements over n frames.  The bursts stay as they are (p. 210); the
    closure and what follows the burst give way together."""
    keep = sum(d for _n, d, _l in parts if d <= 2)
    give = sum(d for _n, d, _l in parts if d > 2)
    out, at, done = [], 0, 0
    for name, d, l in parts:
        if d <= 2:
            out.append((name, d, l))
            continue
        at += d
        to = (2 * at * max(n - keep, 0) + give) // (2 * give)
        out.append((name, max(1, to - done), l))
        done = to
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




def spoken():
    """Finals in running speech: spoken.txt, which says what is in it and from where."""
    out = {}
    for ln in open(os.path.join(ROOT, 'lang', 'cmn', 'data', 'spoken.txt'), encoding='utf-8'):
        if not ln.startswith('#'):
            k, *v = ln.split()
            out[k] = [(v[i], float(v[i + 1]), int(v[i + 2]), None if v[i + 3] == '-' else
                       tuple(int(x) for x in v[i + 3].split('/'))) for i in range(0, len(v), 4)]
    return out


SPOKEN = spoken()
INI_IX = {n: i for i, n in enumerate(['', 'YU'] + sorted(INITIALS))}
FIN_IX = {n: i for i, n in enumerate(sorted(FINALS))}

# The citation register and length, 5.4.1, p. 247, in his logarithmic units of 16 to the
# octave and in centiseconds.  (His program of 1989 has 28, 20 and 28.)
CIT_L, CIT_R, CIT_D = 27.0, 23.0, 28.0


def hertz(x):
    # (5.4.1-3) with the "+0.5" outside: as printed x = 27 is 138 Hz and not his 84.
    return 25.0 * 2 ** ((x + 1) / 16)


def contour(tone, d, r, l):
    """(5.4.1-2) and (5.4.1-3), pp. 244 and 246: values by the frame, the length that has
    voice in it, and the whole length.  A light one is half as long, in the middle (5.4.3)."""
    A, B, Cc, D, E, T = {
        0: (0, 0.50 * r + l, 0, d / 2, d / 2, 0),
        1: (0, 0.81 * r + l, 0, 1.10 * d, d, 0),
        2: (-1.13 * r, 1.50 * r + l, 1 / (3.20 * d), 1.29 * d, 1.14 * d, 5 * d / 28),
        3: (-2.90 * r, 2.90 * r + l, 1 / (5.00 * d), 1.70 * d, 1.62 * d, 25 * d / 28),
        4: (0.50 * r, 0.50 * r + l, 1 / (0.70 * d), d, 0.85 * d, d / 7),
    }[tone]
    return (lambda t: A * math.cos(Cc * math.pi * (min(t, E) - T)) + B), E, D


# The middle of the voice in the thesis's units, which is where the pitch of a sentence by his
# formulas was.
MIDDLE = 38.0


def melody(s, before, after, k, left, end):
    """The pitch at seven points of a final, in his units.  `end` is the mark after the
    phrase, or '?' only if the pitch asks."""
    ta, tb = after.tone if after else 5, before.tone if before else 5
    a, b = min(s.at, 2), min(s.of - 1 - s.at, 2)
    g = min(left, 2) if left else (0 if end != ',' else 3)
    q = M['pitch.question'][min(left, 5)] if end == '?' else 0
    return [MIDDLE + (M['pitch.mean'][i] + M['pitch.before'][s.tone][tb][i] + M['pitch.after'][s.tone][ta][i] +
                      M['pitch.end'][s.tone][g][i] + M['pitch.start'][min(k, 15)][i] + M['pitch.word'][a][b][i] +
                      M['pitch.voiced'][voiced(s.ini)][s.tone][i] + q) / 75.0 for i in range(POINTS)]


def asks(flat):
    """Whether a question has its pitch raised.  Measured, one that ends in ma has, and one
    with a question word, or a verb and its negative, or ba at the end, has not."""
    v = [(s.ini.rstrip('1'), s.fin, s.tone) for s in flat]
    if v[-1][1:] == ('a', 0) and v[-1][0] in ('m', 'b'):
        return v[-1][0] == 'm'
    for i, (a, b, t) in enumerate(v):
        n = v[i + 1] if i + 1 < len(v) else ('', '', 5)
        if a == 'sh' and (b == 'ei' or b == 'en' and n == ('m', 'e', 0)) or (a, b, t) == ('z', 'en', 3):
            return False        # who, what, how
        if flat[i].at == 0 and ((a, b) == ('n', 'a') and (t == 3 or t == 2 and n == ('l', 'i', 3)) or
                                (a, b) == ('j', 'i') and (t == 3 or t == 2 and n == ('d', 'ian', 3))):
            return False        # which, where; how many, what time
        if (a, b, t) == ('d', 'uo', 1) and n[:2] in (('sh', 'ao'), ('j', 'iou'), ('d', 'a'), ('ch', 'ang'), ('g', 'ao'), ('YU', 'van')):
            return False        # how much, how long, how big, how far
        if i and i + 1 < len(v) and (a, b) in (('b', 'u'), ('m', 'ei')) and v[i - 1][:2] == n[:2]:
            return False        # is it or is it not
    return True


def along(p, u):
    """The pitch at a part of the final: the points are at 5, 20 and so on to 95 in 100."""
    x = (u - 0.05) / 0.15
    if x <= 0:
        return p[0]
    if x >= POINTS - 1:
        return p[-1]
    i = int(x)
    return p[i] + (p[i + 1] - p[i]) * (x - i)


FORMANTS = ('F1', 'F2', 'F3')


class Syl:
    def __init__(self, ini, fin, tone):
        self.ini, self.fin, self.tone, self.P, self.k, self.n = ini, fin, tone, 1, 0, 1
        self.er = False
        self.at, self.of = 0, 1         # its place in its word, and how many are in it
        self.bare = False               # a consonant with no final, in a word of Latin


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
    """Sandhi in words (5.5.2), and where each is in its word and in the phrase."""
    for w in words:
        w = [s for s in w if not s.bare]
        t = [s.tone for s in w]
        if len(w) in (2, 3) and t[-2:] == [3, 3]:
            w[-2].tone = 2
            if len(w) == 3 and t[0] == 3:
                w[0].tone = 2
        elif len(w) == 4 and t == [3, 3, 3, 3]:
            w[0].tone = w[2].tone = 2
        for i, s in enumerate(w):
            s.at, s.of = i, len(w)
    flat = [s for w in words for s in w if not s.bare]
    loose, k = [[] for _ in range(len(flat) + 1)], 0
    for s in (s for w in words for s in w):
        if s.bare:
            loose[k].append(s.ini)
        else:
            k += 1
    for k, s in enumerate(flat):
        s.k, s.n = k, len(flat)
    return flat, loose


class Seg:
    def __init__(self, name, dur, lou=0, at=None):
        self.e, self.n, self.lou = EL[name], dur, lou
        self.f0 = None
        self.fin = None
        self.at = at            # its formants, if they are not the element's

    def tgt(self, row):
        if self.at and row in FORMANTS:
            return self.at[FORMANTS.index(row)]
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
        flat, loose = prosody(words)
        if not flat:
            continue
        # A syllable with a consonant beside it is not alone.
        alone = len(flat) == 1 and not loose[0] and not loose[1]
        mark = '.' if end == '?' and not asks(flat) else end
        at, done = 0.0, 0       # where the phrase has come to in its lengths and in frames
        for s in flat + [None]:
            # A consonant by itself is as long as its kind is, wherever it is.
            for c in loose[s.k if s else -1]:
                at += 100 * math.exp((M['initial.mean'][0] + M['initial.base'][INI_IX[c]]) / 1000) * tempo
                n = max(sum(min(d, 3) for _n, d, _l in INITIALS[c]), rnd(at) - done)
                segs += [Seg({'C2': 'S', 'C5': 'SH'}.get(q, q), d, l) for q, d, l in spread(INITIALS[c], n)]
                done += n
            if s is None:
                break
            ini = INITIALS.get(s.ini, [])
            fin = [(*q, None) for q in (er_coloured(s.fin) if s.er else FINALS[s.fin])]
            if not alone and not s.er and s.fin in SPOKEN:
                fin = SPOKEN[s.fin]
            glide = s.ini in ('', 'YU', 'y', 'w')
            if alone:
                # A syllable alone is as it was measured, alone: 5.4.1 and 5.4.2.
                d = CIT_D * tempo
                f, E, D = contour(s.tone, d, CIT_R * tempo, CIT_L * (1 + 0.9 * (1 - tempo)))
                nf = max(4, rnd(D))
                pitch = lambda t: f(t * D)
                front = 4 if s.ini in ('', 'YU') else 7
                gap = rnd(D - E)
            else:
                before = flat[s.k - 1] if s.k else None
                after = flat[s.k + 1] if s.k + 1 < s.n else None
                li, lf = lengths(s, before, after, s.k, s.n - 1 - s.k)
                p = melody(s, before, after, s.k, s.n - 1 - s.k, mark)
                # What is lost or won by whole frames goes to the next.
                at += li * tempo
                n = max(sum(min(d, 3) for _n, d, _l in ini), rnd(at) - done) if li else 0
                ini = spread(ini, n) if li else ini
                done += n
                at += lf * tempo
                nf = max(5, rnd(at) - done)
                done += nf
                front = max(2, rnd(nf * (0.2 if s.ini in ('y', 'w') else 0.15))) if glide else 0
                whole, shift = nf, front
                nf -= front
                pitch = lambda t: along(p, (shift + t * (whole - shift)) / whole)
                gap = 0
            for name, dur, lou in ini if not glide else ():
                # Wu & Xu 1987: the second half of an aspirated affricate is an /h/ before
                # an open vowel, which is what C2 and C5 are, and before its own high one
                # is its friction made longer.
                if s.fin in ('IP', 'IR'):
                    name = {'C2': 'S', 'C5': 'SH'}.get(name, name)
                segs.append(Seg(name, dur, lou))
            if glide:
                q = Seg(ini[0][0] if ini else fin[0][0], front, -8 if s.ini == 'YU' else 0)
                q.f0 = [pitch(0)] * q.n if alone else [along(p, (j + 0.5) / whole) for j in range(front)]
                q.fin = s
                segs.append(q)
            share, was = 0.0, 0
            for i, (name, part, lou, form) in enumerate(fin):
                share += part
                to_ = nf if i == len(fin) - 1 else rnd(share * nf)
                if to_ <= was:
                    continue
                q = Seg(name, to_ - was, lou, form)
                q.f0 = [pitch((j + 0.5) / nf) for j in range(was, to_)]
                q.fin = s
                segs.append(q)
                was = to_
            if gap > 0:
                segs.append(Seg('QQ', gap))
        # Between sentences as long as Centigram's English is silent, 340 ms.  His program
        # has 0.8 and 1.2 seconds (750-770), which is for a list of syllables, and the prose
        # 80 and 120 milliseconds; what is kept of them is that a comma is two thirds of it.
        # And 30 and 40 more, which a tone of his ended with.
        n = 27 if end in ',;，；' else 40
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
        t, prop, fc, idur, edur = dom.e.t[row]
        fc += (dom.tgt(row) - t) * (1 - prop) if dom.at and row in FORMANTS else 0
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
# Measured beside AISHELL-3's men, as spoken.txt is, each against its speaker's own /sh/, or /s/
# for /c/, and moved until OpenTV's stood to its own as theirs do.  The friction of /ch/ and /c/
# is as strong as that of /sh/ and /s/, and what comes after a burst has a low half.  The breath
# is 6 dB under what that made it, which was more than before, was not clearer, and hissed.  Others
# were tried so, and were not understood better: they are as they were.
NOISE.update({
    'C1': (72, 0, 23, 38, 44, 39, 50),
    'C2': (66, 48, 28, 48, 59, 53, 50),
    'C4': (72, 0, 64, 57, 54, 55, 0),
    'C5': (66, 48, 43, 52, 44, 36, 0),
    'H': (66, 48, 69, 49, 41, 43, 0),
    'H1': (66, 48, 57, 53, 49, 46, 0),
    'P1': (72, 45, 85, 85, 85, 82, 0),
    'P2': (66, 0, 79, 85, 74, 66, 0),
    'T1': (72, 45, 73, 69, 65, 65, 0),
    'T2': (66, 0, 73, 84, 77, 75, 0),
    'T3': (66, 48, 65, 59, 56, 53, 0),
    'Z1': (72, 0, 85, 66, 73, 75, 0),
    'Z2': (72, 0, 64, 58, 52, 55, 0),
})
# The burst of /g/ is where the vowel's second formant is about to be; at 1800 it is a /zh/.
for _r, _f in (('F2', 1300), ('F3', 2300)):
    _t, _p, _fc, _i, _d = EL['G1'].t[_r]
    EL['G1'].t[_r] = (_f, _p, _fc + (_f - _t) * (1 - _p), _i, _d)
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
            step = rnd(now - own + 1e-9)    # a half is as often as not a hair under or over it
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


def library():
    """The library that was built, for the width of this Python."""
    global _dll
    if _dll is None:
        _dll = C.CDLL(os.path.join(ROOT, 'build', 'bin', 'tvtts64.dll' if struct.calcsize('P') == 8 else 'tvtts.dll'))
        _dll.tvtts_create.restype = C.c_void_p
        _dll.tvtts_create.argtypes = [C.c_uint32]
        _dll.tvtts_set_voice.argtypes = [C.c_void_p, C.c_int]
        _dll.tvtts_speak_frames_periods.argtypes = [C.c_void_p, C.c_char_p, C.POINTER(C.c_uint16),
                                                    C.c_uint32, CB, C.c_void_p]
        _dll.tvtts_text_to_phonemes.argtypes = [C.c_void_p, C.c_char_p, C.c_char_p, C.c_uint32]
    return _dll


_heard, _synth = {}, None


def phonemes(word):
    """What the English engine says a word's sounds are: a word of characters' numbers, for
    cmn_ref.analyse."""
    global _synth
    k = ''.join(map(chr, word))
    if k not in _heard:
        _synth = _synth or library().tvtts_create(11025)
        b = C.create_string_buffer(1024)
        n = library().tvtts_text_to_phonemes(_synth, k.encode('latin-1', 'ignore'), b, 1024)
        _heard[k] = b.value.decode('latin-1') if n >= 0 else ''
    return _heard[k]


def speak(fr, hz, voice=0, rate=11025):
    library()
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
