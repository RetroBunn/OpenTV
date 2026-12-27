# OpenTV for NVDA: the voices that people make.
# This file is covered by the GNU General Public License, version 2 or later.

"""Where custom voices are kept, and how one is sent to somebody else.

A custom voice is one of the library's with some of its settings changed, so what
is kept of it is a name, which voice that is, and the settings that are different.
The voice is kept as the driver's own id for it, "<language>:<index within that
language>", which does not move when a language or a voice is added.

They are in a file of their own in NVDA's configuration folder, and not in its
configuration: that has profiles, and a voice made while the profile of some
program was in use would only be there in that program.  In that folder they are
kept when the add-on is updated, and go along to a portable copy and to the
sign-in screen with everything else.

One to send is a file with the same in it for a single voice, except that every
setting is there, changed or not.
"""

# NVDA ran on Python 3.7 until 2024.1, which cannot evaluate "int | None".
from __future__ import annotations

import json
import os

from typing import NamedTuple

import globalVars
from logHandler import log

from . import _opentv

#: What the id of one begins with, where a library voice has its language.
PREFIX = "custom:"
FILE_NAME = "opentvVoices.json"
#: What a voice in a file of its own ends in.
EXTENSION = ".otv"
#: How long a name may be.
MAX_NAME = 80
#: More than a voice needs, and more than all of them do: little enough to read a file
#: whatever it turns out to be.
MAX_FILE, MAX_ALL = 64 * 1024, 16 * 1024 * 1024


class VoiceError(Exception):
	"""Something is wrong with a voice, said so that it can be shown to a person."""


class Record(NamedTuple):
	"""A custom voice, as it is kept."""
	name: str
	#: The id of the library voice it is made from.
	base: str
	#: The settings that are not that voice's, by their keys.
	changes: dict


_records = None
_next = 1
#: What there is in the file that this version cannot make anything of, such as a voice
#: made from one it does not have.  It is not shown, and it is written back as it was.
_others = {}
#: Library voice ids, "<language>:<index within it>", to what _opentv.voices() says.
_library = None


# ---- the library's voices ---------------------------------------------------


def libraryVoices() -> dict:
	"""The library's voices by the driver's id for each."""
	global _library
	if _library is None:
		_library = {"%s:%d" % (v[1], v[2]): v for v in _opentv.voices()}
	return _library


def label(voiceId: str) -> str:
	"""A library voice as it is listed: "Peter (American English)"."""
	_index, _code, _local, name, langName = libraryVoices()[voiceId]
	return "%s (%s)" % (name, langName)


def defaults(base: str) -> dict:
	"""What a library voice has for every setting, by key."""
	values = _opentv.voiceValues(libraryVoices()[base][0])
	return {p.key: v for p, v in zip(_opentv.params(), values)}


# ---- the ones that are kept -------------------------------------------------


def _path() -> str:
	return os.path.join(globalVars.appArgs.configPath, FILE_NAME)


def _cleanName(name) -> str:
	if not isinstance(name, str):
		raise VoiceError("The voice has no name.")
	name = " ".join("".join(c if c.isprintable() else " " for c in name).split())[:MAX_NAME].strip()
	if not name:
		raise VoiceError("The voice needs a name.")
	return name


def _makeRecord(name, base, values) -> Record:
	"""A voice out of whatever a file or the dialog says it is."""
	name = _cleanName(name)
	if not isinstance(base, str) or base not in libraryVoices():
		raise VoiceError("%s is made from a voice that this version of OpenTV does not have." % name)
	if not isinstance(values, dict):
		raise VoiceError("%s has no settings." % name)
	was = defaults(base)
	changes = {}
	for p in _opentv.params():
		value = values.get(p.key, was[p.key])
		if isinstance(value, bool) or not isinstance(value, int):
			raise VoiceError("%s has something other than a number for %s." % (name, p.name.lower()))
		value = max(p.min, min(p.max, value))
		if value != was[p.key]:
			changes[p.key] = value
	return Record(name, base, changes)


def _read(path: str, most: int):
	"""What is in one of our files, which may be anybody's."""
	with open(path, "rb") as f:
		data = f.read(most + 1)
	try:
		if len(data) > most:
			raise ValueError("too long")
		data = json.loads(data.decode("utf-8-sig"))
		if not isinstance(data, dict):
			raise ValueError("not an object")
		return data
	except (ValueError, RecursionError) as e:
		raise VoiceError("This is not an OpenTV voice.") from e


def _readAll():
	"""Take the voices out of the file.  An OSError is for the caller: a file that cannot
	be read just now is not one to write over."""
	global _records, _next, _others
	records, others, following = {}, {}, 1
	try:
		data = _read(_path(), MAX_ALL)
	except FileNotFoundError:
		data = {}
	except VoiceError:
		log.error("OpenTV: the custom voices are not readable, and are put aside", exc_info=True)
		if not globalVars.appArgs.secure:
			os.replace(_path(), _path() + ".unreadable")
		data = {}
	voices = data.get("voices")
	for number, v in (voices if isinstance(voices, dict) else {}).items():
		if not number.isdigit():
			others[number] = v
			continue
		following = max(following, int(number) + 1)
		try:
			records[PREFIX + number] = _makeRecord(v["name"], v["base"], v["settings"])
		except (VoiceError, KeyError, TypeError):
			log.warning("OpenTV: a custom voice could not be read: %r" % (v,), exc_info=True)
			others[number] = v
	last = data.get("next")
	if isinstance(last, int):
		following = max(following, last)
	_records, _next, _others = records, following, others


def load() -> dict:
	"""The custom voices there are, by id, in the order they were made."""
	if _records is None:
		try:
			_readAll()
		except OSError:
			log.error("OpenTV: the custom voices could not be read", exc_info=True)
			return {}
	return _records


def _toChange() -> dict:
	"""The same, to be changed and saved."""
	if _records is None:
		try:
			_readAll()
		except OSError as e:
			raise VoiceError("Your voices could not be read. %s" % (e.strerror or e)) from e
	return dict(_records)


def _save(records: dict, following: int):
	"""Write them, and only then have them: if there is no writing them, nothing changes."""
	global _records, _next
	if globalVars.appArgs.secure:
		raise VoiceError("Voices cannot be changed on this screen.")
	data = {
		"format": "opentv-voices",
		"version": 1,
		"next": following,
		"voices": {
			voiceId[len(PREFIX):]: {"name": r.name, "base": r.base, "settings": r.changes}
			for voiceId, r in records.items()
		},
	}
	data["voices"].update(_others)
	temporary = _path() + ".new"
	try:
		with open(temporary, "w", encoding="utf-8") as f:
			json.dump(data, f, ensure_ascii=False, indent="\t")
		os.replace(temporary, _path())
	except OSError as e:
		log.error("OpenTV: the custom voices could not be saved", exc_info=True)
		raise VoiceError("The voice could not be saved. %s" % (e.strerror or e)) from e
	_records, _next = records, following


def find(name: str) -> str | None:
	"""The id of the custom voice with a name, in capitals or not."""
	name = _cleanName(name).casefold()
	return next((i for i, r in load().items() if r.name.casefold() == name), None)


def save(voiceId: str | None, name: str, base: str, values: dict) -> str:
	"""Keep a voice, a new one if it has no id yet.  Another with its name is replaced."""
	record = _makeRecord(name, base, values)
	records = _toChange()
	other = find(record.name)
	following = _next
	if voiceId is None:
		voiceId = other
	elif other is not None and other != voiceId:
		del records[other]
	if voiceId is None:
		voiceId = PREFIX + str(following)
		following += 1
	records[voiceId] = record
	_save(records, following)
	return voiceId


def delete(voiceId: str):
	records = _toChange()
	if records.pop(voiceId, None) is not None:
		_save(records, _next)


def values(voiceId: str) -> dict:
	"""Every setting of a custom voice, by key."""
	record = load()[voiceId]
	return dict(defaults(record.base), **record.changes)


# ---- as the library has them ------------------------------------------------


def custom(base: str, settings: dict) -> _opentv.CustomVoice:
	"""A voice to speak with, out of settings by key."""
	return _opentv.CustomVoice(libraryVoices()[base][0], tuple(
		max(p.min, min(p.max, settings[p.key])) for p in _opentv.params()))


def voice(voiceId: str) -> _opentv.CustomVoice:
	return custom(load()[voiceId].base, values(voiceId))


def alike(voice: _opentv.CustomVoice, like: int) -> _opentv.CustomVoice:
	"""A custom voice as it is in another language, where `like` is the speaker it is made
	from: with whatever is different about it, and the rest as that speaker is there."""
	was = _opentv.voiceValues(voice.like)
	return _opentv.CustomVoice(like, tuple(
		mine if mine != old else theirs
		for mine, old, theirs in zip(voice.values, was, _opentv.voiceValues(like))
	))


# ---- one in a file ----------------------------------------------------------


def exportVoice(voiceId: str, path: str):
	record = load()[voiceId]
	data = {
		"format": "opentv-voice",
		"version": 1,
		"name": record.name,
		"base": record.base,
		"settings": values(voiceId),
	}
	try:
		with open(path, "w", encoding="utf-8") as f:
			json.dump(data, f, ensure_ascii=False, indent="\t")
	except OSError as e:
		raise VoiceError("The voice could not be exported. %s" % (e.strerror or e)) from e


def importVoice(path: str) -> str:
	"""Keep a voice that somebody sent, under a name nothing else has."""
	try:
		data = _read(path, MAX_FILE)
	except OSError as e:
		raise VoiceError("The file could not be read. %s" % (e.strerror or e)) from e
	if data.get("format") != "opentv-voice":
		raise VoiceError("This is not an OpenTV voice.")
	if data.get("version") != 1:
		raise VoiceError("This voice was made with a newer version of OpenTV.")
	record = _makeRecord(data.get("name"), data.get("base"), data.get("settings"))
	name, n = record.name, 2
	while find(name) is not None:
		name = "%s (%d)" % (record.name[:MAX_NAME - 6], n)
		n += 1
	return save(None, name, record.base, record.changes)
