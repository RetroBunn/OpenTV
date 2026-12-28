# Speech Dispatcher

`platform/linux/speech-dispatcher/` is an output module for Speech Dispatcher, which is how speech reaches programs on Linux: Orca, `spd-say`, and anything else that speaks through it.  The module is a program, `sd_opentv`, that the Speech Dispatcher server starts and talks to; it carries the whole library, all 119 voices in seven languages, and has nothing else to install.

It is a work in progress.  It speaks through the server, and passes its tests and the library's on Linux; it has not yet been put to daily use with Orca, and it is built from the source.

## Building

On Ubuntu, Debian and their kind, it is built with:

    sudo apt install build-essential libspeechd-dev speech-dispatcher
    sh harness/build_linux.sh

`harness/build_linux.sh` builds the library for Linux into `build/linux/`, from the same sources and the same committed tables as the Windows build, with the same generators:

| | |
|---|---|
| `libtvtts.so` | the library, for any program; it exports `tvtts_*` and nothing else |
| `libtvtts.a` | the same, to link into one |
| `tv` | the command line speaker |
| `api_test` | `tests/api_test.c`, against it |
| `sd_opentv` | the module, when Speech Dispatcher's headers are there |

`libspeechd-dev` has the headers and `libspeechd_module`, which is Speech Dispatcher's own main loop and protocol for a module built outside it.  One header that module library includes, `spd_audio.h`, is not installed by Speech Dispatcher (0.12.1 does not, and nor does its source as it stands), and what the module needs of it is in one that is.  `platform/linux/speech-dispatcher/compat/spd_audio.h` stands in for it, behind Speech Dispatcher's own directory, so that a real one is used if there is one.

## Installing

    sh platform/linux/speech-dispatcher/install.sh

puts `sd_opentv` in `~/.local/libexec/speech-dispatcher-modules`, which is where Speech Dispatcher looks for a user's own modules (it is `$XDG_DATA_HOME/../libexec/...`), and stops a server that is running, since a server looks for modules when it starts.

    sudo sh platform/linux/speech-dispatcher/install.sh

puts it where Speech Dispatcher's own modules are, for everyone, and stops the server of whoever ran it; other users' servers see it when they next start.  `--uninstall` takes it away again, from wherever the same command would have put it.

Once it is installed, it can be tried:

    spd-say -o opentv "Hello"
    spd-say -o opentv -l de "Guten Tag"
    spd-say -o opentv -y Wanda "Hello"
    spd-say -o opentv -L

In Orca it is "opentv" in the list of speech synthesizers.  To have it by default, `~/.config/speech-dispatcher/speechd.conf` takes `DefaultModule opentv`, or, for one language, `LanguageDefaultModule "de" "opentv"`.

## Voices

The module lists every voice the library has, named as the library names them, each with its language as Speech Dispatcher writes one: `en-US`, `de-DE`, `fr-FR`, `es-MX`, `it-IT`, `en-GB` and `zh-CN`.  Spanish says Mexico, as the SAPI voices and NVDA's do, because it is Latin American.

A voice is chosen from three settings, as Speech Dispatcher sends them:

* The language chooses its first voice, Peter or Dieter or Didier.  Any English but British is American; `es-ES` is the Spanish there is.  A language the library does not have is American English.
* A client asks for the kind of voice as `male1` or `female2`.  The voices are in the same roles in every language, so a kind is the same speaker in all of them: `male1`, `male2` and `male3` are voices 0, 1 and 2, `female1` and `female3` are voice 8 and `female2` voice 9 (Wanda and Julia in English), and a child is the highest of either, which in American English is Johnny for a boy and Rita for a girl.
* A voice's name chooses that voice; and a name in another language than the one asked for is the same speaker in the language asked for, Peter in German being Dieter, as NVDA's language switching has it.  Frank is in English and German both, and is the one of the language asked for.

## Settings

Speech Dispatcher's rate, pitch and volume are -100 to 100, and for rate and pitch 0 is the voice's own.

* Rate is NVDA's slider: as a speed, from a third of the voice's own at -100 to five times it at 100, evenly by ratio, and turned into words a minute with `tvtts_rate_of_speed`.
* Pitch is by ratio from the voice's own, up to a little more than three times higher or lower, within what the engines take.
* Volume is the library's, from nothing at -100 through half at 0 to all of it at 100.  The server's default is 100.
* Punctuation `all` and `most` have the engine say it, and `some` and `none` do not, since the engine has only the two.  As Ubuntu installs it, though, the server does it first: `SymbolsPreproc "char"` in `speechd.conf` has it put the words for the marks into the text, at the level asked and in the language asked, and then tell the module `none`.  So the engine says punctuation itself only for a language the server has no symbols for, or when `SymbolsPreproc` is set below the level asked.
* Spelling puts a space after every character, which is how the engine names letters.
* Capitals apply to a character on its own: `spell` says the language's word for a capital first, and `icon` says it higher.

The server names most characters on their own itself, as text.  One that still comes as a character is said with punctuation on, so that a full stop is said; a key is its name in words, `control alt delete` and `keypad enter`; and a sound icon is the server's to play, which the module reports and does no more about.

## How it works

The library speaks synchronously and hands over audio as it is made, so the module is of Speech Dispatcher's synchronous kind: `module_speak_sync` speaks, and every piece of audio goes to the server as it comes, by `module_tts_output_server`.  The server plays it; the module has no sound system of its own.  Between one piece and the next, `libspeechd_module` reads what the server has sent, so a STOP is seen at once and the library's callback ends the utterance.

Text comes as SSML: `<speak>`, the server's `<mark name="..."/>` at the end of each sentence, and `&lt;`, `&gt;` and `&amp;` for the characters.  A client can send SSML of its own.  A mark becomes the engine's `ESC[<n>i`, numbered from 1 and kept under 251, and is reported by name when the engine comes to it; a `<break/>` becomes the engine's pause; the escaped and numbered characters are the characters; and every other tag is left out.  An ESC in the text is a space, because it would start an engine command, as the NVDA driver has it.

A PAUSE ends at the next of the server's own marks, which is where it goes on from, as Speech Dispatcher's eSpeak module does it.

The engine's punctuation setting stays on until it is turned off, into later utterances, so the module keeps account of it and turns it off when it is not wanted; a voice of another language is another engine, which begins with it off.

## Testing

    python3 tests/speechd_test.py

drives the module as the server does, on its standard input and output, with no server and no sound, and holds what it says to what the library says itself through `libtvtts.so`, sample for sample: the voice a language, a name or a kind comes to, rate, pitch and volume, marks where the library has them, SSML, breaks and escapes, what is not to reach the engine, STOP, PAUSE, characters, capitals, keys, sound icons and spelling.

The library's own tests run on Linux as well, against `build/linux`: `api_test`, `tests/zh_test.py`, whose hash of its audio is the same as on Windows at both widths, and `tests/thread_test.py`.

What the engine says can depend on what it said before, which matters when writing a test of it.  "a b c" is not the same after anything at all as it is as the first thing a synth says, though nearly everything else is, so a reference made on a new synth is only good for text that does not do that.
