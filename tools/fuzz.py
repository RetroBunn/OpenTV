"""Compare one language's C with its DLL on made-up text.

The corpora in tests/ were written by hand, and what a person thinks to write
leaves whole tables unread.  This makes its inputs instead.  The words come out
of the engine itself -- Italian's two packed dictionaries and its list of words
known by their stress, German's packed list of words and its dictionaries of
prefixes, stems and endings, French's packed dictionary and its abbreviations --
so every one of them gets said sooner or later,
and around them go numbers, dates, times, abbreviations, acronyms, punctuation,
stray bytes, host escapes and, for some inputs, a mail header in mode 4, words
given in phonemes, or entries added to the lexicon.  The voice, rate, pitch,
volume and sampling rate are drawn as well.

Each input is said by build/check/tvh.exe, which drives the original, and by
the language's hook build, which has the C in place of it, and the two have to
agree to the byte.  An input the original crashes on is counted apart and not
held against the C.

Usage: python tools/fuzz.py [--lang it|de|fr] [-n COUNT] [--seed S] [-j N]
                            [--keep DIR] [--hook EXE] [--cover FILE]

--hook build/check/tv64.exe, or tv.exe, puts the library itself to the test.

Input S+k is the same every time, so a seed that fails can be run again with
-n 1.  --cover writes the blocks the original ran, merged, for covreport.
"""
import argparse
import concurrent.futures as cf
import hashlib
import os
import random
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import difftest  # noqa: E402
import pe32  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TVH = os.path.join(ROOT, "build", "check", "tvh.exe")
LANG = "it"
DLL = BLOCKS = None


def set_lang(lang):
    """Point everything at one language; the default hook build for it."""
    global LANG, DLL, BLOCKS
    LANG = lang
    DLL = os.path.join(ROOT, "TruVoice", "CGRM_%s.DLL" % lang.upper())
    BLOCKS = os.path.join(ROOT, "work", "cgrm_" + lang, "blocks.txt")
    if lang in ("de", "fr"):
        g = globals()
        for name in ("ABBR", "MONTHS", "CAPS", "SMALL", "PHON", "MAIL", "ODD_TLD",
                     "LETTERS"):
            g[name] = g[lang.upper()][name]
        for name in ("number", "dress", "nonsense", "odd_runs"):
            g[name] = g[lang + "_" + name]
        if lang == "fr":
            g["phonemes"] = fr_phonemes
    return os.path.join(ROOT, "build", "check", "tvh_hook_%s.exe" % lang)


def cstr(img, a):
    s = bytearray()
    while img.u8(a):
        s.append(img.u8(a))
        a += 1
    return s.decode("latin-1")


def packed(img, base):
    """One packed dictionary: three letters to two bytes."""
    out = []
    end = img.u32(base + 4 * 26)
    for first in range(26):
        tab, nxt = img.u32(base + 4 * first), img.u32(base + 4 * (first + 1))
        for n in range((nxt - tab) // 4):
            if tab + 4 * n + 4 > end:
                break
            p, stop = img.u32(tab + 4 * n), img.u32(tab + 4 * n + 4)
            nbytes = (n * 5 + 7) // 8
            # what the engine's unpacking table takes, see Stage1_Dict
            mode = 2 if n == 0 else (n - 1) % 3
            used = {0: (n - 1) // 3 * 2, 1: (n - 1) // 3 * 2 + 1,
                    2: n // 3 * 2 - 1}[mode] if n else 0
            while p < stop and p < img.base + len(img.mem) - 40:
                head = img.u8(p) & 0xF
                if n:
                    key = [img.u8(p + 1 + i) for i in range(nbytes + 1)]
                    letters = []
                    for i in range(n):
                        b = i // 3 * 2
                        if i % 3 == 0:
                            v = key[b] & 0x1F
                        elif i % 3 == 1:
                            v = (key[b] >> 3 & 0x1C) | (key[b + 1] & 3)
                        else:
                            v = key[b + 1] >> 2 & 0x1F
                        letters.append(chr(0x40 + v))
                else:
                    letters = []
                out.append(chr(0x41 + first) + "".join(letters))
                p += (img.u8(0x10048960 + mode * 17 + head) + used + 1
                      if head else used + 4)
    return [w for w in out if w.isalpha()]


def stress_words(img):
    out = []
    for i in range(26):
        a = img.u32(0x100533C0 + 4 * i)
        if not img.base <= a < img.base + len(img.mem):
            continue
        while img.u32(a) < 99:
            out.append(cstr(img, a + 4))
            a += 0x1C
    return out


ABBR = ("sig. sig.ra dott. prof. avv. ing. ecc. p.es. c.a. tel. n. pag. vol. "
        "art. km kg cm mm mq ml lt hl gr cl g m l h min sec s.p.a. s.r.l. a.C. "
        "d.C. S.p.A. ca. cfr. fig. cap. gen. col. ten. cap. sen. on. mons. don "
        "S. SS. St. v. vs. p. pp. mr. mrs. nr. int. est. nord. sud lun. mar. "
        "mer. gio. ven. sab. dom. gen. feb. apr. mag. giu. lug. ago. set. ott. "
        "nov. dic. Lit. L. $ % & + = # * / @").split()
MONTHS = ("gennaio febbraio marzo aprile maggio giugno luglio agosto settembre "
          "ottobre novembre dicembre").split()
CAPS = "USA ONU RAI FIAT CGIL TV CD PC IBM BMW KGB CEE NATO IVA ISTAT".split()


def number(r):
    k = r.randrange(16)
    n = r.choice([r.randrange(10), r.randrange(100), r.randrange(1000),
                  r.randrange(10 ** 6), r.randrange(10 ** 10)])
    d, m, y = r.randrange(1, 33), r.randrange(1, 14), r.randrange(1900, 2100)
    if k == 0:
        return str(n)
    if k == 1:
        return "{:,}".format(n).replace(",", ".")
    if k == 2:
        return "%d,%d" % (n, r.randrange(1000))
    if k == 3:
        return "%d%s%d%s%s" % (d, r.choice("-/."), m, r.choice("-/."),
                               r.choice([str(y), "%02d" % (y % 100)]))
    if k == 4:
        return "%d %s %s" % (d, r.choice(MONTHS), r.choice([str(y), ""]))
    if k == 5:
        return "%d:%02d%s" % (r.randrange(26), r.randrange(62),
                              r.choice(["", ":%02d" % r.randrange(60)]))
    if k == 6:
        return "%d/%d" % (r.randrange(1, 12), r.randrange(1, 22))
    if k == 7:
        return "%d%s" % (r.randrange(1, 3000), r.choice("\xba\xaa"))
    if k == 8:
        return "%d%%" % n
    if k == 9:
        return r.choice(["L. ", "Lit. ", "$", "$ ", "\xa3"]) + str(n)
    if k == 10:
        return "%d %s" % (n, r.choice(["km", "kg", "cm", "g", "m", "l", "h",
                                       "min", "sec", "mq", "\xb0"]))
    if k == 11:
        return "0" * r.randrange(1, 4) + str(n)
    if k == 12:
        return "%d-%d-%d" % (r.randrange(100), r.randrange(1000),
                             r.randrange(10000))
    if k == 13:
        return "%d h" % r.randrange(26)
    if k == 14:
        return "%d'%d" % (r.randrange(60), r.randrange(60))
    return "(0%d) %d" % (r.randrange(100), r.randrange(10 ** 7))


def roman(r):
    return "".join(r.choice("IVXLCDM") for _ in range(r.randrange(1, 6)))


def dress(r, w):
    k = r.randrange(12)
    w = w.lower()
    if k == 0:
        return w.upper()
    if k == 1:
        return w.capitalize()
    if k == 2 and w[-1] in "aeiou":
        acc = dict(zip("aeiou", "\xe0\xe8\xec\xf2\xf9"))
        return w[:-1] + acc[w[-1]]
    if k == 3 and w[-1] in "aeiou":
        return w + "'"
    if k == 4 and w[0] in "aeiou":
        return r.choice(["l'", "un'", "d'", "dell'", "c'", "s'", "all'"]) + w
    if k == 5:
        i = r.randrange(len(w))
        return w[:i] + r.choice("\xe0\xe1\xe8\xe9\xec\xf2\xf3\xf9\xfc\xf1\xe7`'1~") + w[i:]
    return w


def nonsense(r):
    s = ""
    for _ in range(r.randrange(1, 5)):
        s += r.choice(["", "b", "c", "ch", "d", "f", "g", "gh", "gl", "gn",
                       "l", "m", "n", "p", "qu", "r", "s", "sc", "sch", "str",
                       "t", "tr", "v", "z", "bb", "cc", "gg", "ll", "mm", "nn",
                       "rr", "ss", "tt", "zz", "cq", "h", "j", "k", "w", "x",
                       "y"])
        s += r.choice(["a", "e", "i", "o", "u", "ia", "ie", "io", "iu", "uo",
                       "ua", "ai", "ei", "oi", "au", "eu", "\xe0", "\xe8",
                       "\xec", "\xf2", "\xf9"])
        s += r.choice(["", "", "", "n", "r", "l", "s", "m"])
    return s


def odd_runs(r, k):
    if k == 0:
        return "".join(r.choice("bcdfghklmnprstvz")
                       for _ in range(r.randrange(2, 12)))
    return "".join(r.choice("aeiou\xe0\xec") for _ in range(r.randrange(2, 22)))


LETTERS = ("abcdefghilmnopqrstuvz", "BCDFGLMNPRSTVZAEIO", "abcdefghijlmnopqrstuvz")
ODD_TLD = [".it", ".exe", ""]


def odd(r):
    """Things nobody writes, that a screen reader reads all the same."""
    k = r.randrange(9)
    if k < 2:
        return odd_runs(r, k)
    if k == 2:
        return "".join(nonsense(r) for _ in range(r.randrange(4, 18)))
    if k == 3:
        return ", ".join(r.choice(LETTERS[0])
                         for _ in range(r.randrange(8, 24)))
    if k == 4:
        return str(r.randrange(10 ** 30))
    if k == 5:
        return r.choice("-=_*.,;:!?/|<>~#@&%$") * r.randrange(1, 40)
    if k == 6:
        return "".join(chr(r.randrange(32, 256)) for _ in range(r.randrange(1, 14)))
    if k == 7:
        return r.choice(["http://www.", "c:\\", ""]) + nonsense(r) + r.choice(
            ["@", ".", "\\", "/", "_"]) + nonsense(r) + r.choice(ODD_TLD)
    return r.choice(words_en) if r.random() < .5 else (
        nonsense(r).upper() + r.choice("0123456789") + nonsense(r))


words_en = ("backspace enter shift control windows delete escape tab caps lock "
            "file edit view help button checkbox link list menu internet "
            "explorer desktop computer software hardware mouse").split()


def escape(r):
    k = r.randrange(9)
    e = "\x1b["
    if k == 0:
        return e + "%dv" % r.randrange(12)
    if k == 1:
        return e + "%dr" % r.choice([60, 100, 150, 180, 200, 240, 50, 400])
    if k == 2:
        return e + "%dp" % r.choice([0, 50, 80, 120, 200, 400])
    if k == 3:
        return e + "%d%s" % (r.randrange(8), r.choice("IPNAlgsbt"))
    if k == 4:
        return e + r.choice("0123") + r.choice("PIEb")
    if k == 5:
        return e + "%d;%d%s" % (r.randrange(300), r.randrange(300),
                                r.choice("lpr!/"))
    if k == 6:
        return e + r.choice("xXiFCHm")
    if k == 7:
        return r.choice(["\x01", "\x7f", "\x80", "\x93", "\x94", "\x85", "\t",
                         "\x0c"])
    return e + "".join(r.choice("0123456789;:!/[abcPNv") for _ in range(4))


PHON = "AEIOUaeiouBCDFGKLMNPRSTVZWYbdfgjlnqrstwyz3@|~"
SMALL = ["il", "la", "lo", "i", "gli", "le", "un", "una", "di",
         "a", "da", "in", "con", "su", "per", "tra", "e",
         "\xe8", "non", "che", "chi", "cosa", "come", "dove",
         "quando", "perch\xe9", "quale", "quanto", "se", "ma"]
MAIL = (" <x.y@z.it>\n", ["Mario Rossi <mario.rossi@ditta.it>", "a.b@c.it (Aldo)"],
        "niente", "c@d.it")


def phonemes(r):
    return ("\x1b[0N" if r.random() < .3 else "") + "{" + "".join(
        r.choice(PHON) + r.choice(["", "", "1", "2"])
        for _ in range(r.randrange(2, 9))) + "}"


def sentence(r, words):
    out = []
    for _ in range(r.randrange(1, 14)):
        k = r.random()
        if k < .66:
            t = dress(r, r.choice(words))
        elif k < .74:
            t = nonsense(r)
        elif k < .84:
            t = number(r)
        elif k < .88:
            t = r.choice(ABBR)
        elif k < .90:
            t = r.choice(CAPS) if r.random() < .6 else "".join(
                r.choice(LETTERS[1]) + r.choice(["", "."])
                for _ in range(r.randrange(1, 6)))
        elif k < .92:
            t = roman(r)
        elif k < .93:
            t = odd(r)
        elif k < .95:
            t = r.choice(LETTERS[2]) + r.choice(["", ".", ")"])
        elif k < .965:
            t = escape(r)
        else:
            t = r.choice(SMALL)
        out.append(t)
        out.append(r.choice([" "] * 14 + [", ", "; ", ": ", " - ", " (", ") ",
                                          "/", "'", '"', "  ", "\r\n", ".",
                                          "..."]))
    return "".join(out).rstrip(" ,;:-(/") + r.choice(
        [".", ".", ".", "?", "!", ":", "", "...", "?!", ";"])


def make(seed, words):
    r = random.Random(seed)
    opts = []
    if r.random() < .5:
        opts += ["-v", str(r.randrange(10))]
    if r.random() < .35:
        opts += ["-s", str(r.choice([50, 60, 80, 100, 118, 130, 170, 190, 200,
                                     220, 235, 250]))]
    if r.random() < .25:
        # (a pitch of nought is divided by in CGRM_FR.DLL)
        opts += ["-p", str(r.choice([60 if LANG == "fr" else 0, 50, 70, 90, 140,
                                     220, 400]))]
    if r.random() < .15:
        opts += ["-V", str(r.choice([0, 2000, 10000, 30000, 50000, 65535]))]
    if r.random() < .25:
        opts.append("-8")
    if r.random() < .15:
        opts.append("-P0")
    if r.random() < .15:
        opts.append("-T0")
    if r.random() < .1:
        opts.append("-i")
    if r.random() < .1:
        for _ in range(r.randrange(1, 4)):
            w = r.choice(words).upper()
            opts += ["-L", "%s=%s" % (w, "".join(
                r.choice("aeiouAEIOUBDFGKLMNPRSTVZ")
                for _ in range(r.randrange(2, 8))))]
    text = " ".join(sentence(r, words) for _ in range(r.randrange(1, 5)))
    if r.random() < .12:
        opts += ["-M", "4"]
        if "-P0" not in opts and r.random() < .7:
            opts.append("-P0")
        # the first line decides whether this is a message at all
        head = r.choice(["Received:", "Return-Path:", "Message-Id:", "Xref:",
                         "From", "X-Nothing:"]) + MAIL[0]
        for h in ("From", "To", "Subject", "Date", "Cc", "Bcc", "X-Mailer"):
            # (in French it is read as "De", which the original takes for a
            # numeral, and says what is on its stack after an abbreviation)
            if r.random() < .6 and not (LANG == "fr" and h == "From"):
                head += "%s: %s\n" % (h, r.choice(MAIL[1] + [
                    "Thu, 3 Mar 1994 12:34:56 +0100", "3 Mar 94 1:02:03",
                    "19 Dec 1995", "" if h == "X-Mailer" else MAIL[2],
                    sentence(r, words)]))
        quoted = "".join(r.choice(["> ", ">", "| ", ": ", "", "+ "]) +
                         sentence(r, words) + "\n"
                         for _ in range(r.randrange(5)))
        text = head + r.choice(["\n", ".\n", ""]) + quoted + text
    elif r.random() < .03:
        # (no From: in French, as above)
        text = (text[:20] + "\x1b[4XReceived: a b\n%s: %s\n\n" % (
            "Subject" if LANG == "fr" else "From", MAIL[3]) + text[20:])
    elif r.random() < .1:
        text = phonemes(r) + " " + text
    data = text.encode("cp1252", "replace")
    if LANG == "fr":
        # letters that are all Roman numerals and not one, or one with an e after
        # it: CGRM_FR.DLL says whatever is on its stack
        data = re.sub(rb"(?<![A-Za-z\xc0-\xff])[IVXLCDM]+e?(?![A-Za-z\xc0-\xff])",
                      fr_roman, data)
        # phonemes to the end of the text, accented letters and all
        data = re.sub(rb"\x1b\[1I(?![^\x1b]*\x1b\[0I)", b"\x1b[0I", data)
    if LANG in ("de", "fr"):
        # TextIn_ReadEscape in CGRM_DE.DLL has room for an escape of nineteen
        # characters, and the next two go over its return address; French's is
        # the same
        data = re.sub(rb"(\x1b\[[^A-Za-z]{15})(?=[^A-Za-z])", rb"\1r", data)
    return opts, data


# ---- German ------------------------------------------------------------------

def de_words(img):
    """The packed list of words, and the dictionaries of morphs: by themselves,
    and a few thousand joined the ways German joins them."""
    out = []
    T = img.u32(0x1004E99C)
    last = img.u32(T + 4 * 26)
    for li in range(26):
        tab, nxt = img.u32(T + 4 * li), img.u32(T + 4 * (li + 1))
        for n in range(0, 32):
            if tab + 4 * n + 4 > last or tab + 4 * n >= nxt:
                break
            p, stop = img.u32(tab + 4 * n), img.u32(tab + 4 * n + 4)
            # how many bytes the letters take, and the state they end in
            state, k = 1, 0
            for _ in range(n):
                state = {1: 2, 2: 0, 0: 1}[state]
                if state:
                    k += 1
            if state == 2:
                k -= 1
            while p < stop:
                m = img.u8(p) & 0x1F
                key = [img.u8(p + 1 + i) for i in range(k + 2)]
                key[0] &= 0xFC
                word = chr(0x41 + li)
                for i in range(n):
                    b = i // 3 * 2
                    if i % 3 == 0:
                        v = key[b] >> 2 & 0x1F
                    elif i % 3 == 1:
                        v = key[b + 1] & 0x1F
                    else:
                        v = (key[b + 1] >> 3 & 0x1C) | (key[b + 2] & 3)
                    word += chr(0x40 + v)
                out.append(word)
                st = 1 if n == 0 else state
                p += (img.u8(0x1004E938 + st * 33 + m) + k) if m else k + 3
    morphs = {}
    for kind in (2, 3, 4, 5, 6):
        t = img.u32(0x1004E9B8 + 4 * kind)
        h = [img.u16(t + 2 * i) for i in range(5)]
        for i in range(h[0]):
            e = t + img.u16(t + h[2] + 2 * i)
            w = "".join(chr(img.u8(e + 2 + j)) for j in range(img.u8(e + 1)))
            if w.isalpha():
                morphs.setdefault(kind, []).append(w)
    r = random.Random(7)
    joined = []
    pre, stem = morphs.get(5, []), list(out)
    end = morphs.get(4, []) + morphs.get(6, [])
    for _ in range(6000):
        w = r.choice(stem)
        if r.random() < .5 and pre:
            w = r.choice(pre) + w
        if r.random() < .5 and end:
            w += r.choice(end)
        if r.random() < .35:
            w += r.choice(["", "", "S", "EN", "ER"]) + r.choice(stem)
        joined.append(w)
    for kind in morphs:
        out += morphs[kind]
    return out + joined


DE = {
    "ABBR": ("hr. fr. dr. prof. ing. dipl. usw. z.B. d.h. u.a. bzw. ca. vgl. "
             "evtl. ggf. inkl. exkl. st. str. nr. tel. km kg cm mm m g l h min "
             "sek mrd mio dm pf. fr. sfr. km/h m\xb2 v.Chr. n.Chr. Abb. Abs. "
             "Art. Aufl. Bd. S. Jh. Jan. Feb. M\xe4r. Apr. Jun. Jul. Aug. Sep. "
             "Okt. Nov. Dez. Mo. Di. Mi. Do. Fr. Sa. So. GmbH AG KG e.V. "
             "Hauptstr. Telefonnr. $ % & + = # * / @").split(),
    "MONTHS": ("Januar Februar M\xe4rz April Mai Juni Juli August September "
               "Oktober November Dezember").split(),
    "CAPS": ("USA UNO ARD ZDF ADAC BMW VW AEG TV CD PC IBM KGB EG NATO DGB "
             "SPD CDU FDP GMBH").split(),
    "SMALL": ("der die das den dem des ein eine einen einem und oder aber in "
              "im am zu zum zur von vom mit bei nach aus auf f\xfcr \xfcber "
              "nicht ist sind war ich du er sie es wir ihr wer was wo wie wann "
              "warum welche da\xdf wenn um bis seit").split(),
    "PHON": "AEIOUYCWaeiouyphdfgBDGPTKLMNRrFVSZszxXHJclmn~@Qqjtbkvw|",
    "MAIL": (" <x.y@z.de>\n", ["Hans Meier <hans.meier@firma.de>", "a.b@c.de (Otto)"],
             "nichts", "c@d.de"),
    "ODD_TLD": [".de", ".exe", ""],
    "LETTERS": ("abcdefghijklmnopqrstuvwxyz\xe4\xf6\xfc\xdf", "BCDFGHKLMNPRSTVWZAEIOU",
                "abcdefghijklmnopqrstuvwxyz\xe4\xf6\xfc"),
}


def de_odd_runs(r, k):
    if k == 0:
        return "".join(r.choice("bcdfghjklmnpqrstvwxz\xdf")
                       for _ in range(r.randrange(2, 12)))
    return "".join(r.choice("aeiouy\xe4\xf6\xfc") for _ in range(r.randrange(2, 22)))


def de_number(r):
    k = r.randrange(16)
    n = r.choice([r.randrange(10), r.randrange(100), r.randrange(1000),
                  r.randrange(10 ** 6), r.randrange(10 ** 10)])
    d, m, y = r.randrange(1, 33), r.randrange(1, 14), r.randrange(1900, 2110)
    if k == 0:
        return str(n)
    if k == 1:
        return "{:,}".format(n).replace(",", r.choice(". "))
    if k == 2:
        return "%d,%d" % (n, r.randrange(1000))
    if k == 3:
        return "%s%d%s%d%s%s" % (r.choice(["", "am ", "der ", "den ", "vom "]), d,
                                 r.choice("-/."), m, r.choice("-/."),
                                 r.choice([str(y), "%02d" % (y % 100), ""]))
    if k == 4:
        return "%s%d. %s %s" % (r.choice(["", "am ", "der ", "dem ", "des "]), d,
                                r.choice(MONTHS), r.choice([str(y), ""]))
    if k == 5:
        return "%d%s%02d%s" % (r.randrange(26), r.choice(":."), r.randrange(62),
                               r.choice(["", " Uhr", ":%02d" % r.randrange(60)]))
    if k == 6:
        return "%d/%d" % (r.randrange(1, 12), r.randrange(1, 22))
    if k == 7:
        return "%s%d." % (r.choice(["", "der ", "dem ", "am ", "die ", "eines "]),
                          r.randrange(1, 3000))
    if k == 8:
        return "%d%s%%" % (n, r.choice(["", " "]))
    if k == 9:
        return r.choice(["DM ", "Fr. ", "$", "$ ", "\xa3"]) + str(n)
    if k == 10:
        return "%d %s" % (n, r.choice(["km", "kg", "cm", "g", "m", "l", "h", "min",
                                       "sek", "Mio", "Mrd", "Mio DM", "Mrd. DM",
                                       "\xb0", "Pf.", "DM", "Mark"]))
    if k == 11:
        return "0" * r.randrange(1, 4) + str(n)
    if k == 12:
        return "%d-%d-%d" % (r.randrange(100), r.randrange(1000),
                             r.randrange(10000))
    if k == 13:
        return "%d Uhr%s" % (r.randrange(26), r.choice(["", " %d" % r.randrange(60)]))
    if k == 14:
        return "%05d %s" % (r.randrange(10 ** 5), r.choice(["Berlin", "Bonn"]))
    return "(0%d) %d" % (r.randrange(100), r.randrange(10 ** 7))


def de_dress(r, w):
    k = r.randrange(14)
    w = w.lower()
    if r.random() < .45:
        for a, b in (("ae", "\xe4"), ("oe", "\xf6"), ("ue", "\xfc"), ("ss", "\xdf")):
            w = w.replace(a, b)
    if k == 0:
        return w.upper()
    if k < 6:
        return w.capitalize()
    if k == 6:
        return w + r.choice(["en", "e", "er", "es", "em", "s", "n", "t", "te",
                             "ung", "heit", "keit", "lich", "isch", "bar", "chen"])
    if k == 7:
        return r.choice(["ge", "be", "ver", "ent", "zer", "un", "an", "auf", "aus",
                         "ein", "vor", "\xfcber", "unter", "mi\xdf", "er"]) + w
    if k == 8:
        return w + r.choice(["strasse", "str.", "weg", "platz", "gasse", "allee",
                             "nr.", "graben", "'s", "'"])
    if k == 9:
        i = r.randrange(len(w))
        return w[:i] + r.choice("\xe4\xf6\xfc\xdf\xe9\xe0\xf1\xe7`'1~@") + w[i:]
    return w


def de_nonsense(r):
    s = ""
    for _ in range(r.randrange(1, 5)):
        s += r.choice(["", "b", "bl", "br", "c", "ch", "ck", "d", "f", "fl", "g",
                       "gr", "h", "j", "k", "kn", "l", "m", "n", "p", "pf", "ph",
                       "qu", "r", "rh", "s", "sch", "sp", "st", "str", "t", "th",
                       "tsch", "tz", "v", "w", "x", "y", "z", "zw"])
        s += r.choice(["a", "e", "i", "o", "u", "\xe4", "\xf6", "\xfc", "ei", "ai",
                       "au", "eu", "\xe4u", "ie", "aa", "ee", "oo", "ah", "eh",
                       "ieh", "oe", "ue", "ae", "y"])
        s += r.choice(["", "", "", "n", "r", "l", "s", "m", "ng", "nk", "ch", "ck",
                       "tz", "\xdf", "ss", "ll", "tt", "cht", "g", "d", "b"])
    return s


# ---- French ------------------------------------------------------------------

def fr_roman(m):
    """The same letters, small if the DLL would come to grief over them."""
    w = m.group(0)
    body = w[:-1] if w.endswith(b"e") else w
    if w == body and roman_value(body.decode("ascii")) > 0:
        return w
    return w.lower()


def roman_value(s):
    """Roman_Value in lang/fra/engine/number.c."""
    follow = {"C": "CILVX", "D": "CILVX", "I": "I", "L": "IVX", "M": "CDILMVX",
              "V": "I", "X": "IVX"}
    pairs = {"CD": 400, "CM": 900, "IV": 4, "IX": 9, "XC": 90, "XL": 40}
    one = {"C": 100, "D": 500, "I": 1, "L": 50, "M": 1000, "V": 5, "X": 10}
    total = i = 0
    while i < len(s):
        if s[i:i + 2] in pairs:
            total += pairs[s[i:i + 2]]
            i += 2
            continue
        if i + 1 < len(s) and s[i + 1] not in follow[s[i]]:
            return -1
        total += one[s[i]]
        i += 1
    return total


def fr_words(img):
    """The packed dictionary."""
    acc = {}
    for i in range(32):
        acc.setdefault((chr(img.u8(0x1004D2D8 + i)), chr(img.u8(0x1004D2B8 + i))),
                       chr(0xE0 + i))
    out = []
    T = 0x100509F0
    last = img.u32(T + 4 * 26)
    for li in range(26):
        tab, nxt = img.u32(T + 4 * li), img.u32(T + 4 * (li + 1))
        for n in range(0, 32):
            if tab + 4 * n + 4 > last or tab + 4 * n >= nxt:
                break
            p, stop = img.u32(tab + 4 * n), img.u32(tab + 4 * n + 4)
            state, k = 1, 0
            for _ in range(n):
                state = {1: 2, 2: 0, 0: 1}[state]
                if state:
                    k += 1
            if state == 2:
                k -= 1
            while p < stop:
                m = img.u8(p) & 0x1F
                key = [img.u8(p + 1 + i) for i in range(k + 2)]
                key[0] &= 0xFC
                word = chr(0x41 + li)
                for i in range(n):
                    b = i // 3 * 2
                    if i % 3 == 0:
                        v = key[b] >> 2 & 0x1F
                    elif i % 3 == 1:
                        v = key[b + 1] & 0x1F
                    else:
                        v = (key[b + 1] >> 3 & 0x1C) | (key[b + 2] & 3)
                    word += "'" if v == 0 else chr(0x40 + v) if v < 27 else chr(0x16 + v)
                out.append(word)
                st = 1 if n == 0 else state
                p += (img.u8(0x10053D88 + st * 33 + m) + k) if m else k + 3
    res = []
    for w in out:
        t = ""
        for c in w:
            if c in "12345" and t and (t[-1], c) in acc:
                t = t[:-1] + acc[t[-1], c]
            else:
                t += c
        res.append(t.lower())
    ends = ("", "s", "e", "es", "x", "ent", "er", "ez", "ons", "ait", "aient", "ment",
            "ant", "\xe9", "\xe9e", "\xe9s", "\xe8re", "eau", "eaux", "ette", "age",
            "tion", "ique")
    r = random.Random(7)
    return [w for w in res if w] + [
        r.choice(res) + r.choice(ends) for _ in range(4000)]


def fr_abbr(img):
    """The spellings of the abbreviations."""
    out = []
    for i in range(654):
        w = cstr(img, 0x1005B928 + 0x2C + img.u32(FR_ABBR + 4 * i))
        if w:
            out.append(w)
    return out


FR_ABBR = 0x1005AEF0
FR = {
    "ABBR": ("m. mm. mme mmes mlle mlles dr. pr. me st. ste etc. p. pp. ex. p.ex. "
             "c.-\xe0-d. cf. env. t\xe9l. n\xb0 av. bd. bld. pl. r. rte km kg cm mm "
             "m g l h min sec s. cl dl ml ha km/h m\xb2 m\xb3 f. ff. fr. ct. c. "
             "janv. f\xe9vr. avr. juil. sept. oct. nov. d\xe9c. lun. mar. mer. jeu. "
             "ven. sam. dim. av.J.-C. apr.J.-C. J.-C. S.A. S.A.R.L. Cie. vol. fig. "
             "chap. art. \xe9d. bibl. mgr. s.v.p. r.s.v.p. q.c.m. n.b. p.s. "
             "$ % & + = # * / @").split(),
    "MONTHS": ("janvier f\xe9vrier mars avril mai juin juillet ao\xfbt septembre "
               "octobre novembre d\xe9cembre").split(),
    "CAPS": ("USA ONU SNCF RATP EDF GDF TGV HLM PTT TVA PME TV PC BNP IBM BMW URSS "
             "OTAN CEE RER SMIC ANPE CGT UNESCO").split(),
    "SMALL": ("le la les l un une des du de \xe0 au aux et ou mais donc or ni car que "
              "qui quoi dont o\xf9 il elle on nous vous ils elles je tu me te se lui "
              "leur y en ne pas plus ce cet cette ces mon ton son ma ta sa mes tes "
              "ses notre votre est sont a ont \xe9tait si tr\xe8s bien six dix huit "
              "neuf cinq sept vingt cent deux trois quatre").split(),
    "PHON": "@AEIOQUabcdeioquBCDFGJKLMNPRSTVZWYhn~rxw_|",
    "MAIL": (" <x.y@z.fr>\n", ["Jean Dupont <jean.dupont@societe.fr>", "a.b@c.fr (Luc)"],
             "rien", "c@d.fr"),
    "ODD_TLD": [".fr", ".exe", ""],
    "LETTERS": ("abcdefghijklmnopqrstuvwxyz\xe9\xe8\xe0\xe7", "BDFGHJKNPQRSTWZAEOU",
                "abcdefghijklmnopqrstuvwxyz\xe9\xe0\xf4"),
}


def fr_phonemes(r):
    return "\x1b[1I" + "".join(
        r.choice(PHON) + r.choice(["", "", "", ":", '"', "1", "2", " ", ", "])
        for _ in range(r.randrange(2, 24))) + "\x1b[0I"


def fr_odd_runs(r, k):
    if k == 0:
        return "".join(r.choice("bcdfghjklmnpqrstvwxz\xe7")
                       for _ in range(r.randrange(2, 12)))
    return "".join(r.choice("aeiouy\xe9\xe8\xea\xe0\xf4\xef")
                   for _ in range(r.randrange(2, 22)))


def fr_number(r):
    k = r.randrange(18)
    n = r.choice([r.randrange(10), r.randrange(100), r.randrange(1000),
                  r.randrange(10 ** 6), r.randrange(10 ** 10)])
    d, m, y = r.randrange(1, 33), r.randrange(1, 14), r.randrange(1900, 2110)
    if k == 0:
        return str(n)
    if k == 1:
        return "{:,}".format(n).replace(",", r.choice([".", " ", "\xa0"]))
    if k == 2:
        return "%d,%d" % (n, r.randrange(1000))
    if k == 3:
        return "%s%d%s%d%s%s" % (r.choice(["", "le ", "du ", "au "]), d,
                                 r.choice("-/."), m, r.choice("-/."),
                                 r.choice([str(y), "%02d" % (y % 100), ""]))
    if k == 4:
        return "%s%s %s %s" % (r.choice(["", "le ", "du "]),
                               r.choice([str(d), "1er", "%de" % d]),
                               r.choice(MONTHS), r.choice([str(y), ""]))
    if k == 5:
        return "%d%s%02d%s" % (r.randrange(26), r.choice([":", "h", " h ", "H"]),
                               r.randrange(62), r.choice(["", " min", ":%02d" %
                                                          r.randrange(60)]))
    if k == 6:
        return "%d/%d" % (r.randrange(1, 12), r.randrange(1, 22))
    if k == 7:
        return "%d%s" % (r.randrange(1, 3000),
                         r.choice(["e", "er", "\xe8me", "nd", "nde", "\xe8re", "es",
                                   "eme", "re"]))
    if k == 8:
        return "%d%s%%" % (n, r.choice(["", " "]))
    if k == 9:
        return "%s%d%s" % (r.choice(["", "$", "$ ", "\xa3"]), n,
                           r.choice([" F", "F", " FF", " Frs", " francs", ""]))
    if k == 10:
        return "%d %s" % (n, r.choice(["km", "kg", "cm", "g", "m", "l", "h", "min",
                                       "sec", "ha", "km/h", "m\xb2", "\xb0", "\xb0C",
                                       "millions", "MF", "ko", "Mo"]))
    if k == 11:
        return "0" * r.randrange(1, 4) + str(n)
    if k == 12:
        return "%d-%d-%d" % (r.randrange(100), r.randrange(1000),
                             r.randrange(10000))
    if k == 13:
        return "%d h" % r.randrange(26)
    if k == 14:
        return "%05d %s" % (r.randrange(10 ** 5), r.choice(["Paris", "Lyon"]))
    if k == 15:
        return " ".join("%02d" % r.randrange(100) for _ in range(r.randrange(2, 6)))
    if k == 16:
        return "n\xb0 %d" % n
    return "(%d) %d" % (r.randrange(100), r.randrange(10 ** 8))


def fr_dress(r, w):
    k = r.randrange(16)
    if k == 0:
        return w.upper()
    if k == 1:
        return w.capitalize()
    if k == 2:
        return w + r.choice(["s", "e", "es", "x", "nt", "ent", "ment", "z", "t"])
    if k == 3:
        return r.choice(["d\xe9", "re", "r\xe9", "anti", "contre", "entre", "in", "im",
                         "co", "con", "mono", "ultra", "a", "h"]) + w
    if k < 6 and w[0] in "aeiouyh\xe9\xe8\xea\xe0\xe2\xee\xf4\xfb":
        return r.choice(["l'", "d'", "j'", "n'", "m'", "t'", "s'", "c'", "qu'",
                         "jusqu'", "lorsqu'", "L'", "D'", "QU'"]) + w
    if k == 6:
        return w + r.choice(["-il", "-elle", "-t-il", "-l\xe0", "-ci", "-moi", "-vous",
                             "-nous", "-le", "-y", "-en", "-ce"])
    if k == 7:
        i = r.randrange(len(w))
        return w[:i] + r.choice("\xe9\xe8\xea\xeb\xe7\xe0\xe2\xee\xef\xf4\xfb\xf9\xfc"
                                "\xf1\xdf`'1~@-") + w[i:]
    if k == 8:
        return w + "-" + r.choice(SMALL)
    return w


def fr_nonsense(r):
    s = ""
    for _ in range(r.randrange(1, 5)):
        s += r.choice(["", "b", "bl", "br", "c", "ch", "cl", "cr", "d", "dr", "f", "fl",
                       "fr", "g", "gl", "gn", "gr", "gu", "h", "j", "k", "l", "m", "n",
                       "p", "ph", "pl", "pr", "ps", "qu", "r", "s", "sc", "sp", "st",
                       "t", "th", "tr", "v", "vr", "w", "x", "y", "z", "\xe7"])
        s += r.choice(["a", "e", "i", "o", "u", "\xe9", "\xe8", "\xea", "\xe0", "ai",
                       "ei", "au", "eau", "eu", "oeu", "ou", "oi", "oy", "ui", "ay",
                       "ey", "an", "en", "in", "on", "un", "ain", "ein", "oin", "ien",
                       "am", "em", "im", "om", "um", "ail", "eil", "euil", "ouil",
                       "ille", "\xee", "\xf4", "\xfb", "\xef", "y"])
        s += r.choice(["", "", "", "n", "r", "l", "s", "m", "t", "x", "d", "nt", "ss",
                       "ll", "nn", "tt", "rr", "bb", "gne", "que", "ble", "tre"])
    return s + r.choice(["", "", "e", "es", "ent", "s", "x", "t", "z", "er", "ez"])


def library(opts):
    """The same settings for build/check/tv.exe and tv64.exe, which are the
    library: extensions off, its own numbering of the voices, and no DLL.
    None for the settings it has no answer to."""
    if "-L" in opts or "-i" in opts:
        return None
    o = list(opts)
    if "-v" in o:
        k = o.index("-v") + 1
        o[k] = str(int(o[k]) + difftest.voice_base(LANG))
    else:
        o += ["-v", str(difftest.voice_base(LANG))]
    return ["-C"] + o


def say(exe, opts, path, out, cov=None, limit=40):
    cmd = [exe] + opts
    if cov:
        cmd += ["-c", BLOCKS, "-C", cov]
    dll = [] if os.path.basename(exe) in ("tv.exe", "tv64.exe") else [DLL]
    try:
        p = subprocess.run(cmd + dll + ["@" + path, out], timeout=limit,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return "timeout"
    if p.returncode != 0 or not os.path.exists(out):
        return "crash"
    with open(out, "rb") as f:
        return hashlib.md5(f.read()).hexdigest()


def one(args):
    seed, words, tmp, hook, cov = args
    opts, text = make(seed, words)
    path = os.path.join(tmp, "f%d.txt" % seed)
    with open(path, "wb") as f:
        f.write(text)
    a_wav, b_wav = path[:-4] + ".a.wav", path[:-4] + ".b.wav"
    covf = path[:-4] + ".cov" if cov else None
    a = say(TVH, opts, path, a_wav, covf)
    if os.path.basename(hook) in ("tv.exe", "tv64.exe"):
        theirs = library(opts)
        b = a if theirs is None else say(hook, theirs, path, b_wav)
    else:
        b = say(hook, opts, path, b_wav)
    ran = set()
    if covf and os.path.exists(covf):
        with open(covf) as f:
            ran = set(line.split()[0] for line in f if line.strip())
        os.remove(covf)
    for w in (a_wav, b_wav):
        if os.path.exists(w):
            os.remove(w)
    if a == b and a not in ("crash", "timeout"):
        os.remove(path)
    return seed, opts, a, b, path, ran


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lang", default="it", choices=("it", "de", "fr"))
    ap.add_argument("-n", type=int, default=500)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("-j", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--keep", help="keep the inputs that differ here")
    ap.add_argument("--hook")
    ap.add_argument("--cover", help="write the blocks the original ran")
    ap.add_argument("--show", action="store_true",
                    help="print input --seed and stop")
    a = ap.parse_args()

    default_hook = set_lang(a.lang)
    img = pe32.Image(DLL)
    if a.lang == "de":
        words = de_words(img)
    elif a.lang == "fr":
        words = fr_words(img)
        ABBR.extend(fr_abbr(img))
    else:
        words = (packed(img, 0x1005B500) + packed(img, 0x100578C0) +
                 stress_words(img))
    words = sorted(set(w for w in words if w.isalpha()))
    if a.show:
        opts, text = make(a.seed, words)
        print(opts)
        print(text)
        return 0
    tmp = a.keep or tempfile.mkdtemp(prefix="%sfuzz" % a.lang)
    os.makedirs(tmp, exist_ok=True)
    hook = os.path.abspath(a.hook or default_hook)
    same = bad = crashed = 0
    blocks = set()
    print("%d words" % len(words))
    with cf.ThreadPoolExecutor(a.j) as ex:
        jobs = ((s, words, tmp, hook, a.cover)
                for s in range(a.seed, a.seed + a.n))
        for seed, opts, x, y, path, ran in ex.map(one, jobs):
            blocks |= ran
            if x == y and x not in ("crash", "timeout"):
                same += 1
            elif x in ("crash", "timeout"):
                crashed += 1
                if x != y:
                    print("seed %d: the original %ss and the C does not" %
                          (seed, x))
                else:
                    print("seed %d: both %s" % (seed, x))
            else:
                bad += 1
                print("seed %d DIFFERS (%s) %s  %s" % (seed, y[:7],
                                                       " ".join(opts), path))
    print("%d identical, %d different, %d the original could not say" %
          (same, bad, crashed))
    if a.cover:
        with open(a.cover, "w") as f:
            f.write("".join(b + "\n" for b in sorted(blocks)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
