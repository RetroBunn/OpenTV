"""Mandarin through the library, as a host calls it: marks, rates, Latin letters, every voice.

    python tests/zh_test.py
"""
import ctypes as C
import hashlib
import os
import random
import struct
import sys
import wave

W = struct.calcsize('P') * 8
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = C.CDLL(os.path.join(ROOT, 'build', 'bin', 'tvtts64.dll' if W == 64 else 'tvtts.dll') if os.name == 'nt'
           else os.path.join(ROOT, 'build', 'linux', 'libtvtts.so'))
sys.stdout.reconfigure(encoding='utf-8')


class Ev(C.Structure):
    _fields_ = [('type', C.c_int32), ('count', C.c_uint32), ('samples', C.POINTER(C.c_int16)),
                ('mark', C.c_uint32), ('sample_pos', C.c_uint32)]


CB = C.CFUNCTYPE(C.c_int, C.POINTER(Ev), C.c_void_p)
D.tvtts_create.restype = C.c_void_p
D.tvtts_create.argtypes = [C.c_uint32]
D.tvtts_destroy.argtypes = [C.c_void_p]
for f in ('voice', 'rate', 'pitch'):
    getattr(D, 'tvtts_set_' + f).argtypes = [C.c_void_p, C.c_int]
    getattr(D, 'tvtts_get_' + f).argtypes = [C.c_void_p]
D.tvtts_set_volume.argtypes = [C.c_void_p, C.c_uint32]
D.tvtts_voice_name.restype = C.c_char_p
D.tvtts_voice_language.restype = C.c_char_p
# UTF-16 as bytes: a wchar_t is that on Windows and UTF-32 elsewhere.
D.tvtts_speak_utf16.argtypes = [C.c_void_p, C.c_char_p, CB, C.c_void_p]

ZH = next(i for i in range(D.tvtts_voice_count()) if D.tvtts_voice_language(i) == b'zh')


def say(s, text, stop_after=None):
    pcm, marks, ends, pos = [], [], [], [0]
    bad = []

    @CB
    def cb(e, _u):
        e = e.contents
        if e.sample_pos != pos[0]:
            bad.append((e.type, e.sample_pos, pos[0]))
        if e.type == 0:
            pcm.append(C.string_at(e.samples, e.count * 2))
            pos[0] += e.count
        elif e.type == 1:
            marks.append((e.mark, pos[0]))
        else:
            ends.append(pos[0])
        return 1 if stop_after is not None and pos[0] > stop_after else 0
    r = D.tvtts_speak_utf16(s, text.encode('utf-16-le') + b'\0\0', cb, None)
    assert not bad, (text, bad[:3])
    return b''.join(pcm), marks, ends, r


def new(v=0, rate=11025):
    """A synth with a voice as a host sets one: at its own pitch and rate."""
    s = D.tvtts_create(rate)
    D.tvtts_set_voice(s, ZH + v)
    D.tvtts_set_pitch(s, D.tvtts_voice_pitch(ZH + v))
    D.tvtts_set_rate(s, D.tvtts_voice_rate(ZH + v))
    return s


if __name__ == '__main__':
    n = 0

    def check(ok, what):
        global n
        n += not ok
        print('%-72s %s' % (what, 'ok' if ok else 'FAIL'))
    print(W, 'bits;', [D.tvtts_voice_name(ZH + i).decode() for i in range(11)])
    s = new()
    E = '\x1b['
    a, m, e, r = say(s, '你好，我叫彼得。')
    check(len(a) > 20000 and len(e) == 1 and r == 0, 'it speaks, with one end: %.2f s' % (len(a) / 22050))
    b, m, e, r = say(s, E + '1i你好，' + E + '2i我叫彼得。' + E + '3i')
    check(b == a, 'marks change nothing that is heard')
    check([x for x, _ in m] == [1, 2, 3] and m[0][1] <= m[1][1] <= m[2][1], 'and are in order: %s' % m)
    # where the second is: the start of what is after the comma
    c = memoryview(b).cast('h')
    q = [i for i in range(0, m[1][1], 110) if max(abs(v) for v in c[i:i + 110]) > 300]
    check(m[1][1] - q[-1] < 400 and not any(c[m[1][1] - 1500:m[1][1] - 200]) and max(abs(v) for v in c[m[1][1]:m[1][1] + 2500]) > 1000, 'the second is after the pause and before the word')
    check(say(s, '你好，我叫彼得。')[0] == a, 'the same again')
    D.tvtts_set_rate(s, 300)
    f = say(s, '你好，我叫彼得。')[0]
    D.tvtts_set_rate(s, 80)
    g = say(s, '你好，我叫彼得。')[0]
    D.tvtts_set_rate(s, 150)
    check(len(f) < len(a) * .6 and len(g) > len(a) * 1.3, 'rate: %.2f s at 300, %.2f at 150, %.2f at 80' % (len(f) / 22050, len(a) / 22050, len(g) / 22050))
    check(say(s, '你好，我叫彼得。')[0] == a, 'and back')
    x = say(s, E + '120p你好' + E + '42p。')[0]
    check(D.tvtts_get_pitch(s) == 85 and x != say(s, '你好。')[0], 'a pitch in the text is for the text')
    h, m, e, r = say(s, '我用NVDA和Windows。')
    check(len(e) == 1 and len(h) > len(a), 'English in Chinese: %.2f s' % (len(h) / 22050))
    h2 = say(s, '我用和。')[0]
    check(len(h) - len(h2) > 22050, 'and is heard')
    # Words in Latin letters have Mandarin's sounds, so that no voice can be taken for the
    # American one with the same speaker.  Its own name has its tones.
    for v in (0, 1, 9):
        for x in ('Hello.', 'Peter (American English)', 'NVDA'):
            D.tvtts_set_voice(s, ZH + v)
            a1 = say(s, x)[0]
            D.tvtts_set_voice(s, v)
            b1 = say(s, x)[0]
            check(len(a1) > 5000 and a1 != b1 and abs(len(a1) - len(b1)) > 200, '%s in voice %d is not English: %.2f s and %.2f' % (x, v, len(a1) / 22050, len(b1) / 22050))
    D.tvtts_set_voice(s, ZH)
    D.tvtts_set_pitch(s, D.tvtts_voice_pitch(ZH))
    D.tvtts_set_rate(s, D.tvtts_voice_rate(ZH))
    for x, y in (('Wei', 'wěi'), ('Mei', 'méi'), ('Hao', 'hào'), ('Lao Wang', 'lǎowáng'), ('Xiao Le', 'xiǎolè')):
        check(say(s, x)[0] == say(s, y)[0], '%s has its tones' % x)
    check(say(s, 'Weird')[0] != say(s, 'Wei')[0] and len(say(s, 'C++')[0]) > len(say(s, 'C')[0]) * 1.4, 'a name is a whole word, and a plus is said')
    h, m, e, r = say(s, E + '1iOpen ' + E + '2iMicrosoft ' + E + '3iWord' + E + '4i')
    check([x for x, _ in m] == [1, 2, 3, 4] and m[0][1] < m[1][1] < m[2][1] < m[3][1], 'marks between Latin words: %s' % m)
    a1 = say(s, 'Zyxwv')[0]
    D.tvtts_add_lexicon(b'zyxwv', b'&HeLO1.')
    check(say(s, 'Zyxwv')[0] != a1, 'a word that a caller adds is heard')
    # A number is Chinese whatever it stands beside, so what it is and what it is said
    # with are the same sound.
    for x, y in (('5', '五'), ('1 of 5', '一of五'), ('Windows 11', 'Windows十一'), ('MP3', 'MP三'), ('3:05 PM', '下午三点零五分'),
                 ('$5.99', '五点九九美元'), ('2026-11-30', '二零二六年十一月三十日'), ('50%', '百分之五十'), ('１２３', '一百二十三'),
                 ('5km', '五公里'), ('nǐhǎo', '你好')):
        check(abs(len(say(s, x)[0]) - len(say(s, y)[0])) < 2 * 1200 if 'i' in x and 'o' in x and x[0] not in '1W' else say(s, x)[0] == say(s, y)[0],
              '%s is said as %s' % (x, y))
    # And there is no gap where Chinese meets Latin: nothing longer than a stop's closure.
    def longest(pcm):
        x, n, best, seen = memoryview(pcm).cast('h'), 0, 0, False
        for i in range(0, len(x) - 110, 110):
            if max(abs(v) for v in x[i:i + 110]) > 200:
                best, n, seen = max(best, n if seen else 0), 0, True
            else:
                n += 10
        return best
    for x in ('我用Windows很好', '我用NVDA和Windows', '1 of 5', 'Windows 11', '打开Microsoft Word吧'):
        check(longest(say(s, x)[0]) < 100, '%s: the longest silence in it is %d ms' % (x, longest(say(s, x)[0])))
    check(longest(say(s, '我用Windows。你呢？')[0]) > 200, 'and after a stop there is one')

    # A line of fewer than forty columns is a sentence, as it is in the other languages, and
    # so is what is before an empty one; a longer line goes on in the next, and a word that
    # is divided is one word.
    twenty = '我们今天早上七点从学校出发去公园看花和鸟'
    for x in ('你好\n我们走', '你好\r\n我们走', '你好\nWindows', 'Windows\n我们走', 'Windows\nNVDA', twenty[:19] + '\n我们走',
              twenty + '\n\n我们走', '“你好”\n我们走', '你好。\nWindows', '他说“你好。”Windows', '你好，\n我们走'):
        check(longest(say(s, x)[0]) >= 200, '%r has a pause in it' % x)
    for x in (twenty + '\n我们走', '你好\n', '\n你好', '\n\n 你好 \n\n', 'This is a long line of English that goes on\nin the next'):
        check(longest(say(s, x)[0]) <= 100, '%r has none' % x)
    for x, y in (('我们今天早上从学校出发去参观故宫博物院和北\n  京动物园', '我们今天早上从学校出发去参观故宫博物院和北京动物园'),
                 ('This is a long line of English that goes on\nin the next', 'This is a long line of English that goes on in the next'),
                 ('你好\r\n我们走', '你好。我们走'), ('你好\n', '你好'), ('\n你好', '你好')):
        check(say(s, x)[0] == say(s, y)[0], '%r is %r' % (x, y))
    h, m, e, r = say(s, E + '1i第一行\n' + E + '2i第二行\n\n' + E + '3i第三行' + E + '4i\n')
    check([k for k, _ in m] == [1, 2, 3, 4] and len(e) == 1 and all(b - a > 5000 for (_, a), (_, b) in zip(m, m[1:])), 'marks and the ends of lines')
    h, m, e, r = say(s, E + '1i第' + E + '2i12' + E + '3i页' + E + '4i')
    check([x for x, _ in m] == [1, 2, 3, 4] and m[1][1] < m[2][1] < m[3][1], 'marks round a number: %s' % m)
    h, m, e, r = say(s, E + '5iHello, world. ' + E + '6i世界' + E + '7i')
    check([x for x, _ in m] == [5, 6, 7] and len(e) == 1, 'marks over both: %s' % m)
    D.tvtts_set_volume(s, 0x2000)
    v = say(s, '你好，我叫彼得。')[0]
    D.tvtts_set_volume(s, 0xffff)
    pk = lambda z: max(abs(t) for t in memoryview(z).cast('h'))
    check(pk(v) * 2.5 < pk(a), 'volume: %d of %d' % (pk(v), pk(a)))
    check(say(s, E + '149s你好。')[0][:11025 // 2 * 2].count(0) > 10000, 'a pause of a second')
    _p, _m, e, r = say(s, '你好，我叫彼得。', 3000)
    check(r == 1 and e == [], 'stopping stops')
    check(say(s, '你好，我叫彼得。')[0] == a, 'and it speaks again as it did')
    for t in ('', ' ', '。', '？！', E + '1i', '的', '一', '不', 'abc', '123', '😀', 'é', '🙂好', '〇'):
        p, m, e, r = say(s, t)
        check(r == 0 and len(e) == 1 and len(m) == t.count('i' if t.startswith('\x1b') else '\0'), 'says %r: %.2f s' % (t, len(p) / 22050))
    # every voice, and both sample rates, unclipped
    for hz in (11025, 8000):
        for v in range(11):
            s2 = new(v, hz)
            p = say(s2, '今天天气很好，我们一起去公园吧。四是四，十是十。')[0]
            k = memoryview(p).cast('h')
            check(pk(p) < 32767 and len(p) > hz, '%s at %d: peak %d' % (D.tvtts_voice_name(ZH + v).decode(), hz, pk(p)))
            D.tvtts_destroy(s2)
    # At the ends of the pitch every tone is still its own shape.
    for p in (50, 500):
        s2 = new()
        D.tvtts_set_pitch(s2, p)
        four = [say(s2, '妈麻马骂'[k])[0] for k in range(4)]
        check(len(set(four)) == 4 and all(pk(x) < 32767 for x in four), 'four tones at a pitch of %d, unclipped' % p)
    s2 = new()
    D.tvtts_set_pitch(s2, 50)
    low = say(s2, '马上骂麻')[0]
    D.tvtts_set_pitch(s2, 51)
    check(low != say(s2, '马上骂麻')[0], 'and a pitch of 51 is not one of 50')
    random.seed(3)
    al = '一不三两个得长只为什么了何我你的儿百千万零年月日点第:.%，。！？0123456789 abc XY\x1b[12ips49s世界好是' + '繁體漢字'
    tot = 0
    for _ in range(1500):
        t = ''.join(random.choice(al) for _ in range(random.randint(1, 30)))
        p, m, e, r = say(s, t)
        assert len(e) == 1 and r == 0, repr(t)
        tot += len(p)
        D.tvtts_set_rate(s, 150)
    check(True, 'fuzz: 1500 texts, %.0f s' % (tot / 22050))
    s = new()
    h = hashlib.md5()
    for t in ('你好，我叫彼得。我会说普通话。', '現在是下午3:05，銀行裡沒有人。', '有一回，北风跟太阳在那儿争论谁的本事大。', 'NVDA 是一个屏幕阅读器。'):
        h.update(say(s, t)[0])
    print('audio', h.hexdigest(), 'all passed' if not n else 'FAILED')
    sys.exit(bool(n))
