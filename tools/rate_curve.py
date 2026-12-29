"""Measure how long each engine takes at each row of its rate table.

Usage: python tools/rate_curve.py [--write] [--check] [--lang de]

TVTTS_EXT_FINE (src/tv_rate.h) needs to know, for each of the 26 rows, how long the
engine takes to say something with every frame a hundredth of a second, against ten
thousand for row 13, which is 150 words a minute.  This measures it with the library
that is built and that extension off, and prints it; --write puts it in the source,
and then the library has to be built again.  The French timing (TVTTS_EXT_RHYTHM) is off
as well, since it shortens what the fine rate would have played faster; its curve has the
same rows, and they are written to both.

--check measures instead how fast each rate comes out, against what it is meant to
be, and what a slider that goes evenly by speed would feel: how many of its hundred
and one places differ from the one before, the longest stretch that does not, and the
biggest step.
"""
import argparse
import ctypes
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SOURCES = {
    "en": ("src/engine/engine.c", "tv_rate_curve"),
    "de": ("lang/deu/engine/params.c", "tv_de_rate_curve"),
    "fr": ("lang/fra/engine/params.c", "tv_fr_rate_curve"),   # and tv_fr_rate_curve_paced
    "es": ("lang/spa/engine/params.c", "tv_es_rate_curve"),
    "it": ("lang/ita/engine/params.c", "tv_it_rate_curve"),
}

TEXT = {
    "en": ["When the morning came, the old man walked down to the river and looked "
           "at the boats.",
           "Nobody was there yet, and the water was quiet.",
           "Would you like to open the file again, or should I close the window?",
           "The meeting is on the third of October, at half past nine.",
           "Press the tab key to move between the buttons, then press enter.",
           "My brother bought a new computer, but it does not work with the old "
           "printer."],
    "de": ["Als der Morgen kam, ging der alte Mann hinunter zum Fluss und sah sich "
           "die Boote an.",
           "Niemand war noch da, und das Wasser war ruhig.",
           "M\xf6chten Sie die Datei noch einmal \xf6ffnen, oder soll ich das Fenster "
           "schlie\xdfen?",
           "Die Sitzung ist am dritten Oktober, um halb zehn.",
           "Dr\xfccken Sie die Tabulatortaste, um zwischen den Schaltfl\xe4chen zu "
           "wechseln.",
           "Mein Bruder hat einen neuen Rechner gekauft, aber er geht nicht mit dem "
           "alten Drucker."],
    "fr": ["Quand le matin est venu, le vieil homme est descendu \xe0 la rivi\xe8re et "
           "a regard\xe9 les bateaux.",
           "Personne n'\xe9tait encore l\xe0, et l'eau \xe9tait calme.",
           "Voulez-vous ouvrir le fichier de nouveau, ou dois-je fermer la "
           "fen\xeatre ?",
           "La r\xe9union est le trois octobre, \xe0 neuf heures et demie.",
           "Appuyez sur la touche de tabulation pour passer d'un bouton \xe0 l'autre.",
           "Mon fr\xe8re a achet\xe9 un nouvel ordinateur, mais il ne marche pas avec "
           "la vieille imprimante."],
    "es": ["Cuando lleg\xf3 la ma\xf1ana, el viejo baj\xf3 hasta el r\xedo y mir\xf3 "
           "los barcos.",
           "Nadie hab\xeda llegado todav\xeda, y el agua estaba tranquila.",
           "\xbfQuiere abrir el archivo otra vez, o debo cerrar la ventana?",
           "La reuni\xf3n es el tres de octubre, a las nueve y media.",
           "Pulse la tecla de tabulaci\xf3n para moverse entre los botones.",
           "Mi hermano compr\xf3 una computadora nueva, pero no funciona con la "
           "impresora vieja."],
    "it": ["Quando venne la mattina, il vecchio scese al fiume e guard\xf2 le barche.",
           "Nessuno era ancora arrivato, e l'acqua era calma.",
           "Vuole aprire di nuovo il file, o devo chiudere la finestra?",
           "La riunione \xe8 il tre ottobre, alle nove e mezza.",
           "Prema il tasto di tabulazione per passare da un pulsante all'altro.",
           "Mio fratello ha comprato un computer nuovo, ma non funziona con la "
           "vecchia stampante."],
}

ROWS = 26
EXT_FINE = 0x200
EXT_RHYTHM = 0x80000
EXT_PROMPT = 0x200000
TOP, HIGHEST, LOWEST, BASE = 1786, 600, 10, 46


class Event(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int32), ("count", ctypes.c_uint32),
                ("samples", ctypes.c_void_p), ("mark", ctypes.c_uint32),
                ("pos", ctypes.c_uint32)]


CALLBACK = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(Event), ctypes.c_void_p)


def load(path=None):
    lib = ctypes.CDLL(path or os.path.join(ROOT, "build", "bin", "tvtts64.dll"))
    lib.tvtts_create_lang.restype = ctypes.c_void_p
    lib.tvtts_create_lang.argtypes = [ctypes.c_uint32, ctypes.c_char_p]
    lib.tvtts_set_rate.argtypes = [ctypes.c_void_p, ctypes.c_int]
    lib.tvtts_speak_bytes.argtypes = [ctypes.c_void_p, ctypes.c_char_p,
                                      ctypes.c_uint32, CALLBACK, ctypes.c_void_p]
    lib.tvtts_destroy.argtypes = [ctypes.c_void_p]
    lib.tvtts_voice_language.restype = ctypes.c_char_p
    return lib


def samples(lib, lang, wpm, rows=False):
    """How many samples all of TEXT takes at a rate.

    In the rows below 118 words a minute the engines put pauses in by a pattern of
    sixteen that goes on from one utterance to the next, so for those (rows) it is said
    that many times.  With the extension on they are not used."""
    times = 16 if rows and wpm < 118 else 1
    synth = lib.tvtts_create_lang(11025, lang.encode())
    lib.tvtts_set_rate(synth, wpm)
    n = [0]

    def on_event(ev, _user):
        if ev.contents.type == 0:
            n[0] += ev.contents.count
        return 0

    cb = CALLBACK(on_event)
    for text in TEXT[lang] * times:
        data = text.encode("cp1252")
        lib.tvtts_speak_bytes(synth, data, len(data), cb, None)
    lib.tvtts_destroy(synth)
    return n[0] / times


def read_curve(lang):
    path, name = SOURCES[lang]
    src = open(os.path.join(ROOT, path), encoding="utf-8").read()
    m = re.search(r"const TvRateCurve %s = \{\n    \{(.*?)\},\n    (\d+),\n    1,[^\n]*\n"
                  r"    (\d+)" % name, src, re.S)
    return ([int(x) for x in re.findall(r"\d+", m.group(1))], int(m.group(2)),
            int(m.group(3)))


def write_curve(lang, dur):
    path, name = SOURCES[lang]
    path = os.path.join(ROOT, path)
    src = open(path, encoding="utf-8", newline="").read()
    nl = "\r\n" if "\r\n" in src else "\n"
    body = nl
    for i in range(0, ROWS, 9):
        body += "        " + ", ".join("%5d" % x for x in dur[i:i + 9])
        body += ("," if i + 9 < ROWS else "") + nl
    src = re.sub(r"(const TvRateCurve %s(?:_paced)? = \{\r?\n    \{).*?(    \},)" % name,
                 lambda m: m.group(1) + body + m.group(2), src, flags=re.S)
    open(path, "w", encoding="utf-8", newline="").write(src)


# The same sums as src/tv_rate.h.
def anchor(shift, k):
    return BASE + 8 * k + (2 if k == 9 else 0) + (shift if k == 14 else 0)


def time_at(dur, shift, low, wpm):
    last = anchor(shift, 25)
    nine = anchor(shift, 9)
    if wpm < nine:
        real = 10 * LOWEST + (wpm - LOWEST) * (low - 10 * LOWEST) // (nine - LOWEST)
        return dur[9] * low // real
    if wpm >= last:
        span = (HIGHEST - last) // 2
        return dur[25] * (TOP * span) // (TOP * span + (wpm - last) *
                                          (dur[25] - TOP) // 2)
    k = (wpm - BASE) >> 3
    if wpm < anchor(shift, k):
        k -= 1
    a, b = anchor(shift, k), anchor(shift, k + 1)
    return dur[k] + int((dur[k + 1] - dur[k]) * (wpm - a) / (b - a))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--lang", choices=sorted(SOURCES))
    a = ap.parse_args()
    lib = load()
    for lang in [a.lang] if a.lang else SOURCES:
        dur, shift, low = read_curve(lang)
        if not a.check:
            lib.tvtts_set_extensions(lib.tvtts_get_extensions() & ~(EXT_FINE | EXT_RHYTHM | EXT_PROMPT))
            got = [samples(lib, lang, anchor(shift, r), True) for r in range(ROWS)]
            new = [int(round(x * 10000 / got[13])) for x in got]
            print(lang, new)
            if a.write:
                write_curve(lang, new)
            continue
        ref = samples(lib, lang, 150)
        worst = (0, 0)
        for w in list(range(LOWEST, HIGHEST, 9)) + [600]:
            real = samples(lib, lang, w) * 10000.0 / ref
            want = time_at(dur, shift, low, w)
            worst = max(worst, (abs(real / want - 1), w))
        voice = next(i for i in range(lib.tvtts_voice_count())
                     if lib.tvtts_voice_language(i) == lang.encode())
        wpm = []
        for p in range(101):
            k = 3.0 ** ((p - 50) / 50.0) if p < 50 else 5.0 ** ((p - 50) / 50.0)
            wpm.append(lib.tvtts_rate_of_speed(voice, int(round(1000 * k))))
        n = [samples(lib, lang, w) for w in wpm]
        flat = run = same = 0
        for i in range(100):
            run = run + 1 if n[i + 1] >= n[i] else 0
            same += n[i + 1] >= n[i]
            flat = max(flat, run)
        step = max(n[i] / n[i + 1] for i in range(100))
        small = min(n[i] / n[i + 1] for i in range(100))
        print("%s  0%%: %d wpm %.2fx  50%%: %d wpm  100%%: %d wpm %.2fx   "
              "steps %.3f..%.3f, %d not faster, longest %d;  worst rate %.1f%% off at "
              "%d wpm" % (lang, wpm[0], n[50] / n[0], wpm[50], wpm[100], n[50] / n[100],
                          small, step, same, flat, worst[0] * 100, worst[1]))


if __name__ == "__main__":
    main()
