"""Reproduce a recording of a real 1995 engine from its DLL, sample for sample.

Italian.wav, German.wav and French.wav are recordings of the real engines, made
with Balabolka at its defaults, of

    Salve. Questo è un esempio di sintesi vocale in italiano con TruVoice.
    Hallo. Dies ist ein Beispiel für Sprachsynthese auf Deutsch mit dem
    TruVoice-System.
    Bonjour. Voici une démonstration de synthèse vocale en français à l'aide du
    système de synthèse vocale TruVoice.

Balabolka speaks a sentence at a time, so each is two SAPI TextData items, and
each item was spoken by an engine in its starting state: two separate tvh runs
concatenated are the recording exactly, 74250 frames of it in Italian, 66990 in
German and 111980 in French, while one engine fed the whole line comes out short.
Whether the second item keeps the space that led it makes no difference to the
audio.

French comes out exactly only when the byte of the engine at 0x8ae0 is not nought
to begin with.  It says that the sentence being spoken is a question; nothing in
the DLL sets it until it has come to the end of a sentence, and the second of these
is long enough to be begun on before that.  The object is on the engine thread's
stack, and what it was is whatever was there; with it nought, as the harness has it,
the beginning of the sentence has another intonation.

A recording is the only thing that tests the harness's own reconstruction of
the engine thread -- everything else compares the decompiled C against the DLL
*as this harness drives it*.  They are not in the repository (*.wav is ignored);
without one, or without its DLL, this says so and succeeds.

Usage:  python tools/reftest.py [--lang it|de|fr] [--dll DLL] [--ref WAV]

Spanish has tools/es_reftest.py, whose recording is of several voices.
"""
import argparse
import os
import subprocess
import sys
import tempfile
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TVH = os.path.join(ROOT, "build", "check", "tvh.exe")

#: the recording, the folder the C is in, what was said, and what the harness is
#: to be told
LANGS = {
    "it": ("Italian.wav", "lang/ita",
           ["Salve.",
            "Questo \u00e8 un esempio di sintesi vocale in italiano con TruVoice."],
           []),
    "de": ("German.wav", "lang/deu",
           ["Hallo.",
            "Dies ist ein Beispiel f\u00fcr Sprachsynthese auf Deutsch mit dem "
            "TruVoice-System."], []),
    "fr": ("French.wav", "lang/fra",
           ["Bonjour.",
            "Voici une d\u00e9monstration de synth\u00e8se vocale en fran\u00e7ais "
            "\u00e0 l'aide du syst\u00e8me de synth\u00e8se vocale TruVoice."],
           ["-m", "0x8ae0=1"]),
}


def pcm(path):
    w = wave.open(path, "rb")
    try:
        return w.readframes(w.getnframes()), w.getframerate()
    finally:
        w.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lang", choices=sorted(LANGS), help="default: every one")
    ap.add_argument("--dll")
    ap.add_argument("--ref")
    args = ap.parse_args()

    if not os.path.exists(TVH):
        print("missing %s: run harness/build.sh" % os.path.relpath(TVH, ROOT))
        return 1
    bad = 0
    for lang in [args.lang] if args.lang else sorted(LANGS):
        bad |= one(lang, args.dll, args.ref)
    return bad


def one(lang, dll, wav):
    name, where, items, opts = LANGS[lang]
    dll = dll or os.path.join(ROOT, "TruVoice", "CGRM_%s.DLL" % lang.upper())
    wav = wav or os.path.join(ROOT, name)
    for p in (dll, wav):
        if not os.path.exists(p):
            print("no %s, so there is nothing to compare" % os.path.relpath(p, ROOT))
            return 0
    print(name)
    hook = os.path.join(ROOT, "build", "check", "tvh_hook_%s.exe" % lang)
    tmp = tempfile.mkdtemp(prefix="reftest")
    ref, sr = pcm(wav)

    # The oracle drives the original DLL; the hook build patches every function
    # written for the language over it first.  Both have to produce the
    # recording, so the second run is what tests the decompilation.
    runs = [("original engine", TVH)]
    if os.path.exists(hook):
        runs.append(("with %s hooked in" % where, hook))

    bad = 0
    for label, exe in runs:
        out = b""
        for i, it in enumerate(items):
            tin = os.path.join(tmp, "item%d.txt" % i)
            twav = os.path.join(tmp, "%s_item%d.wav" % (os.path.basename(exe), i))
            with open(tin, "wb") as f:
                f.write(it.encode("cp1252"))   # a 1995 Windows DLL: cp1252 in
            r = subprocess.run([exe] + opts + [dll, "@" + tin, twav],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            if r.returncode != 0:
                print("%s failed on item %d:\n%s" % (exe, i, r.stderr.decode("latin1")))
                return 1
            out += pcm(twav)[0]
        if out == ref:
            print("  %-24s identical: %d frames (%.2f s @ %d Hz)"
                  % (label, len(ref) // 2, len(ref) / 2.0 / sr, sr))
            continue
        bad = 1
        k = 0
        while k < min(len(out), len(ref)) and out[k] == ref[k]:
            k += 1
        print("  %-24s DIFFERS: produced %d frames, reference %d; identical for "
              "the first %d" % (label, len(out) // 2, len(ref) // 2, k // 2))
    return bad


if __name__ == "__main__":
    sys.exit(main())
