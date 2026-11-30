#!/usr/bin/env python3
"""The dictionaries that Mandarin's is compiled from, read: for tools/gen_cmn_dict.py.

They are expected in work/dict, which is not in the repository.  Where each is from, and its
licence, is in lang/cmn/research/sources.md:

    cedict.txt            CC-CEDICT, as MDBG publishes it
    Unihan_Readings.txt   out of Unihan.zip, which has to be there too
    jieba.txt             jieba's dict.txt
    alone.txt, words.txt  made by tools/cmn_learn.py of g2pM's training sentences
"""
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DICT = os.path.join(ROOT, 'work', 'dict')

# Characters on their own whose commonest reading is grammar's and not the dictionary's
# first.  A few dozen, closed class.
ALONE = dict(的='de0', 了='le0', 着='zhe0', 著='zhe0', 地='de0', 得='de0', 吗='ma0', 嗎='ma0', 呢='ne0', 吧='ba0',
             啊='a0', 呀='ya0', 们='men0', 們='men0', 么='me0', 麼='me0', 过='guo4', 過='guo4', 和='he2', 还='hai2',
             還='hai2', 都='dou1', 为='wei4', 為='wei4', 长='chang2', 長='chang2', 行='xing2', 重='zhong4', 好='hao3',
             只='zhi3', 没='mei2', 沒='mei2', 会='hui4', 會='hui4', 要='yao4', 大='da4', 少='shao3', 看='kan4',
             教='jiao4', 当='dang1', 當='dang1', 中='zhong1', 上='shang4', 下='xia4', 说='shuo1', 說='shuo1',
             谁='shei2', 誰='shei2', 这='zhe4', 這='zhe4', 那='na4', 哪='na3', 一='yi1', 不='bu4', 个='ge4', 個='ge4',
             子='zi3', 儿='er2', 兒='er2', 两='liang3', 兩='liang3', 几='ji3', 幾='ji3', 便='bian4', 种='zhong3',
             種='zhong3', 分='fen1', 相='xiang1', 将='jiang1', 將='jiang1', 更='geng4', 把='ba3', 给='gei3', 給='gei3')


def tok(p):
    """One CEDICT syllable as ours, or None."""
    p = p.replace('u:', 'v').lower()
    if p in ('r5', 'r0'):
        return 'r0'
    m = re.fullmatch(r'([a-z]+)([1-5])', p)
    return m.group(1) + str(int(m.group(2)) % 5) if m else None


class Lexicon:
    def __init__(self):
        self.words, self.other = {}, {}
        rank = {}
        for ln in open(os.path.join(DICT, 'cedict.txt'), encoding='utf-8'):
            if ln.startswith('#'):
                continue
            m = re.match(r'(\S+) (\S+) \[([^\]]*)\] /(.*)/', ln)
            if not m:
                continue
            py = [tok(x) for x in m.group(3).split()]
            if None in py:
                continue
            d = m.group(4).lower().replace('erhua variant of', 'of')
            # Names, variants and old readings after everything else.
            r = (2 if re.search(r'variant of|old form|archaic|\(old\)|used in', d) else 0) \
                + (1 if m.group(3)[:1].isupper() else 0) + (2 if d.startswith('surname') else 0)
            for w in sorted({m.group(1), m.group(2)}):
                if len(w) != len(py):
                    continue
                # A word with a light syllable and without is commoner with: 东西, a
                # thing, and not east and west.
                r -= 0.5 * (len(py) > 1 and py[-1].endswith('0') and w[0] != '不')
                self.other.setdefault(w, []).append(py)
                if w not in self.words or r < rank[w]:
                    self.words[w], rank[w] = py, r
        self.freq, tot = {}, 0
        for ln in open(os.path.join(DICT, 'jieba.txt'), encoding='utf-8'):
            w, f = ln.split()[:2]
            self.freq[w] = int(f)
            tot += int(f)
        self.tot = math.log(tot)
        self.char = {}
        for ln in open(os.path.join(DICT, 'Unihan_Readings.txt'), encoding='utf-8'):
            if ln.startswith('U+'):
                c, k, v = ln.rstrip('\n').split('\t')
                c = chr(int(c[2:], 16))
                if k == 'kHanyuPinlu':
                    self.char[c] = plain(v.split()[0].split('(')[0])
                elif k == 'kMandarin' and c not in self.char:
                    self.char[c] = plain(v.split()[0])
        self.maxlen = max(map(len, self.words))
        # What a character alone is most often, where it is not what the dictionaries have
        # first: counted in g2pM's labelled sentences (Apache 2.0).
        self.alone = {}
        p = os.path.join(DICT, 'alone.txt')
        if os.path.exists(p):
            self.alone = dict(x.split() for x in open(p, encoding='utf-8'))
        # And which of a word's readings, the same way.
        p = os.path.join(DICT, 'words.txt')
        if os.path.exists(p):
            for x in open(p, encoding='utf-8'):
                w, *py = x.split()
                self.words[w] = py

    def single(self, c):
        return ALONE.get(c) or self.alone.get(c) or self.char.get(c) or (self.words.get(c) or [None])[0]

    def cost(self, w):
        f = self.freq.get(w, 0)
        if not f and len(w) > 1:
            f = 2 if w in self.words else 0
        return self.tot - math.log(max(f, 0.5))

    def segment(self, s):
        n = len(s)
        best = [(0.0, 0)] + [None] * n
        for i in range(1, n + 1):
            for j in range(max(0, i - self.maxlen), i):
                w = s[j:i]
                if i - j > 1 and w not in self.words:
                    continue
                c = best[j][0] + self.cost(w)
                if best[i] is None or c < best[i][0]:
                    best[i] = (c, j)
        out = []
        while n:
            out.append(s[best[n][1]:n])
            n = best[n][1]
        return out[::-1]

    def read(self, w):
        if len(w) == 1:
            p = self.single(w)
            return [p] if p else None
        return list(self.words[w])


MARKS = {}
for _i, _row in enumerate(('āáǎà', 'ēéěè', 'īíǐì', 'ōóǒò', 'ūúǔù', 'ǖǘǚǜ')):
    for _t, _c in enumerate(_row, 1):
        MARKS[_c] = ('aeiouv'[_i], _t)
MARKS.update({'ḿ': ('m', 2), 'ń': ('n', 2), 'ň': ('n', 3), 'ǹ': ('n', 4), 'ế': ('e', 2), 'ề': ('e', 4)})


def plain(p):
    """Pinyin with a mark on it, as letters and a number."""
    t, out = 0, ''
    for c in p:
        if c in MARKS:
            b, t = MARKS[c]
            out += b
        else:
            out += 'v' if c == 'ü' else c
    return out + str(t)
