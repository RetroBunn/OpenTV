#!/usr/bin/env python3
"""Compile the word lists into the tables of src/engine/words.c and lang/fra/engine/words.c.

    python tools/gen_words.py            write en_words.h, gb_words.h and fr_words.h
    python tools/gen_words.py --check    only say whether they are up to date

A line is a word and how it is said, in the phonemes tvtts_add_lexicon takes, or for French
those of its stage 1; # starts a comment.  Several words can share a line, with semicolons
between the entries.

In French an entry can be the beginning of a verb: "amen*er AM@N" is amener, amenez, amenons
and the rest, and FR_ENDINGS has the endings.  A word that is there by itself comes first.
"""
import re
import sys
import unicodedata
from pathlib import Path

DATA = Path(__file__).resolve().parent.parent / 'lang' / 'eng' / 'data'
PHONEMES = set("EiAeaowOub3v@|fIy4krgc5U" "PBTDKGFVXxSZszCJMNL~RWYH" "lnmjtqdh" "[012")
LISTS = (('en_words', 'The words the engine gets wrong; TVTTS_EXT_WORDS.'),
         ('gb_words', 'The words British English says its own way.'))


def read(path):
    """{WORD: pronunciation}, checked: no word twice, no letter that is not a phoneme."""
    out = {}
    for number, line in enumerate(path.read_text(encoding='ascii').splitlines(), 1):
        for entry in line.split('#')[0].split(';'):
            if not entry.strip():
                continue
            where = '%s:%d: ' % (path.name, number)
            parts = entry.split()
            if len(parts) != 2:
                raise SystemExit(where + 'not a word and its phonemes: %r' % entry)
            word, pron = parts[0].upper().replace("'", '@'), parts[1]
            if not re.fullmatch('[A-Z@]+', word):
                raise SystemExit(where + 'not a word: %s' % parts[0])
            if set(pron) - PHONEMES or len(pron) > 43 or pron.count('1') > 1:
                raise SystemExit(where + 'not a pronunciation: %s %s' % (parts[0], pron))
            if word in out and out[word] != pron:
                raise SystemExit(where + '%s is there already, as %s' % (parts[0], out[word]))
            out[word] = pron
    return out


FRENCH = Path(__file__).resolve().parent.parent / 'lang' / 'fra' / 'data'
FR_PHONEMES = set('@AEIOQUaeoqubcdi' 'BDGKPTCFJSVZ' 'LMNRn~WYhH_')
FR_ACCENTS = {'\u0301': '1', '\u0300': '2', '\u0302': '3', '\u0308': '4', '\u0327': '5'}
FR_COMMON = {'ez': 'EZ_', 'ons': 'c', 'ais': 'e', 'ait': 'e', 'ions': 'IYc', 'iez': 'IYE',
             'aient': 'eT_'}
FR_ENDINGS = {
    'er': dict(FR_COMMON, **{'er': 'E', '\xe9': 'E', '\xe9e': 'E', 'ant': 'b', 'a': 'A', 'ai': 'E',
                             'as': 'A', '\xe8rent': 'eRT_',
                             'e': '@', 'es': '@Z_', 'ent': '@T_', 'ions': 'Yc', 'iez': 'YE'}),
    'ir': dict(FR_COMMON, **{'ir': 'IR', 'u': 'U', 'ue': 'U', 'ant': 'b', 'ions': 'Yc', 'iez': 'YE'}),
    're': dict(FR_COMMON, **{'ant': 'b', 'ions': 'Yc', 'iez': 'YE'}),
    'fut': dict(FR_COMMON, **{'ai': 'E', 'as': 'A', 'a': 'A', 'ont': 'c'}),
}


def fr_spell(word, where):
    """A word as stage 1 has it: capitals, and an accent as a digit after its letter."""
    word = word.lower().replace('\u0153', 'oe').replace("'", '@')
    out = ''.join(FR_ACCENTS.get(c, c.upper()) for c in unicodedata.normalize('NFD', word))
    if not re.fullmatch('[A-Z@1-5]+', out):
        raise SystemExit(where + 'not a word: %s' % word)
    return out


def fr_read(path):
    """{WORD: pronunciation}, with the verbs written out."""
    out, verbs = {}, {}
    for number, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        for entry in line.split('#')[0].split(';'):
            if not entry.strip():
                continue
            where = '%s:%d: ' % (path.name, number)
            parts = entry.split()
            if len(parts) != 2 or set(parts[1]) - FR_PHONEMES or len(parts[1]) > 40:
                raise SystemExit(where + 'not a word and its phonemes: %r' % entry)
            word, star, kind = parts[0].partition('*')
            if star:
                for end, pron in FR_ENDINGS[kind].items():
                    verbs.setdefault(fr_spell(word + end, where), parts[1] + pron)
            else:
                word = fr_spell(word, where)
                if out.get(word, parts[1]) != parts[1]:
                    raise SystemExit(where + '%s is there already, as %s' % (parts[0], out[word]))
                out[word] = parts[1]
    return {**verbs, **out}


def fr_header():
    """What lang/fra/engine/words.c is made with."""
    words, ends, section = fr_read(FRENCH / 'fr_words.txt'), {'an': set(), 'silent': set()}, None
    for number, line in enumerate((FRENCH / 'fr_ent.txt').read_text(encoding='utf-8').splitlines(), 1):
        line = line.split('#')[0].strip()
        if line.startswith('['):
            section = ends[line.strip('[]')]
        else:
            for word in line.split():
                where = 'fr_ent.txt:%d: ' % number
                if not word.endswith('ent') or word in section:
                    raise SystemExit(where + 'not in -ent, or there already: %s' % word)
                section.add(word)
    lines = table('fr_words', 'The words the French engine gets wrong; TVTTS_EXT_WORDS.', words)
    for name, about, key in (('fr_ent', 'Words in -ent, not -ment, that sound it.', 'an'),
                             ('fr_ment', 'Verbs in -ment, which do not.', 'silent')):
        lines += ['', '/* %s */' % about, 'static const char *const g_%s[] = {' % name]
        lines += ['    "%s",' % w for w in sorted(fr_spell(w, '') for w in ends[key])] + ['};']
    return len(words), '\n'.join(lines) + '\n'


def table(name, about, words):
    lines = ['/* Generated by tools/gen_words.py from %s.txt -- do not edit by hand.' % name,
             ' * %s  Sorted, for a binary search. */' % about,
             'static const TvWord g_%s[] = {' % name]
    lines += ['    { "%s", "%s" },' % x for x in sorted(words.items())]
    return lines + ['};']


def main():
    words = {name: read(DATA / (name + '.txt')) for name, _ in LISTS}
    longest = max(len(w) for d in words.values() for w in d)
    stale = False
    for name, about in LISTS:
        lines = table(name, about, words[name])
        if name == 'en_words':
            lines += ['', '/* The longest word in either list. */',
                      '#define TV_WORDS_LONGEST %d' % longest]
        path, text = DATA / (name + '.h'), '\n'.join(lines) + '\n'
        if not path.exists() or path.read_text(encoding='ascii') != text:
            stale = True
            if '--check' in sys.argv:
                print('%s is not what tools/gen_words.py makes of %s.txt' % (path.name, name))
            else:
                path.write_text(text, encoding='ascii')
        print('%s: %d words' % (name, len(words[name])))
    count, text = fr_header()
    path = FRENCH / 'fr_words.h'
    if not path.exists() or path.read_text(encoding='ascii') != text:
        stale = True
        if '--check' in sys.argv:
            print('fr_words.h is not what tools/gen_words.py makes of fr_words.txt and fr_ent.txt')
        else:
            path.write_text(text, encoding='ascii')
    print('fr_words: %d words' % count)
    return 1 if stale and '--check' in sys.argv else 0


if __name__ == '__main__':
    sys.exit(main())
