"""Reproduce Italian.wav from CGRM_IT.DLL, sample for sample.

Italian.wav is a recording of the real Italian engine, made with Balabolka at
its defaults, of

    Salve. Questo è un esempio di sintesi vocale in italiano con TruVoice.

Balabolka speaks a sentence at a time, so that is two SAPI TextData items, and
each was spoken by an engine in its starting state: two separate tvh runs
concatenated are the recording exactly, 74250 frames of it, while one engine
fed the whole line comes out 3080 frames short.  Whether the second item keeps
the space that led it makes no difference to the audio.

The recording is the only thing that tests the harness's own reconstruction of
the engine thread for Italian -- everything else compares the decompiled C
against CGRM_IT.DLL *as this harness drives it*.  It is not in the repository
(*.wav is ignored); without it, or without the DLL, this says so and succeeds.

Usage:  python tools/it_reftest.py [--dll TruVoice/CGRM_IT.DLL] [--ref Italian.wav]
"""
import argparse
import os
import subprocess
import sys
import tempfile
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TVH = os.path.join(ROOT, "build", "check", "tvh.exe")
TVH_HOOK = os.path.join(ROOT, "build", "check", "tvh_hook_it.exe")

ITEMS = ["Salve.",
         "Questo \u00e8 un esempio di sintesi vocale in italiano con TruVoice."]


def pcm(path):
    w = wave.open(path, "rb")
    try:
        return w.readframes(w.getnframes()), w.getframerate()
    finally:
        w.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dll", default=os.path.join(ROOT, "TruVoice", "CGRM_IT.DLL"))
    ap.add_argument("--ref", default=os.path.join(ROOT, "Italian.wav"))
    args = ap.parse_args()

    for p in (args.dll, args.ref):
        if not os.path.exists(p):
            print("no %s, so there is nothing to compare" % os.path.relpath(p, ROOT))
            return 0
    if not os.path.exists(TVH):
        print("missing %s: run harness/build.sh" % os.path.relpath(TVH, ROOT))
        return 1

    tmp = tempfile.mkdtemp(prefix="it_reftest")
    ref, sr = pcm(args.ref)

    # The oracle drives the original DLL; the hook build patches every function
    # written in lang/ita/engine/ over it first.  Both have to produce the
    # recording, so the second run is what tests the decompilation.
    runs = [("original engine", TVH)]
    if os.path.exists(TVH_HOOK):
        runs.append(("with lang/ita hooked in", TVH_HOOK))

    bad = 0
    for label, exe in runs:
        out = b""
        for i, it in enumerate(ITEMS):
            tin = os.path.join(tmp, "item%d.txt" % i)
            twav = os.path.join(tmp, "%s_item%d.wav" % (os.path.basename(exe), i))
            with open(tin, "wb") as f:
                f.write(it.encode("cp1252"))   # a 1995 Windows DLL: cp1252 in
            r = subprocess.run([exe, args.dll, "@" + tin, twav],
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
