# TruVoice for NVDA: the binding to the library.
# This file is covered by the GNU General Public License, version 2 or later.

"""Loads the TruVoice library, runs synthesis on a background thread and
feeds NVDA's audio player.

The library is synchronous: ``tvtts_speak_utf16`` blocks and calls back with
audio and index marks interleaved in stream order, and the callback aborts it
by returning non-zero.  That suits a screen reader -- cancellation is a flag
rather than a lock -- but it has to run somewhere other than the thread NVDA
calls ``speak`` on, hence the queue and thread here, which follow the shape of
NVDA's own eSpeak driver.
"""

# NVDA ran on Python 3.7 until 2024.1, which cannot evaluate "int | None".
from __future__ import annotations

import os
import queue
import threading
from ctypes import (
	CDLL,
	CFUNCTYPE,
	POINTER,
	Structure,
	c_char_p,
	c_int,
	c_int16,
	c_int32,
	c_uint32,
	c_void_p,
	c_wchar_p,
	cast,
	sizeof,
	string_at,
)

from typing import NamedTuple

import nvwave
from logHandler import log

#: The engine's native sample rate, and the one the driver begins at.  See
#: SAMPLE_RATES for the others.
SAMPLE_RATE = 11025

#: NVDA has been a 64-bit process since 2026.1 and was a 32-bit one before that,
#: and a process can only load a library of its own width.  The package has both,
#: in folders that TGSpeechBox, by Tamas Geczy, names the same way.
ARCH_FOLDER = {4: "x86", 8: "x64"}[sizeof(c_void_p)]

TVTTS_AUDIO = 0
TVTTS_MARK = 1
TVTTS_END = 2


class TvttsEvent(Structure):
	_fields_ = [  # noqa: RUF012
		("type", c_int32),
		("count", c_uint32),
		("samples", POINTER(c_int16)),
		("mark", c_uint32),
		("samplePos", c_uint32),
	]


class _ParamInfo(Structure):
	_fields_ = [  # noqa: RUF012
		("key", c_char_p),
		("name", c_char_p),
		("group", c_char_p),
		("unit", c_char_p),
		("min", c_int32),
		("max", c_int32),
	]


callbackType = CFUNCTYPE(c_int, POINTER(TvttsEvent), c_void_p)

dll = None
#: The library, once it has been loaded, whether or not it is what is speaking.
_loaded = None
player = None
bgThread = None
bgQueue = None
synth = None
onIndexReached = None
isSpeaking = False
#: Audio handed to us but not yet given to the player.  It is held so that a
#: mark can be attached to the chunk it follows: see _callback.
_pending = bytearray()
#: And how much of it before the player has it, mark or no mark: two seconds, in
#: bytes.  What is longer is heard while the rest of it is made.
HOLD_SECONDS = 2
_hold = SAMPLE_RATE * 2 * HOLD_SECONDS
#: Marks the driver could not put in the text, because an escape after the
#: last word changes how the engine reads it.  Reported at the end instead.
_trailingMarks = ()
#: Whether what is being spoken is the last piece of an utterance, after which
#: there is an end to report.  A change of language makes pieces of one.
_lastPiece = True


def _dllPath() -> str:
	return os.path.join(os.path.dirname(__file__), ARCH_FOLDER, "tvtts.dll")


def _outputDevice() -> str:
	"""The audio device NVDA is set to speak through.

	2025.1 moved the setting from speech to audio, and keeps a device ID in it
	rather than a name.  Each version's player takes what that version keeps.
	"""
	import buildVersion
	import config

	if (buildVersion.version_year, buildVersion.version_major) >= (2025, 1):
		return config.conf["audio"]["outputDevice"]
	return config.conf["speech"]["outputDevice"]


#: Whether the player has been given any of the utterance that is being spoken.
_fed = False


def _flush(onDone=None):
	"""Give the player everything held so far, and hang onDone off it."""
	global _pending, _fed
	if _pending:
		data, _pending = bytes(_pending), bytearray()
		_fed = True
		player.feed(data, onDone=onDone)
	elif onDone and _fed:
		# A second mark in one place, or one that a new language begins with.  What was
		# fed before it may still be playing, so it waits its turn behind two samples
		# of silence.
		player.feed(bytes(4), onDone=onDone)
	elif onDone:
		onDone()


@callbackType
def _callback(evPtr, user):  # noqa: ARG001
	try:
		global _pending, isSpeaking
		if not isSpeaking:
			return 1
		ev = evPtr.contents
		if ev.type == TVTTS_AUDIO:
			# Never all of it: a mark that is next has to have some to go on the end of.
			if len(_pending) >= _hold:
				_flush()
			_pending += string_at(cast(ev.samples, c_void_p), ev.count * 2)
		elif ev.type == TVTTS_MARK:
			# Everything before this mark has already been handed over, so
			# the notification belongs on the end of what is buffered.
			mark = ev.mark
			_flush(onDone=lambda mark=mark: onIndexReached(mark))
		elif ev.type == TVTTS_END:
			# player.idle() waits for that last chunk, so the held marks
			# have been reported by the time the end notification goes.
			marks = _trailingMarks
			if marks or _lastPiece:
				_flush(onDone=lambda: [onIndexReached(m) for m in marks])
			if _lastPiece:
				player.idle()
				isSpeaking = False
				onIndexReached(None)
		return 0
	except Exception:
		log.error("TruVoice callback", exc_info=True)
		return 1


class BgThread(threading.Thread):
	def __init__(self):
		super().__init__(name=f"{self.__class__.__module__}.{self.__class__.__qualname__}")
		self.daemon = True

	def run(self):
		while True:
			func, args, kwargs = bgQueue.get()
			if not func:
				break
			try:
				func(*args, **kwargs)
			except Exception:
				log.error("Error running function from queue", exc_info=True)
			bgQueue.task_done()


def _execWhenDone(func, *args, mustBeAsync=False, **kwargs):
	if mustBeAsync or bgQueue.unfinished_tasks != 0:
		bgQueue.put((func, args, kwargs))
	else:
		func(*args, **kwargs)


class Param(NamedTuple):
	"""Something that can be set of a voice, as the library has it."""
	#: What a file knows it by.
	key: str
	name: str
	group: str
	#: "%", "Hz" or nothing.
	unit: str
	min: int
	max: int


class CustomVoice(NamedTuple):
	"""A voice that somebody has made.  It can be given to anything here that takes a
	voice, which is otherwise the index of one the library has."""
	#: The voice of the library's it is made from, which is what language it speaks.
	like: int
	#: A value for each of params().
	values: tuple


#: What each language's slot for one of those has in it (tvtts_define_voice).
_defined = {}


def _number(voice) -> int:
	"""The number the library has for a voice.

	There is one slot in use for a language, and it is given the voice that is about to
	speak: nothing is ever part way through speaking when this is called.
	"""
	if not isinstance(voice, CustomVoice):
		return voice
	code = voiceLanguage(voice.like)
	known = _defined.get(code)
	if known is None or known[0] != voice:
		values = (c_int32 * len(voice.values))(*voice.values)
		number = dll.tvtts_define_voice(0, voice.like, values, len(values))
		if number < 0:
			log.error("OpenTV: the library would not take a voice: %r" % (voice,))
			return voice.like
		known = _defined[code] = (voice, number)
	return known[1]


class Piece(NamedTuple):
	"""Some text in one voice, or in whichever is set."""
	text: str
	#: Marks to report once it has been heard.
	marks: tuple = ()
	#: (voice, pitch, rate), or None to speak it as things are.
	settings: tuple | None = None


def _setSettings(settings):
	voice, pitch, rate = settings
	if voice is not None:
		# First: a voice of another language is another engine.
		dll.tvtts_set_voice(synth, _number(voice))
	dll.tvtts_set_pitch(synth, pitch)
	dll.tvtts_set_rate(synth, rate)


def _speak(pieces, home=None):
	global isSpeaking, _pending, _trailingMarks, _lastPiece, _fed
	isSpeaking = True
	_pending = bytearray()
	_fed = False
	for i, piece in enumerate(pieces):
		# stop() may have come between two of them.
		if not isSpeaking:
			break
		_trailingMarks = piece.marks
		_lastPiece = i == len(pieces) - 1
		if piece.settings is not None:
			_setSettings(piece.settings)
		dll.tvtts_speak_utf16(synth, c_wchar_p(piece.text), _callback, None)
	_trailingMarks = ()
	_lastPiece = True
	# An inline pitch or rate escape changes the same state the setters
	# do and stays in effect afterwards, so a capital's raised pitch
	# would stay raised for good if it were not put back here; and so would
	# the voice of another language.
	if home is not None:
		_setSettings(home)


def speakPieces(pieces, home=None):
	"""Speak some pieces as one utterance, and put the voice, pitch and rate back."""
	_execWhenDone(_speak, pieces, home, mustBeAsync=True)


def speak(text: str, trailingMarks=(), restore=None):
	"""Speak some text in the voice that is set, and put the pitch and rate back."""
	speakPieces(
		[Piece(text, tuple(trailingMarks))],
		None if restore is None else (None, *restore),
	)


def stop():
	"""Drop anything queued and cut the current utterance short."""
	global isSpeaking, _pending, _trailingMarks
	# Let the callback unwind the library, then clear the queue of anything
	# not yet started.
	isSpeaking = False
	_trailingMarks = ()
	try:
		while True:
			bgQueue.get_nowait()
			bgQueue.task_done()
	except queue.Empty:
		pass
	_pending = bytearray()
	player.stop()


def pause(switch: bool):
	player.pause(switch)


#: The language a voice belongs to when the library will not say, which
#: happens only if the binding is older than the library it loaded.
DEFAULT_LANGUAGE = 'en'


def languageCount() -> int:
	return _library().tvtts_language_count()


def language(index: int) -> str:
	code = _library().tvtts_language(index)
	return code.decode('ascii') if code else ''


def languageName(code: str) -> str:
	"""A language as a person reads it: "American English"."""
	name = _library().tvtts_language_name(code.encode('ascii'))
	return name.decode('mbcs') if name else code


def voiceLanguage(index: int) -> str:
	code = _library().tvtts_voice_language(index)
	return code.decode('ascii') if code else DEFAULT_LANGUAGE


def voices() -> list:
	"""Every voice the library carries, in its own order.

	The library numbers voices across the languages -- English's first, then
	the next language's -- and each one says which language it speaks.  What comes back is
	(index, language code, index within that language, name, language name),
	because the driver's voice ids are "<language>:<index within it>": that way
	adding a language does not renumber anybody's saved voice, while the index
	the library wants is still to hand.
	"""
	out = []
	counts = {}
	for i in range(voiceCount()):
		code = voiceLanguage(i)
		local = counts.get(code, 0)
		counts[code] = local + 1
		out.append((i, code, local, voiceName(i), languageName(code)))
	return out


#: The output rates the library has, as (index, hertz, label), and there are no
#: others.  The first two are the engine's own.  The rest are the second of them
#: with a wide-band filter after it, which gives the voice a top above 5.5 kHz.
SAMPLE_RATES = (
	(0, 8000, '8 kHz'),
	(1, 11025, '11 kHz'),
	(2, 16000, '16 kHz'),
	(3, 22050, '22 kHz'),
	(4, 32000, '32 kHz'),
	(5, 44100, '44.1 kHz'),
	(6, 48000, '48 kHz'),
)


def sampleRateHz(which: int) -> int:
	return dll.tvtts_sample_rate_hz(which)


def getSampleRate() -> int:
	return dll.tvtts_get_sample_rate(synth)


def setSampleRate(which: int) -> bool:
	"""Change the output rate, reopening the player to match.

	The engine rebuilds its filters for the new rate, so this cannot be done
	part way through an utterance; anything still speaking is stopped first.
	"""
	global player, _hold
	if which == getSampleRate():
		return True
	stop()
	bgQueue.join()
	if dll.tvtts_set_sample_rate(synth, which) != 0:
		log.error('TruVoice: could not change sample rate to %r' % (which,))
		return False
	hz = sampleRateHz(which)
	_hold = hz * 2 * HOLD_SECONDS
	old = player
	player = nvwave.WavePlayer(
		channels=1,
		samplesPerSec=hz,
		bitsPerSample=16,
		outputDevice=_outputDevice(),
	)
	try:
		old.close()
	except Exception:
		log.debugWarning('TruVoice: closing the old player failed')
	return True


def _setVoice(voice):
	dll.tvtts_set_voice(synth, _number(voice))


def setVoice(voice):
	_execWhenDone(_setVoice, voice)


def setRate(wpm: int):
	_execWhenDone(dll.tvtts_set_rate, synth, wpm)


def setPitch(value: int):
	_execWhenDone(dll.tvtts_set_pitch, synth, value)


def setVolume(value: int):
	_execWhenDone(dll.tvtts_set_volume, synth, value)


def voiceCount() -> int:
	return _library().tvtts_voice_count()


def voiceName(index: int) -> str:
	name = _library().tvtts_voice_name(index)
	return name.decode("utf-8") if name else str(index)


def params() -> tuple:
	"""What there is to set of a voice, in the library's order."""
	lib = _library()
	out = []
	for i in range(lib.tvtts_voice_param_count()):
		p = lib.tvtts_voice_param(i).contents
		out.append(Param(
			p.key.decode("ascii"), p.name.decode("ascii"), p.group.decode("ascii"),
			p.unit.decode("ascii"), p.min, p.max,
		))
	return tuple(out)


def voiceValues(voice) -> tuple:
	"""What a voice has for each of params()."""
	if isinstance(voice, CustomVoice):
		return voice.values
	lib = _library()
	values = (c_int32 * lib.tvtts_voice_param_count())()
	if lib.tvtts_get_voice_params(voice, values, len(values)) < 0:
		raise ValueError("no voice %r" % (voice,))
	return tuple(values)


def voiceRate(voice) -> int:
	return _library().tvtts_voice_rate(voice.like if isinstance(voice, CustomVoice) else voice)


def rateOfSpeed(voice, permille: int) -> int:
	"""Words a minute at which a voice is this many thousandths as fast as it
	is of itself.  Words a minute are not an even scale, and not the same one
	in any two languages; a speed is."""
	return _library().tvtts_rate_of_speed(
		voice.like if isinstance(voice, CustomVoice) else voice, permille)


def voicePitch(voice) -> int:
	if isinstance(voice, CustomVoice):
		return voice.values[[p.key for p in params()].index("pitch")]
	return _library().tvtts_voice_pitch(voice)


def markSequence(index: int) -> str:
	buf = bytes(16)
	n = dll.tvtts_mark_sequence(buf, len(buf), index)
	return buf[:n].decode("mbcs") if n else ""


def breakSequence(ms: int) -> str:
	buf = bytes(16)
	n = dll.tvtts_break_sequence(buf, len(buf), max(0, ms))
	return buf[:n].decode("mbcs") if n else ""


def punctuationSequence(on: bool) -> str:
	"""Say punctuation aloud, so "Hi, there." reads its comma and period.

	The driver does not use it: NVDA does its own symbol processing, and
	the flag would outlast the utterance that set it.  It is here because
	it is part of the library's surface and the test drives it.
	"""
	buf = bytes(16)
	n = dll.tvtts_punctuation_sequence(buf, len(buf), 1 if on else 0)
	return buf[:n].decode("mbcs") if n else ""


def pitchSequence(pitch: int) -> str:
	buf = bytes(16)
	n = dll.tvtts_pitch_sequence(buf, len(buf), pitch)
	return buf[:n].decode("mbcs") if n else ""


def rateSequence(wpm: int) -> str:
	buf = bytes(16)
	n = dll.tvtts_rate_sequence(buf, len(buf), wpm)
	return buf[:n].decode("mbcs") if n else ""


def isAvailable() -> bool:
	return os.path.isfile(_dllPath())


def _bind(lib: CDLL):
	lib.tvtts_create.restype = c_void_p
	lib.tvtts_create.argtypes = [c_uint32]
	lib.tvtts_destroy.restype = None
	lib.tvtts_destroy.argtypes = [c_void_p]
	lib.tvtts_speak_utf16.restype = c_int
	lib.tvtts_speak_utf16.argtypes = [c_void_p, c_wchar_p, callbackType, c_void_p]
	lib.tvtts_set_sample_rate.restype = c_int
	lib.tvtts_set_sample_rate.argtypes = [c_void_p, c_int]
	lib.tvtts_get_sample_rate.restype = c_int
	lib.tvtts_get_sample_rate.argtypes = [c_void_p]
	lib.tvtts_sample_rate_hz.restype = c_uint32
	lib.tvtts_sample_rate_hz.argtypes = [c_int]
	for name in ("tvtts_set_voice", "tvtts_set_rate", "tvtts_set_pitch"):
		getattr(lib, name).restype = None
		getattr(lib, name).argtypes = [c_void_p, c_int]
	lib.tvtts_set_volume.restype = None
	lib.tvtts_set_volume.argtypes = [c_void_p, c_uint32]
	lib.tvtts_voice_count.restype = c_int
	lib.tvtts_voice_count.argtypes = []
	lib.tvtts_language_count.restype = c_int
	lib.tvtts_language_count.argtypes = []
	lib.tvtts_language.restype = c_char_p
	lib.tvtts_language.argtypes = [c_int]
	lib.tvtts_language_name.restype = c_char_p
	lib.tvtts_language_name.argtypes = [c_char_p]
	lib.tvtts_voice_language.restype = c_char_p
	lib.tvtts_voice_language.argtypes = [c_int]
	lib.tvtts_voice_name.restype = c_char_p
	lib.tvtts_voice_name.argtypes = [c_int]
	for name in ("tvtts_voice_rate", "tvtts_voice_pitch"):
		getattr(lib, name).restype = c_int
		getattr(lib, name).argtypes = [c_int]
	for name in ("tvtts_mark_sequence", "tvtts_break_sequence"):
		getattr(lib, name).restype = c_int
		getattr(lib, name).argtypes = [c_char_p, c_uint32, c_uint32]
	lib.tvtts_voice_param_count.restype = c_int
	lib.tvtts_voice_param_count.argtypes = []
	lib.tvtts_voice_param.restype = POINTER(_ParamInfo)
	lib.tvtts_voice_param.argtypes = [c_int]
	lib.tvtts_get_voice_params.restype = c_int
	lib.tvtts_get_voice_params.argtypes = [c_int, POINTER(c_int32), c_int]
	lib.tvtts_define_voice.restype = c_int
	lib.tvtts_define_voice.argtypes = [c_int, c_int, POINTER(c_int32), c_int]
	lib.tvtts_rate_of_speed.restype = c_int
	lib.tvtts_rate_of_speed.argtypes = [c_int, c_int]
	for name in ("tvtts_punctuation_sequence", "tvtts_pitch_sequence", "tvtts_rate_sequence"):
		getattr(lib, name).restype = c_int
		getattr(lib, name).argtypes = [c_char_p, c_uint32, c_int]


def _library() -> CDLL:
	"""The library, for what can be asked of it without anything to speak with: which
	voices there are, and what they are like.  The voice manager asks when another
	synthesizer is in use."""
	global _loaded
	if _loaded is None:
		lib = CDLL(_dllPath())
		_bind(lib)
		_loaded = lib
	return _loaded


def initialize(indexCallback):
	"""@param indexCallback: called with a mark index, or None at the end of
	an utterance.  It runs on the audio player's thread, not NVDA's main one.
	"""
	global dll, player, bgThread, bgQueue, synth, onIndexReached, _hold

	dll = _library()
	_hold = SAMPLE_RATE * 2 * HOLD_SECONDS
	_defined.clear()
	synth = dll.tvtts_create(SAMPLE_RATE)
	if not synth:
		raise RuntimeError("tvtts_create failed")
	player = nvwave.WavePlayer(
		channels=1,
		samplesPerSec=SAMPLE_RATE,
		bitsPerSample=16,
		outputDevice=_outputDevice(),
	)
	onIndexReached = indexCallback
	bgQueue = queue.Queue()
	bgThread = BgThread()
	bgThread.start()


def terminate():
	global dll, player, bgThread, bgQueue, synth, onIndexReached
	stop()
	bgQueue.put((None, None, None))
	bgThread.join()
	dll.tvtts_destroy(synth)
	player.close()
	synth = None
	player = None
	bgThread = None
	bgQueue = None
	onIndexReached = None
	dll = None
