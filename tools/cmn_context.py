#!/usr/bin/env python3
"""How a character that stands alone is read by the characters around it, learned.

    python tools/cmn_context.py

After tools/gen_cmn_dict.py, whose dictionary says which characters stand alone; and then
that again, which puts what this writes, lang/cmn/data/context.txt, into the dictionary.
Needs scikit-learn, and in work/dict, besides what tools/cmn_text.py names:

    g2pm_{train,dev,test}.{sent,lb}   g2pM's labelled sentences (Apache 2.0)
    aishell3_train.txt, _test.txt     AISHELL-3's train/content.txt and test/content.txt
                                      (Apache 2.0): 88,035 sentences with every syllable
                                      as it was said

A reading is worth a number for itself and one for each of the characters one and two
before and after, and the one that comes to most is taken.  A character is kept only if
that is right more often than its commonest reading, in the two test parts, which nothing
is learned from.
"""
import collections
import os
import sys

import numpy as np
from scipy.sparse import csr_matrix
from sklearn.linear_model import LogisticRegression

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cmn_ref as R     # noqa: E402
import cmn_text as T    # noqa: E402

OUT = os.path.join(R.ROOT, 'lang', 'cmn', 'data', 'context.txt')
# Two readings in the dictionary, where a sentence does not say which or the standard has
# only one of them: a tone changed by its neighbour, a name's, a dialect's.
NOT = set('与打跑过子场档片更据要呢吧啊啦强哦耶嗯宁兴')
# 得 before what is got, and not the light one after a verb, which some speakers give a tone.
GOT_AFTER, GOT_BEFORE = set('#所获摘取夺赢博求才已可各共仅独'), set('一两三四五六七八九十分奖了到知')


def features(s, i):
    g = lambda j: s[j] if 0 <= j < len(s) and '一' <= s[j] <= '鿿' else '#'
    a, b = g(i - 1), g(i + 1)
    return [a, b, g(i - 2) if a != '#' else '#', g(i + 2) if b != '#' else '#']


def alone(s):
    """Where in a text the characters are that are words by themselves."""
    s = [R._lex.t2s.get(ord(c), ord(c)) for c in s]
    out, i = set(), 0
    while i < len(s):
        j = i
        while j < len(s) and R.is_han(s[j]) == 1:
            j += 1
        k = i
        for t, _p in R._lex.segment(s[i:j]) if j > i else ():
            if len(t) == 1:
                out.add(k)
            k += len(t)
        i = max(j, i + 1)
    return out


def sentences():
    """(part, character, reading, features) of every character alone that is labelled."""
    p = lambda f: open(os.path.join(T.DICT, f), encoding='utf-8')
    for part in ('train', 'dev', 'test'):
        for s, l in zip(p('g2pm_%s.sent' % part), p('g2pm_%s.lb' % part)):
            i = s.index('▁')
            s, g = s.rstrip('\n').replace('▁', ''), T.tok(l.strip())
            if i in alone(s):
                yield part != 'test', 'g', s[i], g, features(s, i)
    for part in ('train', 'test'):
        for ln in p('aishell3_%s.txt' % part):
            z = ln.rstrip('\n').split('\t')[1].split()
            ch, py = z[::2], [T.tok(x) for x in z[1::2]]
            if len(ch) != len(py) or None in py or any(len(c) != 1 for c in ch):
                continue
            al = alone(ch)
            for i, c in enumerate(ch):
                g = py[i]
                if c == '一':
                    # Whether it keeps its tone; which other it has is the next's to say.
                    if g[:-1] == 'yi':
                        yield part != 'test', 'a', c, 'yi1' if g == 'yi1' else 'yi4', features(ch, i)
                    continue
                if i not in al:
                    continue
                if g[-1] == '2' and i + 1 < len(py) and py[i + 1][-1] in '23' and g[:-1] + '3' in READ.get(c, ()):
                    g = g[:-1] + '3'
                f = features(ch, i)
                if c == '得' and g == 'de2' and f[0] not in GOT_AFTER and f[1] not in GOT_BEFORE:
                    g = 'de0'
                if g in READ.get(c, ()):
                    yield part != 'test', 'a', c, g, f


R.analyse('一')
lx = T.Lexicon()
READ = {c: {p[0] for p in v} for c, v in lx.other.items() if len(c) == 1}


def learn(v, reads):
    n = collections.Counter((k, c) for _g, f in v for k, c in enumerate(f))
    ix = {f: i for i, f in enumerate(sorted(f for f, m in n.items() if m > 1))}
    at = [(i, ix[k, c]) for i, (_g, f) in enumerate(v) for k, c in enumerate(f) if (k, c) in ix]
    X = csr_matrix((np.ones(len(at)), tuple(zip(*at))), shape=(len(v), len(ix)))
    m = LogisticRegression(max_iter=500).fit(X, [reads.index(g) for g, _f in v])
    W, B = m.coef_, m.intercept_
    if len(reads) == 2:
        W, B = np.vstack([0 * W, W]), np.append(0, B)
    # Against the first reading, in 32nds.
    W, B = W - W[:1], B - B[:1]
    W, B = np.clip(np.round(32 * W), -127, 127).astype(int)[1:], np.round(32 * B).astype(int)[1:]
    return B, {f: W[:, i] for f, i in ix.items() if W[:, i].any()}


def choose(m, f):
    s = m[0] + sum((m[1][k, c] for k, c in enumerate(f) if (k, c) in m[1]), 0 * m[0])
    return int(np.argmax(s)) + 1 if s.max() > 0 else 0


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    train, test = collections.defaultdict(list), collections.defaultdict(list)
    for tr, src, c, g, f in sentences():
        if c not in NOT:
            (train if tr else test)[c].append((g, f) if tr else (g, f, src))
    out, sums = [], collections.Counter()
    for c, v in sorted(train.items()):
        n = collections.Counter(g for g, _f in v)
        reads = [g for g, m in sorted(n.items(), key=lambda x: (-x[1], x[0])) if m >= 5 and m >= .012 * len(v)][:4]
        if len(reads) < 2:
            continue
        m = learn([x for x in v if x[0] in reads], reads)
        was = R._lex.single(ord(c))[0]
        a = sum(R.code(g) == was for g, _f, _s in test[c])
        b = sum(reads[choose(m, f)] == g for g, f, _s in test[c])
        if c != '一' and b < a + 2:
            continue
        sums.update(n=len(test[c]), was=a, now=b)
        print(c, reads, '%d: %d, %d' % (len(test[c]), a, b), len(m[1]))
        out.append('%s %s %s' % (c, ','.join(reads), ','.join(map(str, m[0]))))
        for (k, x), w in sorted(m[1].items()):
            out.append('  %d%s %s' % (k, x, ','.join(map(str, w))))
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# Written by tools/cmn_context.py, which says what it is.  A character, its readings, and what\n'
                '# each after the first is worth; then the same for the characters before it, after it, two\n'
                '# before and two after (0 to 3; # is for none).  From g2pM (Kakao Brain) and AISHELL-3\n'
                '# (Beijing Shell Shell Technology), both Apache 2.0.\n')
        f.write('\n'.join(out) + '\n')
    print(dict(sums), len(out), 'lines')
