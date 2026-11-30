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
voice.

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

import math

from collections import OrderedDict

from autoSettingsUtils.driverSetting import DriverSetting
from autoSettingsUtils.utils import StringParameterInfo
from logHandler import log
from speech.commands import (
	BreakCommand,
	CharacterModeCommand,
	IndexCommand,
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

from . import _opentv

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
		for index, code, local, _name, _langName in _opentv.voices():
			vid = "%s:%d" % (code, local)
			self._voiceIds[vid] = index
			self._voiceOrder.append(vid)
		self._voice = self._voiceOrder[0]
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
		"""
		parts: list[str] = []
		#: Escapes seen since the last text, with the mark each carries.
		held: list[tuple[str, int | None]] = []
		for item in speechSequence:
			if isinstance(item, str):
				text = self._escapeText(item)
				if not text:
					continue
				# Text follows, so the held escapes are no longer trailing.
				parts.extend(escape for escape, _ in held)
				held.clear()
				parts.append(text)
			elif isinstance(item, IndexCommand):
				held.append((_opentv.markSequence(item.index), item.index))
			elif isinstance(item, BreakCommand):
				held.append((_opentv.breakSequence(item.time), None))
			elif isinstance(item, PitchCommand):
				held.append((_opentv.pitchSequence(
					int(round(self._enginePitch * item.multiplier)),
				), None))
			elif isinstance(item, RateCommand):
				held.append((_opentv.rateSequence(
					self._rateOf(self._rate, item.multiplier),
				), None))
			elif isinstance(item, CharacterModeCommand):
				# Nothing to do: a letter on its own already says its name.
				pass
			else:
				log.debugWarning(f"Unsupported speech command: {item}")
		# Marks that ended up trailing cannot be sent as escapes, so the
		# library reports them once the audio before them has played.
		trailing = [index for _, index in held if index is not None]
		text = "".join(parts)
		if text:
			# An inline pitch or rate escape stays in effect for every later
			# utterance on this synth, and cannot be closed with a trailing
			# escape, so the setters put both back once the text is spoken.
			_opentv.speak(text, trailing, (self._enginePitch, self._engineRate))
		else:
			# Nothing to say, but the caller is still owed the notifications.
			for index in trailing:
				self._onIndexReached(index)
			self._onIndexReached(None)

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

		The tag is what lets NVDA pick a voice by language when automatic
		language switching is on, and the prefix means a language can be added
		without renumbering the first one's voices.  The name a person reads
		carries the language too, because the list runs across all of them.
		"""
		voices = OrderedDict()
		for _index, code, local, name, langName in _opentv.voices():
			vid = "%s:%d" % (code, local)
			voices[vid] = VoiceInfo(vid, "%s (%s)" % (name, langName), code)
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

	def _voiceIndex(self, value: str) -> int:
		"""The index the library wants for one of our ids.

		Not the number in the id: that one counts within a language and the
		library counts across all of them, so they part company at the second.
		"""
		return self._voiceIds.get(self._voiceId(value), 0)

	def _get_voice(self) -> str:
		return self._voice

	def _set_voice(self, value: str):
		value = self._voiceId(value)
		if value not in self.availableVoices:
			value = self._voiceOrder[0]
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

	def _rateOf(self, percent: int, multiplier: float = 1.0) -> int:
		"""Words a minute for a slider position, which is a speed and so is even,
		and not the same in two languages; or for some multiple of it."""
		return _opentv.rateOfSpeed(
			self._voiceIndex(self._voice),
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
