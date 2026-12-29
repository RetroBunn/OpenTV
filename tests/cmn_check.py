"""Mandarin's C front end against its Python, syllable for syllable and byte for byte.

    python tests/cmn_check.py [how many of each kind]

Texts are made out of the dictionary: words of it at random, characters, numbers, and the
characters the rules are about.  Both widths are checked if both are built.
"""
import os
import random
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
sys.stdout.reconfigure(encoding='utf-8')
import cmn_proto as P   # noqa: E402
import cmn_ref as R     # noqa: E402

N = int(sys.argv[1]) if len(sys.argv) > 1 else 300
random.seed(20261130)
lx = R.Lex()
words = [chr(c) + ''.join(map(chr, r)) for c, l in lx.words.items() for _n, _q, r, _k in l]
trad = {v: k for k, v in lx.t2s.items()}
L = []
for _ in range(N):
    s = ''.join(random.choice(words) + random.choice(['', '', '', '，', '。', '？']) for _ in range(random.randint(1, 8)))
    L.append(''.join(chr(trad.get(ord(c), ord(c))) for c in s) if random.random() < .3 else s)
L += random.sample(words, N) + [chr(c) for c in random.sample(sorted(lx.chars), N)]
AL = '一不三两个得长只为什么了何我你的儿百千万零年月日点第:.%，。！？0123456789 abcé'
L += [''.join(random.choice(AL) for _ in range(random.randint(1, 24))) for _ in range(N)]
NUM = list('01234567890123456789012345678901234567890123456789-/:.,~$¥€£+*=<>×÷°CF%‰ 个年点万亿）)') +     ['km', 'kg', 's', 'st', 'nd', 'th', 'PM', ' a.m.', 'kWh', 'Hz', '①', 'Ⅲ', '⑫', '½', '２', '：', '－', '℃', ' - ', ' + ', 'GB', '2026', '12:30', ',000']
L += [''.join(random.choice(NUM) for _ in range(random.randint(1, 18))) for _ in range(N * 6)]
L += [str(random.randint(0, 10 ** random.randint(1, 15))) + random.choice(['', '年', '%', '.5', ':30', '个', 'km', '-5', '/8']) for _ in range(N)]
L += ['%d%s%02d%s%02d' % (random.randint(1, 2100), a, random.randint(0, 14), a, random.randint(0, 33)) for a in '-/.:' for _ in range(N // 4)]
TONED = 'nǐ hǎo Běijīng xièxie pǔtōnghuà lǜsè nǚér xī’ān café résumé ZHŌNGGUÓ jiē jiě māma zhuàng ér yuè quán'.split()
L += [' '.join(random.choice(TONED) for _ in range(random.randint(1, 4))) for _ in range(N)]
L += [''.join(random.choice('aeiouāǎǐěnghzxqyw') for _ in range(random.randint(1, 60))) for _ in range(N)]
L += ['1' * 70, '12,' + '345,' * 30 + '678', '9' * 64 + '%', '1.' * 40 + '1', 'ā' * 60]
L += ['的', '了。', '啊，的。', '这儿有点儿冷。', '不', '一', '。', '，', '为什么？']
L += '你好吗？ 你去哪里？ 他是谁？ 你知道他是谁吗？ 现在几点？ 有几个？ 这是什么？ 你怎么了？ 多少钱？ 多久？ 多远？ 多大？ 多长？ 多高？ 你去不去？ 有没有人？ 走吧？ 你呢？ 你喜欢他？ 他自己去？ 天气很好，你去？ 吗？'.split()
# Latin letters, alone and among characters, with what stands between them, and names.
LATIN = '''Windows Google NVDA USB OpenTV WeChat iPhone don't TruVoice three splash twist queen music few view boy fire
hour bear beer cure button little rhythm hmm shh Mr I a the and you TV tv PCs X-ray AT&T R&D C++ C# F# Ctrl+V Alt++
www.google.com node.js U.S. e.g. http://a.com/b?c=d me@site.org Wi-Fi café naïve Dvořák ﬁne Wei Shan Xiao Le Xiao Le.
Da Gang Da Lao Wang Weird Li Mandarin (Mandarin) Chinese strength judge measure church singer finger camera member
number sorry world film apple reader's HELLO Hello judge's OK ok'''.split()
SEP = [' ', ' ', ' ', '', ', ', '. ', '? ', ': ', '-', '/', '_', ' & ', '@', '#', '+', '，', '。', "'", '’', '(', ')', '1', '我', '的']
L += LATIN + [' '.join(LATIN[i:i + 2]) for i in range(len(LATIN))]
L += [''.join(random.choice(random.choice((LATIN, LATIN, words))) + random.choice(SEP) for _ in range(random.randint(1, 7))) for _ in range(N * 2)]
L += [''.join(random.choice('abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ') for _ in range(random.randint(1, 14))) for _ in range(N)]
L = [x for x in L if x.strip()]
src = os.path.join(ROOT, 'build', 'check', 'cmn_in.txt')
dst = os.path.join(ROOT, 'build', 'check', 'cmn_out.bin')
heard = os.path.join(ROOT, 'build', 'check', 'cmn_say.txt')
with open(src, 'w', encoding='utf-8', newline='\n') as f:
    f.write('\n'.join(L) + '\n')
want = []
for s in L:
    a = R.analyse(s, P.phonemes)
    items = []
    for x in a:
        items += [0xff00 | ord(x)] if isinstance(x, str) else list(x) + [0xfff0]
    ph = R.phrases(a)
    want.append((items, b''.join(map(bytes, P.frames(ph, 0.77)[0])) if ph else b''))
with open(heard, 'w', encoding='utf-8', newline='\n') as f:
    f.write('\n' + ''.join('%s\t%s\n' % x for x in P._heard.items()))
bad = 0
for exe in ('cmn_check.exe', 'cmn_check32.exe'):
    p = os.path.join(ROOT, 'build', 'check', exe)
    if not os.path.exists(p):
        continue
    assert subprocess.run([p, src, dst, heard]).returncode == 0
    d = open(dst, 'rb').read()
    at = nf = diff = 0
    for s, (items, fr) in zip(L, want):
        n, = struct.unpack_from('<I', d, at)
        got = list(struct.unpack_from('<%dH' % n, d, at + 4))
        at += 4 + 2 * n
        m, = struct.unpack_from('<I', d, at)
        f = d[at + 4:at + 4 + 22 * m]
        at += 4 + 22 * m
        nf += m
        if got != items or f != fr:
            diff += 1
            if diff < 4:
                print('differs:', s, 'syllables' if got != items else 'frames')
    print('%s: %d texts, %d frames, %d differ' % (exe, len(L), nf, diff))
    bad += diff
print('all passed' if not bad else 'FAILED')
sys.exit(bool(bad))
