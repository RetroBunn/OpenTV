# OpenTV

**OpenTV** — a decompilation of the Centigram TruVoice text-to-speech system into portable C, verified byte-for-byte against the original 1995 and 1997 binaries.

TruVoice was a text-to-speech system that was originally developed by Centigram Communications Corp. as an evolution of the original Speech Plus Prose 2000 system, made famous by the late Stephen Hawking in 1985 up until his death in 2018.

Its most famous use is as the default voice in Microsoft Agent, as well as in Bonzi Buddy, but can also be heard in text-to-speech videos on YouTube that were made with Speakonia.

OpenTV is the same engine as ordinary C: no COM, no registry, no 32-bit
bridge. It builds as a command-line tool, a flat C library, an NVDA add-on
and SAPI 5 voices, at both 32 and 64 bits.

## Status

| | |
|---|---|
| Engine | 223 functions in 24 source files, each hooked over the original for differential testing |
| Verified | 335/335 configurations byte-identical, in all three builds |
| Reference | 3/3 against audio recorded from the shipping engine |
| Word widths | 32-bit and 64-bit, both byte-identical to the original |
| Interfaces | a C library, an NVDA driver, and SAPI 5 voices at both word widths; on Linux, a Speech Dispatcher module, a work in progress |
| Remaining | SAPI 4 COM glue, config dialogs and `waveOut` playback are documented but not ported |

As far as we know the 64-bit build is the first time TruVoice has ever run as
64-bit code.

## Building

Needs an `x86_64` mingw-w64 toolchain (used in `-m32` freestanding mode for
the 32-bit side), `dlltool`, and Python 3. `pefile` is only needed by the
tools that read a DLL, not by an ordinary build.

```sh
sh harness/build.sh
```

That produces three directories.  `build/bin/` is what you would use:

| | |
|---|---|
| `tvtts.dll`, `tvtts64.dll` | the flat C library, 43 exports |
| `libtvtts.a`, `libtvtts64.a` | import libraries, to link against either |
| `tvsapi.dll`, `tvsapi64.dll` | the SAPI 5 voices, one per word width |
| `speakwin.exe` | the speak window |

`build/check/` is the verification machinery, which is not something you
run by hand -- `tools/difftest.py` drives it:

| | |
|---|---|
| `tvh.exe` | the oracle: maps the original DLL with its own PE loader and sandboxed imports |
| `tvh_hook.exe`, `tvh_hook_es.exe` | the same, with decompiled C patched in over the original |
| `tv.exe`, `tv64.exe` | command line: text or a file in, WAV out |
| `api_test*.exe` | library tests |
| `sapi_test*.exe` | the SAPI 5 server, driven without SAPI |
| `gb_check.exe` | British English against American |

`build/obj/` is intermediates and can be deleted at any time.  The build
finishes by printing all of that, so there is no need to go looking.

`tools/extract_data.py` is how the engine tables in `lang/enu/data/` and
`lang/spa/data/` were made, kept in the tree so that anyone with the originals
can check that what is committed is what comes out of them. It is not part of
a normal build.

```sh
./build/check/tv64.exe -v 0 "Hello world." out.wav
```

## Using it

### As a library

```c
#include "tvtts.h"

tvtts_synth *s = tvtts_create(11025);      /* or 8000 */
tvtts_set_voice(s, 0);
tvtts_speak_utf8(s, "Hello world.", on_event, NULL);
tvtts_destroy(s);
```

Audio and index marks arrive through one callback in stream order. There are
also text-to-phoneme and phoneme-to-speech entry points, a user lexicon, and
inline escapes for marks, pauses, pitch and rate. See
[docs/LIBRARY.md](docs/LIBRARY.md).

### As an NVDA synthesizer

```sh
python tools/make_addon.py
```

Produces `build/bin/opentv-<version>.nvda-addon`. It is a native driver over
the library — no SAPI anywhere — with a 64-bit build of it and a 32-bit one inside, so
it runs in NVDA 2025.1 and later, on either side of NVDA becoming a 64-bit program.
See [docs/NVDA.md](docs/NVDA.md).

### With Speech Dispatcher, on Linux

A work in progress.  `speech-dispatcher/` is an output module for Speech Dispatcher,
which is how Orca and other Linux programs speak, with every voice of the library in it.
It speaks, and passes its tests, and has not yet been put to daily use.  It is built
from the source:

```sh
sudo apt install build-essential libspeechd-dev speech-dispatcher
sh harness/build_linux.sh
sh speech-dispatcher/install.sh
spd-say -o opentv "Hello"
```

`harness/build_linux.sh` builds the library for Linux too, as `build/linux/libtvtts.so`.
See [docs/SPEECHD.md](docs/SPEECHD.md).

### As a speak window

`build/bin/speakwin.exe` is a window for typing text and hearing it:
voice, rate, pitch, volume and sample rate, with F5 to speak, F6 to pause,
F7 to stop and F8 to reset. It exports to WAV as well.

It is plain Win32 and uses only stock controls, so NVDA, JAWS and Narrator
read it without the program implementing anything for them.
See [docs/SPEAKWIN.md](docs/SPEAKWIN.md).

### The voices

Ten per language, in the engine's own order.  British English is the American
engine with its vowels moved, so its ten are the same voices under British
names:

| | 0 | 1 | 2 | 3 | 4 |
|---|---|---|---|---|---|
| American | Peter | Sidney | Eager Eddie | Deep Douglas | Biff |
| German | Dieter | Horst | Willi | Helmut | Klaus |
| French | Didier | Gustave | Guillaume | Jérôme | Nicolas |
| Spanish | Pedro | Jorge | Ricardo | Paco | Luis |
| Italian | Piero | Sergio | Giorgio | Mauro | Massimo |
| British | Nigel | Clive | Eager Edwin | Deep Duncan | Rupert |

| | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|
| American | Grandpa Amos | Melvin | Alex | Wanda | Julia |
| German | Opa | Heinz | Fritz | Petra | Marga |
| French | Gaston | Henri | François | Madeleine | Jacqueline |
| Spanish | Ezequiel | Rogelio | Carlos | Josefa | Isabel |
| Italian | Armando | Enzo | Franco | Grazia | Licia |
| British | Gramps Amos | Malcolm | Alistair | Fiona | Imogen |

The languages are in the order SAPI 4 lists them, and British English, which is not
one of Centigram's, is last.

A voice is not a recording or a model. It is fifteen integers that bend the
synthesiser's 22 parameter tracks on the way past, stored as percentage
deviations from voice 0. [docs/VOICES.md](docs/VOICES.md) has the details,
and `tools/voicedump.py` prints them out of your own binaries.

Which means a voice can be *written*, and the engine carries the voice in four
bits, so sixteen fit per language where ten are defined. One of OpenTV's own sits
above them in each language: **Frank**, a deep male voice put on this engine from
MindMaker's TextAssist; **Frank** again in German, whose name is German
already; **Fabrice**, who is Frank speaking French; **Francisco**, who is Frank
speaking Spanish; **Federico**, who is Frank speaking Italian; and **Bernard**, who
is Frank in General British. Each is a description of how
it differs from one of Centigram's, so no table from the original binaries is
copied into source, and each is inert below voice ten -- which is why the corpus
is unaffected by any of them.

## How it is verified

Decompiling roughly a thousand functions by eye does not converge. What makes
it tractable is a differential harness:

* `tvh.exe` loads the original DLL and calls the engine directly.
* `tvh_hook.exe` does the same but patches each decompiled C function over
  the original with a five-byte jump, so any one of them can be swapped in
  and compared.
* `tv.exe` is the pure C build, no original code at all.

`tools/difftest.py` runs 59 corpus inputs in 335 configurations — ten voices
at two sample rates, pitch, speed and volume variants, the two front-end
passes on and off, embedded escapes, cp1252 text, malformed escapes, phoneme
input, homographs, user-lexicon entries — and demands the PCM be identical.

```sh
python tools/difftest.py --full            # hooked against the original
python tools/difftest.py --full --port     # standalone 32-bit
python tools/difftest.py --full --port64   # standalone 64-bit
python tools/difftest.py --full --ref      # against a real recording
```

`--ref` is the one that checks the harness itself rather than only the
decompiled code: audio produced by the engine as installed, through an
ordinary SAPI client, matched against all three builds.

All of this needs a copy of the original, and is the only part that
does. Put `CGRM_EN.DLL` in `TruVoice/` and it runs; leave it out and it
says so and skips.

This is not ceremony. The corpus is what caught six real decompilation bugs
that were invisible to smaller tests — inverted conditions and one wrong
stack slot, each of which changed a handful of samples in one phoneme.

## Improvements

OpenTV is a decompilation, not a patched binary, so it can fix what the
original got wrong. Anything that changes engine behaviour sits behind a
flag, all of them on by default:

```c
tvtts_set_extensions(0);              /* the original engines, exactly */
tvtts_set_extensions(TVTTS_EXT_ALL);  /* the default */
```

The corpus runs with them off, so byte-exactness keeps proving the engine
underneath is right while callers get the better behaviour by default.

* **`TVTTS_EXT_RATE`** — the engine's rate table has 26 rows, 46..253 wpm,
  and above them it indexed off the end: the same sentence took ten times
  *longer* at 254 wpm than at 253. OpenTV adds rows that shorten durations
  instead, reaching 400 wpm at about 3.4× the speed of 150. Everything at
  253 and below is bit-for-bit the original, so the voices still sound the
  way people know them.

* **`TVTTS_EXT_FINE`** — fine control of the rate, in every language. The
  engines only ever had rows of it, eight words a minute apart and far from
  even, so a slider had flat stretches and jumps of up to a quarter. Now every
  word a minute from 10 to 600 is a speed of its own, by varying how long a
  frame is, which leaves the pitch and the formants alone; and NVDA's rate
  slider goes from a third of a voice's own speed to five times it in even
  steps. Every row up to a voice's own rate, and that rate, is still bit-for-bit
  the original. Faster than that OpenTV does not use the original's rows, which
  drop sounds and pauses and flatten the timing until it slurs: it says the sentence
  as it would at the voice's own rate, and plays it through faster.

* **`TVTTS_EXT_CLARITY`** — at speed, moves the formants with every frame rather
  than once for each pulse of the voice, which skipped most of them. It does nothing
  at a voice's own rate or below.

* **`TVTTS_EXT_PITCH`** — the Spanish engine clamps every node's pitch to
  50..200 where the English one clamps to 50..500, and both DLLs ship the
  *same* ten-voice table, in which Carlos is 203 and Josefa 208. Those two
  voices sit above their own engine's ceiling, so every node of their
  contour was pinned to it and they spoke in a monotone; measured, Josefa
  held 197–208 Hz across a whole sentence. The flag moves the one constant
  to the value the other generation of the same engine uses — the byte it is
  stored in holds half the pitch, so 500 is what fits and 200 never needed
  the limit. Josefa now moves over 208–269 Hz in that sentence. It does
  nothing to English, which already clamps there.

## What is next

**Every Centigram language is in, and British English beside them.**  One library
carries five engines and six languages, the add-on offers sixty-six voices, and each
is listed with the language it speaks -- "Peter (American English)", "Dieter
(German)", "Didier (French)", "Pedro (Latin American Spanish)", "Piero (Italian)",
"Nigel (British English)" -- and tagged so NVDA's automatic language switching can pick it.
Voices are numbered across the languages, so setting one from another language
switches the engine; `tvtts_set_language` is there for callers that would rather ask
directly.  The standalone build is byte-identical to the originals across all five
corpora at 32 and 64 bits.

**British English is not a sixth engine.**  It is the American one with stage
3's vowel targets re-aimed at Cruttenden's measured General British values, and
a short lexicon for the words whose vowel *choice* differs -- *bath*, *dog*,
*duty* -- swapped in after stage 1, so the stress, the word class and every
allophone the American rules work out survive.  It is non-rhotic: /r/ is kept
before a vowel and nowhere else.  `build/check/gb_check.exe` checks that the
accent reaches every utterance and leaves American untouched, and
`lang/eng/research/` holds the sources and what each one settled.

**The Spanish engine is finished.**  Every function the corpus executes is
decompiled and byte-exact: 196 of 196 functions and 87,277 of 87,277 bytes,
100% of the code the 205 configurations reach, with the C runtime bound to
the DLL's own copy rather than rewritten.  The tokenizer, both rule
interpreters, the classifier, all five pipeline stages, the synthesiser and
the sample generator are all in `lang/spa/engine/`, and 205 of 205 corpus configurations,
the whole `unit_es` suite and a SAPI recording all come back identical.  What
is left in the image is the DLL's SAPI 4 plumbing, which this project
replaces rather than reproduces; 212 functions are written in all, and the only
ones still resolved against the DLL are eleven C runtime entries and the two
calls the engine makes upward.  [docs/SPANISH.md](docs/SPANISH.md) ends with
what remains and how to remeasure.

**So is the Italian engine.**  224 functions, 93,552 bytes: every engine
function that any input has been seen to run, byte-exact over an Italian corpus
of 232 configurations and, beyond it, over inputs made up by the thousand from
the engine's own dictionaries.  It was less of a copy of Spanish than expected.
The two were compiled within the hour, from source trees a few revisions apart,
but one byte in seven of the Spanish C is Italian C as it stands, and the
spelling rules, the stress, the durations, the intonation and the number grammar
are Italian's own.  Three in a hundred of those made-up inputs crash the
original, and none of them this.  [docs/ITALIAN.md](docs/ITALIAN.md) is the
record.

**And the German engine.**  277 functions, 90,045 bytes, byte-exact over 236
configurations and over made-up inputs by the thousand.  One byte in eleven of it
is Italian's as it stands.  The rest is German's own: the word list, the
dictionaries of prefixes, suffixes and endings a compound is taken apart with,
the spelling rules, the stress, the durations, the intonation and the numbers.
Its tenth voice, Marga, is in the original and was never offered to anyone; here
it can be chosen.  [docs/GERMAN.md](docs/GERMAN.md) is the record.

**And the French engine.**  292 functions, 103,125 bytes, byte-exact over 236
configurations and over made-up inputs by the thousand.  More than half of it has
nothing like it in the other three: its spelling rules are the same machine as the
1997 English engine's, its sounds are written out as a hundred functions where the
others have tables, and its ten voices were tuned on their own.
[docs/FRENCH.md](docs/FRENCH.md) is the record.

The SAPI 5 interface is done, at both word widths: `sapi5/` is a COM server
presenting all sixty-six voices to any SAPI application, with an NSIS installer
beside it.  What a SAPI 5 voice has to implement was taken from Microsoft's
published porting guide and from its own `sapiddk.h`, and
`tools/check_sapi_ddk.py` checks the few declarations that had to be restated
by hand against that header rather than asking to be trusted.
[docs/SAPI5.md](docs/SAPI5.md) has the whole of it.

## Japanese, shelved

OpenTV spoke Japanese for a while.  It was a different kind of thing from the
other languages: there is no Japanese TruVoice to decompile, so its front end
was built from the phonetics literature and Open JTalk's rule stages, and it
drove the 1997 synthesiser through `tvtts_speak_frames`.  It was set aside until
every Centigram language was decompiled, which they now are, and it is not in this
tree.

None of it is lost.  `git log -1 -- lang/jpn` names the commit that took it
out, and reverting that commit puts back everything it touched: the front end
in `lang/jpn/`, its tests and tools, its row in `src/port/api.c`, its build
steps, its SAPI LCID, the dictionary in both packages, `TVTTS_EXT_JA_ROMAJI`,
and the `utf8_text` switch that let a language take UTF-8 rather than cp1252.
The one thing that will not come back that way is the Python prototype the C
was translated from, with the two oracles the C was held to and the
`README.txt` that records its sources segment by segment: they had already
gone from `build/Japanese_test/` by the time Japanese was removed, so they
come back from `bcf2202`, the last commit that has all of it -- to somewhere
outside `build/` this time.

## Documentation

| | |
|---|---|
| [docs/PROGRESS.md](docs/PROGRESS.md) | engine architecture, what is decompiled, what is left |
| [docs/WORKFLOW.md](docs/WORKFLOW.md) | the harness, hooks and how to work on it |
| [docs/LIBRARY.md](docs/LIBRARY.md) | the C API, its contract and its sharp edges |
| [docs/NVDA.md](docs/NVDA.md) | the add-on, and the engine quirks a driver has to handle |
| [docs/VOICES.md](docs/VOICES.md) | voices, the 22 parameter tracks, phoneme input |
| [docs/SPANISH.md](docs/SPANISH.md) | the second engine, and how far it has got |
| [docs/ITALIAN.md](docs/ITALIAN.md) | the third: what carried over from Spanish, what did not, and where the original falls over |
| [docs/GERMAN.md](docs/GERMAN.md) | the fourth: how it takes a compound apart, what it does by accident, and where the original falls over |
| [docs/FRENCH.md](docs/FRENCH.md) | the fifth: where it comes from, what it does by accident, and where the original falls over |
| [docs/SAPI5.md](docs/SAPI5.md) | the SAPI 5 voices, and the two traps that cost time |
| [docs/SPEECHD.md](docs/SPEECHD.md) | the Speech Dispatcher module for Linux, a work in progress, and the Linux build |
| [docs/SPEAKWIN.md](docs/SPEAKWIN.md) | the speak window, and how it stays accessible |
| [lang/eng/research/sources.md](lang/eng/research/sources.md) | British English: the sources, and what each one settles |

## Licence

The OpenTV source is MIT — see [LICENSE](LICENSE). The NVDA add-on under
`nvda-addon/` is GPL v2 or later, as NVDA drivers must be.

**Neither covers the engine tables**, `lang/enu/data/engine.tvdata` and
`lang/spa/data/engine.tvdata`. Those are Centigram's work, included so the
engines can be built and studied without hunting down the original DLLs, and
for no other reason. See [NOTICE](NOTICE).

OpenTV is an independent reimplementation for interoperability and
preservation.
