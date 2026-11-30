#!/usr/bin/env python3
"""What a character alone is most often, and which of a word's readings, from g2pM's training
sentences (Apache 2.0): data/train.sent and data/train.lb of github.com/kakaobrain/g2pM, in
work/dict as g2pm_train.sent and g2pm_train.lb.  Run from the repository's root.
"""
import collections
import os
import sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'tools'))
for f in ('alone.txt', 'words.txt'):
    if os.path.exists('work/dict/' + f):
        os.remove('work/dict/' + f)
import cmn_text as T
sys.stdout.reconfigure(encoding='utf-8')
lx = T.Lexicon()
S = open('work/dict/g2pm_train.sent', encoding='utf-8').read().splitlines()
L = open('work/dict/g2pm_train.lb', encoding='utf-8').read().splitlines()
cnt = collections.defaultdict(collections.Counter)
wcnt = collections.defaultdict(collections.Counter)
for s, l in zip(S, L):
    pos = s.index('▁')
    s = s.replace('▁', '')
    g = l.strip().replace('u:', 'v')
    g = g[:-1] + str(int(g[-1]) % 5)
    at = 0
    for w in lx.segment(s):
        if at <= pos < at + len(w):
            if len(w) == 1:
                cnt[w][g] += 1
            else:
                kinds = {tuple(p) for p in lx.other[w]}
                if len(kinds) > 1:
                    for p in sorted(kinds):
                        wcnt[w][p] += p[pos - at] == g
            break
        at += len(w)
out = {}
for c, k in cnt.items():
    (g, n), tot = max(sorted(k.items()), key=lambda x: x[1]), sum(k.values())
    if tot >= 5 and g != lx.single(c) and n / tot >= .5:
        out[c] = g
with open('work/dict/alone.txt', 'w', encoding='utf-8') as f:
    for x in sorted(out.items()):
        print(*x, file=f)
wo = {}
for w, k in wcnt.items():
    g, n = max(sorted(k.items()), key=lambda x: x[1])
    if n >= 2 and n > k[tuple(lx.words[w])]:
        wo[w] = g
with open('work/dict/words.txt', 'w', encoding='utf-8') as f:
    for w, g in sorted(wo.items()):
        print(w, *g, file=f)
print(len(out), 'characters and', len(wo), 'words differ from the dictionaries')
