"""Several synths speaking at once, against each of them speaking alone.

A synth is for one thread, and different threads may each have one: a program with
two voices talking over one another is nothing unusual, and through SAPI it is the
voice that takes it down if they cannot.  The 1997 engine kept a dozen of stage 2's
variables between all its engines, so two English ones at once did not only sound
wrong but read through each other's nodes; see src/engine/stage2.c.

Every voice says a few things alone, and then all of it again in a random order from
eight threads, and everything has to come out the same.

Usage: python tests/thread_test.py [library] [language,language]

It needs a Python of the library's width, which without an argument is taken to be
this one's, out of build/bin.
"""

import ctypes
import hashlib
import os
import random
import sys
import threading

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
THREADS = 8
TIMES = 3
TEXTS = (
	"Testing 123, the quick brown fox jumps over the lazy dog, doesn't it?",
	"She sells sea shells by the sea shore, and the shells she sells are $45.17 each.",
	"Straße, señor, città, élève: una casa, zwei Häuser, trois maisons, quattro porte.",
	"This is a longer sentence, that goes on for a while, so that others have time "
	"to get in the way of it.",
)


class Event(ctypes.Structure):
	_fields_ = [
		("type", ctypes.c_int32),
		("count", ctypes.c_uint32),
		("samples", ctypes.POINTER(ctypes.c_int16)),
		("mark", ctypes.c_uint32),
		("pos", ctypes.c_uint32),
	]


Callback = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(Event), ctypes.c_void_p)


def load(path):
	d = ctypes.CDLL(path)
	d.tvtts_create.restype = ctypes.c_void_p
	d.tvtts_create.argtypes = [ctypes.c_uint32]
	d.tvtts_destroy.argtypes = [ctypes.c_void_p]
	d.tvtts_set_voice.argtypes = [ctypes.c_void_p, ctypes.c_int]
	# UTF-16 as bytes: a wchar_t is that on Windows and UTF-32 elsewhere.
	d.tvtts_speak_utf16.argtypes = [
		ctypes.c_void_p, ctypes.c_char_p, Callback, ctypes.c_void_p]
	d.tvtts_voice_language.restype = ctypes.c_char_p
	return d


def say(d, voice, text):
	digest = hashlib.md5()

	def on_event(ev, user):
		ev = ev.contents
		if ev.type == 0 and ev.count:
			digest.update(ctypes.string_at(ev.samples, ev.count * 2))
		return 0

	callback = Callback(on_event)
	s = d.tvtts_create(11025)
	d.tvtts_set_voice(s, voice)
	d.tvtts_speak_utf16(s, text.encode('utf-16-le') + b'\0\0', callback, None)
	d.tvtts_destroy(s)
	return digest.hexdigest()


def main():
	bits = ctypes.sizeof(ctypes.c_void_p) * 8
	path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
		ROOT, "build", "bin", {64: "tvtts64.dll", 32: "tvtts.dll"}[bits]) if os.name == "nt" \
		else os.path.join(ROOT, "build", "linux", "libtvtts.so")
	only = sys.argv[2].split(",") if len(sys.argv) > 2 else None
	d = load(path)
	languages = [d.tvtts_voice_language(i).decode() for i in range(d.tvtts_voice_count())]
	jobs = [(v, t) for v, lang in enumerate(languages) if not only or lang in only
		for t in range(len(TEXTS))]
	alone = {job: say(d, job[0], TEXTS[job[1]]) for job in jobs}

	random.seed(1)
	todo = jobs * TIMES
	random.shuffle(todo)
	lock = threading.Lock()
	wrong = []

	def work():
		while True:
			with lock:
				if not todo:
					return
				job = todo.pop()
			try:
				ok = say(d, job[0], TEXTS[job[1]]) == alone[job]
			except OSError as e:
				print("   %s: %s" % (languages[job[0]], e))
				ok = False
			if not ok:
				wrong.append(job)

	threads = [threading.Thread(target=work) for _ in range(THREADS)]
	for t in threads:
		t.start()
	for t in threads:
		t.join()
	print("%d-bit: %d spoken on %d threads, %d of them wrong" % (
		bits, len(jobs) * TIMES, THREADS, len(wrong)))
	for lang in sorted(set(languages)):
		n = sum(languages[v] == lang for v, _t in wrong)
		if n:
			print("   %s: %d" % (lang, n))
	print("all passed" if not wrong else "FAILED")
	return 1 if wrong else 0


if __name__ == "__main__":
	sys.exit(main())
