"""The Speech Dispatcher module, driven as the server drives it, on its standard input and
output, with no server and no sound.

    python3 tests/speechd_test.py [build/linux]

What it says is held to what the library says itself, sample for sample, through
build/linux/libtvtts.so: the voice that a language, a name or a kind of voice comes to,
the rate and pitch of a setting, marks where the library has them, SSML and its escapes,
and what is not to reach the engine.  And that a STOP stops, that a PAUSE ends at the
server's next mark, and that keys, characters and sound icons are answered.
"""
import ctypes as C
import os
import subprocess
import sys
import threading
import queue

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(ROOT, "build", "linux")
MODULE = os.path.join(BUILD, "sd_opentv")

failures = 0


def check(ok, what):
    global failures
    print("%-70s %s" % (what, "ok" if ok else "FAIL"))
    if not ok:
        failures += 1


# --- the library, for what the module should have said -----------------------------

class Ev(C.Structure):
    _fields_ = [("type", C.c_int32), ("count", C.c_uint32), ("samples", C.POINTER(C.c_int16)),
                ("mark", C.c_uint32), ("sample_pos", C.c_uint32)]


CB = C.CFUNCTYPE(C.c_int, C.POINTER(Ev), C.c_void_p)
L = C.CDLL(os.path.join(BUILD, "libtvtts.so"))
L.tvtts_create.restype = C.c_void_p
L.tvtts_create.argtypes = [C.c_uint32]
L.tvtts_destroy.argtypes = [C.c_void_p]
for f in ("voice", "rate", "pitch"):
    getattr(L, "tvtts_set_" + f).argtypes = [C.c_void_p, C.c_int]
L.tvtts_set_volume.argtypes = [C.c_void_p, C.c_uint32]
L.tvtts_voice_name.restype = L.tvtts_voice_language.restype = C.c_char_p
L.tvtts_voice_rate.argtypes = L.tvtts_voice_pitch.argtypes = [C.c_int]
L.tvtts_rate_of_speed.argtypes = [C.c_int, C.c_int]
L.tvtts_speak_utf8.argtypes = [C.c_void_p, C.c_char_p, CB, C.c_void_p]
L.tvtts_punctuation_sequence.argtypes = [C.c_char_p, C.c_size_t, C.c_int]
VOICES = [(L.tvtts_voice_name(i).decode(), L.tvtts_voice_language(i).decode())
          for i in range(L.tvtts_voice_count())]


def first(lang):
    return next(i for i, (_n, l) in enumerate(VOICES) if l == lang)


def reference(text, voice=0, wpm=None, pitch=None, volume=0xffff):
    """Samples and marks (number, sample) as the library says `text`."""
    s = L.tvtts_create(11025)
    L.tvtts_set_voice(s, voice)
    L.tvtts_set_rate(s, wpm if wpm else L.tvtts_rate_of_speed(voice, 1000))
    L.tvtts_set_pitch(s, pitch if pitch else L.tvtts_voice_pitch(voice))
    L.tvtts_set_volume(s, volume)
    pcm, marks, n = [], [], [0]

    @CB
    def cb(e, _u):
        e = e.contents
        if e.type == 0:
            pcm.append(C.string_at(e.samples, e.count * 2))
            n[0] += e.count
        elif e.type == 1:
            marks.append((e.mark, n[0]))
        return 0
    L.tvtts_speak_utf8(s, text.encode(), cb, None)
    L.tvtts_destroy(s)
    return b"".join(pcm), marks


def punct(on):
    b = C.create_string_buffer(16)
    L.tvtts_punctuation_sequence(b, 16, on)
    return b.value.decode()


# --- the module -------------------------------------------------------------------

class Module:
    def __init__(self):
        self.p = subprocess.Popen([MODULE], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL)
        self.q = queue.Queue()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        """The module's output as events: ("line", text), and ("audio", bytes) for a 705
        block, with its HDLC escaping undone."""
        f = self.p.stdout
        while True:
            line = f.readline()
            if not line:
                self.q.put(("eof", ""))
                return
            if line.startswith(b"705-AUDIO\x00"):
                data = line[len(b"705-AUDIO\x00"):-1]
                out, i = bytearray(), 0
                while i < len(data):
                    if data[i] == 0x7d:
                        out.append(data[i + 1] ^ 0x20)
                        i += 2
                    else:
                        out.append(data[i])
                        i += 1
                self.q.put(("audio", bytes(out)))
            elif line.startswith(b"705"):
                continue
            else:
                self.q.put(("line", line.decode("utf-8", "replace").rstrip("\n")))

    def send(self, text):
        self.p.stdin.write(text.encode())
        self.p.stdin.flush()

    def get(self, timeout=60):
        return self.q.get(timeout=timeout)

    def lines_until(self, final, timeout=60):
        """Lines up to one that begins with `final`, which is the last."""
        out = []
        while True:
            kind, v = self.get(timeout)
            if kind == "eof":
                raise RuntimeError("the module ended: %r" % out)
            if kind == "line":
                out.append(v)
                if v.startswith(final):
                    return out

    def settings(self, **kw):
        self.send("SET\n" + "".join("%s=%s\n" % kv for kv in kw.items()) + ".\n")
        return self.lines_until("203 OK SETTINGS")

    def speak(self, data, kind="SPEAK", during=None):
        """What one message comes to: (audio, [(mark, samples before it)], last event)."""
        self.send(kind + "\n")
        self.lines_until("202")
        self.send("".join(("." + l if l.startswith(".") else l) + "\n" for l in data.split("\n")) + ".\n")
        audio, marks, n, sent = [], [], 0, False
        while True:
            kind_, v = self.get()
            if kind_ == "eof":
                raise RuntimeError("the module ended")
            if kind_ == "audio":
                audio.append(v)
                n += len(v) // 2
                if during and not sent:
                    self.send(during)
                    sent = True
            elif v.startswith("700-"):
                marks.append((v[4:], n))
            elif v[:3] in ("702", "703", "704", "301"):
                return b"".join(audio), marks, v[:3]
            elif v.startswith("706-"):
                marks.append(("icon:" + v[4:], n))


def main():
    m = Module()
    m.send("INIT\n")
    out = m.lines_until("299 ")
    check(out[-1] == "299 OK LOADED SUCCESSFULLY", "it starts: %s" % out[0][4:])
    m.send("AUDIO\naudio_output_method=server\n.\n")
    check(m.lines_until("203 OK AUDIO")[-1] == "203 OK AUDIO INITIALIZED", "and sends its audio to the server")
    m.send("LIST VOICES\n")
    lst = [l[4:].split("\t") for l in m.lines_until("200 OK VOICE")[:-1] if l.startswith("200-")]
    check(len(lst) == len(VOICES) == 119, "it lists all %d voices" % len(lst))
    check(lst[0] == ["Peter", "en-US", "none"] and ["Nigel", "en-GB", "none"] in lst and
          ["Pedro", "es-MX", "none"] in lst and ["Wei", "zh-CN", "none"] in lst and
          ["Jérôme", "fr-FR", "none"] in lst, "with their names and languages")
    m.send("LIST VOICES de\n")
    de = m.lines_until("200 OK VOICE")[:-1]
    check(len(de) == 17 and all("\tde-DE\t" in l for l in de), "and those of one language")

    base = dict(rate=0, pitch=0, volume=100, punctuation_mode="none", spelling_mode="off",
                cap_let_recogn="none", language="en", voice="male1", synthesis_voice="NULL")
    m.settings(**base)
    text = "The old man walked down to the river, and looked at the boats."
    a, marks, end = m.speak("<speak>%s</speak>" % text)
    want, _ = reference(text)
    check(end == "702" and a == want and len(a) > 20000, "a sentence is the library's, sample for sample")

    a, marks, end = m.speak('<speak>Hello there.<mark name="__spd_1"/> How are you?<mark name="__spd_2"/></speak>')
    want, wm = reference("Hello there.\x1b[1i How are you?\x1b[2i")
    check(a == want and [x for x, _ in marks] == ["__spd_1", "__spd_2"] and
          [p for _, p in marks] == [p for _, p in wm], "the server's marks, where the library has them")

    a, marks, end = m.speak("<speak>%s</speak>" % "&lt;3 &amp; &quot;you&quot; &#233;t&#xe9;")
    want, _ = reference('<3 & "you" été')
    check(a == want, "SSML's escapes are the characters")
    a, _m, end = m.speak('<speak>One<break time="500ms"/>two</speak>')
    want, _ = reference("One\x1b[99stwo")
    check(a == want, "a break is a pause")
    a, _m, end = m.speak("<speak>Not\x1b[300p this.</speak>")
    want, _ = reference("Not [300p this.")
    check(a == want, "and ESC in the text is a space, and not a command")

    a, _m, end = m.speak("<speak>Hi, there.</speak>")
    none_, _ = reference("Hi, there.")
    m.settings(punctuation_mode="all")
    b, _m, end = m.speak("<speak>Hi, there.</speak>")
    allp, _ = reference(punct(1) + "Hi, there.")
    m.settings(punctuation_mode="none")
    c, _m, end = m.speak("<speak>Hi, there.</speak>")
    check(a == none_ and b == allp and b != a and c == a, "punctuation said or not, and off again after")

    for lang in ("de", "fr", "es", "it", "en-GB", "zh"):
        m.settings(language=lang)
        t = {"zh": "今天天气很好。"}.get(lang, "Eins, zwei, drei.")
        a, _m, end = m.speak("<speak>%s</speak>" % t)
        want, _ = reference(t, first(lang))
        check(a == want, "language %s is its first voice, %s" % (lang, VOICES[first(lang)][0]))
    m.settings(language="es-ES")
    a, _m, end = m.speak("<speak>Hola.</speak>")
    check(a == reference("Hola.", first("es"))[0], "es-ES is the Spanish there is")
    m.settings(language="en-gb")
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(a == reference("Hello.", first("en-GB"))[0], "and en-gb British")

    m.settings(language="fr", voice="female1")
    a, _m, end = m.speak("<speak>Bonjour.</speak>")
    check(a == reference("Bonjour.", first("fr") + 8)[0], "female1 in French is %s" % VOICES[first("fr") + 8][0])
    m.settings(language="en", voice="male1", synthesis_voice="Wanda")
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(a == reference("Hello.", 8)[0], "a voice by name")
    m.settings(language="de", synthesis_voice="Frank")
    a, _m, end = m.speak("<speak>Hallo.</speak>")
    check(a == reference("Hallo.", first("de") + 10)[0], "Frank in German is the German one")
    m.settings(language="de", synthesis_voice="Wanda")
    a, _m, end = m.speak("<speak>Hallo.</speak>")
    check(a == reference("Hallo.", first("de") + 8)[0], "and Wanda in German is %s" % VOICES[first("de") + 8][0])
    m.settings(language="de", synthesis_voice="Kit")
    a, _m, end = m.speak("<speak>Hallo.</speak>")
    check(a == reference("Hallo.", first("de") + 11)[0], "and Kit %s" % VOICES[first("de") + 11][0])
    m.settings(language="en", synthesis_voice="NULL", voice="child_male")
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(a == reference("Hello.", 13)[0], "and a boy in English is Johnny, the highest")
    m.settings(voice="child_female")
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(a == reference("Hello.", 14)[0], "and a girl Rita")
    m.settings(language="en", synthesis_voice="NULL", voice="male1")

    m.settings(rate=100)
    a, _m, end = m.speak("<speak>%s</speak>" % text)
    want, _ = reference(text, 0, L.tvtts_rate_of_speed(0, 5000))
    check(a == want and len(a) < len(reference(text)[0]) / 3, "rate 100 is five times as fast")
    m.settings(rate=-100)
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(a == reference("Hello.", 0, L.tvtts_rate_of_speed(0, 333))[0], "and -100 a third")
    m.settings(rate=0, pitch=100)
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(a == reference("Hello.", 0, None, round(L.tvtts_voice_pitch(0) * 10 ** 0.5))[0], "pitch 100 is the voice's own times 3.16")
    m.settings(pitch=0, volume=0)
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(a == reference("Hello.", 0, None, None, 0x7fff)[0], "volume 0 is half")
    m.settings(volume=100)

    # The library is many times faster than speech, so how much audio has gone before the
    # STOP comes depends on how soon it is sent; the text is long enough that that does not
    # decide it.
    long_ = " ".join([text] * 400)
    whole = len(reference(long_)[0])
    a, _m, end = m.speak("<speak>%s</speak>" % long_, during="STOP\n")
    check(end == "703" and len(a) < whole / 4, "STOP stops (%d of %d samples)" % (len(a) // 2, whole // 2))
    a, marks, end = m.speak("<speak>%s</speak>" % "".join(
        '%s<mark name="__spd_%d"/> ' % (text, k) for k in range(300)), during="PAUSE\n")
    check(end == "704" and len(marks) >= 1 and marks[-1][0].startswith("__spd_") and len(marks) < 300,
          "PAUSE ends at the server's next mark (%s)" % (marks[-1][0] if marks else None))
    a, _m, end = m.speak("<speak>Hello.</speak>")
    check(end == "702" and a == reference("Hello.")[0], "and the next is whole")

    # Characters and keys have punctuation said, so that "." is.
    a, _m, end = m.speak("a", "CHAR")
    check(end == "702" and a == reference(punct(1) + "a")[0] and len(a) > 1000, "a character")
    m.settings(cap_let_recogn="spell")
    a, _m, end = m.speak("A", "CHAR")
    check(a == reference(punct(1) + "capital A")[0], "a capital, when capitals are to be said")
    m.settings(cap_let_recogn="none")
    a, _m, end = m.speak("<", "CHAR")
    check(end == "702" and len(a) > 1000, "a < on its own")
    a, _m, end = m.speak("space", "CHAR")
    check(end == "702" and a == reference(punct(1) + "space")[0], "and a space")
    a, _m, end = m.speak("control_alt_delete", "KEY")
    check(end == "702" and a == reference(punct(1) + "control alt delete")[0], "a key")
    a, _m, end = m.speak("kp-enter", "KEY")
    check(a == reference(punct(1) + "keypad enter")[0], "and one on the keypad")
    a, marks, end = m.speak("message", "SOUND_ICON")
    check(end == "702" and a == b"" and marks == [("icon:message", 0)], "a sound icon is the server's to play")

    m.settings(spelling_mode="on")
    # Not "abc": the engine says "a b" otherwise after anything at all than as the first
    # thing a synth says, and a reference is a synth's first.
    a, _m, end = m.speak("<speak>xyz</speak>")
    check(a == reference("x y z ")[0], "spelling, and punctuation off again")
    m.settings(spelling_mode="off")

    m.send("QUIT\n")
    check(m.lines_until("210")[-1] == "210 OK QUIT", "QUIT")
    check(m.p.wait(timeout=10) == 0, "and it exits")
    print("all passed" if not failures else "%d FAILED" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
