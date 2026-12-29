# The NVDA add-on

`platform/windows/nvda/` is a native NVDA synthesizer driver over the library.  There is no SAPI in the way, so no COM, no registry entries and no bridge process.

```
python tools/make_addon.py          ->  build/bin/opentv-<version>.nvda-addon
```

The packaged add-on has the driver in `synthDrivers`, in three modules; the voice manager in `globalPlugins`; and the library twice, `synthDrivers/x64/tvtts.dll` and `synthDrivers/x86/tvtts.dll`, for a 64-bit process and a 32-bit one.  `manifest.ini`, the license and NOTICE go with them.  The libraries are not in the repository, so the package has to be built, and `make_addon.py` looks at the header of each to see that it is for the processor it should be.

## Using it

Choose OpenTV in NVDA's Select Synthesizer dialog.  Its settings are in NVDA's speech settings, and in the settings ring:

| | |
|---|---|
| Voice | a hundred and nineteen, seventeen in each of seven languages, and the ones you make |
| Sample rate | 8, 11, 16, 22, 32, 44.1 or 48 kHz; 11 is the default |
| Rate | 50% is the voice's own speed, 0% a third of it and 100% five times it |
| Pitch | one scale for every voice, so it moves to where a voice is when you choose one |
| Volume | 0 to 100% |

When NVDA's automatic language switching is on, text that is marked as another language is said by the same speaker's voice in that language.  With a Mandarin voice this is how to hear English properly, because what is not marked is read with Mandarin's own sounds.

### Voices of your own

Open the NVDA menu, then Tools, then OpenTV Voice Manager.  It lists the voices you have made, with buttons to make a new one, to edit or delete the one selected, to export it to a file and to import one.  Enter edits the selected voice and Delete deletes it.

A voice has a name, a base voice, which can be any of the hundred and nineteen, and twenty-two settings:

| group | settings |
|---|---|
| Pitch | pitch, intonation |
| Voice | head size, breathiness, aspiration, brightness, consonant noise, loudness |
| Vocal cords | pulse shape, pulse length, pitch roughness, loudness roughness |
| Formants | shift of formants 1 to 4, frequency of formant 5, change of width of formants 1 to 3, width of formants 4 and 5 |

Each says in its label how far it goes, and docs/VOICES.md says what each one does ("Voices that a caller makes").  Test, or Alt+T from anywhere in the dialog, says a sentence in the voice as it stands.  Choosing another base voice puts every setting back to what that voice has.

Once it is saved, a voice is in NVDA's list with the others, and a new one is chosen at once.  To give one to somebody, export it: the `.otv` file can be imported here on another computer, and into OpenTV Settings for the SAPI 5 voices (docs/SAPI5.md).

## Why there are two libraries in it

NVDA became a 64-bit process in 2026.1.  Before that it was a 32-bit one, on 64-bit Windows too, and 2025.3 is the last that runs on 32-bit Windows or on Windows 8.1.  A process can only load a DLL of its own width, so the driver asks how wide it is (`sizeof(c_void_p)`) and loads the one that fits, in process in either case, as TGSpeechBox does and out of folders of the same names.  NVDA 2026 can host a 32-bit synthesizer, but only by running `nvda_synthDriverHost.exe` and marshalling over RPyC.  That is what `sapi4_32.py` and `sapi5_32.py` do, and what this add-on exists to avoid.

Nothing else differs but where NVDA keeps the audio device.  2025.1 moved it from `speech` to `audio`, as a device ID rather than a name, so the driver asks `buildVersion` which of the two to give the player.  Everything else it uses of NVDA (the player, the driver settings and the speech commands) is in 2023.1 as it is in 2026.1, and the driver's annotations are left unevaluated, so it imports on the Python 3.7 that NVDA ran on until 2024.1.  The manifest allows 2019.3 and later.  2025.1 is also where NVDA's own SAPI 5 driver took up Sonic for its rate boost; this add-on does not use it.  Both libraries want nothing but `kernel32` and `msvcrt`.

## How it is put together

`synthDrivers/_opentv.py` is the binding: ctypes over the library, a background thread, and NVDA's `nvwave.WavePlayer`.  `synthDrivers/opentv.py` is the `SynthDriver` NVDA talks to.  `synthDrivers/_opentvVoices.py` keeps the voices that people make, and `globalPlugins/opentvVoiceManager.py` is the dialogs they make them in.  The split follows NVDA's own eSpeak driver, which was the model for the threading and for how index marks reach the user.

Synthesis runs on the background thread.  `tvtts_speak_utf16` blocks and calls back with audio and marks; the callback returns non-zero to abort, so cancelling is a flag rather than a lock.  `cancel()` sets that flag, empties the queue of anything not yet started and stops the player.

Index marks ride the audio.  The library hands a mark over only once every sample before it has been delivered, so the driver buffers the audio it is given and flushes it with `onDone=` attached when a mark arrives, and NVDA then raises `synthIndexReached` when the play cursor actually reaches that point.  Getting this right is what makes "say all" track the caret instead of running ahead of it; see the `sample_pos` note in docs/LIBRARY.md for why the library corrects the position by twelve frames.

The driver holds two seconds of audio at most.  All of it was held once, until the next mark or the end, each new piece joined to all there was before it, and a paragraph of a thousand characters was not heard for an eighth of a second and one of four thousand for a second and a half.  Now what is over two seconds is the player's while the rest is made, all but the last of it, which is what a mark goes on the end of.

Rate, pitch and volume are the 0-100 percentages NVDA gives every driver.  The two sliders do not work the same way, because the two settings are not alike across the voices.

Rate is relative.  Fifty percent is the voice's own default, so every voice speaks at its intended speed with the slider centered.  There is little to lose by this: sixteen of the seventeen in a language default to 150 wpm and only Grandpa Amos, or whoever has that place, differs, at 120.

The slider goes from a third of that speed to five times it, and each step is the same ratio: about 2% below the middle and 3% above it.  It is speed that is spread over it and not words a minute, because those are no even scale, and not the same one in two languages: some are no faster than the one before, and some are up to a quarter faster.  The library is asked for the rate that comes to a speed (`tvtts_rate_of_speed`), and with `TVTTS_EXT_FINE` every word a minute is a rate of its own; see docs/LIBRARY.md.  At 50% that flag changes nothing.

Pitch is absolute.  There is one scale for every voice, so picking a voice moves the slider to wherever that voice sits.  It is logarithmic, because pitch is heard in ratios and not in steps, and that matters more over a range this wide.  Mapped linearly all of Centigram's ten would sit below 36% and most of them below 20%; logarithmically they use the lower two thirds.  These are the American voices, and the ones in the same places in the other languages have the same pitches:

| voice | pitch | slider | | voice | pitch | slider |
|---|---|---|---|---|---|---|
| Sidney | 50 | 0% | | Julia | 152 | 48% |
| Frank | 72 | 16% | | Wendy | 188 | 58% |
| Deep Douglas | 73 | 16% | | Alex | 203 | 61% |
| Peter | 85 | 23% | | Wanda | 208 | 62% |
| Harry | 88 | 25% | | Rita | 239 | 68% |
| Grandpa Amos | 89 | 25% | | Kit | 250 | 70% |
| Melvin | 117 | 37% | | Timmy | 298 | 78% |
| Eager Eddie | 125 | 40% | | Johnny | 308 | 79% |
| Biff | 129 | 41% | |  | | |

The slider spans 50 to 500, which is the engine's whole range: Stage 2 clamps every node it emits to 50..500 and then stores the value halved in a byte, so 500 is the largest pitch whose half still fits.  Sidney sits exactly on the floor.

Centigram's own ten reach only 62%, Wanda's place, and Johnny, the highest of the rest, is at 79%.  That is deliberate: the engine goes a good deal higher than any voice, and what is over that on the slider is pitch nothing else will give you.

Outside 50..500 the base pitch is not simply ignored, because it is arithmetic on the way in rather than the clamped value: below 50 it still lifts the accented nodes, and the audio keeps changing down to about 28 and up to about 516 before saturating.  None of that is a pitch the engine can hold, so the slider stops at the range it can.

There is one asymmetry.  `PitchCommand` goes inline as `ESC[<n>p`, and that escape takes n 25..200 and doubles it (`preformat.c:297`), so inline pitch reaches 400 and no further however high the slider is set.  A capital spoken by a voice already near the top is therefore raised less than one spoken by Peter.  `tvtts_set_pitch`, which is what the slider uses, has no such limit.

Changing voice takes the pitch straight from `tvtts_voice_pitch` rather than back through the percentage, so a voice picked and left alone has exactly its intended pitch; the percentage is only what the slider reads.  Moving the slider then quantises to its 101 steps, which over a 210-unit range is at worst a unit or two.

This replaces an earlier scheme where fifty percent was the voice's own default for pitch as well.  That kept every voice at its natural pitch with the slider centered, but the slider then read 50% whatever voice was chosen and never moved when one was changed.  The travel either side was badly lopsided, too, since Sidney's bottom half covered ten units of pitch while his top half covered two hundred.

The original's rate is a 26-row table picked by `(wpm - 46) >> 3` (`Engine_SetSpeed`), so 46 is the first row and 253 the last.  Outside that it does not merely clamp:

* below 46 the subtraction is unsigned and wraps, giving an index of about `0x1fffffff` and a wild read.  The original segfaults there and so does this, verified against `CGRM_EN.DLL` at 10, 20, 30, 40 and 45, so `tvtts_set_rate` floors the value.
* above 253 the index runs off the end of the table and the engine reads whatever follows.  The same sentence takes 38,544 bytes at 253 and 391,864 at 254, ten times *longer* for asking it to go faster.

So the driver has had three scales.  Mapped to 400 wpm the top third of it was in that second case.  Held to 253 it reached the 26 rows there are.  And mapped to 400 again, with `TVTTS_EXT_RATE` to make something of it, it had as many speeds as there were rows that differed, which was well under half of its hundred and one places.

Voices are keyed `<language>:<index>` (`en:0` is Peter, `en:8` Wanda), and each `VoiceInfo` carries its language, as NVDA writes one: `en_US`, `de_DE`, `fr_FR`, `es_MX`, `it_IT`, `en_GB` and `zh_CN`.  That is how NVDA knows which is the voice's own, and which others can be spoken.  The prefix is there so that adding a language does not renumber anybody's saved voice.  A voice that somebody has made is `custom:<number>`, and has the language of the voice it is made from.

Automatic language switching is the driver's to do.  With the setting on NVDA puts a `LangChangeCommand` in front of text, naming its language, and leaves it to the driver; tagging the voices is not enough, and was all that this driver did at first.  The voice that has been chosen says what is in its own language, and what is in one that nothing here speaks; anything else is said by the voice in the same place of that language, which is the same speaker, so Sidney is Horst in German and Frank is Frank, Fabrice and Federico.  A voice of your own is the speaker it is made from, with the same things about it different.  (The two women are not in the same order in German, so of those it is the nearer in pitch.)  A region counts if there is a voice for it, `en_GB`, and otherwise the language does, `de_AT` and `es_ES`; whether British is a language of its own to somebody who has chosen an American voice is NVDA's setting, "automatic dialect switching".  The other voice is as far up or down from its own rate and pitch as the chosen one is.  From 2026.1 NVDA can say when a language is not supported; its own test for that wants the same region, so the driver answers it, by the same rule that it speaks by.

A voice of another language is another engine, so it cannot change in the middle of an utterance.  The driver makes pieces of one, each with its voice, pitch and rate (`_opentv.Piece`), which the background thread speaks one after the other, with one end to report and then everything put back.  What is said below of the last word of an utterance is so of each piece.

Versions before the prefix saved a bare index.  A saved value with no colon is read as English, so an existing `3` still selects Deep Douglas and nobody's settings break on upgrade.

Sample rate is a combo box rather than a slider, because the engine has seven and nothing between them:

| | |
|---|---|
| 8 kHz | the original's narrowband set, for telephony |
| 11 kHz | what TruVoice shipped, and the default, which is the sound people know |
| 16, 22, 32, 44.1 and 48 kHz | the sound of 11 kHz with a top added over it, which is brighter (docs/LIBRARY.md, "The wide-band filter") |

Changing rate rebuilds the filters and reopens the audio player, so anything speaking is stopped first.  A saved rate that the library does not have is ignored, and the default kept.

Faster than its own rate a voice is spoken as it is at its own, in less time, which keeps fast speech from slurring and its intonation in shape; docs/LIBRARY.md has the measurements.  At 50% and below nothing is affected by it.

The commands are `IndexCommand`, `BreakCommand`, `PitchCommand`, `RateCommand` and `LangChangeCommand`.  All but the last go inline into the text as engine escapes, built by the `tvtts_*_sequence` helpers so the driver does not have to know the encoding.  Each escape was measured rather than assumed:

| command | escape | |
|---|---|---|
| `IndexCommand` | `ESC [ n i` | |
| `BreakCommand` | `ESC [ n s` | n is hundredths of a second biased by 49, so it caps at 2060 ms |
| `PitchCommand` | `ESC [ n p` | the engine's pitch is exactly 2n, so n is half the value `tvtts_set_pitch` takes |
| `RateCommand` | `ESC [ n r` | words per minute, of the speed it asks for |

`CharacterModeCommand` is accepted and ignored, and is deliberately not in `supportedCommands`.  There is nothing for it to do: the engine already names a letter that is given on its own, so "a" is `&A1` ("ay") and not the article.  An earlier version of this driver mapped it to `ESC[2N` / `ESC[2F`, believing that to be spell mode, but flag 2 is *speak punctuation*: with it on, "Hi, there." gains the spoken words "comma" and "period", and no word is ever spelled.  The "about twice as long" that made it look like spelling was the added "period".

### Speech begins at once

The original begins every utterance with 90 to 250 ms of silence, which is a wait after every key.  `TVTTS_EXT_PROMPT` leaves it out, so the first samples the player gets are the first sound.

That has one consequence for marks.  One at the very beginning used to come after that silence, which was fed to the player, and now there may be nothing before it.  At the beginning of an utterance it is reported at once.  At the beginning of a piece in another language, what came before it may still be playing, so the driver gives the player two samples of silence with the mark on the end of them, and it is reached in its turn.

### Voices that people make

`_opentvVoices.py` keeps them in `opentvVoices.json` in NVDA's configuration folder.  They are not in NVDA's configuration, because that has profiles, and a voice made while some program's profile was in use would be there in that program only.  In that folder they are kept when the add-on is updated, and go along to a portable copy and to the sign-in screen.  What is kept of a voice is its name, the id of its base voice, and the settings that differ from it.

The library has four places in each language for such voices (`tvtts_define_voice`).  The driver uses one of them, and gives it whichever voice is about to speak, so there can be as many voices as you like.  The voice manager asks the library what there is to set and how far, and knows none of the settings itself.  It is not offered on the sign-in screen, where there are no files to be had.  Its two dialogs are laid out after the ones that Mason's DECtalk add-on has for DECtalk's voices.

### Nothing may follow the last word

The engine's letter-to-sound rules read the final word of an utterance differently from one with more text after it.  Put any escape after a lone "a" and it stops being final, so the rules give the article, a schwa (`%@`), instead of the letter's name.  Measured, on a fresh synth each time:

```
a                 -> &A1     the letter, "ay"
ESC[42i  a        -> &A1     a leading escape is harmless
a  ESC[42i        -> %@.     the article, "uh"
a  ESC[2F         -> %@.     any escape will do it
```

It happens with every typed letter.  NVDA appends an index to the end of *every* utterance (`speech/manager.py:318`, "Add an index so we know when we've reached the end of this utterance"), and closes a capital with a `PitchCommand()` after the character (`speech/speech.py:_getSpellingCharAddCapNotification`).  Both land exactly there, which is why lowercase letters were affected too.

Only "a" actually changes its phonemes, since it is the one letter whose name and word differ.  The rest keep their name and merely gain a sentence-final pause ("I" goes from `%I` to `%I.`), so "a" was the whole of what could be heard going wrong.

So `speak` holds back every escape it has built since the last piece of text.  If more text follows, the held escapes are emitted ahead of it and nothing is lost.  If none does, they were trailing: index marks among them are reported at the end of the utterance instead, through the library's `trailingMarks`, and the rest is dropped, having nothing left to apply to.

### Inline prosody outlives its utterance

`ESC[<n>p` and `ESC[<n>r` do not merely change the current utterance: they write the same state `tvtts_set_pitch` and `tvtts_set_rate` do, and it persists into every later utterance on that synth.  A capital's raised pitch would therefore stay raised for good.

It cannot be closed with a trailing escape, for the reason above, and it should not be: `ESC[<n>p` carries half the pitch, so restoring an odd pitch that way lands a unit low and stays there.  Instead the driver hands `_opentv.speak` the pitch and rate to restore, and the setters put both back exactly once the text has been spoken.

An ESC in the text itself would start a command, so `speak` replaces any with a space.

## Testing

`python tests/nvda_binding_test.py` drives both halves with NVDA's modules stubbed: a player that records what it was fed and runs each `onDone`.  It covers the ctypes signatures, the callback ABI, the background thread, the order audio and marks arrive in, cancelling and resuming, and the escapes.

It also makes the driver and calls its `speak`, with stubs of the settings it is made of.  The checks that matter are that no piece of an utterance ever ends with an escape, that a held mark is still reported, that a sequence shaped like NVDA's own capital (raise pitch, letter, close pitch) leaves the letter last and restores through the setters, and that a language is spoken by the voice it should be.

It covers the voices that people make as well: how they are kept, exported and imported, and what a damaged file does.

It runs under a Python of either width and loads the library for it, so both are worth running, and given a package it tests what is in that instead:

    py -V:3.14    tests/nvda_binding_test.py build/bin/opentv-<version>.nvda-addon
    py -V:3.14-32 tests/nvda_binding_test.py build/bin/opentv-<version>.nvda-addon

`tests/nvda_source_test.py` does as much on NVDA's own modules, given its source: the driver on the real `SynthDriver`, and what NVDA makes of a sequence before it hands it over, with the languages filled in.

    python tests/nvda_source_test.py build/bin/opentv-<version>.nvda-addon nvda-release-2025.1

`tests/nvda_manager_test.py` makes the voice manager's dialogs with wx and NVDA's own helpers, and works them without showing them, since showing one would take the focus.  It checks the labels, the order and the values of the controls.  It wants a Python that has wx.

    python tests/nvda_manager_test.py nvda-release-2025.1

None of them covers real audio output, which needs NVDA itself.
