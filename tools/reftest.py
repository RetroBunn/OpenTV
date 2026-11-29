"""Reproduce a recording of a real 1995 engine from its DLL, sample for sample.

Italian.wav and German.wav are recordings of the real engines, made with
Balabolka at its defaults, of

    Salve. Questo è un esempio di sintesi vocale in italiano con TruVoice.
    Hallo. Dies ist ein Beispiel für Sprachsynthese auf Deutsch mit dem
    TruVoice-System.

Balabolka speaks a sentence at a time, so each is two SAPI TextData items, and
each item was spoken by an engine in its starting state: two separate tvh runs
concatenated are the recording exactly, 74250 frames of it in Italian and 66990
in German, while one engine fed the whole line comes out short.  Whether the
second item keeps the space that led it makes no difference to the audio.

A recording is the only thing that tests the harness's own reconstruction of
the engine thread -- everything else compares the decompiled C against the DLL
*as this harness drives it*.  They are not in the repository (*.wav is ignored);
without one, or without its DLL, this says so and succeeds.

Usage:  python tools/reftest.py [--lang it|de] [--dll DLL] [--ref WAV]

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

#: the recording, the folder the C is in, and what was said
LANGS = {
    "it": ("Italian.wav", "lang/ita",
           ["Salve.",
            "Questo \u00e8 un esempio di sintesi vocale in italiano con TruVoice."]),
    "de": ("German.wav", "lang/deu",
           ["Hallo.",
            "Dies ist ein Beispiel f\u00fcr Sprachsynthese auf Deutsch mit dem "
            "TruVoice-System."]),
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
    name, where, items = LANGS[lang]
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
            r = subprocess.run([exe, dll, "@" + tin, twav],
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
