# -*- coding: utf-8 -*-
"""What quality do the General British vowels actually come out at?

    python -B tools/gb_vowel_audit.py [gb_formants.exe]

The goals are those of tools/gen_gb_vowels.py, before its F1_REACH: the engine reduces on
its own account and does not always get where it is sent, so where a vowel is aimed and where
it should come out are not the same, and it is the second that matters.

This says the sample sentences, takes the frames each vowel wrote (gb.c's
tv_gb_frame_trace, which build/check/gb_formants.exe sets, so nothing is guessed from the
shape of the numbers), and compares the middle third of every one with the goal.  A miss
with a narrow band is one F1_REACH can put right; one with a wide band varies with the
sounds around it, and a correction would do as much harm as good.
"""
import collections
import concurrent.futures as cf
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
sys.dont_write_bytecode = True
from gb_samples import SAMPLES
from gen_gb_vowels import GB

EXE = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / 'build' / 'check' / 'gb_formants.exe')


def frames(text):
    out = subprocess.run([EXE, 'en-GB', text], capture_output=True, text=True,
                         stdin=subprocess.DEVNULL, check=True).stdout
    rows = [line.split() for line in out.splitlines()]
    return [(int(p[1]), int(p[2]), p[4]) for p in rows if len(p) == 5]


def collect():
    """symbol -> list of (F1, F2) at each occurrence's nucleus."""
    got = collections.defaultdict(list)
    with cf.ThreadPoolExecutor() as pool:
        for said in pool.map(frames, [text for _name, text, _why in SAMPLES]):
            run = []
            for frame in said + [(0, 0, None)]:     # one owner in a row is one occurrence
                if run and frame[2] != run[-1][2]:
                    third = len(run) // 3
                    mid = run[third:max(third + 1, 2 * len(run) // 3)]
                    got[run[0][2]].append([statistics.median(f[i] for f in mid) for i in (0, 1)])
                    run = []
                if frame[2] not in (None, '?'):
                    run.append(frame)
    return got


def main():
    got = collect()
    print('Where the GB vowels come out, over %d sentences.  Hz, F1 and F2.' % len(SAMPLES))
    print('A vowel that glides has two goals, and its middle should be between them.\n')
    print('%-10s %3s  %-23s %-11s %-13s %s'
          % ('set', 'n', 'goal', 'comes out', 'miss', 'half of the misses are between'))
    for sym, name, _source, f1, f2, g1, g2 in GB:
        seen = got.get(sym, [])
        if not seen:
            print('%-10s   0  not in these sentences' % name)
            continue
        mid = [statistics.median(s[i] for s in seen) for i in (0, 1)]
        goal = '%d/%d' % (f1, f2) + (' to %d/%d' % (g1, g2) if g1 else '')
        line = '%-10s %3d  %-23s %4d/%-6d ' % (name, len(seen), goal, *mid)
        if g1 is None:
            line += '%+5d/%-+7d' % (mid[0] - f1, mid[1] - f2)
            if len(seen) > 3:
                for i, want in ((0, f1), (1, f2)):
                    q = statistics.quantiles([s[i] - want for s in seen], n=4)
                    line += '  F%d %+d..%+d' % (i + 1, q[0], q[2])
        print(line.rstrip())


if __name__ == '__main__':
    main()
