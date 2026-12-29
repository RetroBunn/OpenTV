"""Drive the NVDA add-on without NVDA.

Two halves are testable here.  synthDrivers/_opentv.py is the binding: the
ctypes signatures, the callback ABI, the background thread, and the order
audio and marks reach the player.  synthDrivers/opentv.py is the driver, which is
made on stand-ins of what it is made of; tests/nvda_source_test.py makes it on the
real ones.

That matters because speak() is where this add-on's bugs have been.  The
engine's letter-to-sound rules read the last word of an utterance
differently, so an escape placed after the final text turns a lone "a" from
the letter's name into the article -- and NVDA ends a capital with a closing
PitchCommand and an utterance with an index, both after the text.  The
driver has to hold those back, which is what the last section checks.

The NVDA modules both halves import are stubbed with the smallest thing that
behaves like the real one.

Usage: python tests/nvda_binding_test.py [build/bin/opentv-<version>.nvda-addon]

It is worth running with a Python of each width, since the driver has a library for
each.  Without an argument it is the sources here and the libraries in build/bin;
with a package it is what is in the package, unpacked.
"""

import json
import os
import struct
import sys
import tempfile
import types
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ADDON = os.path.join(ROOT, "platform", "windows", "nvda")

#: The engine's command introducer.  Spelled this way so that no string in
#: this file needs a backslash escape.
ESC = chr(27)

failures = 0


def check(ok, what):
	global failures
	print("%-56s %s" % (what, "ok" if ok else "FAIL"))
	if not ok:
		failures += 1


# ---- the NVDA modules the binding touches ---------------------------------


class FakePlayer:
	def __init__(self, **kw):
		self.kw = kw
		self.chunks = []      # (byte offset at feed time, size)
		self.events = []      # ("audio", nbytes) / ("mark", index)
		self.data = b""       # everything fed, so audio can be compared
		self.total = 0
		self.stopped = 0
		self.paused = None

	def feed(self, data, size=None, onDone=None):
		n = len(data) if size is None else size
		self.chunks.append((self.total, n))
		self.events.append(("audio", n))
		self.data += bytes(data[:n])
		self.total += n
		if onDone:
			# The real player runs this when the chunk finishes playing.
			onDone()

	def idle(self):
		pass

	def stop(self):
		self.stopped += 1

	def pause(self, switch):
		self.paused = switch

	def close(self):
		pass


def install_stubs():
	nvwave = types.ModuleType("nvwave")
	nvwave.WavePlayer = FakePlayer
	sys.modules["nvwave"] = nvwave

	logHandler = types.ModuleType("logHandler")

	class _Log:
		def error(self, *a, **k):
			print("   log.error:", a[0] if a else "")

		def warning(self, *a, **k):
			print("   log.warning:", a[0] if a else "")

		def debugWarning(self, *a, **k):
			pass

	logHandler.log = _Log()
	sys.modules["logHandler"] = logHandler

	# The output device is in audio from 2025.1 and in speech before it, so each
	# has its own here to tell which one the player was given.
	config = types.ModuleType("config")
	config.conf = {
		"audio": {"outputDevice": "default"},
		"speech": {"autoLanguageSwitching": True, "outputDevice": "Speakers"},
	}
	sys.modules["config"] = config

	# Custom voices are kept in NVDA's configuration folder.
	globalVars = types.ModuleType("globalVars")
	globalVars.appArgs = types.SimpleNamespace(
		configPath=tempfile.mkdtemp("-opentv-config"), secure=False)
	globalVars.settingsRing = None
	sys.modules["globalVars"] = globalVars
	speechDictHandler = types.ModuleType("speechDictHandler")
	speechDictHandler.loadVoiceDict = lambda synth: None
	sys.modules["speechDictHandler"] = speechDictHandler

	buildVersion = types.ModuleType("buildVersion")
	buildVersion.version_year, buildVersion.version_major = 2025, 1
	sys.modules["buildVersion"] = buildVersion


# ---- the NVDA modules the driver imports -----------------------------------


def install_driver_stubs():
	"""Enough of speech and synthDriverHandler to import the driver.

	The prosody commands are given their multiplier directly; the real ones
	work it out from the user's configured percentage, which is not something
	speak() can see or cares about.
	"""
	# NVDA installs gettext's _ as a builtin before importing drivers.
	import builtins
	if not hasattr(builtins, "_"):
		builtins._ = lambda text: text

	speech = types.ModuleType("speech")
	speech.__path__ = []
	commands = types.ModuleType("speech.commands")

	class SynthCommand:
		def __repr__(self):
			return type(self).__name__

	class IndexCommand(SynthCommand):
		def __init__(self, index):
			self.index = index

	class BreakCommand(SynthCommand):
		def __init__(self, time=0):
			self.time = time

	class CharacterModeCommand(SynthCommand):
		def __init__(self, state):
			self.state = state

	class _Prosody(SynthCommand):
		def __init__(self, multiplier=1):
			self.multiplier = multiplier

	class PitchCommand(_Prosody):
		pass

	class RateCommand(_Prosody):
		pass

	class LangChangeCommand(SynthCommand):
		def __init__(self, lang=None):
			self.lang = lang

	class PhonemeCommand(SynthCommand):
		"""One the driver does not support, to check it is merely ignored."""

	for cls in (SynthCommand, IndexCommand, BreakCommand, CharacterModeCommand,
	            PitchCommand, RateCommand, LangChangeCommand, PhonemeCommand):
		setattr(commands, cls.__name__, cls)

	speechTypes = types.ModuleType("speech.types")
	speechTypes.SpeechSequence = list

	handler = types.ModuleType("synthDriverHandler")

	# NVDA's SynthDriver is an AutoPropertyObject: _get_x and _set_x become
	# the property x.  Without that the driver's settings do not exist as
	# attributes, which is exactly how a broken one reaches a release --
	# the settings dialog is what fails, and nothing here used to touch it.
	class _AutoProperty(type):
		def __new__(mcs, name, bases, ns):
			cls = super().__new__(mcs, name, bases, ns)
			names = set()
			for key in ns:
				if key.startswith("_get_") or key.startswith("_set_"):
					names.add(key[5:])
			for n in names:
				setattr(cls, n, property(getattr(cls, "_get_" + n, None),
					                         getattr(cls, "_set_" + n, None)))
			return cls

	class SynthDriver(metaclass=_AutoProperty):
		# The real base bridges these two; a driver supplies _getAvailableX
		# and the property comes from here.  Custom settings get no such
		# bridge, which is the trap this whole section exists for.
		def _get_availableVoices(self):
			# Kept from the first time it is asked, as NVDA does.
			if not hasattr(self, "_availableVoices"):
				self._availableVoices = self._getAvailableVoices()
			return self._availableVoices

		def _get_availableVariants(self):
			return self._getAvailableVariants()

		@classmethod
		def VoiceSetting(cls):
			return "voice"

		@classmethod
		def RateSetting(cls, minStep=1):
			return "rate"

		@classmethod
		def PitchSetting(cls, minStep=1):
			return "pitch"

		@classmethod
		def VolumeSetting(cls, minStep=1):
			return "volume"

		def __init__(self):
			pass

	class _Notifier:
		def notify(self, **kw):
			pass

	handler.SynthDriver = SynthDriver
	# NVDA's VoiceInfo is a StringParameterInfo with a language on it; the
	# language is what drives automatic voice switching, so the stub has to
	# carry it or the tests cannot see whether the driver sets it.
	class VoiceInfo:
		def __init__(self, id, displayName, language=None):
			self.id, self.displayName = id, displayName
			self.language = language

	handler.VoiceInfo = VoiceInfo
	handler.synthDoneSpeaking = _Notifier()
	handler.synthIndexReached = _Notifier()

	autoSettings = types.ModuleType("autoSettingsUtils")
	autoSettings.__path__ = []
	ds = types.ModuleType("autoSettingsUtils.driverSetting")

	class DriverSetting:
		def __init__(self, id, displayNameWithAccelerator, availableInSettingsRing=False,
			defaultVal=None, displayName=None, useConfig=True):
			self.id = id
			self.defaultVal = defaultVal
			self.displayName = displayName or displayNameWithAccelerator.replace("&", "")

	ds.DriverSetting = DriverSetting
	us = types.ModuleType("autoSettingsUtils.utils")

	class StringParameterInfo:
		def __init__(self, id, displayName):
			self.id, self.displayName = id, displayName

	us.StringParameterInfo = StringParameterInfo
	sys.modules["autoSettingsUtils"] = autoSettings
	sys.modules["autoSettingsUtils.driverSetting"] = ds
	sys.modules["autoSettingsUtils.utils"] = us
	sys.modules["speech"] = speech
	sys.modules["speech.commands"] = commands
	sys.modules["speech.types"] = speechTypes
	sys.modules["synthDriverHandler"] = handler
	return commands


def endsWithEscape(text):
	"""Whether text finishes with an engine command rather than a word."""
	i = text.rfind(ESC)
	if i < 0:
		return False
	for j in range(i + 2, len(text)):
		if text[j].isalpha():
			return j == len(text) - 1
	return True


# ---- the binding -----------------------------------------------------------


def binding_tests(_opentv):
	marks = []
	done = []

	def onIndex(index):
		(done if index is None else marks).append(index)

	_opentv.initialize(onIndex)
	player = _opentv.player
	check(player.kw.get("samplesPerSec") == 11025, "player opened at 11025 Hz")
	check(player.kw.get("channels") == 1 and player.kw.get("bitsPerSample") == 16,
	      "player opened as 16-bit mono")
	check(player.kw.get("outputDevice") == "default",
	      "and on the device NVDA 2025.1 keeps in audio")

	nlang = _opentv.languageCount()
	check(_opentv.voiceCount() >= 10 * nlang,
	      "stock voices are present alongside any extra voices")
	want = ["Peter", "Sidney", "Eager Eddie", "Deep Douglas", "Biff",
	        "Grandpa Amos", "Melvin", "Alex", "Wanda", "Julia"]
	got = [_opentv.voiceName(i) for i in range(10)]
	check(got == want, "the voices are named in the engine's own order")
	if got != want:
		print("     got: %s" % ", ".join(got))
	check(_opentv.voiceRate(0) == 150 and _opentv.voiceRate(5) == 120,
	      "the elderly voice has its own slower default")

	# Every language says what it is called, and every voice which it speaks.
	codes = [_opentv.language(k) for k in range(nlang)]
	order = ["en", "de", "fr", "es", "it", "en-GB", "zh"]
	check(codes == [c for c in order if c in codes],
		"the languages are in SAPI 4's order, with OpenTV's own last")
	check(all(_opentv.languageName(c) for c in codes),
	      "every language has a name a person can read")
	check(_opentv.languageName("en") == "American English",
	      "and English's is the name the project uses elsewhere")
	table = _opentv.voices()
	check(len(table) == _opentv.voiceCount(), "the voice table is complete")
	check(all(t[1] in codes for t in table),
	      "every voice names a language the library has")
	check([t[2] for t in table[:10]] == list(range(10)),
	      "the index within a language counts from zero")
	if nlang > 1:
		want_es = ["Pedro", "Jorge", "Ricardo", "Paco", "Luis",
		           "Ezequiel", "Rogelio", "Carlos", "Josefa", "Isabel"]
		got_es = [t[3] for t in table if t[1] == "es"]
		check(got_es[:10] == want_es, "and so are the Spanish stock voices")
		if got_es[:10] != want_es:
			print("     got: %s" % ", ".join(got_es))
		check([t[2] for t in table if t[1] == "es"] == list(range(len(got_es))),
		      "Spanish counts from zero as well")
	if "it" in codes:
		want_it = ["Piero", "Sergio", "Giorgio", "Mauro", "Massimo",
		           "Armando", "Enzo", "Franco", "Grazia", "Licia", "Federico",
		           "Rico", "Umberto", "Gianni", "Rita", "Timoteo", "Wendy"]
		got_it = [t[3] for t in table if t[1] == "it"]
		check(got_it == want_it, "the Italian voices are all there, with Federico and the six after him")
		if got_it != want_it:
			print("     got: %s" % ", ".join(got_it))
		check(_opentv.languageName("it") == "Italian", "and Italian says it is Italian")
	if "de" in codes:
		want_de = ["Dieter", "Horst", "Willi", "Helmut", "Klaus",
		           "Opa", "Heinz", "Fritz", "Petra", "Marga", "Frank",
		           "Karsten", "Hans", "Jonas", "Rita", "Timo", "Wendy"]
		got_de = [t[3] for t in table if t[1] == "de"]
		check(got_de == want_de, "the German voices are all there, with Frank and the six after him")
		if got_de != want_de:
			print("     got: %s" % ", ".join(got_de))
		check(_opentv.languageName("de") == "German", "and German says it is German")
	if "fr" in codes:
		want_fr = ["Didier", "Gustave", "Guillaume", "J\xe9r\xf4me", "Nicolas",
		           "Gaston", "Henri", "Fran\xe7ois", "Madeleine", "Jacqueline",
		           "Fabrice", "S\xe9bastien", "Michel", "Jeannot", "Margot",
		           "Timoth\xe9e", "Nadia"]
		got_fr = [t[3] for t in table if t[1] == "fr"]
		check(got_fr == want_fr, "the French voices are all there, with Fabrice and the six after him")
		if got_fr != want_fr:
			print("     got: %s" % ", ".join(got_fr))
		check(_opentv.languageName("fr") == "French", "and French says it is French")

	# --- a plain utterance ---
	_opentv.speak("Hello world.")
	_opentv.bgQueue.join()
	check(player.total > 0, "speaking produced audio")
	check(len(done) == 1, "one done-speaking notification")

	# --- marks, and where they land ---
	before = player.total
	marks.clear()
	done.clear()
	text = (_opentv.markSequence(11) + "Alpha "
	        + _opentv.markSequence(22) + "beta "
	        + _opentv.markSequence(33) + "gamma.")
	audio_at_mark = []
	orig_feed = player.feed

	def spy(data, size=None, onDone=None):
		if onDone:
			audio_at_mark.append(player.total + (len(data) if size is None else size))
		orig_feed(data, size, onDone)

	player.feed = spy
	_opentv.speak(text)
	_opentv.bgQueue.join()
	player.feed = orig_feed
	check(marks == [11, 22, 33], "marks arrive in order with their own values")
	check(len(done) == 1, "the utterance still reports done")
	check(all(a <= player.total for a in audio_at_mark),
	      "each mark fires after the audio that precedes it")
	check(player.total > before, "the marked utterance produced audio")

	# --- cancelling ---
	marks.clear()
	done.clear()
	long_text = "This is a considerably longer sentence, " * 8
	_opentv.speak(long_text)
	_opentv.stop()
	_opentv.bgQueue.join()
	check(player.stopped >= 1, "cancelling stops the player")

	# and the synth still works afterwards
	after = player.total
	_opentv.speak("Still here.")
	_opentv.bgQueue.join()
	check(player.total > after, "the synth still speaks after a cancel")

	_opentv.pause(True)
	check(player.paused is True, "pause reaches the player")
	_opentv.pause(False)

	# --- the escapes the driver builds ---
	check(_opentv.markSequence(42) == ESC + "[42i", "mark escape")
	check(_opentv.breakSequence(0) == ESC + "[49s", "a zero break is silence")
	check(_opentv.breakSequence(500) == ESC + "[99s", "500 ms break")
	check(_opentv.breakSequence(60000) == ESC + "[255s", "a long break is clamped")
	check(_opentv.punctuationSequence(True) == ESC + "[2N", "punctuation on")
	check(_opentv.punctuationSequence(False) == ESC + "[2F", "punctuation off")
	check(_opentv.pitchSequence(170) == ESC + "[85p", "pitch escape is half the raw value")
	check(_opentv.pitchSequence(10) == ESC + "[25p", "a low pitch is clamped")
	check(_opentv.pitchSequence(9999) == ESC + "[200p", "a high pitch is clamped")
	check(_opentv.rateSequence(150) == ESC + "[150r", "rate escape")
	check(_opentv.rateSequence(3) == ESC + "[10r",
		"a low rate is clamped to the lowest there is")
	check(_opentv.rateSequence(9999) == ESC + "[600r",
		"a high rate is clamped to the highest OpenTV adds")

	def audioOf(text, **kw):
		start = len(player.data)
		_opentv.speak(text, **kw)
		_opentv.bgQueue.join()
		return player.data[start:]

	# --- a long one is heard while the rest of it is made ---
	# With nothing held back but what a mark has to go on the end of, and every byte and
	# every mark where the library puts it.
	import time

	sentence = "The old man walked down to the river, and looked at the boats. "
	for what, text in (
		("a long paragraph", sentence * 130),
		("a line longer than the library's input ring", sentence * 180),
		("one with marks in it", "".join(_opentv.markSequence(k + 1) + sentence * (k % 7 + 1) for k in range(24))),
	):
		mine, at, piece = [], [], [0]

		@_opentv.callbackType
		def direct(evPtr, user):
			e = evPtr.contents
			if e.type == _opentv.TVTTS_AUDIO:
				mine.append(_opentv.string_at(_opentv.cast(e.samples, _opentv.c_void_p), e.count * 2))
			elif e.type == _opentv.TVTTS_MARK:
				at.append((e.mark, e.samplePos * 2))
			return 0

		_opentv.bgQueue.join()
		_opentv.dll.tvtts_speak_utf16(_opentv.synth, text, direct, None)
		del marks[:]
		fed, heard = [], []
		start = player.total
		orig_feed = player.feed

		def spy(data, size=None, onDone=None):
			fed.append(len(data))
			done_ = None
			if onDone:
				def done_(n=len(marks)):
					onDone()
					heard.extend((m, player.total - start) for m in marks[n:])
			orig_feed(data, size, done_)

		player.feed = spy
		t = time.perf_counter()
		got = audioOf(text)
		t = time.perf_counter() - t
		player.feed = orig_feed
		check(got == b"".join(mine), "%s: every byte is the library's" % what)
		check(len(fed) > 10 and max(fed) < _opentv._hold * 2,
			"and it comes in pieces, the biggest %d bytes" % max(fed))
		if at and at[0][1] == 0 and marks[:1] == [at[0][0]]:
			# One that the text begins with has no sound to wait for.
			heard.insert(0, (at[0][0], 0))
		check([m for m, _ in heard if m] == [m for m, _ in at] and
			all(abs(b - c) < 1 for (_m, b), (_n, c) in zip(heard, at)),
			"and its %d marks are where the library has them" % len(at))
		check(t < 10, "and it does not take for ever (%.2f s)" % t)

	# --- output rate ---
	# The original's two, and five that the wide-band filter makes.
	check(all(_opentv.sampleRateHz(i) == hz for i, hz, _label in _opentv.SAMPLE_RATES)
		and _opentv.sampleRateHz(len(_opentv.SAMPLE_RATES)) == 0,
		"the output rates are the library's, %d of them" % len(_opentv.SAMPLE_RATES))
	check(_opentv.getSampleRate() == 1, "11 kHz is the default")
	before = len(player.data)
	# Reopened as an NVDA older than 2025.1 would, whose device is in speech.
	buildVersion = sys.modules["buildVersion"]
	buildVersion.version_year, buildVersion.version_major = 2024, 4
	check(_opentv.setSampleRate(0), "switching to 8 kHz is accepted")
	buildVersion.version_year, buildVersion.version_major = 2025, 1
	check(_opentv.getSampleRate() == 0, "and takes effect")
	check(_opentv.player.kw.get("samplesPerSec") == 8000,
		"the player is reopened at the new rate")
	check(_opentv.player.kw.get("outputDevice") == "Speakers",
		"and on the device an NVDA before 2025.1 keeps in speech")
	_opentv.speak("Hello world.")
	_opentv.bgQueue.join()
	check(len(_opentv.player.data) > 0, "and it still speaks")
	for i, hz, label in _opentv.SAMPLE_RATES[2:]:
		check(_opentv.setSampleRate(i) and _opentv.getSampleRate() == i
			and _opentv.player.kw.get("samplesPerSec") == hz, "%s, and the player with it" % label)
		_opentv.speak("Hello world.")
		_opentv.bgQueue.join()
		check(len(_opentv.player.data) > hz, "and it speaks")
	check(_opentv.setSampleRate(1), "switching back is accepted")
	check(_opentv.player.kw.get("samplesPerSec") == 11025, "player follows back")
	player = _opentv.player

	# --- the rate floor ---
	# Engine_SetSpeed does (wpm - 46) >> 3 unsigned, so below 46 the index
	# wraps to about 0x1fffffff and the engine reads wildly.  The original
	# crashes there too, so the setter floors it -- if it did not, this
	# would take the test process down rather than fail.
	_opentv.setRate(1)
	_opentv.bgQueue.join()
	check(len(audioOf("Hello world.")) > 0, "an absurdly low rate does not crash")
	_opentv.setRate(_opentv.voiceRate(0))
	_opentv.bgQueue.join()

	# --- what the letter bug actually is ---
	# The engine names a letter given on its own.  It stops doing so as soon
	# as anything follows, which is why the driver may not close an utterance
	# with an escape.  Both halves of that are worth pinning down.
	plain = audioOf("A")
	check(len(plain) > 0, "a lone letter speaks")
	check(audioOf(ESC + "[42i" + "A") == plain,
	      "an escape before the letter is harmless")
	check(audioOf("A" + ESC + "[42i") != plain,
	      "an escape after the letter changes how it reads")

	# --- a mark waits for the sound before it, whatever comes between them ---
	french = next(i for i, c, *_ in _opentv.voices() if c == "fr")
	for what, pieces in (
		("a new language begins with", [
			_opentv.Piece("Hello.", (1,), (0, 85, 150)),
			_opentv.Piece(_opentv.markSequence(2) + "Bonjour.", (), (french, 85, 150)),
		]),
		("in the same place as another", [
			_opentv.Piece("One" + _opentv.markSequence(1) + _opentv.markSequence(2) + " two."),
		]),
	):
		_opentv.bgQueue.join()
		del marks[:]
		waited = []
		orig_feed = player.feed

		def spy(data, size=None, onDone=None):
			n = len(marks)
			orig_feed(data, size, onDone)
			waited.extend(marks[n:])

		player.feed = spy
		_opentv.speakPieces(pieces, (0, 85, 150))
		_opentv.bgQueue.join()
		player.feed = orig_feed
		check([m for m in marks if m] == [1, 2] and [m for m in waited if m] == [1, 2],
			"a mark %s is not reported early" % what)
	marks.clear()
	done.clear()

	# --- so a trailing mark is reported rather than sent ---
	marks.clear()
	done.clear()
	check(audioOf("A", trailingMarks=[42]) == plain,
	      "a held mark leaves the letter alone")
	check(marks == [42], "a held mark is still reported")
	check(len(done) == 1, "and the utterance still reports done")

	# --- inline prosody is local to an utterance in the current API ---
	pitch0, rate0 = _opentv.voicePitch(0), _opentv.voiceRate(0)
	base = audioOf("Hello world.")
	raised = audioOf(ESC + "[150p" + "Hello world.")
	check(raised != base, "an inline pitch escape changes the audio")
	check(audioOf("Hello world.") == base,
	      "the next utterance restores the caller's configured pitch")
	audioOf(ESC + "[150p" + "Hello world.", restore=(pitch0, rate0))
	check(audioOf("Hello world.") == base,
	      "the restore the driver passes puts the pitch back exactly")
	audioOf(ESC + "[250r" + "Hello world.", restore=(pitch0, rate0))
	check(audioOf("Hello world.") == base, "and the rate with it")


# ---- the driver ------------------------------------------------------------


def driver_tests(_opentv, commands):
	from synthDrivers import opentv

	sent = []
	fired = []
	real_speak = _opentv.speakPieces

	def fake_speak(pieces, home=None):
		sent.append((pieces, home))

	_opentv.speakPieces = fake_speak

	# The binding is set up already, for the whole of the test.
	real_init = _opentv.initialize
	_opentv.initialize = lambda cb: None
	try:
		driver = opentv.SynthDriver()
	finally:
		_opentv.initialize = real_init
	driver._onIndexReached = fired.append

	def sayPieces(sequence):
		"""What is asked for, in pieces, and what is put back after it."""
		sent.clear()
		fired.clear()
		driver.speak(sequence)
		return sent[0] if sent else None

	def say(sequence):
		"""The same of something that is all one piece."""
		got = sayPieces(sequence)
		if got is None:
			return None
		(piece,), home = got
		return piece.text, list(piece.marks), home[1:]

	# Pitch is absolute: picking a voice must move the slider to where that
	# voice sits, rather than leaving it reading 50% for all ten.
	pitches = [_opentv.voicePitch(i) for i in range(10)]
	percents = [opentv._pitchToPercent(v) for v in pitches]
	check(len(set(percents)) == len(set(pitches)),
		"each voice's pitch maps to its own slider position")
	check(max(percents) - min(percents) > 50,
		"and they spread across it rather than bunching")
	# The slider covers the engine, not just the voices: everything above
	# Wanda is pitch the engine can reach and no stock voice uses.
	check(max(percents) < 75,
		"the slider keeps headroom above the highest voice")
	check(opentv._pitchFromPercent(100) > max(pitches) * 2,
		"and that headroom is worth having")
	check([p for _, p in sorted(zip(pitches, percents))] == sorted(percents),
		"a higher pitch always reads as a higher position")
	# The round trip only has to be close -- the slider is 101 steps over a
	# 210-unit range -- but a voice left alone must keep its exact pitch.
	# The slider is 101 steps over a ten-fold range, so one step is about
	# 2.3% -- a few units at the top.  A voice picked and left alone still
	# gets its exact pitch; this only bounds what moving the slider costs.
	check(all(abs(opentv._pitchFromPercent(opentv._pitchToPercent(v)) - v)
			<= max(2, v // 20) for v in pitches),
		"percent and pitch round-trip within a step")
	# 50..500 is what stage 2 clamps to, and 500 is the largest pitch
	# whose half still fits the byte it is stored in.
	check(opentv._pitchFromPercent(0) == 50,
		"the bottom of the slider is the engine's lowest pitch")
	check(opentv._pitchFromPercent(100) == 500,
		"and the top is its highest")

	# --- every declared setting must actually resolve --------------------
	# The settings dialog walks supportedSettings and, for each string
	# setting, reads available<Id>s off the synth -- note the capitalize(),
	# which lowercases the rest of the id.  A setting whose accessors are
	# named even slightly wrong raises there, and the whole dialog fails to
	# open.  That shipped once; this is here so it cannot again.
	real_init = _opentv.initialize
	_opentv.initialize = lambda cb: None
	try:
		synth = opentv.SynthDriver()
	finally:
		_opentv.initialize = real_init
	for setting in opentv.SynthDriver.supportedSettings:
		sid = getattr(setting, "id", setting)
		if not isinstance(sid, str):
			continue
		check(hasattr(synth, sid),
			"setting %r is readable as an attribute" % sid)
		# Only the string settings carry a choice list.
		if type(setting).__name__ == "DriverSetting":
			attr = "available%ss" % sid.capitalize()
			choices = getattr(synth, attr, None)
			check(choices is not None, "%s exists for setting %r" % (attr, sid))
			check(choices is not None and len(list(choices.values())) > 0,
				"%s offers at least one choice" % attr)
			# And the dialog round-trips the value through the property.
			if choices:
				first = list(choices.keys())[0]
				setattr(synth, sid, first)
				check(str(getattr(synth, sid)) == str(first),
					"setting %r round-trips through its property" % sid)

	# --- voice ids carry their language -----------------------------------
	# The ids are prefixed so that adding a language does not renumber anyone's
	# saved voice, and so NVDA can pick a voice by language.
	voices = synth.availableVoices
	codes = [_opentv.language(k) for k in range(_opentv.languageCount())]
	want = ["%s:%d" % (t[1], t[2]) for t in _opentv.voices()]
	check(list(voices) == want, "voices are keyed language:index")
	locales = {"en": "en_US", "de": "de_DE", "fr": "fr_FR", "es": "es_MX",
		"it": "it_IT", "en-GB": "en_GB", "zh": "zh_CN"}
	check(all(v.language == locales[k.partition(":")[0]] for k, v in voices.items()),
		"and each carries its language, as NVDA writes one")
	check(voices["en:8"].displayName == "Wanda (American English)",
		"the name a person reads says which language it speaks")
	if "es" in codes:
		check(voices["es:0"].displayName == "Pedro (Latin American Spanish)",
			"and so does a voice of the second language")
		check(voices["es:0"].language == "es_MX",
			"which is tagged for automatic language switching")
	if "it" in codes:
		check(voices["it:10"].displayName == "Federico (Italian)",
			"and Federico is listed under his own language")
		check(voices["it:0"].language == "it_IT",
			"and the Italian voices are tagged Italian")
	if "de" in codes:
		check(voices["de:10"].displayName == "Frank (German)",
			"the German Frank says which Frank he is")
		check(voices["en:10"].displayName != voices["de:10"].displayName,
			"and so does the English one")
		check(voices["de:0"].language == "de_DE",
			"and the German voices are tagged German")
	if "fr" in codes:
		check(voices["fr:3"].displayName == "J\xe9r\xf4me (French)",
			"a name with accents is read as it is written")
		check(voices["fr:0"].language == "fr_FR",
			"and the French voices are tagged French")

	# A setting saved before the prefix existed is a bare index and means
	# English; migrating it keeps people on the voice they chose.
	synth.voice = "3"
	check(synth.voice == "en:3", "a bare saved index migrates to English")
	check(synth._rateOf(50) == _opentv.voiceRate(3),
		"and really selects that voice")
	synth.voice = "en:5"
	check(synth.voice == "en:5", "a prefixed id is taken as it is")
	# A voice of another language is a different index to the library than
	# the number in its id, which is what the map in the driver is for.
	if "es" in codes:
		synth.voice = "es:2"
		es_index = next(t[0] for t in _opentv.voices() if t[1:3] == ("es", 2))
		check(synth.voice == "es:2", "a voice of another language selects")
		check(synth._voiceIndex("es:2") == es_index,
			"and reaches the library's own index for it")
		check(synth._rateOf(50) == _opentv.voiceRate(es_index),
			"so its defaults come from the right engine")
	synth.voice = "zz:99"
	check(synth.voice == "en:0", "an unknown voice falls back to the first")

	# The seven rates are in the list, and the setting keeps to them.
	check([v.displayName for v in synth.availableSamplerates.values()] ==
		["8 kHz", "11 kHz", "16 kHz", "22 kHz", "32 kHz", "44.1 kHz", "48 kHz"],
		"seven sample rates are offered")
	synth.samplerate = "5"
	check(synth.samplerate == "5" and
		_opentv.player.kw.get("samplesPerSec") == 44100, "44.1 kHz can be chosen")
	synth.samplerate = "7"
	check(synth.samplerate == "5", "one that there is not leaves it in place")
	synth.samplerate = "1"
	check(synth.samplerate == "1", "and back to 11 kHz")

	# The rate slider is even in speed, in every language: a third of the
	# voice's own at 0%, its own at 50% and five times it at 100%.
	for lang in codes:
		first = next(t[0] for t in _opentv.voices() if t[1] == lang)
		synth.voice = "%s:0" % lang
		rates = [synth._rateOf(p) for p in range(101)]
		speeds = [_opentv.dll.tvtts_speed_of_rate(first, w) for w in rates]
		check(rates[50] == _opentv.voiceRate(first),
			"%s: the middle of the rate slider is the voice's own rate" % lang)
		check(abs(speeds[0] - 333) < 12 and abs(speeds[100] - 5000) < 30,
			"%s: and its ends are a third and five times that" % lang)
		check(all(b >= a * 0.995 and b < a * 1.07
				for a, b in zip(speeds, speeds[1:])),
			"%s: with no step that is slower, and none that is a jump" % lang)
		check(sum(a == b for a, b in zip(rates, rates[1:])) <= 5,
			"%s: and all but a few of the steps are different rates" % lang)
	synth.voice = "en:0"
	synth.rate = 90
	check(synth._rateOf(90, 1.0) == synth._engineRate,
		"a rate command that changes nothing asks for the same rate")
	check(synth._rateOf(90, 1.1) > synth._engineRate,
		"and one that speeds up goes above it, even near the top")
	synth.rate = 50

	# The reported bug: changing voice left the slider reading 50%.
	moved = []
	for i in (0, 1, 8):
		pitch = _opentv.voicePitch(i)
		moved.append(opentv._pitchToPercent(pitch))
	check(len(set(moved)) == 3,
		"Peter, Sidney and Wanda each report a different slider position")
	check(moved[1] < moved[0] < moved[2],
		"lowest voice lowest, highest voice highest")

	check(commands.CharacterModeCommand not in opentv.SynthDriver.supportedCommands,
	      "the driver no longer claims character mode")

	# The sequence NVDA sends for a typed capital, verbatim in shape:
	# raise the pitch, the letter, put the pitch back.
	text, trailing, restore = say([
		commands.PitchCommand(multiplier=1.6),
		"A",
		commands.PitchCommand(),
	])
	check(text == ESC + "[68p" + "A", "a capital is raised in pitch before the letter")
	check(not endsWithEscape(text), "and nothing follows the letter")
	check(restore == (85, 150), "the pitch is put back through the setters instead")

	# NVDA ends an utterance with an index.
	text, trailing, restore = say([commands.IndexCommand(1), "A", commands.IndexCommand(2)])
	check(text == ESC + "[1i" + "A", "an index before the text is sent as an escape")
	check(trailing == [2], "an index after the text is held back")
	check(not endsWithEscape(text), "so the utterance still ends in the letter")

	# An index between two pieces of text is not trailing at all.
	text, trailing, restore = say(["one ", commands.IndexCommand(5), "two"])
	check(text == "one " + ESC + "[5i" + "two" and trailing == [],
	      "an index between words stays where it was")

	# Character mode is accepted and ignored.
	text, trailing, restore = say([
		commands.CharacterModeCommand(True),
		"A",
		commands.CharacterModeCommand(False),
	])
	check(text == "A", "character mode adds nothing either side of the letter")

	# A break after the last word has nothing left to apply to.
	text, trailing, restore = say(["Hi.", commands.BreakCommand(500)])
	check(text == "Hi." and trailing == [], "a trailing break is dropped")
	text, trailing, restore = say([commands.BreakCommand(500), "Hi."])
	check(text == ESC + "[99s" + "Hi.", "a leading break is kept")

	# An unsupported command is ignored rather than fatal.
	text, trailing, restore = say([commands.PhonemeCommand(), "Hi."])
	check(text == "Hi.", "an unsupported command is ignored")

	language_tests(_opentv, commands, driver, sayPieces, fired)

	# Nothing to say, but the notifications are still owed.
	check(say([commands.IndexCommand(9)]) is None, "an index alone speaks nothing")
	check(fired == [9, None], "and its mark and end are reported anyway")

	# ESC in the text would be read as a command.
	text, trailing, restore = say(["a" + ESC + "[2Nb"])
	check(ESC not in text, "an escape in the text is neutralised")

	_opentv.speakPieces = real_speak


def language_tests(_opentv, commands, driver, sayPieces, fired):
	"""Automatic language switching: NVDA names a language, and the driver changes
	voice for it."""
	import config

	Lang, Index, Pitch = (
		commands.LangChangeCommand, commands.IndexCommand, commands.PitchCommand)
	ids = {v: k for k, v in driver._voiceIds.items()}

	def spoken(sequence):
		pieces, home = sayPieces(sequence)
		return [(ids[p.settings[0]], p.text) for p in pieces], ids[home[0]]

	check(Lang in driver.supportedCommands, "the driver says it can change language")

	# What NVDA sends of a page in one language with a bit of another in it.
	got, home = spoken([Lang("en_US"), "Hello.", Lang("de_DE"), "Guten Tag.",
		Lang("en_US"), "Goodbye."])
	check(got == [("en:0", "Hello."), ("de:0", "Guten Tag."), ("en:0", "Goodbye.")],
		"a language is spoken by a voice of it, and back again")
	check(home == "en:0", "and the voice that was chosen is put back after")

	for lang, vid in (("de", "de:0"), ("de_AT", "de:0"), ("fr_FR", "fr:0"),
			("fr_CA", "fr:0"), ("es", "es:0"), ("es_ES", "es:0"), ("it_IT", "it:0"),
			("en_GB", "en-GB:0"), ("en-gb", "en-GB:0"), ("en", "en:0"),
			("en_AU", "en:0"), ("ja_JP", "en:0"), (None, "en:0")):
		got, home = spoken([Lang(lang), "x"])
		check(got == [(vid, "x")] and home == "en:0", "%s is for %s" % (lang, vid))

	# What NVDA asks, since 2026.1, to say that a language is not supported.
	check(all(driver.languageIsSupported(x) for x in (None, "en", "en_US", "en_AU",
		"en_GB", "de", "de_DE", "de_AT", "fr_CA", "es_ES", "es_MX", "it_CH")),
		"a language that will be spoken is supported, wherever it is of")
	check(not any(driver.languageIsSupported(x) for x in ("ja", "ja_JP", "pt_BR", "ru")),
		"and one that will not be is not")

	# The same speaker, wherever the voice is from.
	for vid, lang, want in (("en:1", "de", "de:1"), ("en:10", "de", "de:10"),
			("en:10", "fr", "fr:10"), ("en:8", "de", "de:9"), ("en:9", "de", "de:8"),
			("en:8", "es", "es:8"), ("de:9", "en", "en:8"), ("it:5", "fr", "fr:5"),
			("en-GB:3", "it", "it:3"),
			("en:11", "de", "de:11"), ("fr:13", "en_GB", "en-GB:13"),
			("en:14", "it", "it:14"), ("en:16", "es", "es:16")):
		driver.voice = vid
		check(spoken([Lang(lang), "x"])[0] == [(want, "x")],
			"%s speaks %s as %s" % (vid, lang, want))
	driver.voice = "en-GB:0"
	check(spoken([Lang("en_GB"), "x", Lang("en"), "y"])[0] == [("en-GB:0", "xy")],
		"a British voice is not changed for English that is of nowhere")
	check(spoken([Lang("en_US"), "x"])[0] == [("en:0", "x")],
		"but is for American")
	driver.voice = "en:0"

	# Marks, pauses and pitch over a change.
	pieces, _home = sayPieces([Index(1), "One ", Index(2), Lang("de"), Index(3), "zwei",
		Lang("en"), Index(4)])
	check([(p.text, p.marks) for p in pieces] ==
		[(ESC + "[1i" + "One ", (2,)), (ESC + "[3i" + "zwei", (4,))],
		"marks are reported on the side of a change they were on")
	check(not any(endsWithEscape(p.text) for p in pieces),
		"and no piece ends in an escape")
	pieces, _home = sayPieces(["One", commands.BreakCommand(500), Lang("de"), "zwei"])
	check([p.text for p in pieces] == ["One", ESC + "[99s" + "zwei"],
		"a pause before a change is made after it")
	pieces, _home = sayPieces([Lang("de"), Pitch(1.6), "A", Pitch()])
	check([p.text for p in pieces] == [ESC + "[68p" + "A"],
		"a capital is raised in the voice it is said in")
	pieces, _home = sayPieces([Pitch(2), "One", Lang("fr"), "deux"])
	check([p.text for p in pieces] == [ESC + "[%dp" % _opentv.voicePitch(p.settings[0]) + t
		for p, t in zip(pieces, ("One", "deux"))] and len(pieces) == 2,
		"a pitch that is still in effect is, of the next voice's own")

	# Where the sliders are, the other voice's are too.
	driver.rate = 80
	driver.pitch = 40
	pieces, home = sayPieces(["One", Lang("fr"), "deux"])
	(v1, p1, r1), (v2, p2, r2) = (p.settings for p in pieces)
	check((v1, p1, r1) == home == (v1, driver._enginePitch, driver._engineRate),
		"the chosen voice is as the sliders have it")
	check(abs(p2 - p1 * _opentv.voicePitch(v2) / _opentv.voicePitch(v1)) <= 1,
		"the other is as far from its own pitch")
	a, b = (_opentv.dll.tvtts_speed_of_rate(v, r) for v, r in ((v1, r1), (v2, r2)))
	check(abs(a - b) < a * 0.03, "and as fast as its own rate is")
	driver.rate = 50
	driver.pitch = 23

	# And only when it is wanted: NVDA names the language to report it as well.
	config.conf["speech"]["autoLanguageSwitching"] = False
	check(spoken([Lang("de"), "Hallo"])[0] == [("en:0", "Hallo")],
		"with automatic switching off the voice stays")
	config.conf["speech"]["autoLanguageSwitching"] = True
	check(sayPieces([Lang("de"), Index(7)]) is None and fired == [7, None],
		"a change with nothing said after it is still reported")


def piece_tests(_opentv):
	"""Pieces of one utterance, through the library."""
	marks, done = [], []
	_opentv.onIndexReached = lambda i: (done if i is None else marks).append(i)
	player = _opentv.player

	def audioOf(pieces, home):
		start = len(player.data)
		marks.clear()
		done.clear()
		_opentv.speakPieces(pieces, home)
		_opentv.bgQueue.join()
		return player.data[start:]

	table = {"%s:%d" % (t[1], t[2]): t[0] for t in _opentv.voices()}
	Piece = _opentv.Piece

	def settings(vid):
		v = table[vid]
		return v, _opentv.voicePitch(v), _opentv.voiceRate(v)

	en, de = settings("en:0"), settings("de:0")
	one = audioOf([Piece("Hello there.", (), en)], en)
	two = audioOf([Piece("Guten Tag.", (), de)], en)
	both = audioOf([Piece("Hello there.", (1,), en), Piece("Guten Tag.", (2,), de)], en)
	check(len(one) > 0 and len(two) > 0 and both == one + two,
		"two pieces are what each of them is alone")
	check(marks == [1, 2], "each piece's marks are reported")
	check(len(done) == 1, "and there is one end to it")
	check(audioOf([Piece("Hello there.")], None) == one,
		"the voice, the pitch and the rate are as they were after it")

	# A quiet voice stays quiet in another language.
	def loudest(data):
		return max(abs(x) for x in memoryview(data).cast("h"))

	_opentv.setVolume(0x2000)
	_opentv.bgQueue.join()
	quiet = audioOf([Piece("Hello there.", (), en), Piece("Guten Tag.", (), de)], en)
	check(loudest(quiet[len(one):]) * 2 < loudest(two), "and as loud")
	_opentv.setVolume(0xFFFF)
	_opentv.bgQueue.join()

	# Stopping between them.
	_opentv.speakPieces([Piece("One, two, three, four. " * 6, (), en)] * 4, en)
	_opentv.stop()
	_opentv.bgQueue.join()
	check(audioOf([Piece("Hello there.")], None) == one,
		"stopping part way through leaves the voice as it was")


def custom_tests(_opentv, commands):
	"""Voices that somebody has made: the library's part, where they are kept, and the
	driver's."""
	import globalVars
	from synthDrivers import _opentvVoices as store, opentv

	player = _opentv.player
	params = _opentv.params()
	keys = [p.key for p in params]
	check(len(params) >= 20 and len(set(keys)) == len(keys) and keys[0] == "pitch",
		"the library says what there is to set of a voice")
	check(all(p.name and p.group and p.min < p.max for p in params),
		"each with a name, a group and a range")
	voices = store.libraryVoices()
	check(all(p.min <= v <= p.max for vid in voices
		for p, v in zip(params, _opentv.voiceValues(voices[vid][0]))),
		"and every voice of its own is within them")

	def audio(settings, text="Hello there, how are you?"):
		start = len(player.data)
		_opentv.speakPieces([_opentv.Piece(text, (), settings)], settings)
		_opentv.bgQueue.join()
		return player.data[start:]

	def of(voice):
		return voice, _opentv.voicePitch(voice), _opentv.voiceRate(voice)

	# One in each language, unchanged and changed, by turns: they share a slot.
	for code in ("en", "de", "fr", "es", "it", "en-GB", "zh"):
		base = code + ":3"
		index = voices[base][0]
		text = "\u4f60\u597d" if code == "zh" else "Hello there."
		same = store.custom(base, store.defaults(base))
		other = store.custom(base, dict(store.defaults(base), head=80, breathiness=40))
		# The French engine's first utterance is not quite what it says after that.
		audio(of(index), text)
		was = audio(of(index), text)
		check(audio(of(same), text) == was, "%s: a voice with nothing changed is that voice" % code)
		changed = audio(of(other), text)
		check(changed != was and len(changed) > 5000, "%s: and with something changed is not" % code)
		check(audio(of(same), text) == was and audio(of(other), text) == changed,
			"%s: one after the other is each as it was" % code)

	# ---- where they are kept

	path = os.path.join(globalVars.appArgs.configPath, store.FILE_NAME)
	check(store.load() == {} and not os.path.exists(path), "there are none to begin with")
	values = dict(store.defaults("en:0"), pitch=120, head=110)
	first = store.save(None, "  My  voice ", "en:0", values)
	check(first == "custom:1" and store.load()[first] == ("My voice", "en:0", {"pitch": 120, "head": 110}),
		"one that is saved has what is different about it")
	check(store.values(first) == values, "and all of its settings are to be had")

	def again():
		store._records = None
		return store.load()

	check(again()[first] == ("My voice", "en:0", {"pitch": 120, "head": 110}), "it is there after a restart")
	check(store.save(first, "Ren\u00e9", "fr:2", store.defaults("fr:2")) == first
		and again() == {first: ("Ren\u00e9", "fr:2", {})}, "it can be changed, name and all")
	second = store.save(None, "Other", "de:1", dict(store.defaults("de:1"), pitch=9999))
	check(second == "custom:2" and store.load()[second].changes == {"pitch": 500},
		"what is out of range is held in it")
	check(store.find("REN\u00c9") == first, "a name is found whatever its capitals")
	check(store.save(second, "ren\u00e9", "de:1", store.defaults("de:1")) == second
		and list(store.load()) == [second], "one with the name of another replaces it")
	store.delete(second)
	check(again() == {} and store.save(None, "Third", "en:0", values) == "custom:3",
		"the number of one that has gone is not used again")

	def refused(do, *args):
		try:
			do(*args)
		except store.VoiceError as e:
			return bool(str(e))
		return False

	check(refused(store.save, None, " \t ", "en:0", values), "a voice needs a name")
	check(refused(store.save, None, "x", "xx:0", values), "and a voice there is to be made from")

	# ---- in a file of its own

	folder = tempfile.mkdtemp("-opentv-voices")
	sent = os.path.join(folder, "Third" + store.EXTENSION)
	store.exportVoice("custom:3", sent)
	copy = store.importVoice(sent)
	check(store.load()[copy] == ("Third (2)", "en:0", {"pitch": 120, "head": 110}),
		"a voice that is exported and imported is another like it")
	store.delete("custom:3")
	store.delete(copy)
	third = store.importVoice(sent)
	check(store.load()[third].name == "Third", "under its own name if nothing has it")

	good = {"format": "opentv-voice", "version": 1, "name": "N", "base": "en:0", "settings": {}}
	bad = os.path.join(folder, "bad.otv")
	kept = dict(store.load())
	for what, data in (
		("is not JSON", b"\xff\xfe\x00"),
		("is a list", b"[]"),
		("is nested without end", b"[" * 60000),
		("is far too long", b" " * (store.MAX_FILE + 1)),
		("is of something else", json.dumps(dict(good, format="dectalk-voice")).encode()),
		("is of a later version", json.dumps(dict(good, version=2)).encode()),
		("has no name", json.dumps(dict(good, name=None)).encode()),
		("is made from no voice there is", json.dumps(dict(good, base="xx:1")).encode()),
		("is made from a list", json.dumps(dict(good, base=["en:0"])).encode()),
		("has no settings", json.dumps(dict(good, settings=3)).encode()),
		("has a setting that is text", json.dumps(dict(good, settings={"head": "9"})).encode()),
		("has one that is not a number", b'{"format":"opentv-voice","version":1,"name":"N","base":"en:0","settings":{"head":NaN}}'),
	):
		with open(bad, "wb") as f:
			f.write(data)
		check(refused(store.importVoice, bad) and store.load() == kept, "a file that %s is refused" % what)
	check(refused(store.importVoice, os.path.join(folder, "none.otv")), "and one that is not there")
	with open(bad, "w", encoding="utf-8") as f:
		json.dump(dict(good, name="A\n\u0007B", settings={"head": 10 ** 30, "unheard of": 1}), f)
	odd = store.importVoice(bad)
	check(store.load()[odd] == ("A B", "en:0", {"head": params[keys.index("head")].max}),
		"what is merely odd in one is put right")
	store.delete(odd)

	# What this version does not know what to do with is not lost by it.
	with open(path, encoding="utf-8") as f:
		data = json.load(f)
	data["voices"]["50"] = {"name": "Later", "base": "pt:0", "settings": {}}
	with open(path, "w", encoding="utf-8") as f:
		json.dump(data, f)
	check(list(again()) == [third], "a voice made from one there is not is left out")
	store.save(None, "Next", "en:0", values)
	with open(path, encoding="utf-8") as f:
		data = json.load(f)
	check(data["voices"]["50"]["name"] == "Later" and "51" in data["voices"], "and is still in the file")
	with open(path, "w") as f:
		f.write("{")
	check(again() == {} and os.path.exists(path + ".unreadable"), "a file that is broken is put aside")
	globalVars.appArgs.secure = True
	check(refused(store.save, None, "x", "en:0", values) and not os.path.exists(path),
		"nothing is written from the sign-in screen")
	globalVars.appArgs.secure = False

	# ---- in the driver

	mine = store.save(None, "Mine", "en:0", dict(store.defaults("en:0"), pitch=120, breathiness=30))
	real_init = _opentv.initialize
	_opentv.initialize = lambda cb: None
	try:
		synth = opentv.SynthDriver()
	finally:
		_opentv.initialize = real_init
	listed = synth.availableVoices
	check(list(listed)[-1] == mine and listed[mine].displayName == "Mine (American English)"
		and listed[mine].language == "en_US", "it is in the list of voices, with its language")
	synth.voice = mine
	check(synth.voice == mine and synth._enginePitch == 120 and
		synth.pitch == opentv._pitchToPercent(120), "it can be chosen, and brings its own pitch")
	check(synth._rateOf(50) == _opentv.voiceRate(0), "and the rate of the voice it is made from")

	sent = []
	real_speak = _opentv.speakPieces
	_opentv.speakPieces = lambda pieces, home=None: sent.append((pieces, home))

	def said(*sequence):
		sent.clear()
		synth.speak(list(sequence))
		return sent[0]

	Lang = commands.LangChangeCommand
	pieces, home = said("One ", Lang("de"), "zwei", Lang("en"), "three", Lang("en_GB"), "four")
	voice = store.voice(mine)
	check(home[0] == voice and [p.settings[0] == voice for p in pieces] == [True, False, True, False],
		"it speaks what is in its own language")
	german = pieces[1].settings[0]
	there = dict(zip(keys, _opentv.voiceValues(voices["de:0"][0])))
	check(german.like == voices["de:0"][0] and
		dict(zip(keys, german.values)) == dict(there, pitch=120, breathiness=30),
		"in German it is Dieter, with the same things different")
	check(pieces[1].settings[1] == 120, "at the pitch it is given")
	check(pieces[3].settings[0].like == voices["en-GB:0"][0], "and in British English it is Nigel")
	synth.pitch = 60
	pieces, home = said("One ", Lang("de"), "zwei")
	check(home[1] == pieces[1].settings[1] == synth._enginePitch, "the pitch slider moves both")

	# A change while it is in use.
	store.save(mine, "Mine", "en:0", dict(store.defaults("en:0"), pitch=120, breathiness=60))
	synth.refreshVoices()
	check(synth.voice == mine and dict(zip(keys, synth._custom.values))["breathiness"] == 60
		and synth.pitch == 60, "a change to it is taken up, and the pitch slider stays")
	store.save(mine, "Renamed", "en:0", dict(store.defaults("en:0"), pitch=140))
	synth.refreshVoices()
	check(synth.availableVoices[mine].displayName == "Renamed (American English)"
		and synth._enginePitch == 140, "a change to its pitch moves the slider, and its name the list")
	synth.previewVoice("de:1", dict(store.defaults("de:1"), pitch=90))
	(piece,), home = sent[-1]
	check(piece.settings[0].like == voices["de:1"][0] and piece.settings[1] == 90 and
		home[0] == store.voice(mine), "a voice can be tried without keeping it")
	synth.previewVoice("de:1", dict(store.defaults("de:1"), pitch=9999))
	check(sent[-1][0][0].settings[1] == 500, "within the range of each setting")
	check(set(opentv.PREVIEWS) == {_opentv.language(k) for k in range(_opentv.languageCount())},
		"and there is something to say in every language")
	store.delete(mine)
	synth.refreshVoices()
	check(synth.voice == "en:0" and mine not in synth.availableVoices and synth._custom is None,
		"when it is deleted, the voice it was made from speaks")
	synth.voice = "custom:77"
	check(synth.voice == "en:0", "and one that is not there is the first")
	_opentv.speakPieces = real_speak
	start = len(player.data)
	for code in opentv.PREVIEWS:
		before = len(player.data)
		synth.previewVoice(code + ":0", dict(store.defaults(code + ":0"), head=90))
		_opentv.bgQueue.join()
		check(len(player.data) - before > 60000, "a trial in %s is heard" % code)


def main():
	global failures
	package = sys.argv[1] if len(sys.argv) > 1 else None
	bits = struct.calcsize("P") * 8
	print("a %d-bit process, and %s" % (bits, package or "the sources"))
	install_stubs()
	commands = install_driver_stubs()
	addon = ADDON
	if package:
		# A DLL cannot be deleted while it is loaded, so the folder is left to
		# the system's own clearing out.
		addon = tempfile.mkdtemp("-opentv")
		with zipfile.ZipFile(package) as z:
			z.extractall(addon)
	sys.dont_write_bytecode = True
	sys.path.insert(0, addon)
	from synthDrivers import _opentv
	check(os.path.dirname(os.path.dirname(os.path.abspath(_opentv.__file__))) == addon,
		"the driver is the one asked for")
	check(_opentv._dllPath() == os.path.join(addon, "synthDrivers",
			{64: "x64", 32: "x86"}[bits], "tvtts.dll"),
		"and it wants the library of this width")
	if not package:
		# Exercise the current build, not a stale DLL left beside the sources.
		_opentv._dllPath = lambda: os.path.join(ROOT, "build", "bin",
			{64: "tvtts64.dll", 32: "tvtts.dll"}[bits])

	check(_opentv.isAvailable(), "the library is where the driver expects it")
	binding_tests(_opentv)
	print()
	driver_tests(_opentv, commands)
	print()
	piece_tests(_opentv)
	print()
	custom_tests(_opentv, commands)

	_opentv.terminate()
	check(_opentv.synth is None, "terminate tears the synth down")

	print("all passed" if not failures else "FAILED")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
