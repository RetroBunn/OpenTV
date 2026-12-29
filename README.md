# OpenTV

OpenTV is a decompilation of the Centigram TruVoice text-to-speech system into portable C, verified byte for byte against the original 1995 and 1997 binaries.

Centigram Communications Corp. developed TruVoice from the Speech Plus Prose 2000 system, which Stephen Hawking made famous from 1985 until his death in 2018.

TruVoice is best known as the default voice of Microsoft Agent and as the voice of Bonzi Buddy, and it can also be heard in YouTube text-to-speech videos made with Speakonia.

OpenTV is the same engine as ordinary C, with no COM, no registry and no 32-bit bridge. It builds as a flat C library, an NVDA add-on, SAPI 5 voices and a command-line tool, at both 32 and 64 bits, and there is a small program, TVPad, for typing text and hearing it.

It speaks American English, German, French, Latin American Spanish, Italian, British English and Mandarin Chinese, with seventeen voices in each, and you can make voices of your own. The first five languages are Centigram's engines. British English and Mandarin are OpenTV's.

## Status

| | |
|---|---|
| Engines | five, 1,228 functions between them, with the decompiled C hooked over the original for differential testing |
| Verified | 1,209 of 1,209 configurations byte-identical, in all three builds |
| Reference | 3/3 against audio recorded from the shipping engine |
| Word widths | 32-bit and 64-bit, both byte-identical to the original |
| Languages | seven, with 119 voices |
| Interfaces | a C library, an NVDA driver, and SAPI 5 voices at both word widths; on Linux, a Speech Dispatcher module, a work in progress |
| Remaining | the original's SAPI 4 COM glue, config dialogs and `waveOut` playback are documented but not ported |

As far as we know, the 64-bit build is the first time TruVoice has ever run as 64-bit code.

## Building

The build needs Python 3 and two mingw-w64 compilers, one for 32-bit programs and one for 64-bit ones. In [MSYS2](https://www.msys2.org) they are these two packages, and the build finds them there by itself:

```sh
pacman -S mingw-w64-i686-gcc mingw-w64-x86_64-gcc
```

With others, put `i686-w64-mingw32-gcc` and `x86_64-w64-mingw32-gcc` on the path, or name them in `CC32` and `CC64`. Only the tools that read a DLL need `pefile`; an ordinary build does not.

```sh
sh harness/build.sh
```

That produces three directories.  `build/bin/` is what you would use:

| | |
|---|---|
| `tvtts.dll`, `tvtts64.dll` | the flat C library, 47 exports |
| `libtvtts.a`, `libtvtts64.a` | import libraries, to link against either |
| `tvsapi.dll`, `tvsapi64.dll` | the SAPI 5 voices, one per word width |
| `OpenTVSettings.exe` | OpenTV Settings, where the SAPI 5 voices are set up |
| `TVPad.exe` | TVPad, a window for typing text and hearing it |

`build/check/` holds the tests.  `tools/difftest.py` drives the first three:

| | |
|---|---|
| `tvh.exe` | the oracle: maps the original DLL with its own PE loader and sandboxed imports |
| `tvh_hook.exe`, and `_de`, `_fr`, `_es` and `_it` | the same, with decompiled C patched in over the original, for each engine |
| `tv.exe`, `tv64.exe` | command line: text or a file in, WAV out |
| `api_test*.exe` | library tests |
| `sapi_test*.exe` | the SAPI 5 server, driven without SAPI |
| `sapi_real_test*.exe` | the SAPI 5 voices as a program has them, through SAPI |
| `config_test.exe` | OpenTV Settings, worked on a desktop that is not shown |
| `gb_check.exe` | British English against American |
| `cmn_check*.exe` | the Mandarin front end |

`build/obj/` holds intermediates and can be deleted at any time.  The build finishes by printing all of that, so you don't have to go looking.

`tools/extract_data.py` made the engine tables, the `engine.tvdata` in the `data` folder of each of Centigram's languages under `lang/`. It stays in the tree so that anyone with the originals can check that what is committed is what comes out of them, and it is not part of a normal build.

To hear a sentence from the command line:

```sh
./build/check/tv64.exe -v 0 "Hello world." out.wav
```

## Using it

### As a library

```c
#include "tvtts.h"

tvtts_synth *s = tvtts_create(11025);      /* or 8000, or 16000 to 48000 */
tvtts_set_voice(s, 0);
tvtts_speak_utf8(s, "Hello world.", on_event, NULL);
tvtts_destroy(s);
```

Audio and index marks arrive through one callback in stream order. The library also has text-to-phoneme and phoneme-to-speech entry points, a user lexicon, voices that a program makes for itself, seven sample rates, and inline escapes for marks, pauses, pitch and rate. See [docs/LIBRARY.md](docs/LIBRARY.md).

### As an NVDA synthesizer

```sh
python tools/make_addon.py
```

This produces `build/bin/opentv-<version>.nvda-addon`, a native driver over the library with no SAPI in between. It carries a 64-bit and a 32-bit build of the library, so it runs in NVDA 2019.3 and later, both before and after NVDA became a 64-bit program.

All 119 voices are in NVDA's list, each with its language, and text in another language is said by the same speaker's voice in that language when NVDA's automatic language switching is on. The sample rate can be anything from 8 to 48 kHz. To make voices of your own, open the NVDA menu, then Tools, then OpenTV Voice Manager. See [docs/NVDA.md](docs/NVDA.md).

### With SAPI 5 programs, on Windows

```sh
makensis platform/windows/sapi5/installer.nsi
```

This needs [NSIS](https://nsis.sourceforge.io) and produces `build/bin/OpenTV-SAPI5-Setup.exe`, which asks which languages to install and puts their voices in the list of every SAPI 5 program, 32-bit and 64-bit.

It also puts OpenTV Settings in the Start menu. There you can choose the sample rate, make voices, and keep a dictionary of words that should be said another way. What you change is for you alone, needs no administrator, and is used by programs that are already open from the next thing they say. See [docs/SAPI5.md](docs/SAPI5.md).

### With Speech Dispatcher, on Linux

`platform/linux/speech-dispatcher/` is an output module for Speech Dispatcher, which is how Orca and other Linux programs speak, and it has every voice of the library.  It is a work in progress: it speaks and passes its tests, but it has not been used day to day yet.  Build it from the source:

```sh
sudo apt install build-essential libspeechd-dev speech-dispatcher
sh harness/build_linux.sh
sh platform/linux/speech-dispatcher/install.sh
spd-say -o opentv "Hello"
```

`harness/build_linux.sh` also builds the library for Linux, as `build/linux/libtvtts.so`.  See [docs/SPEECHD.md](docs/SPEECHD.md).

### With TVPad

`build/bin/TVPad.exe` is a window for typing text and hearing it, with voice, rate, pitch, volume and sample rate, and F5 to speak, F6 to pause, F7 to stop and F8 to reset. It exports to WAV as well.

It is plain Win32 and uses only stock controls, so NVDA, JAWS and Narrator read it without the program implementing anything for them.  See [docs/TVPAD.md](docs/TVPAD.md).

### The voices

There are seventeen in each language:

| | American | German | French | Spanish | Italian | British | Mandarin |
|---|---|---|---|---|---|---|---|
| 0 | Peter | Dieter | Didier | Pedro | Piero | Nigel | Wei |
| 1 | Sidney | Horst | Gustave | Jorge | Sergio | Clive | Shan |
| 2 | Eager Eddie | Willi | Guillaume | Ricardo | Giorgio | Eager Edwin | Xiao Le |
| 3 | Deep Douglas | Helmut | Jérôme | Paco | Mauro | Deep Duncan | Da Gang |
| 4 | Biff | Klaus | Nicolas | Luis | Massimo | Rupert | Qiang |
| 5 | Grandpa Amos | Opa | Gaston | Ezequiel | Armando | Gramps Amos | Lao Wang |
| 6 | Melvin | Heinz | Henri | Rogelio | Enzo | Malcolm | Ming |
| 7 | Alex | Fritz | François | Carlos | Franco | Alistair | Tao |
| 8 | Wanda | Petra | Madeleine | Josefa | Grazia | Fiona | Fang |
| 9 | Julia | Marga | Jacqueline | Isabel | Licia | Imogen | Mei |
| 10 | Frank | Frank | Fabrice | Francisco | Federico | Bernard | Hao |
| 11 | Kit | Karsten | Sébastien | Juanito | Rico | Robin | Xiao Kai |
| 12 | Harry | Hans | Michel | Humberto | Umberto | Harold | Han |
| 13 | Johnny | Jonas | Jeannot | Pepito | Gianni | Jack | Xiao Bao |
| 14 | Rita | Rita | Margot | Rita | Rita | Moira | Li |
| 15 | Timmy | Timo | Timothée | Timoteo | Timoteo | Toby | Xiao Tian |
| 16 | Wendy | Wendy | Nadia | Wendy | Wendy | Gwen | Wen |

The first ten of each language are Centigram's, in the engine's own order.  The other seven are OpenTV's, brought to this engine from MindMaker's TextAssist: Frank, a deep male voice, and Kit, Harry, Johnny, Rita, Timmy and Wendy, of whom Kit, Johnny and Timmy are children.  British English and Mandarin are spoken with the American voices, so theirs are the same speakers under names of their own.

The library numbers the voices across the languages, in the order of the table, so Dieter is 17 and Didier 34.  Centigram's languages are in the order SAPI 4 lists them, and OpenTV's come after.

Each voice is fifteen integers that bend the synthesiser's 22 parameter tracks on the way past, stored as percentage deviations from voice 0.  [docs/VOICES.md](docs/VOICES.md) has the details, and `tools/voicedump.py` prints them out of your own binaries.

That means a voice can be written by hand.  Each of OpenTV's seven is stored as how it differs from one of Centigram's, so no table from the original binaries is copied into the source for them, and none of them changes anything for voices 0 to 9.

### Voices of your own

A voice can be made out of any of these by changing some of its twenty-two settings, among them the size of the head, the breathiness, the brightness, the shape of the pulse and the place of each formant.  The voice manager in the NVDA add-on does it, and so does OpenTV Settings for the SAPI voices.  Both can save a voice as an `.otv` file to send to somebody, and either can open what the other saved.  A program does the same with `tvtts_define_voice`.

## Projects that use OpenTV

[Singing Voice Studio](https://github.com/masonasons/SingingVoiceStudio), by Mason, is a program for writing songs and having speech synthesisers sing them, and it is built to be used with a screen reader. TruVoice is one of the engines that sing in it. On Windows it has OpenTV's American English engine compiled in, with all seventeen voices.

## How it is verified

Decompiling roughly a thousand functions by eye does not converge, so OpenTV is checked with a differential harness:

* `tvh.exe` loads the original DLL and calls the engine directly.
* `tvh_hook.exe` does the same but patches each decompiled C function over the original with a five-byte jump, so any one of them can be swapped in and compared.
* `tv.exe` is the pure C build, with no original code at all.

`tools/difftest.py` runs 59 English inputs in 303 configurations and requires the PCM to be identical.  With `--lang` it does the same for the other four engines, in 235 configurations for German, 235 for French, 205 for Spanish and 231 for Italian.  The configurations cover ten voices at two sample rates; pitch, speed and volume variants; the two front-end passes on and off; embedded escapes, cp1252 text and malformed escapes; and phoneme input, homographs and user-lexicon entries.

```sh
python tools/difftest.py --full            # hooked against the original
python tools/difftest.py --full --port     # standalone 32-bit
python tools/difftest.py --full --port64   # standalone 64-bit
python tools/difftest.py --full --ref      # against a real recording
```

`--ref` checks the harness itself as well as the decompiled code: it matches all three builds against audio that the engine, as installed, produced through an ordinary SAPI client.

This verification is the only part of OpenTV that needs a copy of the original.  Put `CGRM_EN.DLL`, or the DLL of another language, in `TruVoice/` and it runs; leave it out and it says so and skips.

The corpus caught six real decompilation bugs that smaller tests missed: inverted conditions and one wrong stack slot, each of which changed a handful of samples in one phoneme.

## Improvements

Because OpenTV is a decompilation, it can also fix what the original got wrong.  Anything that changes engine behaviour sits behind a flag, and all of them are on by default:

```c
tvtts_set_extensions(0);              /* the original engines, exactly */
tvtts_set_extensions(TVTTS_EXT_ALL);  /* the default */
```

The corpus runs with them off, so byte-exactness keeps proving the engine underneath is right while callers get the better behaviour by default.  [docs/LIBRARY.md](docs/LIBRARY.md) describes each flag, with the measurements behind it.  In short:

* Speed.  The original has 26 speeds, 46 to 253 words a minute, and above them it read past the end of a table, so the same sentence took ten times *longer* at 254 than at 253.  With `TVTTS_EXT_RATE` and `TVTTS_EXT_FINE` every word a minute from 10 to 600 is a speed of its own.  Faster than a voice's own rate, OpenTV says the sentence as it would at that rate and plays it through faster, because the original's fast rows drop sounds and pauses and slur.  `TVTTS_EXT_CLARITY` keeps the formants moving with every frame at speed.  NVDA's rate slider goes from a third of a voice's own speed to five times it in even steps.

* Pitch.  The engines of 1995 hold the pitch between narrower limits than the 1997 one, so Carlos and Josefa, who sit above the limit of their own engine, spoke in a monotone.  `TVTTS_EXT_PITCH`, `TVTTS_EXT_FLOOR` and `TVTTS_EXT_CONTOUR` give every language the range from 50 to 500 Hz with its intonation kept.  `TVTTS_EXT_GLIDE` lets the pitch slide in every engine, where it moved in steps.

* Timing.  In French, Spanish, German and Italian, `TVTTS_EXT_RHYTHM` gives every sound the length that people give it when they read aloud, measured on recordings of them.  French is also spoken 1.55 times as fast as it was and Spanish a quarter faster, which is how fast people speak them.

* Melody.  `TVTTS_EXT_MELODY` gives French the tunes of a French reader, and `TVTTS_EXT_EXCLAIM` gives the four engines of 1995 the exclamation of the 1997 one.

* Words.  `TVTTS_EXT_WORDS` puts right the words that the engines get wrong in all five languages, and reads numbers, dates, sums of money, units, abbreviations and short words in capitals as people do.  `TVTTS_EXT_CAMEL` reads `CamelCase` as two words.

* Sounds.  `TVTTS_EXT_VOWELS` and `TVTTS_EXT_CONSONANTS` move vowels and consonants to where the speakers of French, Spanish, German and Italian have them, and `TVTTS_EXT_SPEAKERS` gives those languages' voices every setting of the American ones.  `TVTTS_EXT_NOISE` and `TVTTS_EXT_LIMIT` keep noise in step with the voice and loud samples from popping.

* Long texts, and short waits.  The originals lose part of a long text and can hang on one; `TVTTS_EXT_LONG` says all of it.  They also begin every utterance with 90 to 250 ms of silence, which `TVTTS_EXT_PROMPT` leaves out, so that speech begins when it is asked for.

* `TVTTS_EXT_VOICE` lets Marga, who is in the German DLL but was never offered to anyone, be chosen.

The original speaks at 8 and 11.025 kHz.  OpenTV also has 16, 22.05, 32, 44.1 and 48 kHz, where the engine goes on as it is and a filter adds the top of the sound that the lower rates have no room for.  They are chosen like any rate and need no flag, and 11.025 kHz is still the default.

## Languages

Every Centigram language is in, with British English and Mandarin beside them.  One library carries five engines and seven languages.  Each voice is listed with the language it speaks, as in "Peter (American English)", "Dieter (German)", "Didier (French)", "Pedro (Latin American Spanish)", "Piero (Italian)", "Nigel (British English)" and "Wei (Mandarin Chinese)".  Setting a voice from another language switches the engine; `tvtts_set_language` is there for callers that would rather ask directly.  The standalone build is byte-identical to the originals across all five corpora at 32 and 64 bits.

American English is the engine of 1997, with 223 functions decompiled.  Its dictionary has six thousand words of that time, so OpenTV looks first in a list of its own, with everyday words, computer words, initials and names that the letter rules got wrong.  [docs/PROGRESS.md](docs/PROGRESS.md) is the record.

British English is the American engine with stage 3's vowel targets re-aimed at Cruttenden's measured General British values, plus a lexicon for the words whose vowels differ (*bath*, *dog*, *duty*) and a list of some 3,900 more that British English says its own way, swapped in after stage 1 so that the stress and the word class that the American rules work out survive.  It is non-rhotic: /r/ is kept before a vowel and nowhere else.  Numbers and pounds are read the British way, so 105 is "one hundred and five".  `build/check/gb_check.exe` checks that the accent reaches every utterance and leaves American untouched, and `lang/eng/research/` holds the sources and what each one settled.

The Spanish engine has 212 functions written, and every function the corpus executes is decompiled and byte-exact, 87,277 bytes in all, with the C runtime bound to the DLL's own copy rather than rewritten.  What is left in the image is the DLL's SAPI 4 plumbing, which this project replaces instead of reproducing.  The Spanish is Latin American, and so are the timing and the names of the letters.  [docs/SPANISH.md](docs/SPANISH.md) ends with what remains and how to remeasure.

The Italian engine has 224 functions and 93,552 bytes, covering every engine function that any input has been seen to run, byte-exact over its corpus and over thousands of inputs made up from the engine's own dictionaries.  It turned out to be less of a copy of Spanish than expected.  The two were compiled within the hour, from source trees a few revisions apart, but only one byte in seven of the Spanish C is Italian C as it stands, and the spelling rules, the stress, the durations, the intonation and the number grammar are Italian's own.  Three in a hundred of those made-up inputs crash the original, and none of them crash OpenTV.  Counted by how often each word is said, 98.9% now have the sounds and the stress that a dictionary gives them, where 96.4% did.  [docs/ITALIAN.md](docs/ITALIAN.md) is the record.

The German engine has 277 functions and 90,045 bytes, byte-exact over its corpus and over thousands of made-up inputs.  One byte in eleven of it is Italian's as it stands.  The rest is German's own: the word list, the dictionaries of prefixes, suffixes and endings that a compound is taken apart with, the spelling rules, the stress, the durations, the intonation and the numbers.  Counted the same way, 98.5% of its words are now right, where 93.5% were.  [docs/GERMAN.md](docs/GERMAN.md) tells the rest.

The French engine has 292 functions and 103,125 bytes, byte-exact over its corpus and over thousands of made-up inputs.  More than half of it has nothing like it in the other three.  Its spelling rules are the same machine as the 1997 English engine's, its sounds are written out as a hundred functions where the others have tables, and its ten voices were tuned on their own.  It is the language that OpenTV changes most: its melody, its timing and speed, its vowels, the noise of its consonants, its R and its voices.  The record is [docs/FRENCH.md](docs/FRENCH.md).

Mandarin is OpenTV's own, since no Mandarin TruVoice has surfaced to decompile.  Its front end is built from the phonetics literature, takes text in Chinese characters, and drives the 1997 synthesiser frame by frame, so it has the American voices and all the same rates and pitches.  English words in it are said by the English engine in the same voice, and numbers, dates and money are said in Chinese.  See [docs/MANDARIN.md](docs/MANDARIN.md).

## Japanese, shelved

OpenTV spoke Japanese for a while.  It was a different kind of thing from the other languages: there is no Japanese TruVoice to decompile, so its front end was built from the phonetics literature and Open JTalk's rule stages, and it drove the 1997 synthesiser through `tvtts_speak_frames`.  It was set aside until every Centigram language was decompiled, which they now are, and it is not in this tree.

None of it is lost.  `git log -1 -- lang/jpn` names the commit that took it out, and reverting that commit puts back everything it touched: the front end in `lang/jpn/`, its tests and tools, its row in `src/port/api.c`, its build steps, its SAPI LCID, the dictionary in both packages, `TVTTS_EXT_JA_ROMAJI`, and the `utf8_text` switch that let a language take UTF-8 rather than cp1252.  The revert won't bring back the Python prototype the C was translated from, with the two oracles the C was held to and the `README.txt` that records its sources segment by segment.  Those had already gone from `build/Japanese_test/` by the time Japanese was removed, so they come back from `bcf2202`, the last commit that has all of it, and belong somewhere outside `build/` this time.

## Documentation

| | |
|---|---|
| [docs/PROGRESS.md](docs/PROGRESS.md) | engine architecture, what is decompiled, what is left |
| [docs/WORKFLOW.md](docs/WORKFLOW.md) | the harness, hooks and how to work on it |
| [docs/LIBRARY.md](docs/LIBRARY.md) | the C API, its contract and its sharp edges |
| [docs/NVDA.md](docs/NVDA.md) | the add-on, its voice manager, and the engine quirks a driver has to handle |
| [docs/VOICES.md](docs/VOICES.md) | voices, the 22 parameter tracks, phoneme input |
| [docs/SPANISH.md](docs/SPANISH.md) | the second engine: how it was decompiled, and what was put right |
| [docs/ITALIAN.md](docs/ITALIAN.md) | the third: what carried over from Spanish, what did not, and where the original falls over |
| [docs/GERMAN.md](docs/GERMAN.md) | the fourth: how it takes a compound apart, what it does by accident, and where the original falls over |
| [docs/FRENCH.md](docs/FRENCH.md) | the fifth: where it comes from, what it does by accident, and where the original falls over |
| [docs/MANDARIN.md](docs/MANDARIN.md) | OpenTV's own language: how its speech is made, and from which sources |
| [docs/SAPI5.md](docs/SAPI5.md) | the SAPI 5 voices, OpenTV Settings, and the traps in SAPI |
| [docs/SPEECHD.md](docs/SPEECHD.md) | the Speech Dispatcher module for Linux, a work in progress, and the Linux build |
| [docs/TVPAD.md](docs/TVPAD.md) | TVPad, and how it stays accessible |
| [lang/eng/research/sources.md](lang/eng/research/sources.md) | British English: the sources, and what each one settles |
| [lang/cmn/research/sources.md](lang/cmn/research/sources.md) | Mandarin: the same |

## Licence

The OpenTV source is under the MIT licence; see [LICENSE](LICENSE). The NVDA add-on under `platform/windows/nvda/` is GPL v2 or later, as NVDA drivers must be.

**Neither covers the engine tables**, the five `engine.tvdata` files under `lang/`. Those are Centigram's work, included so the engines can be built and studied without hunting down the original DLLs, and for no other reason. The Mandarin dictionary is under CC BY-SA 4.0, and the tables of tunes and of sound lengths, which were measured on recordings, are under CC BY 4.0. See [NOTICE](NOTICE).

OpenTV is an independent reimplementation for interoperability and preservation.
