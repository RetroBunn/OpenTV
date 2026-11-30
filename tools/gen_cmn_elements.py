#!/usr/bin/env python3
"""lang/cmn/data/elements.txt, from a transcription of Shi's Appendix A.

The transcription is lang/cmn/research/shi1990_appendix_a.txt, which is not in the
repository: it is his table, whole.  What is here is what the engine has a use for, the
eight parameters of ten that become tracks, with the one misprint put right that would be
heard.  It only has to be run again if the transcription is found to be wrong.
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'lang', 'cmn', 'research', 'shi1990_appendix_a.txt')
DST = os.path.join(ROOT, 'lang', 'cmn', 'data', 'elements.txt')
ALL = ('FN', 'ALF', 'F1', 'A1', 'F2', 'A2', 'F3', 'A3', 'AHF', 'V')
KEPT = ('ALF', 'F1', 'F2', 'A2', 'F3', 'A3', 'AHF', 'V')

if __name__ == '__main__':
    out = ['# What the front end needs of each phonetic element, after Shi (1990), Appendix A; see NOTICE.',
           '# element rank ; ' + ' ; '.join(KEPT),
           '# each: target, proportion, fixed contribution, frames inside, frames outside']
    for ln in open(SRC, encoding='utf-8'):
        if ln.startswith('#') or not ln.strip():
            continue
        head, *rows = [x.strip() for x in ln.split(';')]
        name, rank, _page = head.split()
        r = dict(zip(ALL, rows))
        if name == 'I7':
            # Printed 2250 (p. 348), where half of the target is 1250 and every like element
            # has that: a boundary of 3500 in the third formant of /ing/.
            assert r['F3'].split()[2] == '2250'
            r['F3'] = r['F3'].replace('2250', '1250')
        out.append('%s %s ; %s' % (name, rank, ' ; '.join(r[k] for k in KEPT)))
    with open(DST, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out) + '\n')
    print(len(out) - 3, 'elements')
