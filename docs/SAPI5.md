# OpenTV as a SAPI 5 voice

`platform/windows/sapi5/` is a COM in-process server that presents the decompiled engines to any SAPI 5 application: book readers, audio games, the Windows Speech control panel, screen readers that have no driver of their own.  It is built at both word widths and has a hundred and nineteen voices, seventeen each in American English, German, French, Latin American Spanish, Italian, British English and Mandarin Chinese, and the ones that people make.

It sits on top of `include/tvtts.h` and knows nothing about the engines' internals, so it gained every language after the first for free.  (French's names have accents, and it had to be told that a name is UTF-8.)

| | |
|---|---|
| `platform/windows/sapi5/sapi_ddk.h` | the SAPI declarations mingw-w64 does not ship |
| `platform/windows/sapi5/tvsapi.c` | the server: the class, the voices, `Speak` |
| `platform/windows/sapi5/tvsapi.def` | the four COM exports, undecorated, and the part of the library that OpenTV Settings uses |
| `platform/windows/sapi5/voicelist.c` | the voices that people make, for SAPI to list with the others |
| `platform/windows/sapi5/settings.c` | the sample rate, the voices and the dictionary, as they are kept |
| `platform/windows/sapi5/voicefile.c` | one voice in an `.otv` file |
| `platform/windows/sapi5/config.c`, `config.rc` | OpenTV Settings |
| `platform/windows/sapi5/installer.nsi` | the installer, both word widths |
| `platform/windows/sapi5/sapi_test.c` | drives the server without SAPI |
| `platform/windows/sapi5/sapi_real_test.c` | speaks with the voices through SAPI itself |
| `platform/windows/sapi5/config_test.c` | works OpenTV Settings, with nothing of it seen or heard |
| `tools/check_sapi_ddk.py` | checks `sapi_ddk.h` against Microsoft's own header |

## Building and installing

`sh harness/build.sh` produces `build/bin/tvsapi.dll`, `build/bin/tvsapi64.dll` and `build/bin/OpenTVSettings.exe` along with everything else.  The installer is a separate step and needs NSIS:

```
makensis platform/windows/sapi5/installer.nsi        # writes build/bin/OpenTV-SAPI5-Setup.exe
```

A build can also be registered in place, from an elevated prompt:

```
regsvr32 build\bin\tvsapi64.dll                       # 64-bit applications
C:\Windows\SysWOW64\regsvr32 build\bin\tvsapi.dll     # 32-bit applications
```

**Both word widths are worth installing.**  A SAPI voice is not shared between them.  A 32-bit application can load only a 32-bit voice, a 64-bit one only a 64-bit voice, and each reads its own view of the registry.  Installing only the 64-bit voice is the usual way this goes wrong: the Speech control panel shows the voices and a 32-bit reader shows none.

`DllRegisterServer` writes everything itself: two classes under `HKLM\SOFTWARE\Classes\CLSID`, one token per voice under `HKLM\SOFTWARE\Microsoft\Speech\Voices\Tokens`, and a line under `Voices\TokenEnums` for the voices that people make.  `regsvr32 /u` takes out every token whose CLSID is this server's, and registering clears them the same way before it writes, so a voice an older build had and this one does not cannot leave a token behind.  That matters because the voice number in a token outlives the voice: when Japanese was shelved its ten tokens would have gone on naming numbers that had become British voices.

The installer puts both DLLs and OpenTV Settings in one folder, with a shortcut to OpenTV Settings in the Start menu for everybody who uses the computer.  It asks which languages to install, all of them checked to begin with, and writes the codes of those checked (`en de en-GB`, say) to `Languages` under `HKLM\SOFTWARE\OpenTV`, in the 64-bit view.  `DllRegisterServer` registers tokens for those languages only, at both widths, and for every language when there is no such value, as after a bare `regsvr32`.  Every language is in both DLLs either way, so running the installer again with another choice is all it takes to change it.

## OpenTV Settings

OpenTV Settings, in the Start menu, is where a person sets the voices up.  It has three pages.  What you change is kept at once, so there is one button, Close.  It is for you alone and needs no administrator, and a program that is already open uses it from the next thing it says.  Uninstalling the voices leaves it where it is.

General has the sample rate, 8 to 48 kHz, with a button that says something at it.  The voices were made at 11 kHz, which is the default, and from 16 kHz up they are brighter (docs/LIBRARY.md, "The wide-band filter").

Voices is the voice manager of the NVDA add-on again (docs/NVDA.md, "Voices of your own"): a list of the voices you have made, with New, Edit, Delete, Export and Import, and an editor with a name, a base voice and the twenty-two settings.  The base voices offered are those of the languages that are installed.  A voice is in the list of every SAPI program as soon as it is saved, as "OpenTV" with its name and language, and an `.otv` file from the add-on can be imported here or the other way about.

Dictionary is a list of words that should be said another way.  A word has these fields:

| | |
|---|---|
| Word | what is written, one word or several |
| Language | the one it is for, or all of them |
| Say it as | how to say it |
| Written in | ordinary spelling, or phonemes, which American and British English take (docs/VOICES.md) |
| Only with the same capital letters | for a word like *IT*, which should be left alone in small letters |

Test says the word as it stands, and Show phonemes gives what the engine makes of the spelling, to begin from.  A word counts where it is one by itself and not where it is a part of another, and the longest one that fits is used.  SAPI programs send whole sentences or single words, and both go through the dictionary.

### Where it is kept

`settings.c` keeps all of it under `HKCU\SOFTWARE\OpenTV`, which both word widths see alike:

| | |
|---|---|
| `SampleRate` | in hertz |
| `Voices\<number>` | a voice's name, its base (`en:0`, as in the add-on) and, under `Settings`, each setting that is not the base's |
| `NextVoice` | the number the next voice gets; none is used twice, because a program may have kept one to choose a voice by |
| `Dictionary` | a line for each word: the language or `*`, the flags, the word and what to say, with tabs between them |
| `Changed` | one more after every change |

The server looks at `Changed` before each thing it says, and reads the rest again when it has moved.  All of this is read inside whatever program is speaking, so a value of the wrong type or length is as if it were not there, and a setting out of its range is taken to the end of it.  Phonemes are checked before the engine is given them, because a stray bracket among them can stop the engine, and the program it is speaking for with it.

The program has no engine of its own.  It uses the `tvsapi.dll` beside it, which tells it what there is to set in a voice and how far, and does the speaking, so a voice sounds there as it will in a program.  It is built of Windows' own controls, each made right after the text that names it, as TVPad is (docs/TVPAD.md has why).

## How it is put together

SAPI knows about engines; applications know about *voices*.  One engine implementation can stand for any number of voices, so there is one CLSID and a token per voice, each token naming the same server and carrying an `OpenTVVoice` value that says which voice it is.  SAPI creates the object from the token and then calls `ISpObjectWithToken::SetObjectToken`, which is where that number is read.

A voice that somebody has made cannot have a token there, because SAPI takes its tokens from `HKEY_LOCAL_MACHINE`, where writing one needs an administrator, and does not look in `HKEY_CURRENT_USER`.  But it also asks every class that is named under `Voices\TokenEnums` for any more there are.  `voicelist.c` is such a class.  Each time a program asks for the voices it reads the ones that this person has made and answers with a token for each, with the number in `OpenTVCustom`.

The library has room for four voices of that kind in each language at a time, for a whole process.  A voice has one of the four for as long as it is speaking.  If a program has four different ones speaking at once in one language, the fifth waits for one of them to finish.

Each token also carries the attributes SAPI filters on:

| | |
|---|---|
| `Name` | `OpenTV Peter (American English)` |
| `Language` | `409`, `407`, `40c` or `410`, the LANGID each original DLL states in its own version resource; `80a`, Mexico, for Spanish, whose DLL says Spain and speaks Latin American; `809` for British; `804`, China, for Mandarin |
| `Gender` | `Female` for voices 8, 9, 14 and 16 of every language (Wanda, Julia, Rita and Wendy), `Male` for the rest |
| `Age` | `Senior` for voice 5, the elderly one (Grandpa Amos, Ezequiel), `Child` for 11, 13 and 15 (Kit, Johnny and Timmy), `Adult` for the rest |
| `Vendor` | `OpenTV` |

The name carries the `OpenTV` prefix because SAPI puts every vendor's voices into one list, so a name has to say whose it is.  Microsoft's own read `Microsoft David Desktop` for the same reason.  TVPad and the NVDA driver leave the prefix off, because there a voice is already listed under OpenTV.

Gender and age are not recorded anywhere in the engine; they are derived from the position a voice holds within its own language, which is the same in every language (docs/VOICES.md).  A voice that somebody has made has its base voice's.

The engine is linked into the server statically rather than loaded from `tvtts.dll` beside it.  A COM server is loaded by full path and its own directory is not searched for dependents, so a `tvsapi.dll` that needed `tvtts.dll` next to it would load in some hosts and not others.  Each DLL is about 10 MB, nearly all of it the five engines and the data of the seven languages.

## Rate, pitch and volume

SAPI gives rate and pitch as -10..+10 around the voice's own default, and volume as 0..100.  The NVDA driver already maps this engine onto a slider, and the two should not disagree, so `platform/windows/sapi5/tvsapi.c` uses the same two scales: both by ratio, rate as a speed against the voice's own.

Twenty logarithmic steps from 50 to 500 is a ratio of `10^(1/20)` each, so one SAPI step multiplies the pitch by about 1.122.  Josefa, whose own pitch is 208, runs 65..500 across the range; Sidney at 50 is already on the floor and runs 50..158.

Rate goes from a third of the voice's own speed at -10 to five times it at +10, where SAPI itself says three times, so as to be the NVDA slider's.  Which words a minute that comes to depends on the language and is the library's to say (`tvtts_rate_of_speed`).  At nought a voice speaks at its own rate.

The audio is mono and 16-bit, at the rate chosen in OpenTV Settings.  `GetOutputFormat` answers with that whatever the program asks for, and SAPI converts it if it has to.  `Speak` goes by the format it is handed, since the person may have chosen another rate since SAPI last asked.

An utterance begins with its first sound (`TVTTS_EXT_PROMPT`), where the original began with a tenth to a quarter of a second of silence.

## What it does and does not do

The server implements plain text, `<silence>`, `<bookmark>`, `<pitch>`, `<rate>`, `<volume>`, spell-out, `SPF_NLP_SPEAK_PUNC`, abort, and the bookmark event.

The following are not implemented, each for a reason:

* `SPVA_Pronounce` carries SAPI phone ids, whose alphabet is not this engine's.  The engine has its own one-character alphabet (docs/VOICES.md) and `tvtts_speak_phonemes` for it; a converter between the two is a separate piece of work and the fragment is passed over until it exists.
* Word and sentence boundary events need a character offset per word, and `tvtts.h` reports index marks but not offsets.  A host that wants word highlighting will not get it.
* Phoneme and viseme events would need the same, plus the mapping above.
* Sentence skipping cannot be done: the engine renders an utterance in one pass with no way back into it.  `GetSkipInfo` is answered by reporting none skipped and abandoning the call, which is what the specification says to do when the whole amount cannot be managed.
* `ISpTokenUI`, the Settings button in the Speech control panel, has no dialog behind it.  OpenTV Settings is in the Start menu.
* SAPI lexicons are not consulted.  The dictionary in OpenTV Settings does what they are for.

## Three traps

The first two cost time, so each is written down where it is relied on.

**`Speak` comes first in `ISpTTSEngine`'s vtable, `GetOutputFormat` second.**  Microsoft's TTS Engine Vendor Porting Guide describes them the other way round, because that is prose order, not vtable order.  Transposing them puts SAPI's `GetOutputFormat` call onto `Speak`, with four arguments where five are expected, and the voice crashes its host on the first utterance.  `platform/windows/sapi5/sapi_ddk.h` states the order and `tools/check_sapi_ddk.py` checks it.

**A bookmark fragment's text is the bookmark's name, not words to speak.**  JAWS sends every word as its own `SPVA_Speak` fragment with an `SPVA_Bookmark` between each pair.  Appending fragment text blindly reads the bookmark names aloud; dropping them without putting anything back runs the neighbouring words together.  The name is kept for the event and a space is restored at the seam when neither side brought one.  This one is Panthera Speech's finding, adapted with it; see NOTICE.

A third, smaller trap is that **the engine ignores mark 0.**  `ESC[0i` produces no event where `ESC[1i` does, which is of a piece with the rest of its escapes using zero to mean off, so the numbers handed to it start at one.

## Verifying it

```
python tools/check_sapi_ddk.py          # the declarations, against the Windows SDK
build\check\sapi_test.exe        build\bin\tvsapi64.dll
build\check\sapi_test32.exe      build\bin\tvsapi.dll
build\check\sapi_real_test64.exe build\bin\tvsapi64.dll
build\check\sapi_real_test32.exe build\bin\tvsapi.dll
build\check\config_test.exe
```

The last three need `build\bin` in the `PATH`.  None of them needs an administrator or changes anything on the computer: each has a registry file of its own, which Windows lets a process put where `HKEY_LOCAL_MACHINE` and `HKEY_CURRENT_USER` are, for itself alone.  So they can be run on a computer whose voices are in use.

`sapi_test` reaches the server through its own `DllGetClassObject` and drives it with an `ISpTTSEngineSite` and an `ISpObjectToken` of its own.  It checks the exports, the reference counting, the output format, audio, bookmarks by name and by number, the JAWS pattern, abort, silence, an empty utterance, every language, and that a foreign CLSID and an unknown token are refused, at both word widths.  Then it checks what `DllRegisterServer` writes: among other things, that it clears a stale token of its own and leaves another vendor's alone, that a choice of languages registers those and no others, and that `DllUnregisterServer` takes everything out again.  It sets `OPENTV_SAPI_TEST_HIVE`, with which the server registers under a key of this project's own in `HKEY_CURRENT_USER`.  SAPI does not read that place: it is for the test, and is no per-user install.

`sapi_real_test` asks SAPI for the voices as any program does, and speaks into memory with them.  That covers SAPI's own half, that the tokens are where it looks and that the fragments arrive shaped as expected, and with it the sample rates, the voices that people make and the dictionary, each compared with what the library says.

`config_test` goes through OpenTV Settings as a person would, on a desktop that is not shown.  It asks Windows for the name of every control the way a screen reader does, and prints them, so that the names and their order can be read.

To hear the installed voices, the Speech control panel's *Preview Voice* is the shortest path.  They appear there as `OpenTV Peter (American English)` and the rest.

## Provenance

The interface definitions are not written from memory.  `sapi.h`, `sapi51.h` and their `DEFINE_GUID` IIDs come from the mingw-w64 toolchain the project already compiles against, which supplies `SPVSTATE`, `SPVACTIONS`, `SPVPITCH`, `SPVCONTEXT`, `SPEVENT`, `ISpEventSink`, `ISpObjectToken`, `ISpObjectWithToken` and the token registry constants.

There is no mingw-w64 counterpart for `sapiddk.h`, and mixing the two header sets is not possible: Microsoft's `windows.h` stops a mingw compile at once with `#error "No Target Architecture"`.  So `ISpTTSEngine`, `ISpTTSEngineSite`, `SPVTEXTFRAG`, `SPVSKIPTYPE` and `SPVESACTIONS` are restated in `platform/windows/sapi5/sapi_ddk.h`, read out of Windows Kits 10.0.26100.0, and `tools/check_sapi_ddk.py` compares the two so the restatement is checked rather than trusted.  `SPDFID_WaveFormatEx` is declared by mingw but defined by no mingw library; its value was taken from the byte image of the SDK's `sapi.lib`, where it occurs once, in the object MIDL built from `sapiint_i.c`.

The semantics are from Microsoft's published [TTS Engine Vendor Porting Guide](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee431802(v=vs.85)): what `Speak` must do, when to call `GetActions`, and that events are queued before the audio they belong to.
