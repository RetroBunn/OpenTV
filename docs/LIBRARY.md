# tvtts: TruVoice as a library

`include/tvtts.h` is a flat C API over the decompiled engine, for screen readers and anything else that wants the synthesizer without SAPI.  It needs no COM, no registry, no window messages, no threads and no audio device, and the only thing it asks of the host is a C runtime.

```
build/bin/tvtts.dll      the library (imports msvcrt.dll and nothing else)
build/bin/libtvtts.a     its import library
build/check/tv.exe         the command line front end, built on the API
build/check/api_test.exe   the tests, linked statically
build/check/api_test_dll.exe   the same tests across the DLL boundary
```

Exports are plain cdecl names, undecorated, so `ctypes` and P/Invoke bind them without a mangled-name dance.

## The contract

The caller drives synthesis on its own thread and plays the samples itself.  That is deliberate: a screen reader already owns its output device, its ducking and its cancellation, and a library that owns a thread and a device fights it for all three.

```c
tvtts_synth *s = tvtts_create(11025);
tvtts_set_voice(s, 0);
tvtts_speak_utf8(s, "Hello world.", on_event, NULL);
tvtts_destroy(s);
```

`tvtts_speak_*` blocks until the utterance finishes.  One callback receives audio and index marks interleaved in stream order:

```c
static int on_event(const tvtts_event *ev, void *user)
{
    if (ev->type == TVTTS_AUDIO)
        queue(ev->samples, ev->count);        /* int16 mono */
    else if (ev->type == TVTTS_MARK)
        bookmark_at(ev->mark, ev->sample_pos);
    return should_stop();                     /* non-zero aborts at once */
}
```

Returning non-zero aborts synthesis and `tvtts_speak_*` returns 1.  Cancelling needs no lock and has no race, since it is just the callback saying no.  The synth is left ready for the next call, and that is tested: an utterance spoken after an abort is byte-identical to the same utterance on a fresh synth.

## Index marks

The engine takes marks inline in the text, so a caller with a sequence of (text, bookmark) pieces writes an escape between them:

```c
char esc[16];
tvtts_mark_sequence(esc, sizeof esc, 42);     /* ESC [ 4 2 i */
```

**Mark 0 is reserved.**  The engine uses it as its own end-of-item marker, and it also tells the node to stop reporting, so the library never passes it on.  Number your marks from 1.

### What sample_pos means

`sample_pos` is where the mark's audio lands in the stream, which is *not* where the event arrives.  A mark fires when stage 3 reaches it, and stage 3 runs ahead of the synthesizer: it has already written the mark's frames into the parameter tracks, but they have not been turned into samples yet.  The queue is twelve frames deep, about 120 ms, at either sample rate.

Reporting the raw output position would put a screen reader's caret 120 ms early on every bookmark, so the library corrects it: the earliest of the 22 track write positions is where the mark's frames sit, and a frame is a hundredth of a second of output.  Checked against a mark placed before the first word of an utterance, the corrected position lands within one frame of where speech actually starts.

That is English.  In the 1995 engines (German, French, Spanish and Italian) it is stage 4 that reaches a mark, and stage 4 keeps step with the synthesizer, so the position is where the stream has got to and nothing need be added.  What they queue is two words rather than English's three, and until French went in all of them were read as three, and their marks were lost.

A mark is then held until the stream reaches it, so when one arrives every sample before `sample_pos` has already been handed over and `sample_pos` is exactly how much audio you have been given.  That is the whole reason it is done here: otherwise every caller would have to keep its own list of pending marks and split an audio buffer it had not received yet.  Buffer the audio, flush it with a completion callback when a mark arrives, and let the host raise the bookmark when playback reaches that point.  That is what `platform/windows/nvda/` does.

## Text

The engine reads cp1252, because that is what SAPI's `WideCharToMultiByte` handed it.  `tvtts_speak_utf8` and `tvtts_speak_utf16` do the same conversion, so a character with no cp1252 byte becomes what Windows made of it: a letter without its accent for *ř* or *ł*, a space or a hyphen for the ones of other widths, and `?` where there is nothing like it.  The 27 places cp1252 differs from Latin-1 (curly quotes, dashes, the euro sign) keep their own bytes.  `tvtts_speak_bytes` takes cp1252 directly.

## Phonemes

The library goes both ways between text and the engine's own phoneme alphabet, which has one character per phoneme, and "1" and "2" for primary and secondary stress:

```c
char p[256];
tvtts_text_to_phonemes(s, "hello", p, sizeof p);   /* p = "&HeLO1." */
tvtts_speak_phonemes(s, "HeLO1", on_event, NULL);  /* says "hello" */
```

`tvtts_text_to_phonemes` is snprintf-shaped: it returns the bytes needed including the terminator, truncates rather than overruns a short buffer, and takes a NULL buffer to measure.  It works by running the text through the engine and discarding the audio, because the trace is a side effect of synthesizing, so it costs what speaking costs and advances the synth the same way.  Settings are untouched, and the utterance after one is byte-identical to the utterance before.

`tvtts_speak_phonemes` brackets the string with `ESC[1I` and `ESC[0I`, which is precisely what `tts_SpeakPhoneme` does in the 5.1 builds of the original.  The bracket notation that the rule interpreter also understands (`[HH AH L OW]`) is a separate path.

The round trip is close but not guaranteed exact.  Speaking the phonemes this returns for "hello" gives byte-identical audio to speaking the word; for "hi" it matches in length and differs by at most 192 of a full-scale 32,768, a small difference in the final fall.  docs/VOICES.md has the measurements and where the escape was found.

## Frames

Underneath the phonemes the synthesizer is driven by frames: 22 bytes of parameter tracks, one frame to a hundredth of a second, which is 110 samples at 11025 Hz and 80 at 8000.  docs/VOICES.md has what each track is and what a value in it is worth.  Three entry points work at this level, all English only.

```c
tvtts_speak_frames(s, frames, n, on_event, NULL);           /* frames in */
tvtts_phonemes_to_frames(s, "HeLO1", on_frame, NULL);       /* frames out */
tvtts_speak_frames_periods(s, frames, periods, n, on_event, NULL);
```

Every utterance starts on `TVTTS_LEAD_FRAMES` frames of silence, twelve of them at the tracks' starting values, before the first frame anybody asked for.  So `tvtts_speak_frames` renders that lead and then every frame it is given: exactly `(TVTTS_LEAD_FRAMES + n) * 110` samples at 11025 Hz.  It used to stop three frames short, because the reader keeps two frames behind the writer and had nothing behind the last ones to let it reach them; the ring is now padded past the end and the reader stopped at the caller's last frame.  And on a synth that had not yet spoken, it used to give the frames voice 0's breath, aspiration and gain whatever voice was set, because only speaking pushed the voice into the engine; frames now push it the same way.

`tvtts_phonemes_to_frames` goes the other way.  It speaks the phonemes as `tvtts_speak_phonemes` does and, in place of the audio, hands the callback every frame the synthesizer reads (`TVTTS_FRAME`) and the start of every phoneme it plays (`TVTTS_PHONEME`), then `TVTTS_END` with the number of frames.  Frames are numbered from 0, the first after the lead; a phoneme's `frame` is its first, and it arrives before that frame does.  The phonemes are the ones stage 3 commits, so after the rules: a phoneme they inserted is there, and a pause, a breath or a held tone is a phoneme of its own, a space.  "HeLO1" comes out as H, e, L and O from frames 0, 7, 15 and 22, the running sum of stage 2's durations, with the stress on the O, and then the pause.  The closing pause can come as several holds, the last of them starting past the final frame, because the synthesizer stops part way into the closing silence rather than at its end.

The frames are taken where `Synth_Frame` reads them, before a voice's adjustments, so spoken back on a synth set the same way they say the same thing again, byte for byte.  That holds for "hello", for a sentence with its pauses, in a voice with jitter of its own and in Frank, and for an utterance long enough that `Tracks_Op` rebases every position by 0x800 part way through.  The tests check all of those (`test_frames_out`).  That is what it is for: take what the engine would say, change its timing or its pitch, and speak it.

Two things a caller changing frames should know.  The voice whose adjustments a frame gets is in the frame, the high nibble of track 21, as stage 3 writes it; the synth's own voice gives only the breath, the aspiration and the gain.  And the voicing amplitude is track 0: a frame with none has no pitch, whatever track 17 says.

`tvtts_speak_frames_periods` gives a frame its pitch exactly.  Track 17 holds the pitch halved, and `Synth_Frame` turns it into a whole number of samples to the period, so what a frame asks for and what it gets can be some way apart: about a third of a semitone near 400 Hz.  `periods[i]` is instead how long each period of frame i lasts, in `TVTTS_PERIOD_UNIT` (256ths of a sample), and 0 leaves the frame to track 17.  A period counts on a voiced frame.

A period can go past the engine's own range of 22 to 221 samples at 11025 Hz, both ways: as long as 16 bits of 256ths reach, 255.99 samples, which is 43 Hz, and as short as 7, which is 1575 Hz and what a shorter one is held to.  The glottal pulse is a set share of the period: `g_tab_5848` gives its speed for v, how many samples each half of it takes, as 102940 over v, and stops at 4, where the next would be past 16 bits; a 0 past its end is a pulse that never opens, and the voicing comes out 24 dB down.  The engine's own pitches never get there.  A period given shorter can, and `Synth_Frame` gives the frame the fastest pulse there is instead, halves of 3.1 samples.  The voicing keeps its level to about 9 samples, D6, and under 8 the source's own scaling by the period, a quarter of its samples, halves it.

`Synth_Frame` makes a pulse as loud and as long as the whole samples of its period ask for, so both go in steps.  At 21 samples, a C5 at 11025 Hz, a voice is suddenly a quarter louder, and at others the end of the pulse, where most of the sound is, moves by a sample or two at once.  Speech goes past such a step once, but a note held with vibrato goes back and forth over it, and clicked every time.  So for a period that is given both are worked out from all of it, to a 256th of a sample (`given_speed` and `given_level`), and a period can move as slowly as it likes without a step.  Over a range of pitches a voice is as loud as it was, to 0.2 dB, though a single note can be a few decibels louder or quieter than it was next to a step.

The generator begins a period on a sample, so a fraction is played as whole periods.  `Synth_Frame` puts the whole samples in the frame's two slots, what is left over is added up, and at the start of each period `Synth_Generate` adds a sample if the leftovers have made one.  50.5 is played as 50, 51, 50, 51, and ten of them last 505 samples, so over any stretch the periods are as long as asked, which is the pitch exactly.

With `TVTTS_EXT_GLIDE` on, the engine also moves the pulse of each period on to where the period begins, between two samples, as it does for a glide (see that flag below).  A period of 50.5 is then as smooth as one of 50, and a period that is a whole number of samples comes out bit for bit as it does without the flag.  With the flag off every pulse begins on a sample, and the port does the adding up (`tv_tap_latch`).  That leaves a pattern of periods a sample apart, which a voice with jitter of its own hides and a steady one at a high pitch does not: there it can be heard as roughness.

A period given keeps the voice's jitter, because the jitter is most of what a voice's creak is (docs/VOICES.md, "Creakiness").  `Synth_Frame` draws it as it does in speech, on track 17's pitch, and the period moves by the same proportion: the period given, times the frame's pitch over the jittered pitch.  A draw of 0, or a voice with no jitter (Peter, Frank), leaves the period exactly as given; Grandpa Amos's, given 50 samples at a pitch of 100, wander either side of 50, as his speech does.  Track 17 says how deep it goes, so a frame given a period should still carry its pitch there.  The draws are the ones speech makes, so the shimmer drawn after them is too.  Singing Voice Studio sings its creaking voices this way, and measured period by period they keep the creak they have when they speak: Grandpa Amos's periodicity is 0.82 speaking and 0.80 sung so, where retuned to even periods it was 0.96.

None of it changes speech.  The engine reports through six hook pointers (`src/engine/tap.c`), NULL in the hook build and acting only for a synth that is tracing or has periods to give; every corpus configuration renders the same bytes as before, with the extensions off and with them on.

## Output rate

There are seven output rates, chosen by an index rather than in hertz, because nothing between them is available:

```c
tvtts_set_sample_rate(s, TVTTS_SR_44K);
```

| index | name | hertz | |
|---|---|---|---|
| 0 | `TVTTS_SR_8K` | 8000 | the original's narrowband set, for telephony |
| 1 | `TVTTS_SR_11K` | 11025 | the default, and what the voices are known to sound like |
| 2 | `TVTTS_SR_16K` | 16000 | this and the rest have the wide-band filter |
| 3 | `TVTTS_SR_22K` | 22050 | |
| 4 | `TVTTS_SR_32K` | 32000 | |
| 5 | `TVTTS_SR_44K` | 44100 | |
| 6 | `TVTTS_SR_48K` | 48000 | |

`tvtts_create` takes the same rates in hertz.  Any other is refused, at creation as well as here.

Changing rate re-initialises the filters and the output stage, so it is refused part way through an utterance; call it between them.  Going out to another rate and back returns byte for byte to where it was.

Voice, pitch, rate and volume survive the change.  They have to be put back deliberately: the re-initialisation restores the engine's own defaults, and the values the library caches to avoid redundant work would otherwise say they were still applied.  Note that the getters report what was asked for rather than what the engine holds, so they cannot themselves detect the two drifting apart.

### The wide-band filter

The engines have resonator tables for 8000 and 11025 samples a second and no others.  Over 11 kHz they go on at 11025, with the sound they have at that rate, and what is over 5.5 kHz is made beside them.  So a voice is the same one at 48 kHz up to about 5.4 kHz, what it says takes exactly as long, and marks come at the same moments.  8000 and 11025 have none of this.

The engine's sound is raised to the rate by `src/port/wide.c`.  Each new sample is a weighted sum of the 192 of the engine's around it, which lets the speech through as it is and leaves out the mirror image of it that samples have when they are only repeated or joined up by lines.

The top is made by a second synthesizer, `src/port/wide_top.c`, which goes at 22050 with the engine's own pulses and noise, sample by sample.  Only what it has over the engine's band is kept.  Friction goes through the engine's filters for it, moved to the new rate, and an s goes on from the level it has under the join.  The voice goes through three formants above its own, so that a vowel has a top as well as a consonant: just over the join a vowel is some 5 dB weaker than just under it, and by 9 kHz some 20 dB weaker.

The voice's own formants are left out of the top on purpose.  The engine changes them where a pulse begins, while the filters are ringing, and each change is a small jump that has as much at 6 kHz as anywhere.  Under the voice it cannot be heard, and in a top by itself it was a click, most of all in Wendy.  The breath of a voice, which Wendy and Harry have most of, is left out as well: its own formants would leave nothing of it up there, and without them it was a hiss behind the vowels.  The noise stops at 8 kHz, which is all that 16000 Hz has room for.

This is how OpenEVV makes its wideband voice, which has an engine at 11025 as well.  The numbers of the curve, the end of the noise and the levels are the ones it settled on by ear, and the three formants are placed so that the seventeen English voices, taken together, come to those levels (`tools/gen_wide.py`, NOTICE).

The filter needs 96 samples after the one it is making, so what the engine hands over reaches the caller 9 ms of speech later, and the end of an utterance waits for nothing.  Thirty seconds of speech take under a second to make at 48000 Hz.

Frames and periods are still the engine's.  A frame given to `tvtts_speak_frames` is a hundredth of a second at any rate, and at 16000 Hz and up a period given to `tvtts_speak_frames_periods` is in 256ths of a sample at 11025 Hz.

## Voices

The library numbers its voices across every language it has, a hundred and nineteen of them, seventeen to a language:

| voices | language | first | last |
| --- | --- | --- | --- |
| 0..16 | `en`, American English | Peter | Wendy |
| 17..33 | `de`, German | Dieter | Wendy |
| 34..50 | `fr`, French | Didier | Nadia |
| 51..67 | `es`, Latin American Spanish | Pedro | Wendy |
| 68..84 | `it`, Italian | Piero | Wendy |
| 85..101 | `en-GB`, British English | Nigel | Gwen |
| 102..118 | `zh`, Mandarin Chinese | Wei | Wen |

`tvtts_voice_count`, `tvtts_voice_name` and `tvtts_voice_language` say what there is.  A name is unique within a language but not across them: there is a Frank in English and another in German, and a Rita in four languages.  Setting a voice of another language switches the synth to that language's engine, so `tvtts_set_voice(s, 0)` on a German synth gives Peter, in English.

In each language the first ten are Centigram's, in the engine's own order, and the eleventh is OpenTV's own: Frank, who is the same voice as Fabrice in French, Francisco in Spanish, Federico in Italian and Bernard in British English.  Six more of OpenTV's own come after him, who like Frank are from MindMaker's TextAssist: Kit, Harry, Johnny, Rita, Timmy and Wendy in American English, of whom Kit, Johnny and Timmy are children.  docs/VOICES.md has their names in the other languages.  British English has the American ten under British names, and each Mandarin voice is the same speaker as the American voice in its place.  The English engine's own table names its ten, indexed 0..9: Peter, Sidney, Eager Eddie, Deep Douglas, Biff, Grandpa Amos, Melvin, Alex, Wanda, Julia.  That is the order the engine registers them in, which is *not* the order the name strings sit in memory (see docs/VOICES.md).  Peter and Grandpa Amos land in the same place under either order, so checking those two alone proves nothing, and did not.

`tvtts_voice_rate` and `tvtts_voice_pitch` give a voice's defaults, which is what to reset to after the user has been moving sliders.  docs/VOICES.md has both the ordering and what a voice actually is.

### Making a voice

A voice can be made out of any of the library's by changing some of its settings.  There are twenty-two of them, and the library says what they are:

```c
int n = tvtts_voice_param_count();
const tvtts_voice_param_info *p = tvtts_voice_param(i);   /* key, name, group, unit, min, max */
```

`key` is what a file should know a setting by: it does not change, and a new setting goes on the end.  `name` and `group` are for a person to read, and `unit` is `"%"`, `"Hz"` or empty.  docs/VOICES.md has what each of them does ("Voices that a caller makes").

`tvtts_get_voice_params` gives what a voice has for each, and `tvtts_define_voice` makes one out of a set of them:

```c
int32_t v[64];
int n = tvtts_get_voice_params(0, v, 64);     /* Peter's */
v[2] = 85;                                    /* "head": a smaller head */
int mine = tvtts_define_voice(0, 0, v, n);    /* slot 0, made from voice 0 */
tvtts_set_voice(s, mine);
tvtts_set_pitch(s, tvtts_voice_pitch(mine));
```

* What comes back is a number for `tvtts_set_voice` and everything else that takes a voice.  It is not counted by `tvtts_voice_count`, and the voice has no name: what to call it is the caller's business.  The result is -1 for a slot or a voice that there is not.
* Each language has `TVTTS_CUSTOM_VOICES` slots, four of them, and a voice is in the language of the one it is made from.  So slot 0 in English and slot 0 in German are two voices.  Defining a slot again replaces what was in it, under the same number.
* Values past the end of the array are the voice's own, and one outside its range is held to it.  With nothing changed the result is the voice it was made from, sample for sample, and `api_test` checks that in every language.
* It has to be made from one of the library's voices, and not from another that was made.
* Definitions belong to the process and not to a synth.  Do not define a slot while any synth is speaking with it.  After one is defined again, call `tvtts_set_voice` on the synths that use it.

## Rules

* A `tvtts_synth` is **not thread safe**.  Give each thread its own; they share nothing, and `tests/thread_test.py` has every voice speak from eight threads at once to see that they do not.  The 1997 engine did share, a dozen of stage 2's variables between all the engines of a process, and they are each engine's here.
* `tvtts_add_lexicon` is **process-global**, because the engine's user lexicon is one static table, and it is not thread safe against anything.  Add entries before you start speaking.
* Settings persist across utterances, as SAPI's did, and so do the inline escapes.  `ESC[<n>p`, `ESC[<n>r` and the `ESC[<n>N` flags write the same state the setters do and stay in effect on that synth until something changes them back.  Use the setters to restore; they take the full pitch where the escape takes half of it, so they can express odd values the escape cannot.
* Pitch is 50..500.  Stage 2 clamps every node it emits to that and stores the value halved in a byte, so 500 is the largest pitch whose half still fits.  Outside it the base value still moves the accented nodes (the audio keeps changing down to about 28 and up to about 516), but nothing there is a pitch the engine can hold.  `tvtts_set_pitch` does not enforce the range, because the corpus checks the original at 40; `tvtts_pitch_sequence` reaches only 400, since the `ESC[<n>p` escape takes n 25..200 and doubles it.  `TVTTS_PITCH_MIN` and `TVTTS_PITCH_MAX` are in the header.
* **Do not put an escape after the last word.**  The engine reads the final word of an utterance by different rules, and an escape after it means it is no longer final: a lone "a" becomes the article rather than the letter's name.  Emit marks before the text they follow, and report any that would trail once the audio has been delivered.
* Rate is 46..400 words per minute with the extensions on, 46..253 without.  The engine picks a 26-row table with `(wpm - 46) >> 3`, unsigned.  Below 46 that wraps to an index of about `0x1fffffff` and reads wildly.  The original crashes there, and so does this, which is why `tvtts_set_rate` floors it.  Above row 25 the original ran off the end of the table (a sentence at 254 wpm came out ten times longer than at 253), and `TVTTS_EXT_RATE` replaces that with rows of its own, up to `TVTTS_RATE_MAX_EXT`.  With the extension off the original's behavior is still there, because the corpus checks it at 260 and 400.  46..76 all select the slowest row.
* `tvtts_set_compat` is for reproducing the original exactly, not for normal use: it turns off the two front-end passes the original exposed through the registry, and sets how many NUL bytes follow the text.  That last one changes the audio, because the feed routine branches on the total length.

## Extensions

Because OpenTV is a decompilation, it can fix things the 1997 engine got wrong.  Anything that changes what the engine does sits behind a flag, all of them on by default:

```c
tvtts_set_extensions(0);              /* the 1997 engine, exactly */
tvtts_set_extensions(TVTTS_EXT_ALL);  /* the default */
```

The byte-exact corpus, 303 configurations in English and 906 in the other four engines, is the only evidence that the decompilation is correct (it is what caught six real decompilation bugs), and it works by comparing against the original binary, which has no extensions.  So `tools/difftest.py` passes `-C` and the corpus keeps proving the engine underneath is right, while callers get the better behavior by default.  Improvements are tested separately, in `tests/api_test.c`.

The flags are process-wide rather than per-synth, like `tvtts_add_lexicon`.

### TVTTS_EXT_RATE

The engine's rate table has 26 rows, 46..253 wpm in steps of eight, indexed by `(wpm - 46) >> 3`.  Above row 25 it indexed off the end and read whatever followed, which made speech *slower* and stranger rather than faster: the same sentence took 38,544 bytes at 253 wpm and 391,864 at 254.

The extension clamps the index into the table and, for the rows past the original's, shortens durations instead.  The final duration is `(max - min) * acc/100 + min` from `g_phone_dur`, so the per-phoneme *minimum* is a floor the rate table can never get under, and by row 25 every duration is already sitting on it, which is why the original's fastest row only ever managed 1.86x.

Going faster therefore means taking some of the minimum too, and how that is taken decides whether fast speech is intelligible.  Scaling the whole duration uniformly reaches about 3.4x and mumbles, because a consonant squeezed below its minimum stops reading as a consonant.  The minimum and the part above it are scaled separately instead: the minimum keeps 70% of its length at the top row while the variable part goes to 40%.  Consonants are almost all minimum and vowels are mostly the part above it, so the time comes out of the steady parts.  That costs top speed (about 2.9x instead of 3.4x) and measures 7% more spectral flux at identical duration, flux being a proxy for how distinct one segment is from the next.

| wpm | extension on | original |
|---|---|---|
| 150 | 1.00x | 1.00x |
| 253 | 1.86x | 1.86x |
| 260 | 2.28x | 0.18x (ten times longer) |
| 330 | 2.86x | 0.52x |
| 400 | 3.39x | 1.80x |

Every row the original had is left alone, so 46..253 wpm is bit for bit what it always was, verified against `CGRM_EN.DLL` itself as well as against the classic build.  The voices still sound the way people know them; only the range that used to be broken behaves differently.

### TVTTS_EXT_FINE

Every word a minute is a rate of its own, and there are more of them: 10 to 600.

With `TVTTS_EXT_RATE` alone a rate is one of 45 rows, eight words a minute apart, in every language.  How much faster a row is than the last depends on the language and on the row.  French was the same from 254 to 278, Spanish hardly moved from 198 to 222, English was all but the same from 254 to 318, and between 253 and 254 English, German and French went up by a quarter and Italian by a sixth.  A length there is two or three frames, and cutting it by a few in a hundred does nothing at all until it takes a whole one off everything at once.  Of the hundred and one places NVDA's slider has, 34 to 50 were different speeds.

The synthesizer reads 22 tracks of parameters, one frame of them for every hundredth of a second.  Reading them faster or slower than that makes everything go by that much faster or slower, and leaves the pitch and the formants where they were.  So the rows stay, and what is between them is how far the tracks move on for each frame made (`src/tv_retime.h`, with the rates in `src/tv_rate.h`).  Pitch, formants and bandwidths are interpolated between the frames on either side, and when frames are passed over their loudness is averaged, so a short burst is still heard.  The last frame of an utterance is cut to what is left of it.

  * from 120 up to a voice's own rate a row's first word a minute is the original's, bit for bit, and so is the voice's own, which is not always the first of its row (120 and 160 are in the middle of theirs);
  * between two of those the time taken goes evenly from the one's to the other's;
  * below 120 it is spoken at the row of 120 and more slowly, because the rows under that give the small words full vowels and pitch peaks of their own, and 10 comes out at about 10 real words a minute;
  * and faster than a voice's own rate it is spoken at its own row, and reading the tracks faster does all of the rest, to 5.6 times the speed of 150 at 600.

Faster than a voice's own rate the rows are not used, because they are not only shorter.  English leaves out pauses from row 19, drops a /t/ or a /d/ between consonants from row 14 and more of them from 19, drops /h/, and brings every length down to its least, so that no sound is longer than another.  The other four have thresholds of their own, at rows 9 and 19 and thereabouts.  That was how a 1990s engine went faster, and it is what slurs; and past the last row, where lengths were cut to two or three frames, what was left of the timing and the pitch came in lumps.  TGSpeechBox found the same thing and has the answer, which its author calls the speed split: its front end never goes past a speed it says well, and the synthesizer plays through what that gives faster.

Measured, with forty sentences for a speech recognizer, slowed back down after being spoken fast so that what it hears is what is left and not how quick it is:

| Peter, words wrong | 1x | 1.5x | 2x | 2.5x | 3x |
|---|---|---|---|---|---|
| before | 33% | 52% | 69% | 73% | 86% |
| now | 33% | 37% | 48% | 59% | 68% |

Each of the rows was tried as the one to stop at, and the voice's own was the best of them by a long way.  It comes to what a time compressor makes of speech at its own rate, and lengthening what moves at the cost of what stands still did not do any better.

And this is the shape of the sentence, against the same one at its own rate, stretched to fit:

| | 2x before | 2x now | 3x before | 3x now |
|---|---|---|---|---|
| pitch, correlation | 0.67 | 0.98 | 0.62 | 0.91 |
| pitch, how far off | 1.3 semitones | 0.3 | 1.4 | 0.5 |
| loudness, correlation | 0.37 | 0.81 | 0.30 | 0.62 |

Both of those were measured when a faster rate was still made with shorter frames.

Each engine has a table of how long it takes at each row, which `tools/rate_curve.py` measures.  The library comes out within half a percent of what the table says at every rate in English and German, and within about 5% in the other three, where 10 words a minute is the furthest off.

`ESC[<n>r` takes all of it.  In the original a number over 255 in an escape loses the whole escape, and one up to that is held to 253; so a `RateCommand` from NVDA did nothing to a voice already above it.

A slider should move in speed and not in words a minute.  They are each engine's own idea of them and not an even scale in any.  `tvtts_rate_of_speed(voice, 1500)` is the rate at which a voice is one and a half times as fast as at its own, and `tvtts_speed_of_rate` is the other way about.  The NVDA driver and the SAPI voices use them: a third of the voice's own speed at one end and five times it at the other, and each step the same ratio.

| NVDA, 0% to 100% | before | now |
|---|---|---|
| English | 0.58x to 3.3x, 34 speeds, steps to 27% | 0.33x to 5x, 101 speeds, steps to 5.6% |
| German | 0.41x to 3.5x, 38, to 26% | 0.33x to 5x, 101, to 3.9% |
| French | 0.55x to 3.3x, 36, to 25% | 0.34x to 5x, 98, to 6.0% |
| Spanish | 0.26x to 3.5x, 41, to 18% | 0.34x to 5x, 101, to 4.3% |
| Italian | 0.46x to 3.3x, about 45, to 17% | 0.33x to 5x, 101, to 4.1% |

It needs `TVTTS_EXT_RATE` on as well.

### TVTTS_EXT_CLARITY

The formants of the cascade change where a period of the voice begins, in the original, and that is about once a frame: a hundredth of a second, at a pitch of 100.  Make a frame a third as long and two in three of them never reach a low voice at all, and those are what a consonant is made of.  So when a frame is shorter than three quarters of its length the formants change with the frame.  Over five voices it is worth two or three words in a hundred at 2.5x and 3x, most of it in the lowest.

Widening the bandwidths, which is what this did before, made no difference on top of that and is not done.  It is still what happens, in English, past 253 without `TVTTS_EXT_FINE`.

#### Without TVTTS_EXT_FINE

Fast speech slurs for a physical reason: a formant resonator with a narrow bandwidth has a long impulse response.  Shorten the phonemes enough and the resonator is still ringing from the last one when the next arrives, and the two smear together.

The fix is to widen the bandwidths as the rate climbs, so each resonator settles inside its own phoneme.  That maps onto this engine directly: the byte offset into tables 6 and 7 *is* the bandwidth in hertz, so widening is a plain scale of the offset, applied to F1, the nasal branch and F2/F3/F4 in `Synth_Frame`.

The idea and its constants come from Tamas Geczy's TGSpeechBox, which does the same to its cascade bandwidths above a speed threshold (see NOTICE).  His ramp starts at 2.5x the base rate and reaches a 1.3x widening at 4.5x.  This engine tops out near 3.4x, so taking 4.5 literally would deliver only 44% of the effect at the fastest rate there is; the ramp is stretched to finish at the last rate row instead, with the same curve and endpoints fitted to the range this engine has.

There is a second half to it, aimed at intonation rather than clarity.  `Stage2_Contour` lays its pitch contour across the phrase's *phoneme count* (`pitch -= (pos * v) / total`), so the shape is rate-invariant by construction and completes whatever the speed.  That is the opposite of TGSpeechBox, whose declination is hertz per second and gets multiplied by speed so that it finishes in time.  So nothing is missing here; the problem is the opposite one.  The same excursions are traversed three times faster, and a pitch movement crammed into a third of the time does not read as the same intonation.  People flatten their pitch when speaking quickly rather than moving it faster, so the range is narrowed as the rate climbs, with the lost half given back as a lift so that the voice keeps its center instead of sinking.  Measured over two sentences at 400 wpm, the 10-90 percentile spread of F0 goes from 50.9 Hz to 32.9 Hz while the median stays within 1.5 Hz.

The bandwidth half starts at about 310 wpm and the pitch half at the first added row, so everything the original could reach is untouched, and it changes timbre and intonation only: the duration of an utterance at a given rate is identical with it on or off, to the sample.  `TV_BW_ROW_START` and `TV_BW_MAX_Q8` in `src/engine.h` are where to tune it.

### TVTTS_EXT_PITCH

This matters in Spanish and French, and a little in Italian and German.  Stage 2 clamps every contour node before storing it.  The 1995 Spanish engine clamps to 0x32..0xc8 where the 1997 one clamps to 0x32..0x1f4, but both DLLs ship the same ten-voice table, in which Carlos is 203 and Josefa 208.  Those two sit above their own engine's ceiling, so their whole contour pins to it and they speak in a monotone.  The flag moves that one constant to the value the other generation of the same engine uses.  Below the old ceiling nothing changes at all.  Italian already clamps a node to the same 500, but the line its contour falls along to 400, and the flag moves that one up with it; German is as Italian; and French's line stops at 240, and goes to 500 with it.

### TVTTS_EXT_CONTOUR

The Spanish, German and French engines build their contour by adding fixed numbers of hertz to the base pitch, so the excursion is an interval only at the pitch the voice was tuned at; raise the pitch and the voice goes flat while keeping its speed and timbre.  The 1997 engine takes its excursion as a fraction of the pitch instead, which is why English keeps its intonation wherever it is put.

The flag scales the excursion by the pitch against a fixed reference of 85, the pitch at which the two engines' contours already agree (measured, not chosen), so the interval is restored across the range and the center tracks what English does.  One reference serves every voice, because neither engine's contour depends on who is speaking; at 85 itself the scale is one and every voice is byte-identical either way.  Italian's contour is in semitones and has no need of it.  Above about pitch 300 the widened contour starts to reach the 0x1f4 ceiling and have its peaks taken off, which is the same limit English runs into.  See docs/SPANISH.md for the measurements.

### TVTTS_EXT_FLOOR

In Spanish, Italian, German and French, the 1995 engine calls a pitch track under 60 an error and substitutes 65, a low C at 65.41 Hz, which is audibly where the bottom of the range stops.  The 1997 engine has no such check, and nothing needs it: Stage 2 has already clamped the track to 50, which is the floor English works down to.

It matters most for whichever voice sits lowest.  Jorge and Sidney both have a pitch of 50, and without this only Sidney can get there.  Above the substitution the flag changes nothing at all.  See docs/SPANISH.md.

### TVTTS_EXT_EXCLAIM

The 1997 English engine has a contour for a sentence that ends in an exclamation mark: it begins at up to three times the voice's pitch, comes down to it half way to the last stressed vowel, climbs to more than twice it there, and falls.  The engines of 1995 (Spanish, French, Italian and German) do not, and this flag is for them.  Spanish and French make a full stop of the mark in their letter-to-sound rules, so that the two sentences are the same bytes, in the DLLs as here.  Italian takes another tone on the last stressed syllable and German a stronger stress, some 25 hertz.

The flag takes English's line for an exclamation over English's line for a statement, and multiplies the engine's own pitch by it, phoneme by phoneme.  What each language's melody is stays, and what it hangs on moves.  Where the sentence ends and its last stress is are looked for in the engine's window, behind it, and in the text waiting to come in, since Spanish sees twenty phonemes and no further than a comma, and Italian and French split a long sentence.  A statement and a question are the same bytes with it on or off.  Nothing is longer or shorter.  See `src/tv_exclaim.h`.

### TVTTS_EXT_LIMIT

The Spanish, French, Italian and German engines each end by shifting a sample left by three into sixteen bits, and one that is too loud comes out with its sign turned over, which is a pop.  It is rare in a voice as it was set and common in one that has been moved up, where a harmonic comes to a formant.  The flag turns the level down from the sample that is over, by as much as that one needs, and lets it back over a fifth of a second.  Nothing that fitted is changed.  See `src/tv_limit.h`.  In Spanish the flag also keeps the filters inside 32 bits.  Josefa's could leave them, and from there to the end of the sentence she was a roar at the top of the range; it happened in 2 of 96 texts at one setting or another.

### TVTTS_EXT_LONG

In every language, a text goes into a ring of 4096 characters, ten or twenty lines at a time, and what there is no room for is lost: the end of a line of more than some 4,080 characters, all of one of more than 32,767, and lines in the middle of a text whose paragraphs are long.  240 sentences in paragraphs of a thousand characters came to 41% of themselves in English and a third in Spanish.  Numbers are words by the time they reach a second ring, and what there is no room for there is lost as well: of 120 numbers of six figures Spanish said 69.  And what ends a text is nine characters of commands; the engines of 1995 look for the rest of one that was cut for ever.  Centigram's DLLs do it too: the English and the Spanish, on the same texts, lose what these lose, sample for sample.

With the flag a text that may not fit goes in as there is room, done to as it would have been, and is divided only after a space and never in a command, so that the engine cannot tell (`src/tv_feed.h`); and words go on to the second ring as there is room for them (`src/tv_room.h`).  A text that fits goes in as it always did and is the same, sample for sample.

A long text found something in Spanish, which is what TVTTS_EXT_NOISE is for, below.  Without that flag the same is done to a long text, and to any that is a second out, since the rest of it would not be said.  And Mandarin, which puts a text together before it says it, says a long one a few sentences at a time.

What was left of a text that was stopped is forgotten, whatever the flag.  It was the beginning of the next: the engine would say the words of the old one that it had read.

### TVTTS_EXT_NOISE

In Spanish only, a K after a pause, as in *, que* or at the start of a sentence, is given two frames of noise where the closure before it allowed for three, and the track that the noise of every sound is on is a frame behind the others from there to the end of the utterance, and another for each; or eight, where there is no closure, as before the r of *cristal*.  The DLL does it.  The s and f and j of a sentence came a tenth of a second early after ten of them, and a second after a hundred; what ends an utterance is reckoned by the track that is furthest behind, so that the silence after a paragraph went, and then the end of its last word; and at some two hundred there is no room in the tracks for what is next and no more is said.  The marks, which go by the same track, were early as well.

With the flag the sound after the K has that much more noise, at its end, and everything after it is where its voice is.  The K is as it was, with the tail that goes into the next sound.

### TVTTS_EXT_WORDS

For English, French, Spanish, German and Italian, and for one thing in every language.  The English engine has a dictionary of six thousand words, of 1997, and reads the rest by letter rules.  The rules are good, but they start *closet* with "close", put a T in the middle of *headaches*, say *dev* as "deaf", and read *USB* and *DNA* as words.

With the flag the engine looks in a list of its own first, `lang/eng/data/en_words.txt`, which has some 1,300 entries: everyday words, computer words, initials, names, and British spellings such as *organise* and *paediatric*, which are said as the American ones are.  An ending comes off before the word is looked up, so *closet* does for *closets*.  Fourteen of the words are the ones that Lernout & Hauspie added to the dictionary after they bought the engine.

It also stops four abbreviations from being read where they are words.  "Log in." was "log inches", and "I ate a fig." was "I ate a figure"; *in.* and *gal* now need a number in front of them, and *fig.* and *prop.* are words after an article.

A word given with `tvtts_add_lexicon` comes before the list.  Mandarin asks the English engine how a word in Latin letters is pronounced, and so has it too.

In French it does seven things:

* A verb in *-ent* has a silent ending wherever it stands.  The engine knew that after *ils*, and gave *les gens peuvent* the ending of *vent*.
* Words in *-ente* have their T, so *la vente* is no longer "la van".
* Some 1,300 words and forms of verbs come from a list, `lang/fra/data/fr_words.txt`: *fatigué*, *secret*, *quelque*, *peut*, *vient*, *devrait*, *comprenez*, and computer words such as *login* and *Bluetooth*.
* *Tous* has its S in *ils sont tous là* and not in *tous les jours*, and *tel* is a word unless a number or a colon follows, where it is still *téléphone*.
* The ligature in *cœur* and *œuvre* is read as o and e.  It was passed over.
* The euro sign is read, as French says it: 12,50 € is "douze euros cinquante", 0,50 € "cinquante centimes", 5 M€ "cinq millions d'euros" and 25 €/mois "vingt-cinq euros par mois".  *n° 5* is "numéro cinq", and *M. Dupont* and *M. et Mme Dupont* begin with "monsieur".
* A no-break space is a space, as in the other languages below.  French is typed with one before a question mark and inside *12 500*.

docs/FRENCH.md has the rest.

Spanish has good letter rules, so its list has another spelling for each word in place of phonemes: `lang/spa/data/es_words.txt` says *google gúguel* and *texas tejas*.  Numbers and signs are written out before the engine sees them:

* *1,000* and *12,500* are thousands, as *1.000* and *12.500* are.  The engine read the comma of the first as a decimal one and said "uno".  *3.14* is a number, where it was fourteen minutes past three.
* *$5.25* is "cinco pesos con veinticinco centavos", where it was a time of day, and euros, dollars, pounds and yen are said the same way.  The euro sign was left out.
* *3/12/2026*, *28-12-2026* and *2026-12-28* are dates.  The first was a fraction.
* A number agrees with what it counts: *un archivo*, *veintiún años*, *doscientas páginas*.  It does not after a word that it names, as in *página 1* and *nivel 1*.
* Units and degrees are said, *pág. 5* is "página cinco", *1er* and *2do* are ordinals, the letter Y by itself is "i griega" and not the word for *and*, and V and W have their Latin American names.  A capital V alone was "cero", in *Ctrl+V* and *Carlos V* alike.
* Short words in capitals are words.  *LA CASA DE MI TÍO* had four letters in it.

docs/SPANISH.md has the rest.

German takes a long word to pieces and has rules for the pieces, which it cuts wrong at times.  With the flag:

* Some 2,000 words come from a list, `lang/deu/data/de_words.txt`, with the endings that they can have and as parts of longer words: *zum*, *sofort*, *überall*, *irgendwo*, *Chance*, *Team*, *Idee*, *Restaurant*, and computer words such as *E-Mail* and *Download*.
* The rules cut and stress better: *Datei* and *passieren* are stressed at the end, *holt* and *sucht* keep their long vowel, *ab-* is a prefix with a stress, and a D or a G before an ending is hard only where it should be.
* *Seite 1* is "eins", *1 Datei* "eine Datei" and *1 Ordner* "ein Ordner", where all three were "ein".
* *24.12.2026* and *2026-12-24* are dates, *3. Oktober* is an ordinal at the beginning of a line too, and ordinals have the ending that goes with the words around them.
* The figures after a comma are said one by one, a point between figures or in an address is said, *20-30* is "zwanzig bis dreißig" and *5 x 3* "fünf mal drei".
* The euro sign, degrees and units are read, and *5,50 €* is "fünf Euro fünfzig".
* *Ludwig XIV.* is "der Vierzehnte" and *Kapitel IV* "vier".
* Short words in capitals are words.  *DER MANN IST DA* had three of them spelled.

Counted by how often each is said, 98.5% of German words now have the sounds and the stress that a dictionary gives them, and 93.5% did.  docs/GERMAN.md has the rest.

Italian writes neither where the stress of a word is nor, on most words, anything that says so.  With the flag:

* A verb with a pronoun on it keeps its own stress: *mettersi*, *andarsene*, *prendetelo*.  The engine worked that out and then did not use the answer.
* An I or a U that is not a vowel of its own does not have the stress: *chiudi*, *squalo*, *audio*.
* Some 500 endings and single words have the stress where a dictionary has it: *tartufo*, *cinesi*, *uccide*, *triciclo*.
* Some 600 words come from a list, `lang/ita/data/it_words.txt`: *weekend*, *team*, *mouse*, *password*, *Facebook*, English names, and a few Italian ones.
* *sa* is a word and no longer "S A", and *TV* and *PC* are not Treviso and Piacenza.
* *1 pagina* is "una pagina" and *1 file* "un file".  The figures after a comma, dates, times, sums, units, degrees, Roman numerals, *www*, the sign in an e-mail address and the points in one are read.
* Short words in capitals are words: *COME SI FA*.

Counted by how often each is said, 98.9% of Italian words now have the sounds and the stress that a dictionary gives them, and 96.4% did.  Part of that is `TVTTS_EXT_VOWELS`.  docs/ITALIAN.md has the rest.

British English has a second list, `lang/eng/data/gb_words.txt`, with some 3,900 words that it says its own way.  That one belongs to the accent and is there whatever the flag.  So is the way it reads numbers: 105 is "one hundred and five" and 2,450 "two thousand four hundred and fifty", where American English says "one oh five" and leaves the "and" out.  Pounds are read as money, so £105.50 is "one hundred and five pounds and fifty pence" and £5m "five million pounds".

In every language a no-break space is a space.  Web pages and word processors put one wherever a line should not end, and none of the engines knew it.  They ran what was on either side of it together.  In English "Hello world" with one in it was a single word, "10 am" had the word *am* in it, and "12 500" was "one two five zero zero".  It is now a plain space to all of them, and *12 500* is one number.  The English engine would say "twelve five hundred" for that, so there the space becomes a comma where it keeps thousands apart, and stays a space in a telephone number.  See `src/port/spaces.c`.

After a change to any of the lists, run `python tools/gen_words.py` and build.

### TVTTS_EXT_MELODY

For French.  The engine of 1995 gives French a line that falls across the sentence with a little more on each accented word, which is how English goes.  French puts a few words together, such as *la maison* or *il a mangé*, and goes up on the last syllable of the group, which is also longer.  At a comma it is at its highest, where the engine comes down as if the sentence were over.  After a full stop the engine makes for 100 hertz, whoever is speaking, so a low voice turned up as it died away.  And it sings every question alike.

With the flag on, a phrase is looked at whole before any of it is said:

  * the words are put into groups, and each group has a tune that a French reader gave to one like it, taken from a table of 2,561;
  * the pitch is drawn as a curve, so that a vowel goes up or down as it is said, where the engine keeps each sound on one note;
  * a comma goes up more often than not, and a statement comes down within its last syllable and stays down;
  * the voice sinks a little at the end of a sentence, as well as falling;
  * a question such as *Vous venez demain ?* is low just before its last syllable and rises on that one;
  * a question such as *Où habitez-vous ?* is high on the word that asks it and comes down;
  * the last syllable of a group is longer and the others are a little shorter, so a text takes as long as it did, to within a hundredth.

The numbers are fractions of the voice's pitch, so the melody has the same shape in every voice, and `inton` in a voice's definition still scales it.  The same text always gets the same tune.  A sentence that is exclaimed keeps what `TVTTS_EXT_EXCLAIM` gives it, sample for sample.  In a monotone or a whisper only the lengths change.  See `lang/fra/engine/melody.c` and `tune.c`, and docs/FRENCH.md for where the tunes come from.  They are measurements of the SIWIS French Speech Synthesis Database, which is under CC BY 4.0, and NOTICE has the credit that a copy of the library has to carry.

### TVTTS_EXT_RHYTHM

For French, Spanish, German and Italian.  The engine times French by the accent of each word, as English is timed, and gives most sounds of a kind much the same length.  With the flag on:

  * every sound has the length that a French reader gives it, by what it is, by the two sounds on either side of it, and by where it is in its word, its group of words and its phrase.  A consonant is as changeable as a vowel, and a last vowel is up to three times as long as a short one in the middle;
  * a long phrase with no comma has a short stop before its verb, or before a word such as *et* or *que*, if seven syllables have gone by and four or more are to come: *le gouvernement de la province | a annoncé une nouvelle réforme*;
  * a silent *e* inside a word is silent, so *samedi* and *maintenant* have two syllables, and *est-ce que* has two.  *Vendredi* and *petit* keep theirs.

A voice also speaks as fast as French people do.  The engine was slow in French, at 3.8 syllables a second at a voice's own rate where people say between five and a half and six, and now it says 5.65.  Every other rate is faster by the same 1.55 times, and `tvtts_voice_rate`, `tvtts_rate_of_speed` and the number a caller sets are what they were.  Pauses are shorter to match.  A stop is 120 ms at a voice's own speed, and shorter as speech gets faster.  The flag does not need `TVTTS_EXT_MELODY`, and an exclamation is timed by it too.

The numbers are in `lang/fra/data/fr_lengths.txt`.  They are measurements of the SIWIS French Speech Synthesis Database, which is under CC BY 4.0, and NOTICE has the credit that a copy of the library has to carry.  See `lang/fra/engine/rhythm.c`, and docs/FRENCH.md for how they were made.

The Spanish engine works out how long a vowel is and then throws the answer away for one of a dozen fixed lengths.  With the flag on every sound has the length that people give it as they read, by what it is, by the two sounds on either side of it, by the stress of its word, and by where it is in the word and the phrase.  A voice speaks at 6.1 syllables a second where it had 4.8, which makes every rate about a quarter faster; a comma is as long as it was.  No pitch is changed.  The numbers are in `lang/spa/data/es_lengths.txt`, measured on 46 Latin American readers in Multilingual LibriSpeech, which is under CC BY 4.0 as well, and NOTICE has that credit too.  See `lang/spa/engine/rhythm.c`, and docs/SPANISH.md for how they were made.

German is timed the same way, and its speed is what it was: the engine says 5.0 syllables a second, and 90 people reading aloud say 4.9.  What was wrong is how that time is shared out.  A long vowel without the stress was nearly as long as one with it, an L, a K or the *e* of an ending was much too long, and an S or a *sch* was too short.  No pitch is changed.  The numbers are in `lang/deu/data/de_lengths.txt`, from Multilingual LibriSpeech too.  See `lang/deu/engine/rhythm.c` and docs/GERMAN.md.

Italian is timed the same way too, at the speed it had: the engine says 5.1 syllables a second, and 50 people reading aloud say 5.3.  A vowel without the stress was twice as long as people make it, a double consonant half as long again, and an S or an F too short.  The eight voices from Giorgio to Licia also have no percentages for the lengths of their consonants, where Piero and Sergio do, and said them as short as the engine allows; with the flag they are timed like Piero.  Sergio keeps the longer consonants that the engine gives that voice.  No pitch is changed.  The numbers are in `lang/ita/data/it_lengths.txt`, from Multilingual LibriSpeech.  See `lang/ita/engine/rhythm.c` and docs/ITALIAN.md.

### TVTTS_EXT_CONSONANTS

For French and Spanish.  In French an S or a T is noise, and most of it is over 4,000 Hz.  The French tables have nothing up there, as if the engine were for the telephone, so an S is some twenty decibels under the vowel beside it and sounds soft and far away.  In the other languages it is level with the vowel or up to eight under.  The noise itself is the same in every engine, made by the same code.  With the flag on:

  * S, F, CH, T, K, P, Z, V, J, B, D and G each have about the loudness that they have in the other languages, and it is spread over the same frequencies;
  * a P before a vowel or an L is let go with a burst, as a T and a K are.  It had none;
  * an R is not rolled.  The engine has the voice of one before a vowel, as in *Marie*, go down by some 10 dB and up again 25 times a second.  Now it is steady, and a little louder where it is voiced.

In French the vowels, the other consonants and the pitch are as they were.  A P's burst adds 30 ms to it when `TVTTS_EXT_RHYTHM` is off, and with that on it comes out of the P.  See `lang/fra/engine/noise.c`, and docs/FRENCH.md for the numbers.

In Spanish it is about B, D, G and N, which go by the sound beside them.  The engine knew that inside a word and took the beginning of every word for a pause.  With the flag on *la boca* has the soft B of *cabo*, *en casa* the N of *encanto*, and *caldo* a hard D.  No vowel changes, in length or in pitch.  See `lang/spa/engine/stage2.c`.

### TVTTS_EXT_VOWELS

For French.  Some of the engine's vowels are not where French speakers have them.  *Deux* is nearly as open as *neuf*, *tu* leans towards English "too", *si* is an English vowel, and *dans* is too far forward.  The flag gives thirteen vowels, and the sounds that begin *hier* and *huit*, formants from between the published measurements.  The consonants, the lengths and the pitch are as they were, and so is how loud each vowel is, to within about a decibel.  The numbers are for a man's voice, and each voice scales them as it scaled the engine's.  See `fr_vowel_formant` in `lang/fra/engine/vowel.c`, and docs/FRENCH.md for the numbers.

In German it is one vowel, the long *ö* of *schön*.  The engine has its second formant at 1,300 Hz, and forty men who read aloud have it at 1,500.  Their other vowels are where the engine has them.  See docs/GERMAN.md.

In Italian an E and an O that have the stress can each be open or closed, and the spelling does not say which.  The engine has a small dictionary and about twenty endings for it, and made the rest closed.  With the flag some 1,000 endings and words decide: *oggi*, *dopo*, *lettera* and *esercito* are open.  The sounds themselves are the engine's own.  See docs/ITALIAN.md.

### TVTTS_EXT_SPEAKERS

For French, German, Italian and Spanish.  French was tuned apart.  The flag gives its ten voices every setting of the American voice of the same number, so that Didier is Peter, Madeleine is Wanda and François is Alex.  That covers the formants, the pulse, the pitch and the speed, and also the tilt and the fifth formant, which the engine of 1995 has numbers for and does not read.  Fabrice has every setting of Frank's in the same way.

The other three have the American voices under other names already, with the same pitches and speeds and all but three or four of the same numbers.  The pulse of Heinz, Rogelio and Enzo is open for 10 where Melvin's is 8, Marga, Josefa and Grazia have a breath of 21 where Wanda's is 15, and the third formant is raised less in Petra, Isabel and Licia than in Julia, and in Marga than in Wanda.  The flag gives them the American numbers there.  It also has the engine use the tilt and the fifth formant, which are in all of these DLLs and which none of these engines reads, and that is most of what can be heard: Willi, Ricardo and Giorgio are as dark as Eager Eddie.  Frank, Francisco and Federico have every setting of the American Frank's.  German has its last two voices the other way round, so Petra is Julia and Marga is Wanda.

`tvtts_voice_pitch`, `tvtts_voice_rate` and `tvtts_get_voice_params` answer with the American numbers when it is on.  A synth keeps the pitch and the rate that it was set to, so set them again after changing the flag.  See docs/FRENCH.md for the table.

### TVTTS_EXT_GLIDE

Every engine, English and the four of 1995, writes its pitch as track 17: a byte for each hundredth of a second, doubled, so in steps of 2 Hz.  Each frame divides it into the sample rate for two periods of whole samples, which at 11025 Hz is 0.9 Hz of a 100 Hz voice and 3.6 Hz of a 200 Hz one.  A pitch that falls slowly fell in stairs, held for several frames and then dropped, and one that moves quickly moved a step a frame.

With the flag the pitch a frame asks for goes through two one-pole smoothings of 12 ms one after the other, stepped every 5 ms, once for each of the frame's two periods; and each period is given in 256ths of a sample, the fraction left over adding a sample to a period whenever the leftovers make one.  A step of the track is a slide that is over in about 40 ms and a staircase a slope; a pitch held comes to that pitch exactly.  After a frame without a voice the voice starts at its own pitch, as it did.  The jitter a voice has is put on as before, and the five values the engines move up by one are not, since that is a rounding of their own.

Speech that is played faster than the voice's own rate has shorter slides, by as much as it is faster.  With 40 ms at every rate the melody went flat: at 600 words a minute Peter kept 56% of the distance his pitch travels in a stretch of voice, and "I am home." ended at 101 Hz and not at 74.  Now he keeps 96%, and it ends at 77.

A period that is not a whole number of samples begins between two samples, and the generator can only begin one on a sample.  With nothing more done the periods take turns at two lengths, and each pulse is as much as half a sample from its place.  For a period of 37 samples that is over a hundredth of it, and voices were hoarse for it, the high ones most.

So the pulse of each period is moved on by the part of a sample that its period begins at.  It is the engine's own pulse.  `tv_gl_ahead` works its samples out seven ahead of the generator, by the generator's own sums, and each sample of the voice's source is a weighted sum of the sixteen around it, which is how a sound is delayed by less than a sample.  The weights are a windowed sinc, with a row for each 256th of a sample, and `tools/gen_glide.py` makes them into `src/tv_glide_tab.h`.  The row for no delay is a 1 among noughts, so a pulse that begins on a sample is the engine's to the last bit, and a voice keeps the sound it has.

On a vowel held at 131.75 samples to the period, what does not repeat from one period to the next is 41 dB under what does, between 1 and 3 kHz.  At a whole period it is 43 dB, and with the periods taking turns it was 12.  In speech, over thirty voices in six languages, one period is as like the next as it is without the flag, to within 0.7 dB in each of five bands up to 5.2 kHz.  With the periods taking turns it was 2 to 4 dB less like it.  The level of each of 102 voices in each of those bands is within 0.7 dB of what it was.  The weights are true to 4.4 kHz.  Above that a pulse that is moved is a little quieter, by 0.6 dB from 4.4 to 4.8 kHz and 2.7 dB from 4.8 to 5.2, where a voice has little.  With the flag, speech takes a quarter to a third longer to work out than it did.

Mandarin gives its own periods in fractions of a sample for its tones, and `tvtts_speak_frames_periods` takes them from its caller.  With the flag their pulses begin between samples in the same way.  Without it they take turns, as they did.

Only frames already built go into it.  A line drawn through the staircase would need the frames ahead, and those are not settled while stage 3 can still go back over them, which it does for up to twelve; waiting for them changes how stage 3 and the synthesizer take turns, and so what is said.  So nothing waits, the length of everything is as it was, and frames traced with `tvtts_phonemes_to_frames` and spoken with `tvtts_speak_frames` glide exactly as the text did.  `tvtts_speak_frames_periods` gives its own periods, which are not smoothed.  It needs `TVTTS_EXT_FINE`, and is in `src/tv_glide.h`.

### TVTTS_EXT_PROMPT

An utterance begins with its first sound.  In the originals it begins with silence: every engine starts with its synthesizer at rest for `TVTTS_LEAD_FRAMES` frames, which is 120 ms at a voice's own rate, and a word that starts with a P or a T has the silence of that sound on top.  Over the voices and the languages it comes to between 90 and 250 ms, and less at speed.  A text that begins with a comma, dots or a new line has the pause of those before it as well: a new line is half a second in the engines of 1995, and dots are over a second in all but Mandarin.  The engine has its first samples ready in about a third of a millisecond, so nearly all the time between asking for a word and hearing it was this.

With the flag on, the text entry points leave that silence out.  Only samples that are 0 are dropped, so nothing of the first sound is lost, and what is left is the same, to the sample, at every output rate.  A mark in the silence is at 0, and the ones after it are earlier by as much as was dropped.  Two utterances spoken one after the other are closer together by the same amount, which leaves the pause that the first one ends with.

A text that begins with a pause of its own (`tvtts_break_sequence`) is left as it is, because its writer asked for one.  `tvtts_speak_phonemes` and `tvtts_speak_frames` keep the lead, since their callers count frames from it.  At volume 0 nothing is dropped, and an utterance takes as long as it would aloud.  A text with nothing in it to say gives no samples at all, only its marks and `TVTTS_END`.

### TVTTS_EXT_VOICE

This one is for German.  `CGRM_DE.DLL` has ten voices and offers nine: Marga is complete in it, but is left out of the list SAPI is shown, and `Engine_SetVoice` ignores the number.  Only `ESC[9V` in the text reaches the voice.  The flag lets it be chosen; without it, choosing Marga changes nothing but the pitch.  See docs/GERMAN.md.

### TVTTS_EXT_CAMEL

A word written in camel case is read as the words it is made of: `CamelCase` says `Camel Case`, `helloWorld` says `hello World`, `HTMLParser` says `HTML Parser`.

The engine has no notion of it.  A capital inside a word reaches the letter-to-sound rules and changes nothing.  Measured, `CamelCase` renders byte for byte what `camelcase` renders, so without this the two words run together as one.

This arrived as a difference between front ends: NVDA splits such words above its drivers, so the add-on has always sounded right, while TVPad said them joined.  The fix belongs in the library rather than in one window, so `tv`, TVPad and the SAPI voice all now agree, and the add-on is unaffected because NVDA has already split the text by the time it arrives.

The rule is the conventional one, over ASCII letters and digits:

| | |
| --- | --- |
| a capital after a lowercase letter or a digit | `camelCase`, `Camel2Case` |
| a capital after a capital, followed by a lowercase letter | `HTMLParser` -> `HTML Parser` |
| anything else | left alone: `HTML`, `CAMELCASE`, `camelcase` |

That second row is what keeps an initialism whole: without it `HTMLParser` comes out `H T M L Parser`.

Phoneme text is left alone, because a capital names a different phoneme there and splitting `HeLO` would make `He LO`.  It is keyed off a single byte: nothing inside `ESC [ ... <letter>` is touched, and `ESC[1I` and `ESC[0I` are watched going past, because between them the text is phonemes rather than words.  `tvtts_speak_phonemes` does not pass this way at all.

Accented capitals are not split; the rule is ASCII only.

## How this is tested

`tv.exe` is built on the API rather than beside it, so `tools/difftest.py`, which drives it over 303 configurations in English, and 205 to 235 in each of the others, and demands byte-identical PCM against the original engine, exercises the library instead of stepping around it.  The library layer is on the path the whole corpus already covers.

`tests/api_test.c` covers what the corpus cannot reach: a synth used more than once, a synth interrupted part way and reused, marks and their positions, the text conversions, the voice table, and the error paths.  It is built twice, once statically and once against the DLL, so the exports and the calling convention are exercised rather than assumed.

## Consumers

`platform/windows/nvda/` is a native NVDA synthesizer driver built on this API; see docs/NVDA.md.  It is also the worked example of how the callback is meant to be used: buffer the audio, flush it with a completion callback when a mark arrives, and let the host raise the bookmark when playback reaches it.

`platform/linux/speech-dispatcher/` is an output module for Speech Dispatcher, on Linux, built on it with `harness/build_linux.sh`; see docs/SPEECHD.md.  It is the other way of using the callback: the audio goes on to the server as it comes, the marks are reported by name as the engine comes to them, and the callback says stop when the server has.

`platform/windows/sapi5/` is the SAPI 5 voices: a COM server built on this API that presents the library's voices to any SAPI 5 application, with an installer.  See docs/SAPI5.md.

`platform/windows/tvpad/tvpad.c` is TVPad, a Win32 program over the API for typing text, hearing it and saving it as WAV.  See docs/TVPAD.md.
