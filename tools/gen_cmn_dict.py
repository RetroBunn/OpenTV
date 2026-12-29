#!/usr/bin/env python3
"""The Mandarin dictionary, compiled: what the library has built into it.

In: the dictionaries in work/dict (see lang/cmn/research/sources.md for what each is and
its licence).  Out: lang/cmn/data/lexicon.bin, and lexicon.provenance.txt beside it.

The readings and the words are CC-CEDICT's, which is CC BY-SA 4.0, so the file is offered
under that too; OpenTV's MIT licence does not cover it.  See NOTICE.

The format, little-endian:

    8   "OTVCMN02"
    u32 how many characters, how many traditional ones, how many words, bytes of words
    characters   u16 character, u16 syllable, u8 cost, sorted by character
    traditional  u16 traditional, u16 simplified, sorted
    groups       u16 first character, u32 offset of its words; a last one to end the others
    words        u8 length | 0x80 if it has readings of its own, u8 cost,
                 u16 each character after the first, u16 a syllable for each if it has
    u32 how many characters are read by what is beside them; for each of those
        u16 character, u8 how many readings (n), u16 how many neighbours count
        u16 a syllable for each reading, i16 what each after the first is worth
        for each neighbour: u8 where (0 before, 1 after, 2 two before, 3 two after),
            u16 character or 0 for none, i8 what it is worth to each after the first

A syllable is its initial * 512 + its final * 8 + its tone, in the order of INI and FIN
below, which lang/cmn/port/cmn_tab.h is made from too; 0xfffe is the -r suffix and 0xffff
none.  A cost is twelve times minus the log of how often, so that finding the words is
whole-number arithmetic.
"""
import hashlib
import math
import os
import re
import struct
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cmn_proto as P   # noqa: E402
import cmn_text as T    # noqa: E402

INI = ['', 'YU'] + sorted(P.INITIALS)
FIN = sorted(P.FINALS)
OUT = os.path.join(T.ROOT, 'lang', 'cmn', 'data')
SUFFIX, NONE = 0xfffe, 0xffff


def code(p):
    """A syllable as a number."""
    if p is None:
        return NONE
    if p[:-1] == 'r':
        return SUFFIX
    try:
        i, f = P.split(p[:-1])
    except (AssertionError, KeyError):
        return NONE
    return INI.index(i) * 512 + FIN.index(f) * 8 + int(p[-1])


def han(w):
    return all('㐀' <= c <= '鿿' or '豈' <= c <= '﫿' for c in w)


def t2s_map():
    out = {}
    z = zipfile.ZipFile(os.path.join(T.DICT, 'Unihan.zip'))
    for ln in z.read('Unihan_Variants.txt').decode('utf-8').splitlines():
        if ln.startswith('U+') and '\tkSimplifiedVariant\t' in ln:
            c, _k, v = ln.split('\t')
            c, v = chr(int(c[2:], 16)), [chr(int(x[2:], 16)) for x in v.split()]
            if c not in v and ord(c) < 0x10000 and ord(v[0]) < 0x10000 and han(c) and han(v[0]):
                out[c] = v[0]
    # 著 is the traditional 着 in its light reading, which is what is commonest.
    out['著'] = '着'
    # 幺, the one of telephone numbers, has two simplified forms there, and the first is 么.
    out.pop('幺', None)
    return out


def contexts():
    """lang/cmn/data/context.txt, which tools/cmn_context.py learns: how a character alone
    is read by its neighbours."""
    p = os.path.join(OUT, 'context.txt')
    rows = []
    for ln in open(p, encoding='utf-8') if os.path.exists(p) else ():
        if ln.startswith('#'):
            continue
        z = ln.split()
        if ln[0] != ' ':
            rows.append((ord(z[0]), z[1].split(','), [int(x) for x in z[2].split(',')], []))
        else:
            c = z[0][1:]
            rows[-1][3].append((int(z[0][0]), 0 if c == '#' else ord(c), [int(x) for x in z[1].split(',')]))
    out = struct.pack('<I', len(rows))
    for c, reads, bias, w in rows:
        n = len(reads)
        out += struct.pack('<HBH', c, n, len(w)) + struct.pack('<%dH' % n, *[code(x) for x in reads])
        out += struct.pack('<%dh' % (n - 1), *bias)
        for k, x, v in w:
            out += struct.pack('<BH', k, x) + struct.pack('<%db' % (n - 1), *v)
    return out


def build():
    lx = T.Lexicon()
    q = lambda w: max(0, min(255, int(math.floor(12 * lx.cost(w) + 0.5))))
    t2s = t2s_map()

    chars = {}
    for c in set(lx.char) | set(lx.alone) | set(T.ALONE) | {w for w in lx.words if len(w) == 1}:
        if len(c) == 1 and ord(c) < 0x10000 and han(c):
            k = code(lx.single(c))
            if k != NONE:
                chars[c] = (k, q(c))

    words = {}
    trad = {}
    for ln in open(os.path.join(T.DICT, 'cedict.txt'), encoding='utf-8'):
        m = re.match(r'(\S+) (\S+) \[', ln)
        if not m:
            continue
        t, s = m.group(1), m.group(2)
        if 2 <= len(s) <= 15 and han(s) and s in lx.words:
            words[s] = lx.words[s]
        # A traditional word that its characters do not turn into the simplified one is a
        # word of its own, as they leave it.
        if 2 <= len(t) <= 15 and han(t) and t in lx.words:
            u = ''.join(t2s.get(c, c) for c in t)
            if u != s and u not in trad:
                trad[u] = (lx.words[t], q(s))
    ent = {}
    for w, p in words.items():
        ent[w] = (p, q(w))
    for w, (p, c) in trad.items():
        ent.setdefault(w, (p, c))

    groups, body = [], bytearray()
    own = 0
    last = None
    for w in sorted(ent):
        p, c = ent[w]
        if w[0] != last:
            groups.append((ord(w[0]), len(body)))
            last = w[0]
        ks = [code(x) for x in p]
        if NONE in ks:
            continue
        same = all(x in chars and chars[x][0] == k for x, k in zip(w, ks))
        own += not same
        body += struct.pack('<BB', len(w) | (0 if same else 0x80), c)
        body += struct.pack('<%dH' % (len(w) - 1), *map(ord, w[1:]))
        if not same:
            body += struct.pack('<%dH' % len(w), *ks)
    groups.append((0xffff, len(body)))

    ctx = contexts()
    out = b'OTVCMN02' + struct.pack('<4I', len(chars), len(t2s), len(groups), len(body))
    for c in sorted(chars):
        out += struct.pack('<HHB', ord(c), *chars[c])
    for c in sorted(t2s):
        out += struct.pack('<HH', ord(c), ord(t2s[c]))
    for c, o in groups:
        out += struct.pack('<HI', c, o)
    out += bytes(body) + ctx
    return out, len(chars), len(t2s), len(ent), own


def sha(name):
    return hashlib.sha256(open(os.path.join(T.DICT, name), 'rb').read()).hexdigest()


if __name__ == '__main__':
    data, nc, nt, nw, own = build()
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, 'lexicon.bin'), 'wb') as f:
        f.write(data)
    date = [ln for ln in open(os.path.join(T.DICT, 'cedict.txt'), encoding='utf-8') if ln.startswith('#! date')][0].split('=')[1].strip()
    with open(os.path.join(OUT, 'lexicon.provenance.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('''Compiled by tools/gen_cmn_dict.py.

This file, lexicon.bin, is adapted from CC-CEDICT, published by MDBG,
https://www.mdbg.net/chinese/dictionary?page=cc-cedict, of %s, and like it is licensed under
the Creative Commons Attribution-ShareAlike 4.0 International License,
https://creativecommons.org/licenses/by-sa/4.0/.  What was changed: the definitions are left
out, one reading is kept of a word, readings are numbers, and it is put together with what
is below.  CEDICT is copyright (C) 1997, 1998 Paul Andrew Denisowski.

Also in it:
  Unihan, (C) 2026 Unicode, Inc.: readings of single characters and simplified forms.
      https://www.unicode.org/terms_of_use.html
  jieba, (C) 2013 Sun Junyi, MIT: how often words occur.
  g2pM, Kakao Brain, Apache 2.0: counts over its labelled sentences, for the commonest
      reading of a character and of a word that have more than one, and with AISHELL-3
      for how a character alone is read by what is beside it (context.txt).
  AISHELL-3, Beijing Shell Shell Technology Co., Apache 2.0: the transcripts of its
      sentences, for the same.  https://www.openslr.org/93/

characters   %d
traditional  %d
words        %d, of which %d have readings other than their characters'
bytes        %d

sha256 of the inputs:
  cedict.txt              %s
  Unihan_Readings.txt     %s
  jieba.txt               %s
  alone.txt               %s
  words.txt               %s
  context.txt             %s
''' % (date, nc, nt, nw, own, len(data), sha('cedict.txt'), sha('Unihan_Readings.txt'), sha('jieba.txt'), sha('alone.txt'), sha('words.txt'),
       hashlib.sha256(open(os.path.join(OUT, 'context.txt'), 'rb').read().replace(b'\r\n', b'\n')).hexdigest()))
    print(nc, 'characters', nt, 'traditional', nw, 'words', own, 'with readings of their own;', len(data), 'bytes')
