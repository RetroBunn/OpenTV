#!/usr/bin/env python3
"""The engine's noise levels for Shi's elements, solved for by measurement.

His amplitudes are for a parallel synthesizer, where each formant has its own; the engine
has a cascade for the voice and a parallel branch for noise, with corrections of its own
for how far apart the formants are.  So for each element that is noise, tracks 2 to 6 are
moved until the power round each formant stands to an /a/'s as his levels say it does, an
/a/ being 55.8 dB by his table.  One constant is not his, TRIM, which puts /s/ where
Centigram's English /s/ is against its vowel.

Prints NOISE for tools/cmn_proto.py.  Needs numpy, and the transcription of Appendix A,
which has the level of the first formant that the engine has no use for anywhere else and
is not in the repository.
"""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cmn_proto as P   # noqa: E402

FS, FR, LEAD, N = 11025, 110, 12, 60
TRIM = -2.0
S_LIKE = {'S', 'Z4', 'Z5', 'C1', 'C2'}
SH_LIKE = {'SH', 'Z1', 'Z2', 'C4', 'X', 'J1', 'J2', 'Q1', 'Q2'}
ASPIRATED = {'C2', 'C5', 'H', 'H1', 'P2', 'T2', 'T3', 'K2', 'K4'}
ELEMENTS = ('S Z4 C1 C2 SH Z1 Z2 C4 C5 X J1 J2 Q1 Q2 F H H1 P1 P2 T1 T2 T3 K1 K2 K3 K4 B1 D1 G1 G2').split()


def first():
    """The level of each element's first formant."""
    import gen_cmn_elements as G
    out = {}
    for ln in open(G.SRC, encoding='utf-8'):
        if not ln.startswith('#') and ln.strip():
            head, *rows = ln.split(';')
            out[head.split()[0]] = float(dict(zip(G.ALL, rows))['A1'].split()[0])
    return out


A1 = {}


def power(fr, hz):
    x = np.frombuffer(P.speak(fr, hz), np.int16).astype(float)[(LEAD + 10) * FR:(LEAD + N - 5) * FR]
    w = 1024
    s = [x[i:i + w] * np.hanning(w) for i in range(0, len(x) - w, w // 2)]
    p = np.mean([np.abs(np.fft.rfft(q)) ** 2 for q in s], axis=0) * 2 / (w * (np.hanning(w) ** 2).sum())
    return np.fft.rfftfreq(w, 1 / FS), p


def db(v):
    return 10 * math.log10(v + 1e-6)


def frame(f1, f2, f3, b, **kw):
    f = [0] * 22
    f[9], f[10], f[11] = P.rnd(f1 / 4), P.clamp(P.rnd((f2 - 500) / 8), 0, 255), P.rnd(f3 / 16)
    f[12] = P.clamp(max(219, f[11] + 20), 0, 255)
    f[13:16] = [P.clamp(P.rnd(v / 2), 22, 204) for v in b]
    f[16], f[18], f[19] = 14, 17, 8
    for k, v in kw.items():
        f[int(k[1:])] = v
    return f


def reference():
    f = frame(800, 1150, 2700, P.bandwidths('vowel', 800, 1150, 2700), t0=58, t17=55)
    _, p = power([f] * N, [110.0] * N)
    return db(p.sum())


def solve(name, ref):
    t = dict({r: P.EL[name].t[r][0] for r in P.ROWS}, A1=A1[name])
    f1, f2, f3 = t['F1'], t['F2'], t['F3']
    if name in ('H', 'H1'):
        f1, f2, f3 = (800, 1150, 2700) if name == 'H' else (500, 800, 2600)
    kind = 's' if name in S_LIKE or name == 'F' else 'sh' if name in SH_LIKE else 'asp'
    b = P.bandwidths(kind, f1, f2, f3)
    want = {k: ref + t[k] - 55.8 + TRIM for k in ('A1', 'A2', 'A3', 'AHF')}
    m12, m23 = (f1 + f2) / 2, (f2 + f3) / 2
    hi = max(3000, f3 + 250)
    band = {'A1': (max(100, f1 - 300), min(m12, f1 + 300)), 'A2': (max(m12, f2 - 300), min(m23, f2 + 300)),
            'A3': (max(m23, f3 - 300), min(hi, f3 + 300)), 'AHF': (hi, 5000)}
    lev = {'A1': 0.0, 'A2': 45.0, 'A3': 50.0, 'AHF': 55.0}
    # Aspiration is the cascade's, all the formants at once, so it is solved for only in
    # what is aspiration, and only where there is a first formant to put it at.  A burst
    # has Centigram's.
    free = name in ASPIRATED and f1 >= 450
    lev['A1'] = 30.0 if free else {'B1': 40.0, 'T1': 45.0, 'P1': 45.0, 'K1': 45.0, 'K3': 40.0}.get(name, 0.0)
    p1 = 72
    got = None
    for it in range(14):
        if name == 'F':
            f = frame(f1, f2, f3, b, t1=p1, t8=P.rnd(lev['AHF']))
        else:
            f = frame(f1, f2, f3, b, t1=p1, t2=P.rnd(lev['A1']), t3=P.rnd(lev['A2']), t4=P.rnd(lev['A3']),
                      t5=P.rnd(lev['AHF']), t6=P.rnd(lev['AHF']), t8=50 if kind == 's' else 0)
        fq, pw = power([f] * N, [0.0] * N)
        got = {k: db(pw[(fq >= a) & (fq < c)].sum()) for k, (a, c) in band.items()}
        if name == 'F':
            e = db(10 ** (want['A2'] / 10) + 10 ** (want['A3'] / 10) + 10 ** (want['AHF'] / 10)) - db(pw.sum())
            lev['AHF'] = P.clamp(lev['AHF'] + .7 * e, 0, 80)
            continue
        for k in lev:
            if k == 'A1' and not free:
                continue
            lev[k] = P.clamp(lev[k] + .6 * (want[k] - got[k]), 0, 54 if k == 'A1' else 85)
    r = {k: P.rnd(v) for k, v in lev.items()}
    tot = db(pw.sum()) - ref
    err = {k: round(got[k] - want[k], 1) for k in got}
    if name == 'F':
        return (p1, 0, 0, 0, 0, 0, r['AHF']), tot, {}
    return (p1, r['A1'] if r['A1'] >= 12 else 0, r['A2'], r['A3'], r['AHF'], r['AHF'], 50 if kind == 's' else 0), tot, err


if __name__ == '__main__':
    A1.update(first())
    ref = reference()
    print('# tracks 1, 2, 3, 4, 5, 6, 8; level against an /a/; what is left over, by band')
    print('NOISE = {')
    for n in ELEMENTS:
        v, tot, err = solve(n, ref)
        print("    %-5s %-34s  # %5.1f  %s" % ("'%s':" % n, str(v) + ',', tot, ' '.join('%+.0f' % e for e in err.values())))
    print('}')
