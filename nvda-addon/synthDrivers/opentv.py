# OpenTV for NVDA.
# This file is covered by the GNU General Public License, version 2 or later.

"""OpenTV, as a native NVDA synthesizer.

The engines are decompilations of the SAPI 4 originals, built as an ordinary
DLL, so none of SAPI is in the way: no COM, no registry, no bridge process.  See
the project README for what that means and how it is verified.

The library carries the engines it has been taught -- not variants of one
engine but separate decompilations of separate DLLs, two years apart -- with
British English a second language over the American one, and it numbers the
voices across every language.  A voice is listed as its name and the language
it speaks, "Peter (American English)", because names with no language between
them would say nothing about which is which.  The id stays "<language>:<index
within that language>", so adding a language does not renumber anybody's saved
voice.  After them come the voices that somebody has made in the voice manager, each
a voice of the library's with something different about it, whose ids are
"custom:<number>" (_opentvVoices).

Rate, pitch and volume are the percentages NVDA hands every driver; the
engine wants words per minute and its own pitch scale, so they are mapped
here.  The two sliders do not work the same way.

Rate is relative: fifty percent is the voice's own default, so every voice
speaks at its intended speed with the slider centred.  All but the elderly
voice share a default of 150 wpm anyway.

Pitch is absolute: the slider is one scale for every voice, so picking
a voice moves it to wherever that voice sits -- Sidney at the very bottom,
Wanda at 62%.  It is logarithmic, because pitch is heard
in ratios rather than in steps, which is what spreads the ten out evenly
instead of bunching the six male voices into the bottom quarter.
"""

# NVDA ran on Python 3.7 until 2024.1, which cannot evaluate "int | None".
from __future__ import annotations

import math

from collections import OrderedDict

import config
import globalVars
import speechDictHandler
from autoSettingsUtils.driverSetting import DriverSetting
from autoSettingsUtils.utils import StringParameterInfo
from logHandler import log
from speech.commands import (
	BreakCommand,
	CharacterModeCommand,
	IndexCommand,
	LangChangeCommand,
	PitchCommand,
	RateCommand,
)
from speech.types import SpeechSequence
from synthDriverHandler import (
	SynthDriver,
	VoiceInfo,
	synthDoneSpeaking,
	synthIndexReached,
)

from . import _opentv, _opentvVoices

#: How fast speech is at 0% and at 100%, against the voice's own speed, which
#: is 50%.  In between each step is the same ratio, about 2% below the middle
#: and 3% above it, so all but a few of them differ and none is a jump.
#:
#: It is not words a minute that are spread over the slider.  The engines take
#: them in rows of eight, unevenly and each in its own way: French was the same
#: from 254 to 278 and Spanish hardly moved from 198 to 222, and one row could
#: be up to a quarter faster than the next.  The library now has a speed for
#: every word a minute, and says which one comes to a speed that is asked for.
MIN_SPEED, MAX_SPEED = 1.0 / 3.0, 5.0
#: The engine's full pitch range, in the units its voice table uses.
#: Stage 2 clamps every node and stores the value halved in a byte, so 500 is
#: exactly what can be represented -- the largest pitch whose half still fits.
#: The voices sit inside it, Sidney and Jorge lowest at 50 and Josefa highest
#: at 208, which leaves most of the top half of the slider above any stock
#: voice.
#:
#: The Spanish engine clamped at 200 rather than 500 until OpenTV lifted it --
#: which is why Josefa and Carlos, both above 200, used to speak in a monotone.
#: That is TVTTS_EXT_PITCH, on by default, so the range here holds for every
#: language, Italian and German included, whose contours stopped at 400, and
#: French, whose stopped at 240.
MIN_PITCH, MAX_PITCH = 50, 500

#: What NVDA calls each language the library has, as it writes one: "xx_YY".
#: Spanish is Latin American, and says it is Mexico's, as the SAPI voices do.
LOCALES = {
	"en": "en_US",
	"de": "de_DE",
	"fr": "fr_FR",
	"es": "es_MX",
	"it": "it_IT",
	"en-GB": "en_GB",
	"zh": "zh_CN",
}


#: What a voice says to be heard, in each of them.
PREVIEWS = {
	"en": "This is how your voice sounds. The quick brown fox jumps over the lazy dog.",
	"de": "So klingt Ihre Stimme. Zwölf Boxkämpfer jagen Viktor quer über den Sylter Deich.",
	"fr": "Voici votre voix. Portez ce vieux whisky au juge blond qui fume.",
	"es": "Así suena su voz. El veloz murciélago hindú comía feliz cardillo y kiwi.",
	"it": "Ecco la sua voce. Quel vituperabile xenofobo zelante assaggia il whisky ed esclama: alleluia!",
	"en-GB": "This is how your voice sounds. The quick brown fox jumps over the lazy dog.",
	"zh": "这是您的声音。今天天气很好，我们一起去公园散步吧。",
}


def _normalizeLanguage(lang: str) -> str:
	"""A language as NVDA writes one, whatever it came as: "en-gb" is "en_GB"."""
	root, _, region = lang.replace("-", "_").partition("_")
	return root.lower() + ("_" + region.upper() if region else "")


def _speedFromPercent(percent: int) -> int:
	"""Slider position to a speed in thousandths of the voice's own, by ratio."""
	percent = max(0, min(100, percent))
	end = MIN_SPEED if percent < 50 else MAX_SPEED
	return int(round(1000 * end ** (abs(percent - 50) / 50.0)))


def _pitchFromPercent(percent: int) -> int:
	"""Slider position to engine pitch, logarithmically."""
	percent = max(0, min(100, percent))
	lo, hi = math.log(MIN_PITCH), math.log(MAX_PITCH)
	return int(round(math.exp(lo + (hi - lo) * (percent / 100.0))))


def _pitchToPercent(pitch: int) -> int:
	"""Engine pitch back to a slider position."""
	pitch = max(MIN_PITCH, min(MAX_PITCH, pitch))
	lo, hi = math.log(MIN_PITCH), math.log(MAX_PITCH)
	return int(round(100.0 * (math.log(pitch) - lo) / (hi - lo)))


class _Multiplied:
	"""A pitch or a rate to change to, whose escape depends on the voice."""

	def __init__(self, command, multiplier):
		self.command = command
		self.multiplier = multiplier


class SynthDriver(SynthDriver):
	name = "opentv"
	description = "OpenTV"

	supportedSettings = (
		SynthDriver.VoiceSetting(),
		# The engine has exactly two output rates, each with its own
		# resonator tables, so this is a choice rather than a slider.
		DriverSetting("samplerate", _("Sample &rate"), defaultVal="1"),
		SynthDriver.RateSetting(),
		SynthDriver.PitchSetting(),
		SynthDriver.VolumeSetting(),
	)
	supportedCommands = {  # noqa: RUF012
		IndexCommand,
		BreakCommand,
		# NVDA raises the pitch to mark a capital.
		PitchCommand,
		RateCommand,
		# Automatic language switching: the driver changes voice for it.
		LangChangeCommand,
		# CharacterModeCommand is deliberately absent: the engine already
		# names a letter correctly when the letter is all it is given, and
		# the flag it would map to is speak-punctuation, not spell mode.
	}
	supportedNotifications = {synthIndexReached, synthDoneSpeaking}  # noqa: RUF012

	@classmethod
	def check(cls) -> bool:
		return _opentv.isAvailable()

	def __init__(self):
		super().__init__()
		_opentv.initialize(self._onIndexReached)
		# Voice id -> the index the library wants, and the ids in library order.
		# Built once: what the library carries does not change under us.
		self._voiceIds = {}
		self._voiceOrder = []
		#: Language code -> the indices of its voices, in its own order.
		self._languageVoices = {}
		for index, code, local, _name, _langName in _opentv.voices():
			vid = "%s:%d" % (code, local)
			self._voiceIds[vid] = index
			self._voiceOrder.append(vid)
			self._languageVoices.setdefault(code, []).append(index)
		self._voice = self._voiceOrder[0]
		#: The voice, if it is a custom one, and the id of the one it is made from.
		self._custom = None
		self._customBase = None
		self._rate = 50
		self._volume = 100
		# The engine's own units, kept so a PitchCommand or RateCommand can
		# scale from where the user actually is rather than from a default.
		first = self._voiceIds[self._voice]
		self._engineRate = _opentv.voiceRate(first)
		self._enginePitch = _opentv.voicePitch(first)
		# Pitch is absolute, so the slider reads wherever the voice sits;
		# setting the voice below overwrites both of these.
		self._pitch = _pitchToPercent(self._enginePitch)
		# Apply them so the engine and the driver agree from the start.
		self.voice = self._voice
		self.volume = self._volume

	def terminate(self):
		_opentv.terminate()

	# ---- the voice manager ------------------------------------------------

	def refreshVoices(self):
		"""Take up a change to the custom voices.

		If the one in use is among what changed it is heard at once, at the pitch the
		slider is at unless its own has moved; and if it is there no longer, the voice
		it was made from is.
		"""
		vars(self).pop("_availableVoices", None)
		if self._custom is not None:
			was, base = self._custom, self._customBase
			pitch, engine = self._pitch, self._enginePitch
			if self._voice in self.availableVoices:
				self.voice = self._voice
				if _opentv.voicePitch(self._custom) == _opentv.voicePitch(was):
					self._pitch, self._enginePitch = pitch, engine
					_opentv.setPitch(engine)
			else:
				self.voice = base
		# NVDA has the list in its settings ring, too, and a dictionary by a voice's name.
		if globalVars.settingsRing:
			globalVars.settingsRing.updateSupportedSettings(self)
		speechDictHandler.loadVoiceDict(self)

	def previewVoice(self, base: str, settings: dict):
		"""Say something in a voice that has not been kept, at its own pitch."""
		voice = _opentvVoices.custom(base, settings)
		self.cancel()
		_opentv.speakPieces([_opentv.Piece(
			PREVIEWS[base.partition(":")[0]], (),
			(voice, _opentv.voicePitch(voice), self._rateOf(self._rate, voice=voice)),
		)], self._settingsOf(self._voiceIndex(self._voice)))

	# ---- speaking ---------------------------------------------------------

	def speak(self, speechSequence: SpeechSequence):
		"""Say a sequence.

		An engine escape placed after the last text changes how that text
		is read: the letter-to-sound rules no longer see the final word as
		final, so a lone "a" comes out as the article rather than the
		letter's name.  NVDA ends a capital with a closing PitchCommand and
		an utterance with an index, both after the text, which is exactly
		that case -- so anything that would follow the last text is held
		back here.  Marks among it are delivered when the utterance ends
		and the rest is dropped, having nothing left to apply to.

		A change of language is a change of voice, which the engine cannot
		make part way through, so there is a piece of the utterance for each.
		The last text of a piece is the last text of something, too.
		"""
		home = self._voiceIndex(self._voice)
		voice = home
		pitchMultiplier = rateMultiplier = 1
		pieces: list[_opentv.Piece] = []
		parts: list[str] = []
		#: What has come since the last text: a mark, a break, or a pitch or a
		#: rate to change to, which are escapes once it is known that text follows.
		held: list[IndexCommand | BreakCommand | PitchCommand | RateCommand] = []

		def finishPiece():
			if not parts:
				# Nothing was said, so what is held is the next one's.
				return
			marks = tuple(x.index for x in held if isinstance(x, IndexCommand))
			pieces.append(_opentv.Piece("".join(parts), marks, self._settingsOf(voice)))
			parts.clear()
			# A pause goes before what is next, and so does what is still in
			# effect; speaking a piece puts the pitch and the rate back.
			held[:] = [x for x in held if isinstance(x, BreakCommand)]
			if pitchMultiplier != 1:
				held.append(_Multiplied(PitchCommand, pitchMultiplier))
			if rateMultiplier != 1:
				held.append(_Multiplied(RateCommand, rateMultiplier))

		for item in speechSequence:
			if isinstance(item, str):
				text = self._escapeText(item)
				if not text:
					continue
				# Text follows, so the held escapes are no longer trailing.
				parts.extend(self._escapeOf(x, voice) for x in held)
				held.clear()
				parts.append(text)
			elif isinstance(item, (IndexCommand, BreakCommand)):
				held.append(item)
			elif isinstance(item, PitchCommand):
				pitchMultiplier = item.multiplier
				held.append(_Multiplied(PitchCommand, pitchMultiplier))
			elif isinstance(item, RateCommand):
				rateMultiplier = item.multiplier
				held.append(_Multiplied(RateCommand, rateMultiplier))
			elif isinstance(item, LangChangeCommand):
				to = self._voiceForLanguage(item.lang)
				if to != voice:
					finishPiece()
					voice = to
			elif isinstance(item, CharacterModeCommand):
				# Nothing to do: a letter on its own already says its name.
				pass
			else:
				log.debugWarning(f"Unsupported speech command: {item}")
		finishPiece()
		if pieces:
			# Marks after a change of language that nothing was then said in.
			left = tuple(x.index for x in held if isinstance(x, IndexCommand))
			if left:
				pieces[-1] = pieces[-1]._replace(marks=pieces[-1].marks + left)
			# An inline pitch or rate escape stays in effect for every later
			# utterance on this synth, and cannot be closed with a trailing
			# escape, so the setters put both back once the text is spoken.
			_opentv.speakPieces(pieces, self._settingsOf(home))
		else:
			# Nothing to say, but the caller is still owed the notifications.
			for x in held:
				if isinstance(x, IndexCommand):
					self._onIndexReached(x.index)
			self._onIndexReached(None)

	def _escapeOf(self, item, voice) -> str:
		"""A held command as the engine's escape for it, in some voice."""
		if isinstance(item, IndexCommand):
			return _opentv.markSequence(item.index)
		if isinstance(item, BreakCommand):
			return _opentv.breakSequence(item.time)
		if item.command is PitchCommand:
			return _opentv.pitchSequence(
				int(round(self._pitchOf(voice) * item.multiplier)),
			)
		return _opentv.rateSequence(self._rateOf(self._rate, item.multiplier, voice))

	@staticmethod
	def _escapeText(text: str) -> str:
		"""ESC starts an engine command, so text may not contain one."""
		return text.replace("\x1b", " ")

	def cancel(self):
		_opentv.stop()

	def pause(self, switch: bool):
		_opentv.pause(switch)

	def _onIndexReached(self, index: int | None):
		if index is not None:
			synthIndexReached.notify(synth=self, index=index)
		else:
			synthDoneSpeaking.notify(synth=self)

	# ---- voices -----------------------------------------------------------

	# ---- output rate ------------------------------------------------------

	def _get_availableSamplerates(self):
		return OrderedDict(
			(str(i), StringParameterInfo(str(i), label))
			for i, _hz, label in _opentv.SAMPLE_RATES
		)

	def _get_samplerate(self) -> str:
		which = _opentv.getSampleRate()
		return str(which if which >= 0 else 1)

	def _set_samplerate(self, value: str):
		try:
			which = int(value)
		except (TypeError, ValueError):
			return
		if any(which == i for i, _hz, _label in _opentv.SAMPLE_RATES):
			_opentv.setSampleRate(which)

	def _getAvailableVoices(self) -> OrderedDict[str, VoiceInfo]:
		"""Voices keyed "<language>:<index>", each tagged with its language.

		The tag is how NVDA knows which language is the voice's own and which
		others there are; changing to one of them is _voiceForLanguage.  The prefix
		means a language can be added without renumbering the first one's voices.
		The name a person reads carries the language too, because the list runs
		across all of them.
		"""
		voices = OrderedDict()
		for _index, code, local, name, langName in _opentv.voices():
			vid = "%s:%d" % (code, local)
			voices[vid] = VoiceInfo(
				vid, "%s (%s)" % (name, langName), self._locale(code))
		for vid, record in _opentvVoices.load().items():
			code = record.base.partition(":")[0]
			voices[vid] = VoiceInfo(
				vid, "%s (%s)" % (record.name, _opentv.languageName(code)), self._locale(code))
		return voices

	@staticmethod
	def _voiceId(value: str) -> str:
		"""Canonical id for a saved setting.

		Versions before the languages existed saved a bare index, so a value
		with no colon is one of those and means English.  Migrating it here
		rather than resetting keeps everyone on the voice they chose.
		"""
		value = str(value)
		return value if ":" in value else "%s:%s" % (
			_opentv.DEFAULT_LANGUAGE, value)

	def _voiceIndex(self, value: str) -> int | _opentv.CustomVoice:
		"""The index the library wants for one of our ids, or the custom voice in use.

		Not the number in the id: that one counts within a language and the
		library counts across all of them, so they part company at the second.
		"""
		if self._custom is not None and value == self._voice:
			return self._custom
		return self._voiceIds.get(self._voiceId(value), 0)

	def _ownLanguage(self) -> str:
		"""The library's code for the language of the voice in use."""
		return (self._customBase or self._voice).partition(":")[0]

	# ---- automatic language switching -------------------------------------

	@staticmethod
	def _locale(code: str) -> str:
		"""What NVDA calls one of the library's languages."""
		return LOCALES.get(code) or _normalizeLanguage(code)

	def _voiceForLanguage(self, lang: str | None) -> int | _opentv.CustomVoice:
		"""The voice to say something in a language with.

		It is the one that has been chosen if it speaks it, or if there is nothing
		that does; and otherwise the one in the same place among those that do, which
		is the same speaker: Sidney is Horst in German, Frank is Frank.  A region
		is found if there is a voice for it, "en_GB" a British one, and otherwise
		the language is what counts, "de_AT" German and "es_ES" Spanish.
		"""
		home = self._voiceIndex(self._voice)
		own = self._ownLanguage()
		# NVDA sends this to name a language too, whether it is to switch or not.
		if not lang or not config.conf["speech"]["autoLanguageSwitching"]:
			return home
		code = self._codeForLanguage(lang)
		if code is None or code == own:
			return home
		return self._sameSpeaker(home, own, code)

	def _codeForLanguage(self, lang: str) -> str | None:
		"""Which of the library's languages to say one in, if any."""
		lang = _normalizeLanguage(lang)
		root = lang.partition("_")[0]
		# The chosen voice's own first, so that it is kept where it will do.
		own = self._ownLanguage()
		codes = [own] + [c for c in self._languageVoices if c != own]
		return next((c for c in codes if self._locale(c) == lang), None) or next(
			(c for c in codes if self._locale(c).partition("_")[0] == root), None)

	def languageIsSupported(self, lang: str | None) -> bool:
		"""Whether there is a voice for a language.

		NVDA asks since 2026.1, to say so when there is not.  Its own answer wants the
		same region, and would have "de_AT" unsupported before it is spoken in German.
		"""
		return lang is None or self._codeForLanguage(lang) is not None

	def _sameSpeaker(self, voice, own: str, code: str) -> int | _opentv.CustomVoice:
		"""The voice in another language that is the same speaker as this one.  A custom
		voice is the speaker it is made from, with the same things different."""
		if isinstance(voice, _opentv.CustomVoice):
			return _opentvVoices.alike(voice, self._sameSpeaker(voice.like, own, code))
		ours, theirs = self._languageVoices[own], self._languageVoices[code]
		local = min(ours.index(voice), len(theirs) - 1)
		# The two women are not in the same order everywhere: in German the higher
		# voice is the second of them.  So it is the nearer in pitch.
		women = range(8, 10)
		if local in women and len(theirs) >= women.stop:
			pitch = _opentv.voicePitch(voice)
			local = min(women, key=lambda i: abs(_opentv.voicePitch(theirs[i]) - pitch))
		return theirs[local]

	def _pitchOf(self, voice) -> int:
		"""The pitch for a voice: the slider's for the one that has been chosen, and
		for another as far from its own as that is."""
		home = self._voiceIndex(self._voice)
		if voice == home:
			return self._enginePitch
		pitch = _opentv.voicePitch(voice) * self._enginePitch / _opentv.voicePitch(home)
		return max(MIN_PITCH, min(MAX_PITCH, int(round(pitch))))

	def _settingsOf(self, voice) -> tuple:
		"""A voice, and the pitch and rate to speak in it at."""
		return voice, self._pitchOf(voice), self._rateOf(self._rate, voice=voice)

	def _get_voice(self) -> str:
		return self._voice

	def _set_voice(self, value: str):
		value = self._voiceId(value)
		if value not in self.availableVoices:
			value = self._voiceOrder[0]
		record = _opentvVoices.load().get(value)
		self._custom = None if record is None else _opentvVoices.voice(value)
		self._customBase = None if record is None else record.base
		self._voice = value
		_opentv.setVoice(self._voiceIndex(value))
		# Rate is relative to the voice's own default, so re-apply the
		# percentage against the new default rather than the old one.
		self.rate = self._rate
		# Pitch is absolute, so the voice brings its own and the slider
		# follows it.  The engine value is taken from the table rather
		# than back through the percentage, which would round it: a voice
		# picked and left alone sounds exactly as it should.
		self._enginePitch = _opentv.voicePitch(self._voiceIndex(value))
		self._pitch = _pitchToPercent(self._enginePitch)
		_opentv.setPitch(self._enginePitch)

	def _rateOf(
		self, percent: int, multiplier: float = 1.0, voice=None,
	) -> int:
		"""Words a minute for a slider position, which is a speed and so is even,
		and not the same in two languages; or for some multiple of it."""
		return _opentv.rateOfSpeed(
			self._voiceIndex(self._voice) if voice is None else voice,
			int(round(_speedFromPercent(percent) * multiplier)),
		)

	# ---- rate, pitch, volume ---------------------------------------------

	def _get_rate(self) -> int:
		return self._rate

	def _set_rate(self, percent: int):
		self._rate = max(0, min(100, percent))
		self._engineRate = self._rateOf(self._rate)
		_opentv.setRate(self._engineRate)

	def _get_pitch(self) -> int:
		return self._pitch

	def _set_pitch(self, percent: int):
		self._pitch = max(0, min(100, percent))
		self._enginePitch = _pitchFromPercent(self._pitch)
		_opentv.setPitch(self._enginePitch)

	def _get_volume(self) -> int:
		return self._volume

	def _set_volume(self, percent: int):
		self._volume = max(0, min(100, percent))
		_opentv.setVolume(int(self._volume * 0xFFFF / 100))
