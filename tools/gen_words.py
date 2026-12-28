#!/usr/bin/env python3
"""Compile the word lists into the tables of src/engine/words.c, lang/fra/engine/words.c,
lang/deu/engine/words.c, lang/ita/engine/better.c and lang/spa/port/symbols_es.c.

    python tools/gen_words.py            write the headers beside the lists
    python tools/gen_words.py --check    only say whether they are up to date

A line is a word and how it is said, in the phonemes tvtts_add_lexicon takes, or for French
those of its stage 1; # starts a comment.  Several words can share a line, with semicolons
between the entries.

In French an entry can be the beginning of a verb: "amen*er AM@N" is amener, amenez, amenons
and the rest, and FR_ENDINGS has the endings.  A word that is there by itself comes first.

In Spanish, whose letter rules are good, a word has another spelling in place of phonemes.
In Italian a word is written as it sounds, with a few capitals; see it_words.txt.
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


SPANISH = Path(__file__).resolve().parent.parent / 'lang' / 'spa' / 'data'


def es_header():
    """What lang/spa/port/symbols_es.c is made with: words and spellings in cp1252."""
    words = {}
    for number, line in enumerate((SPANISH / 'es_words.txt').read_text(encoding='utf-8').splitlines(), 1):
        for entry in line.split('#')[0].split(';'):
            if not entry.strip():
                continue
            where = 'es_words.txt:%d: ' % number
            parts = entry.split()
            if len(parts) != 2 or not re.fullmatch('[^\\W\\d_]+(-[^\\W\\d_]+)?', parts[0]):
                raise SystemExit(where + 'not a word and its spelling: %r' % entry)
            if len(parts[0]) > 23 or parts[0] not in (parts[0].lower(), parts[0].upper()):
                raise SystemExit(where + 'too long, or neither small nor capitals: %s' % parts[0])
            if parts[0] in words:
                raise SystemExit(where + '%s is there already' % parts[0])
            words[parts[0]] = parts[1].replace('_', ' ')

    def octal(text):
        return ''.join(chr(b) if b < 128 else '\\%03o' % b for b in text.encode('cp1252'))
    pairs = sorted(words.items(), key=lambda x: x[0].encode('cp1252'))
    lines = ['/* Generated by tools/gen_words.py from es_words.txt -- do not edit by hand.',
             ' * Words and spellings that Spanish reads right; TVTTS_EXT_WORDS.  Sorted. */',
             'static const TvWord g_es_words[] = {']
    lines += ['    { "%s", "%s" },' % (octal(w), octal(s)) for w, s in pairs]
    return len(words), '\n'.join(lines + ['};']) + '\n'


GERMAN = Path(__file__).resolve().parent.parent / 'lang' / 'deu' / 'data'
DE_PHONEMES = set("@AEIOUWYCaehiouypdfgbwkv" "BDFGHJKLMNPRSTVXZQcjtqrsxz~'")
DE_LETTERS = str.maketrans({'\xc4': '[', '\xd6': '\\', '\xdc': ']', '\xdf': '^'})


def de_header():
    """What lang/deu/engine/words.c is made with: words in the letters of the engine's stage 1."""
    words = {}
    for number, line in enumerate((GERMAN / 'de_words.txt').read_text(encoding='utf-8').splitlines(), 1):
        for entry in line.split('#')[0].split(';'):
            if not entry.strip():
                continue
            where = 'de_words.txt:%d: ' % number
            parts = entry.split()
            if len(parts) != 2:
                raise SystemExit(where + 'not a word and its phonemes: %r' % entry)
            word, pron = parts
            kind = word[-1] if word[-1] in '*+' else ' '
            # sharp s has no capital that a program can be sure of
            word = ''.join(c if c == '\xdf' else c.upper() for c in word.rstrip('*+')).translate(DE_LETTERS)
            pron = pron.replace('Ts', 't').replace('Ds', 'j')
            if not re.fullmatch(r'[A-Z\[\\\]^]{1,31}', word):
                raise SystemExit(where + 'not a word: %s' % parts[0])
            if set(pron) - DE_PHONEMES or len(pron) > 40 or pron.count("'") > 1:
                raise SystemExit(where + 'not a pronunciation: %s %s' % (parts[0], pron))
            if word in words and words[word] != (kind, pron):
                raise SystemExit(where + '%s is there already, as %s' % (parts[0], words[word][1]))
            words[word] = kind, pron
    lines = ['/* Generated by tools/gen_words.py from de_words.txt -- do not edit by hand.',
             ' * The words the German engine gets wrong; TVTTS_EXT_WORDS.  Sorted.  The first letter of',
             ' * the phonemes is the kind of endings that the word can have. */',
             'static const TvWord g_de_words[] = {']
    lines += ['    { "%s", "%s%s" },' % (w.replace('\\', '\\\\'), k, p) for w, (k, p) in sorted(words.items())]
    return len(words), '\n'.join(lines + ['};']) + '\n'


ITALIAN = Path(__file__).resolve().parent.parent / 'lang' / 'ita' / 'data'
IT_ACCENTS = {'\u0300': '`', '\u0301': '`'}


def it_phonemes(said, where):
    """What the engine's stage 1 has for a word as it_words.txt writes it."""
    if not re.fullmatch("[abdefgiklmnoprstuvwzjCGSLNZEO']+", said) or said.count("'") > 1:
        raise SystemExit(where + 'not a pronunciation: %s' % said)
    said = said.replace('ddz', '1').replace('dz', '2').replace('tts', '3').replace('ts', '4')
    s = re.sub("(?<=[ieE])(r)(?='?[ie])", 'Q', re.sub("(?<=[ieE]')(r)(?=[ie])", 'Q', said))
    s = re.sub('n(?=[gk])', '5', s).replace('rr', '6')
    s = re.sub('L(?=[aeouEO])', '7', s)
    s = re.sub('N(?=[aeouEO])', '8', s)
    made = {'a': 'A', 'e': 'E', 'E': 'a', 'i': 'I', 'o': 'O', 'O': 'o', 'u': 'U', 'j': 'Y', 'w': 'W',
            'r': 'rR', '6': 'rRrRr', 'Q': 'r', '5': 'n', '1': 'qqZ', '2': 'qZ', '3': 'ttS', '4': 'tS',
            'S': 's', 'Z': 'z', '7': 'jY', '8': 'gY', 'L': 'j', 'N': 'g', "'": "'"}
    s = s.replace('CC', '9')
    s = s.replace('GG', '0')
    out = ''.join({'9': 'tts', '0': 'JJz', 'C': 'ts', 'G': 'Jz'}.get(c, made.get(c, c.upper())) for c in s)
    # a consonant at the end lets go of its breath, but for the R, which the engine sees to
    return out + ('@' if out[-1] not in "AEIOUaoYR'" else '')


def it_letters(word, where):
    out = ''.join(IT_ACCENTS.get(c, c.upper()) for c in unicodedata.normalize('NFD', word))
    if not re.fullmatch('[A-Z`]+', out) or len(out) > 27:
        raise SystemExit(where + 'not a word: %s' % word)
    return out


def it_header():
    """What lang/ita/engine/better.c is made with: the words, and the endings."""
    words = {}
    for number, line in enumerate((ITALIAN / 'it_words.txt').read_text(encoding='utf-8').splitlines(), 1):
        for entry in line.split('#')[0].split(';'):
            if not entry.strip():
                continue
            where = 'it_words.txt:%d: ' % number
            parts = entry.split()
            if len(parts) != 2:
                raise SystemExit(where + 'not a word and how it is said: %r' % entry)
            star = parts[0].endswith('*')
            for end in 'oaie' if star else ('',):
                word = it_letters(parts[0].rstrip('*') + end, where)
                if word in words and not star:
                    raise SystemExit(where + '%s is there already' % word)
                words.setdefault(word, it_phonemes(parts[1] + end, where))
    lines = table('it_words', 'The words the Italian engine gets wrong; TVTTS_EXT_WORDS.', words)
    return len(words), '\n'.join(lines) + '\n'


def it_endings():
    kinds, now = {'stress': [], 'open': [], 'closed': []}, None
    for line in (ITALIAN / 'it_endings.txt').read_text(encoding='ascii').splitlines():
        line = line.split('#')[0].strip()
        if line.startswith('['):
            now = kinds[line.strip('[]')]
        elif line:
            now += line.split()
    pairs = [(x.upper(), '+') for x in kinds['open']] + [(x.upper(), '-') for x in kinds['closed']]
    for x in kinds['stress']:
        if not re.fullmatch(r'\^?[a-z]*[A-Z][a-z]*', x):
            raise SystemExit('it_endings.txt: one capital, please: %s' % x)
    if len({k for k, _ in pairs}) != len(pairs) or not all(re.fullmatch(r'\^?[A-Z]+', k) for k, _ in pairs):
        raise SystemExit('it_endings.txt: an ending is there twice, or has something else in it')
    lines = ['/* Generated by tools/gen_words.py from it_endings.txt -- do not edit by hand.',
             ' * Endings, and before each a plus if its E or O is open; TVTTS_EXT_VOWELS.  Sorted. */',
             'static const char *const g_it_endings[] = {']
    lines += ['    "%s%s",' % (q, k) for k, q in sorted(pairs)]
    lines += ['};', '', '/* Endings, and before each how far from the end the vowel with the stress is, 1 for the last',
              ' * letter; TVTTS_EXT_WORDS.  Sorted. */', 'static const char *const g_it_stress[] = {']
    stress = [(x.upper(), len(x) - re.search('[A-Z]', x).start()) for x in kinds['stress']]
    if len({k for k, _ in stress}) != len(stress) or max(n for _, n in stress) > 9:
        raise SystemExit('it_endings.txt: a stress is there twice, or too far from the end')
    lines += ['    "%d%s",' % (n, k) for k, n in sorted(stress)]
    return len(pairs) + len(kinds['stress']), '\n'.join(lines + ['};']) + '\n'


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
    for (count, text), path, of in (
            (fr_header(), FRENCH / 'fr_words.h', 'fr_words.txt and fr_ent.txt'),
            (es_header(), SPANISH / 'es_words.h', 'es_words.txt'),
            (de_header(), GERMAN / 'de_words.h', 'de_words.txt'),
            (it_header(), ITALIAN / 'it_words.h', 'it_words.txt'),
            (it_endings(), ITALIAN / 'it_endings.h', 'it_endings.txt')):
        if not path.exists() or path.read_text(encoding='ascii') != text:
            stale = True
            if '--check' in sys.argv:
                print('%s is not what tools/gen_words.py makes of %s' % (path.name, of))
            else:
                path.write_text(text, encoding='ascii')
        print('%s: %d words' % (path.stem, count))
    return 1 if stale and '--check' in sys.argv else 0


if __name__ == '__main__':
    sys.exit(main())
