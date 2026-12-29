#!/usr/bin/env python3
"""Mandarin's text analysis, as it ships: the reference lang/cmn/port/cmn_text.c is held to.

Reads lang/cmn/data/lexicon.bin and nothing else.  Text in, a list out: a word is a list of
syllables as numbers (see gen_cmn_dict.py), and punctuation is a character.
"""
import bisect
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cmn_proto as P   # noqa: E402

ROOT = P.ROOT
BIN = os.path.join(ROOT, 'lang', 'cmn', 'data', 'lexicon.bin')
INI = ['', 'YU'] + sorted(P.INITIALS)
FIN = sorted(P.FINALS)
SUFFIX, NONE = 0xfffe, 0xffff
BARE = 63               # in the place of a final: the initial is said without one
UNKNOWN = 223           # the cost of a character alone that nobody has counted
MAXLEN = 15


def code(p):
    i, f = P.split(p[:-1])
    return INI.index(i) * 512 + FIN.index(f) * 8 + int(p[-1])


def tone(k):
    return -1 if k >= SUFFIX else k & 7


def set_tone(k, t):
    return k & ~7 | t


class Lex:
    def __init__(self, path=BIN):
        d = open(path, 'rb').read()
        assert d[:8] == b'OTVCMN02'
        nc, nt, ng, nb = struct.unpack_from('<4I', d, 8)
        at = 24
        self.chars = {}
        for i in range(nc):
            c, k, q = struct.unpack_from('<HHB', d, at + 5 * i)
            self.chars[c] = (k, q)
        at += 5 * nc
        self.t2s = dict(struct.unpack_from('<HH', d, at + 4 * i) for i in range(nt))
        at += 4 * nt
        g = [struct.unpack_from('<HI', d, at + 6 * i) for i in range(ng)]
        at += 6 * ng
        body = d[at:at + nb]
        # Every word, by its first character, in the file's order.
        self.words = {}
        for (c, o), (_c, e) in zip(g, g[1:]):
            lst = []
            while o < e:
                b, q = body[o], body[o + 1]
                n = b & 0x7f
                rest = struct.unpack_from('<%dH' % (n - 1), body, o + 2)
                o += 2 * n
                ks = None
                if b & 0x80:
                    ks = struct.unpack_from('<%dH' % n, body, o)
                    o += 2 * n
                lst.append((n, q, rest, ks))
            self.words[c] = lst
        # What tools/cmn_context.py learned: readings, what each after the first is worth,
        # and what each neighbour is to them.
        at += nb
        self.context = {}
        n, at = struct.unpack_from('<I', d, at)[0], at + 4
        for _ in range(n):
            c, m, k = struct.unpack_from('<HBH', d, at)
            reads = struct.unpack_from('<%dH' % m, d, at + 5)
            bias = struct.unpack_from('<%dh' % (m - 1), d, at + 5 + 2 * m)
            at += 5 + 2 * m + 2 * (m - 1)
            w = {}
            for _i in range(k):
                q, x = struct.unpack_from('<BH', d, at)
                w[q, x] = struct.unpack_from('<%db' % (m - 1), d, at + 3)
                at += 2 + m
            self.context[c] = (reads, bias, w)

    def single(self, c):
        if c >= PUA:
            return (c - PUA, 0)
        return self.chars.get(c, (NONE, UNKNOWN))

    def segment(self, s):
        """The cheapest way to make a run of characters of words.  Of two as cheap, the one
        whose last word is the longer."""
        # Syllables said outright are a word.
        if s and s[0] >= PUA:
            return [(s, [c - PUA for c in s])]
        n = len(s)
        best = [1 << 30] * (n + 1)
        back = [0] * (n + 1)
        wrd = [None] * (n + 1)
        best[0] = 0
        for i in range(n):
            q = self.single(s[i])[1]
            if best[i] + q < best[i + 1]:
                best[i + 1], back[i + 1], wrd[i + 1] = best[i] + q, i, None
            for m, q, rest, ks in self.words.get(s[i], ()):
                if i + m <= n and tuple(s[i + 1:i + m]) == rest:
                    if best[i] + q < best[i + m]:
                        best[i + m], back[i + m], wrd[i + m] = best[i] + q, i, (ks,)
        out = []
        while n:
            i = back[n]
            w = s[i:n]
            ks = wrd[n][0] if wrd[n] else None
            out.append((w, list(ks) if ks else [self.single(c)[0] for c in w]))
            n = i
        return out[::-1]


O = ord
DIG = [O(c) for c in '零一二三四五六七八九']
YAO, LIANG = O('幺'), O('两')
SHI, BAI, QIAN, WAN, YII, DIAN, LING = map(O, '十百千万亿点零')


def W(t):
    return [O(c) for c in t]


def digits(ds, yao=False):
    return [YAO if yao and d == 1 else DIG[d] for d in ds]


def number(ds, lead=True):
    """A whole number, as the characters it is said with.  Two thousand is 两千."""
    while len(ds) > 1 and ds[0] == 0:
        ds = ds[1:]
    if len(ds) > 12:
        return digits(ds)
    for cut, unit in ((8, YII), (4, WAN)):
        if len(ds) > cut:
            top, rest = ds[:-cut], ds[-cut:]
            out = ([LIANG] if top == [2] and lead else number(top, lead)) + [unit]
            if any(rest):
                out += ([LING] if rest[0] == 0 else []) + number(rest, False)
            return out
    out, zero = [], False
    for i, d in enumerate(ds):
        k = len(ds) - 1 - i
        if d == 0:
            zero = True
            continue
        if zero and out:
            out.append(LING)
        zero = False
        if d == 2 and k >= 2 and not out and lead:
            out.append(LIANG)
        elif not (d == 1 and k == 1 and len(ds) == 2):
            out.append(DIG[d])
        out += [[], [SHI], [BAI], [QIAN]][k]
    return out or [LING]


def is_han(c):
    return 0x3400 <= c <= 0x9fff or 0xf900 <= c <= 0xfaff or c >= PUA


PUA = 0xf0000           # a syllable said outright: this and its number


def is_digit(c):
    return 48 <= c <= 57


def is_letter(c):
    return 65 <= c <= 90 or 97 <= c <= 122 or 0xc0 <= c <= 0x24f


# What is not a digit and stands for one, as what would be written in its place.
SUBST = {0x2212: '-', 0x2013: '-', 0x301c: '~', 0xff5e: '~', 0x3000: ' ', 0x2103: '°C', 0x2109: '°F', 0xbd: '1/2',
         0xbc: '1/4', 0xbe: '3/4', 0x2153: '1/3', 0x2154: '2/3', 0xffe5: '¥', 0xffe1: '£', 0xa0: ' ', 0x2009: ' ', 0x202f: ' '}
for _i in range(20):
    SUBST[0x2460 + _i] = ' %d ' % (_i + 1)
for _i in range(12):
    SUBST[0x2160 + _i] = SUBST[0x2170 + _i] = ' %d ' % (_i + 1)


def plain(s):
    """Fullwidth forms as the ASCII they are of, and numbers that are one character."""
    out = []
    for c in s:
        if c in SUBST:
            out += [O(x) for x in SUBST[c]]
        elif 0xff01 <= c <= 0xff5d and c != 0xff0c and c != 0xff0e:
            out.append(c - 0xfee0)
        else:
            out.append(c)
    return out


MONEY = {O('$'): W('美元'), O('¥'): W('元'), O('€'): W('欧元'), O('£'): W('英镑')}
OPS = {O('+'): W('加'), O('*'): W('乘'), O('×'): W('乘'), O('÷'): W('除以'), O('='): W('等于'), O('<'): W('小于'), O('>'): W('大于')}
UNITS = {'km': '公里', 'm': '米', 'cm': '厘米', 'mm': '毫米', 'kg': '公斤', 'g': '克', 'mg': '毫克', 't': '吨', 'ml': '毫升',
         'mL': '毫升', 'L': '升', 'h': '小时', 'min': '分钟', 's': '秒', 'ms': '毫秒', 'Hz': '赫兹', 'kHz': '千赫兹',
         'MHz': '兆赫兹', 'GHz': '吉赫兹', 'W': '瓦', 'kW': '千瓦', 'kWh': '千瓦时', 'V': '伏'}
UNITS = {tuple(map(O, k)): W(v) for k, v in UNITS.items()}
MEASURE = set(W('个位只条张本件块元岁天年周次遍倍人名头匹辆台架座间家种样点分秒小米斤公克升度瓶杯碗盒包双对把支枝根朵片份套项段句首封幅组批步万亿千百'))
NIAN, YUE, RI, SHIF, MIAO, DAO, BI, FU, DI, PM, AM = (W(x) for x in ('年', '月', '日', '分', '秒', '到', '比', '负', '第', '下午', '上午'))
PERCENT, PERMILLE, OF, CELSIUS, FAHRENHEIT, DEGREE, MINUS = (W(x) for x in ('百分之', '千分之', '分之', '摄氏度', '华氏度', '度', '减'))
MAXD = 64               # more digits than this are said one by one


def get(s, i):
    return s[i] if 0 <= i < len(s) else 0


def span(s, i):
    """Where the digits that start at i end."""
    while is_digit(get(s, i)):
        i += 1
    return i


def ds(s, i, j):
    return [c - 48 for c in s[i:j] if is_digit(c)]


def val(d):
    v = 0
    for x in d:
        v = min(v * 10 + x, 10 ** 8)
    return v


def whole(s, i):
    """A whole number from i, with commas by the thousand: where it ends, and if it has any."""
    j = span(s, i)
    k, many = j, False
    if 1 <= j - i <= 3:
        while get(s, k) == 44 and span(s, k + 1) == k + 4:
            k, many = k + 4, True
    return (k, True) if many else (j, False)


def letters(s, i):
    while is_letter(get(s, i)):
        i += 1
    return i


def plain_number(s, i, j, commas):
    """A whole number by itself: which way it is said."""
    d = ds(s, i, j)
    n = len(d)
    if commas:
        return number(d)
    if n == 4 and get(s, j) == NIAN[0]:
        return digits(d)
    if n > 1 and d[0] == 0:
        return digits(d, n >= 3)
    if (n == 11 and d[0] == 1) or n > 12 or (n >= 7 and any(d[-3:])):
        return digits(d, n <= 12)
    if d == [2] and get(s, j) in MEASURE:
        return [LIANG]
    # One o'clock, and not a little: the 一 of cheques, which never changes its tone.
    if d == [1] and get(s, j) == DIAN:
        return [O('壹')]
    return number(d)


def at_number(s, i, out):
    """The number that starts at i, whatever it is of; where it ends."""
    j = span(s, i)
    a = ds(s, i, j)
    c = get(s, j)
    if len(a) > MAXD:
        out += digits(a)
        return j

    # dates
    if len(a) == 4 and c in (45, 47, 46):
        k = span(s, j + 1)
        m = span(s, k + 1)
        if 1 <= k - j - 1 <= 2 and get(s, k) == c and 1 <= m - k - 1 <= 2 and get(s, m) != c:
            mo, d = ds(s, j + 1, k), ds(s, k + 1, m)
            if 1 <= val(mo) <= 12 and 1 <= val(d) <= 31:
                out += digits(a) + NIAN + number(mo) + YUE + number(d) + RI
                return m
    if len(a) <= 2 and c == 47:
        k = span(s, j + 1)
        m = span(s, k + 1)
        if 1 <= k - j - 1 <= 2 and get(s, k) == 47 and m - k - 1 == 4:
            mo, d, y = a, ds(s, j + 1, k), ds(s, k + 1, m)
            if val(mo) > 12:
                mo, d = d, mo
            if 1 <= val(mo) <= 12 and 1 <= val(d) <= 31:
                out += digits(y) + NIAN + number(mo) + YUE + number(d) + RI
                return m
    # times, and scores
    if c == 58 and is_digit(get(s, j + 1)):
        k = span(s, j + 1)
        b = ds(s, j + 1, k)
        if len(a) <= 2 and val(a) <= 24 and len(b) == 2 and val(b) < 60:
            m, sec = k, None
            if get(s, k) == 58 and span(s, k + 1) == k + 3 and val(ds(s, k + 1, k + 3)) < 60:
                sec, m = ds(s, k + 1, k + 3), k + 3
            if get(s, m) != 58:
                q = m + (get(s, m) == 32)
                h = get(s, q) | 32
                if h in (97, 112):
                    r = q + 1 + (get(s, q + 1) == 46)
                    if get(s, r) | 32 == 109 and not is_letter(get(s, r + 1)):
                        out += PM if h == 112 else AM
                        m = r + 1 + (get(s, r + 1) == 46 and get(s, q + 1) == 46)
                out += ([LIANG] if val(a) == 2 else number(a)) + [DIAN]
                if any(b) or sec:
                    out += ([LING] if b[0] == 0 and any(b) else []) + number(b) + SHIF
                if sec:
                    out += ([LING] if sec[0] == 0 and any(sec) else []) + number(sec) + MIAO
                return m
        if len(a) <= 3 and len(b) <= 3 and get(s, k) != 58:
            out += number(a) + BI + number(b)
            return k
    # telephones: groups with lines between
    if c == 45 and is_digit(get(s, j + 1)):
        k, g = j, 1
        while get(s, k) == 45 and is_digit(get(s, k + 1)):
            k, g = span(s, k + 1), g + 1
        first2 = span(s, j + 1) - j - 1
        if g >= 3 or (len(a) >= 3 and first2 >= 4 and (a[0] == 0 or len(a) + first2 >= 7) and not (len(a) == 4 and first2 == 4)):
            out += digits(ds(s, i, k), True)
            return k

    j, commas = whole(s, i)
    if len(ds(s, i, j)) > MAXD:
        e = span(s, i)
        out += digits(ds(s, i, e))
        return e
    k = j
    fr = []
    while get(s, k) == 46 and is_digit(get(s, k + 1)):
        m = span(s, k + 1)
        fr.append(ds(s, k + 1, m))
        k = m
    c = get(s, k)
    if fr:
        say = number(ds(s, i, j))
        for f in fr:
            say = say + [DIAN] + digits(f)
    else:
        say = plain_number(s, i, j, commas)
    if c == 37 or c == 0x2030:
        out += (PERCENT if c == 37 else PERMILLE) + (say if fr else number(ds(s, i, j)))
        return k + 1
    if c == 47 and not fr and not commas and is_digit(get(s, k + 1)):
        m = span(s, k + 1)
        if get(s, m) != 47 and m - k - 1 <= 4 and len(a) <= 4:
            out += number(ds(s, k + 1, m)) + OF + number(a)
            return m
    if c in (45, 126) and is_digit(get(s, k + 1)):
        e, _c = whole(s, k + 1)
        x, y = ds(s, i, j), ds(s, k + 1, e)
        if get(s, e) == 37:
            say = PERCENT + (say if fr else number(x))
        elif not fr and len(a) == 4 and len(y) == 4 and e - k - 1 == 4 and get(s, e) == NIAN[0]:
            say = digits(a)
        out += say
        if len(y) <= MAXD and val(x) <= val(y):
            out += DAO
            return k + 1
        return k
    if c == 0xb0:
        q = get(s, k + 1)
        out += say + (CELSIUS if q == 67 else FAHRENHEIT if q == 70 else DEGREE)
        return k + (2 if q in (67, 70) else 1)
    q = letters(s, k)
    if q > k:
        w = tuple(s[k:q])
        if not fr and tuple(x | 32 for x in w) in ((115, 116), (110, 100), (114, 100), (116, 104)):
            out += DI + number(ds(s, i, j))
            return q
        if w in UNITS and not is_digit(get(s, q)):
            out += say + UNITS[w]
            return q
    elif c == 32:
        q = letters(s, k + 1)
        w = tuple(s[k + 1:q])
        if len(w) >= 2 and w in UNITS and not is_digit(get(s, q)):
            out += say + UNITS[w]
            return q
    out += say
    return k


def normalise(s):
    """Numbers as they are said, whatever they are of, and Pinyin that has its tones."""
    s = plain(s)
    out, i, n = [], 0, len(s)
    while i < n:
        c = s[i]
        if is_digit(c):
            i = at_number(s, i, out)
            continue
        if c in MONEY and is_digit(get(s, i + 1 + (get(s, i + 1) == 32))):
            unit = MONEY[c]
            i = at_number(s, i + 1 + (get(s, i + 1) == 32), out)
            while get(s, i) in (WAN, YII):
                out.append(s[i])
                i += 1
            out += unit
            continue
        # what stands between two numbers, or before one
        p, q = i - 1, i + 1
        while get(s, p) == 32:
            p -= 1
        while get(s, q) == 32:
            q += 1
        before = is_digit(get(s, p)) or get(s, p) in (41, 37)
        if c in OPS and is_digit(get(s, q)) and (before or (c == 43 and q == i + 1)):
            out += OPS[c]
            i += 1
            continue
        if c == 45 and is_digit(get(s, q)):
            if before and p < i - 1 and q > i + 1:
                out += MINUS
                i += 1
                continue
            if q == i + 1 and not before and not is_letter(get(s, i - 1)) and get(s, i - 1) != 45:
                out += FU
                i += 1
                continue
        if is_letter(c):
            j = letters(s, i)
            k = pinyin(s[i:j])
            if k:
                out += [PUA + x for x in k]
            else:
                out += s[i:j]
            i = j
            continue
        out.append(c)
        i += 1
    return out


# ---- Pinyin -------------------------------------------------------------------

MARK = {}
for _row, _b in (('āáǎà', 'a'), ('ēéěè', 'e'), ('īíǐì', 'i'), ('ōóǒò', 'o'), ('ūúǔù', 'u'), ('ǖǘǚǜ', 'v')):
    for _t, _c in enumerate(_row, 1):
        MARK[O(_c)] = (O(_b), _t)
        MARK[O(_c.upper())] = (O(_b), _t)
MARK[O('ü')] = MARK[O('Ü')] = (O('v'), 0)
SYLS = {}


def _syllables():
    """Every way a syllable is written, as its number without a tone."""
    fin = 'a o e ai ei ao ou an en ang eng ong i ia ie iao iu ian in iang ing iong u ua uo uai ui uan un uang v ve ue'.split()
    for ini in 'b p m f d t n l g k h j q x zh ch sh r z c s'.split():
        for f in fin:
            SYLS[ini + f] = None
    for w in ('a o e ai ei ao ou an en ang eng er yi ya ye yao you yan yin yang ying yong wu wa wo wai wei wan wen wang '
              'weng yu yue yuan yun').split():
        SYLS[w] = None
    for w in list(SYLS):
        try:
            i, f = P.split(w)
            SYLS[w] = INI.index(i) * 512 + FIN.index(f) * 8
        except (AssertionError, KeyError):
            del SYLS[w]


_syllables()
# Only what there is: an initial and a final that do not go together are not a syllable.
REAL8 = set()


def _real():
    for k, _q in Lex().chars.values():
        if k < SUFFIX:
            REAL8.add(k >> 3 << 3)
    for w in [w for w, k in SYLS.items() if k not in REAL8]:
        del SYLS[w]


_real()


def pinyin(w):
    """A word in Latin letters with tones over them, as syllables; or None."""
    if not any(c in MARK and MARK[c][1] for c in w):
        return None
    ch, tn = [], []
    for c in w:
        b, t = MARK.get(c, (c | 32 if 65 <= c <= 90 else c, 0))
        ch.append(chr(b))
        tn.append(t)
    n = len(ch)
    if n > 48:
        return None
    # The longest syllable first, and back if it does not come out.
    def go(i):
        if i == n:
            return []
        for m in range(min(6, n - i), 0, -1):
            k = SYLS.get(''.join(ch[i:i + m]))
            t = [x for x in tn[i:i + m] if x]
            if k is None or len(t) > 1:
                continue
            r = go(i + m)
            if r is not None:
                return [k + (t[0] if t else 0)] + r
        return None
    return go(0)


END = {}
for _k, _v in {'。．.…': '.', '！!': '!', '？?': '?', '；;': ';', '，,、：:—': ','}.items():
    for _c in _k:
        END[O(_c)] = _v

YI, BU = O('一'), O('不')
YI1, BU4 = code('yi1'), code('bu4')
GE = O('个')
ORDINAL = set(map(O, '第初'))
DIGITS = set(map(O, '零一二三四五六七八九十'))
HUNDREDS = set(map(O, '百千万亿'))
DATES = set(map(O, '月号日'))
# The first of its kind, and not one of them: first class, the first quarter, the first trial.
RANKS = set(map(O, '等级流审季中'))
HOURS_BEFORE, HOURS_AFTER = set(map(O, '午晨早晚夜')), set(map(O, '钟整半左'))
C_NIAN, C_JI, C_BA, C_XIAN, C_SHOU = map(O, '年级把线手')
HOPE = set(map(O, '希生曙光天'))
# 还 before these is to give back, and not still.
BACK = set(map(O, '了钱款债清贷'))
HAI, HUAN = O('还'), code('huan2')


def choose(c, ch, k):
    """Which reading of a character alone its neighbours ask for: tools/cmn_context.py."""
    bias, w = _lex.context[c][1:]
    s = list(bias)
    for q, j in enumerate((k - 1, k + 1, k - 2, k + 2)):
        x = ch[j] if 0 <= j < len(ch) else 0
        for i, v in enumerate(w.get((q, x), ())):
            s[i] += v
    best = 0
    for i in range(len(s)):
        if s[i] > (s[best - 1] if best else 0):
            best = i + 1
    return best


def context(w):
    """The characters alone that are read by what is beside them."""
    ch = [c for t, _p in w for c in t]
    k = 0
    for t, p in w:
        if len(t) == 1 and t[0] == HAI and k + 1 < len(ch) and ch[k + 1] in BACK:
            p[0] = HUAN
        elif len(t) == 1 and t[0] != YI and t[0] in _lex.context:
            p[0] = _lex.context[t[0]][0][choose(t[0], ch, k)]
        k += len(t)


def keeps(ch, k, last):
    """Whether 一 has its first tone: as a number of a row, and as a name for the first.
    `last` is whether it ends a word."""
    if k + 1 == len(ch):
        return True
    p, n, m = ch[k - 1] if k else 0, ch[k + 1], ch[k + 2] if k + 2 < len(ch) else 0
    if n in HUNDREDS:
        return p in ORDINAL or p == SHI
    if n in RANKS or (n == C_NIAN and m == C_JI) or (n == C_BA and m == C_SHOU) or (n == C_XIAN and m not in HOPE) or \
            (n == DIAN and (m in DIGITS or m in HOURS_AFTER or p in HOURS_BEFORE)):
        return True
    if last:
        return n != GE
    if p in ORDINAL or p in DIGITS or p in HUNDREDS or n in DIGITS or n in DATES:
        return True
    return YI in _lex.context and choose(YI, ch, k) == _lex.context[YI][0].index(YI1)


def sandhi(w):
    """The tones that change in company: one, not, and a third before a third."""
    flat = [(i, j) for i in range(len(w)) for j in range(len(w[i][1]))]
    ch = [w[i][0][j] for i, j in flat]
    t = [w[i][1][j] for i, j in flat]
    n = len(t)
    for k in range(n):
        nt = tone(t[k + 1]) if k + 1 < n else -1
        # Between a verb and itself both are light: have a look, is it or not.
        if ch[k] in (YI, BU) and 0 < k < n - 1 and ch[k - 1] == ch[k + 1] and ch[k - 1] not in DIGITS and \
                (k < 2 or ch[k - 2] != ch[k]) and t[k] in (YI1, BU4):
            t[k] = set_tone(t[k], 0)
        elif ch[k] == BU and t[k] == BU4 and nt == 4:
            t[k] = set_tone(t[k], 2)
        elif ch[k] == YI and t[k] == YI1:
            i, j = flat[k]
            if not keeps(ch, k, len(w[i][0]) > 1 and j == len(w[i][0]) - 1):
                if nt == 4 or ch[k + 1] == GE:
                    t[k] = set_tone(t[k], 2)
                elif nt in (1, 2, 3):
                    t[k] = set_tone(t[k], 4)
    # Thirds, in each word first and then from word to word: what AISHELL-3's speakers do
    # in 96 of 100, and in 95 if it is only beside a word of one syllable.
    k = 0
    for t_, p in w:
        m = len(p)
        if m == 4 and all(tone(x) == 3 for x in t[k:k + 4]):
            t[k], t[k + 2] = set_tone(t[k], 2), set_tone(t[k + 2], 2)
        for j in range(k, k + m - 1):
            if tone(t[j]) == 3 and tone(t[j + 1]) == 3:
                t[j] = set_tone(t[j], 2)
        k += m
    for k in range(n - 1):
        if flat[k][0] != flat[k + 1][0] and tone(t[k]) == 3 and tone(t[k + 1]) == 3:
            t[k] = set_tone(t[k], 2)
    for k, (i, j) in enumerate(flat):
        w[i][1][j] = t[k]


_lex = None


# ---- Latin letters: lang/cmn/data/latin.txt, which says what is in it --------------------

def cell(ini, before_i, fins):
    """An initial, or none, or w or y, and a vowel as one number, as Pinyin puts them together."""
    plain_, w, y = fins
    if ini in ('w', 'y'):
        f = w if ini == 'w' else y
    else:
        f = plain_
        if ini == '':
            ini = 'y' if f[0] == 'i' else 'w' if f[0] == 'u' else ''
        elif f[0] == 'i':
            ini = before_i
    if (f[0] == 'u' or f == 'ong') and ini in ('g', 'h', 'k', 'n', 't', 'z', 'zh') or ini == 'l' and f[0] in 'iu' or ini == 'm' and f[0] == 'i':
        ini += '1'
    return INI.index(ini) * 512 + FIN.index(f) * 8


def _latin():
    vowels, nasals, cons, alone, letter, names = {}, {}, {}, {}, {}, []
    cols, rows = [], [('', '')]
    for ln in open(os.path.join(ROOT, 'lang', 'cmn', 'data', 'latin.txt'), encoding='utf-8'):
        f = ln.split()
        if not f or f[0][0] == '#':
            continue
        if f[0] in ('vowel', 'nasal'):
            if tuple(f[2:5]) not in cols:
                cols.append(tuple(f[2:5]))
            for q in f[1].split(','):
                if f[0] == 'nasal':
                    nasals[q[0], q[1]] = cols.index(tuple(f[2:5]))
                else:
                    vowels[q] = cols.index(tuple(f[2:5])), f[5] if len(f) > 5 else ''
        elif f[0] == 'consonant':
            rows.append((f[2], f[3] if len(f) > 3 else f[2]))
            for q in f[1].split(','):
                cons[q] = len(rows) - 1
        elif f[0] == 'alone':
            alone[f[1]] = f[2]
        else:
            says = []
            for q in f[3 if f[0] == 'letter' else 2:]:
                if q == '-r':
                    says.append(SUFFIX)
                elif '/' in q:
                    i, e = q[:-1].split('/')
                    says.append(INI.index(i) * 512 + FIN.index(e) * 8 + int(q[-1]))
                else:
                    says.append(code(q) if q[-1].isdigit() else INI.index(q) * 512 + BARE * 8)
            if f[0] == 'letter':
                letter[f[1]] = f[2], says
            else:
                names.append(([O(c) for c in f[1].replace('_', ' ')], says))
    bare = {q: INI.index(alone.get(q, rows[k][0])) * 512 + BARE * 8 for q, k in cons.items()}
    return vowels, nasals, cons, bare, letter, names, [[cell(*r, c) for c in cols] for r in rows]


VOWELS, NASALS, CONS, ALONE, LETTER, NAMES, CELLS = _latin()
AFTER = {'er': code('er0'), 'yi': code('yi0')}
SIGNS = {O('&'): 'and', O('@'): 'at', O('#'): 'sharp'}


def sounds(ph, word):
    """A stretch of phonemes in syllables, onto `word`: consonants that a vowel comes after are
    its initial, the last of them, and the others are said alone.  A stressed syllable has the
    first tone, or the fourth if it is the word's last, which latin_word sees to."""
    ph = ph.replace('Cs', 'C').replace('Jz', 'J').replace('CR', 'TR').replace('JR', 'DR').replace('Yb', 'U')
    ph = ph.replace('l', '@j').replace('n', '@N').replace('m', '@M')
    q = [c for c in ph if c in CONS or c in VOWELS or c in '12']
    i, held = 0, ''
    while i < len(q):
        c = q[i]
        i += 1
        if c in '12':
            continue
        if c in CONS:
            if held:
                word.append(ALONE[held])
            held = c
            continue
        t = 1 if q[i:i + 1] and q[i] in '12' else 0
        i += t
        col, after = VOWELS[c]
        # The vowel's n or ng, unless it is the next one's.  An m before b or p is an n.
        nx, then = q[i] if i < len(q) else '', q[i + 1] if i + 1 < len(q) else ''
        n = '~' if nx == '~' else 'N' if (nx == 'N' and then not in VOWELS) or (nx == 'M' and then in ('B', 'P')) else ''
        if n and (c, n) in NASALS:
            col, after = NASALS[c, n], ''
            i += 1
        if held == 'V' and c == 'U':        # there is no initial for it before that
            word.append(code('wei0'))
            held = ''
        word.append(CELLS[CONS[held] if held else 0][col] + t)
        held = ''
        if after == '-r':
            word.append(SUFFIX)
        elif after:
            word.append(AFTER[after])
    if held:
        word.append(ALONE[held])


def latin_word(w, ph):
    """A word as the English engine has it, `&` or `%` before each part, in syllables."""
    parts = [x for x in ph.replace('%', '&').replace('.', '').split('&') if x]
    word = []
    up = [chr(c) for c in w if 65 <= c <= 90 or 97 <= c <= 122]
    spelled = len(parts) == len(w)
    for x in parts:
        # A letter's name, if the word is one letter, or letters and no more, or has it as a capital.
        name = next((says for ch, (p, says) in LETTER.items() if (x == p or x == 'I' == ch) and
                     (spelled or ch in up or x == 'I')), None)
        if name is not None:
            word += name
            continue
        k = len(word)
        sounds(x, word)
        if not any(is_full(c) for c in word[k:]):       # nothing but consonants
            word[k:] = [c & ~511 | FIN.index('e') * 8 for c in word[k:]]
    last = max((k for k, c in enumerate(word) if is_full(c)), default=None)
    if last is not None and word[last] & 7 == 1 and not spelled and len(parts) == 1:
        word[last] += 3
    return word


def is_full(k):
    return k < SUFFIX and k >> 3 & 63 != BARE


def is_mark(c):
    return c in (O("'"), 0x2019)


def latin(s, i, j, say):
    """Letters and what is between them: words and punctuation."""
    out, k = [], i

    def letter(m):
        return i <= m < j and is_letter(s[m])

    while k < j:
        c = s[k]
        if letter(k):
            for name, says in NAMES:
                if s[k:k + len(name)] == name and k + len(name) <= j and not letter(k + len(name)):
                    e = k + len(name)
                    out.append(list(says))
                    break
            else:
                e = k + 1
                while letter(e) or e < j and is_mark(s[e]) and letter(e + 1):
                    e += 1
                w = latin_word(s[k:e], say(s[k:e]))
                if w:
                    out.append(w)
            k = e
            continue
        near = k - 1
        while near > i and s[near] == 32:
            near -= 1
        # What English has a word for, beside a word; a point inside a name; what is in an
        # address is no pause.
        w = None
        if c in SIGNS and letter(k - 1 if c == O('#') else near):
            w = [O(x) for x in SIGNS[c]]
            w = latin_word(w, say(w))
        elif c == O('+') and (letter(k - 1) or k - 1 >= i and s[k - 1] == c and letter(k - 2)):
            w = [code('jia1')]
        elif c == O('.') and letter(k - 1) and letter(k + 1):
            if letter(k - 2) and letter(k + 2):
                w = [code('dian3')]
        elif c in (O(':'), O('?'), O('!'), O(',')) and letter(k - 1) and (letter(k + 1) or k + 1 < j and s[k + 1] == O('/')):
            pass
        elif c in END:
            out.append(END[c])
        if w:
            out.append(w)
        k += 1
    return out


def analyse(text, say=None):
    """A list of words, each a list of syllables, and of punctuation.  `say` is what gives the
    English engine's phonemes for a word; without it there is nothing said of what is Latin."""
    global _lex
    if _lex is None:
        _lex = Lex()
    s = [_lex.t2s.get(c, c) for c in normalise([ord(c) for c in text])]
    out, i, n = [], 0, len(s)
    while i < n:
        j = i
        while j < n and is_han(s[j]) == is_han(s[i]) and (s[j] >= PUA) == (s[i] >= PUA):
            j += 1
        if is_han(s[i]):
            w = [(t, p) for t, p in _lex.segment(s[i:j])]
            w = [(t, p) for t, p in w if NONE not in p]
            context(w)
            sandhi(w)
            out += [p for _t, p in w]
        else:
            out += latin(s, i, j, say) if say else [END[c] for c in s[i:j] if c in END]
        i = j
    return out


def spell(k):
    """A syllable's number as letters, for a person."""
    if k == SUFFIX:
        return 'r'
    if k >> 3 & 63 == BARE:
        return INI[k >> 9]
    return '%s+%s%d' % (INI[k >> 9], FIN[k >> 3 & 63], k & 7)


def phrases(items):
    """What cmn_proto's parse makes, of this instead."""
    out, words = [], []
    for x in items:
        if isinstance(x, str):
            if words:
                out.append((words, x))
            words = []
            continue
        word = []
        for k in x:
            if k == SUFFIX:
                if word and not word[-1].bare:
                    word[-1].er = True
                elif words:
                    words[-1][-1].er = True
                continue
            bare = k >> 3 & 63 == BARE
            word.append(P.Syl(INI[k >> 9], '' if bare else FIN[k >> 3 & 63], k & 7))
            word[-1].bare = bare
        if word:
            words.append(word)
    if words:
        out.append((words, '.'))
    return out


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    for x in analyse(' '.join(sys.argv[1:]), P.phonemes):
        print(x if isinstance(x, str) else ' '.join(map(spell, x)), end='  ')
    print()
