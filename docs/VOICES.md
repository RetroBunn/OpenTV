# Voices and synthesis parameters

TruVoice is a formant synthesizer: everything it says is 22 parameter tracks (amplitudes, four formant frequencies, their bandwidths, a pitch period and a few source controls), read one frame at a time and turned into filter coefficients by `Synth_Frame` (`src/engine/frame.c`).  A "voice" is a row of numbers that bends those 22 tracks on the way past.

The numbers themselves are the original's data and are not in this repository.  `python tools/voicedump.py` prints them out of your own copy of the binaries, and finds the tables by signature rather than by address, so it works on any of the five language DLLs.

## Every voice is a deviation from voice 0

The per-voice table is `g_voice_adjust` (`0x100b5068` in the English DLL): one row of fifteen `int32` per voice.  The first seven columns are percentages, applied in `src/engine/frame.c:131` once per frame:

```c
t1c = (p[21] & 0xf0) >> 4;          /* the voice index rides in track 21 */
adj = &g_voice_adjust[t1c * 15];
p[9]  += (adj[0] * p[9])  / 100;    /* F1 */
p[13] += (adj[1] * p[13]) / 100;    /* B1 */
p[10] += (adj[2] * p[10]) / 100;    /* F2, clamped to 0xff */
p[14] += (adj[3] * p[14]) / 100;    /* B2 */
p[11] += (adj[4] * p[11]) / 100;    /* F3 */
p[15] += (adj[5] * p[15]) / 100;    /* B3 */
p[12] += (adj[6] * p[12]) / 100;    /* F4 */
```

Voice 0's seven percentages are all zero, in every language DLL.  Zero percent is identity, so voice 0 falls through the block unchanged: it is the voice the phoneme tables were written for, and the other nine are stored as deviations from it.  In American English that voice is Peter.

The signs read as vocal-tract length.  Deep Douglas, who is voice 3, scales every formant *down* (a longer tract, a bigger speaker), and Wanda and Julia scale them up.  Nothing else about the voice is stored: no spectral envelope, no recorded data.

### The names are not in voice order

The speaker names are stored as an ANSI string followed by the same name in UTF-16, but reading them in the order they sit in memory gets the voices wrong.  The compiler emitted the literals for every name after the first in the reverse of the order the engine registers them, so the block reads Peter, Julia, Wanda, Alex, Melvin, Grandpa Amos, Biff, Deep Douglas, Eager Eddie, Sidney while the voices are

| 0 | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| Peter | Sidney | Eager Eddie | Deep Douglas | Biff |

| 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|
| Grandpa Amos | Melvin | Alex | Wanda | Julia |

Peter and Grandpa Amos are the only two that land in the same place under both orders, which is a good way to be fooled: checking those two alone says nothing.  The authority is the initialisation code, which pushes each voice's two names in turn, and `tools/voicedump.py` takes the order from that rather than from the addresses.  The same reversal holds in all five language DLLs.

The remaining columns of the row are not percentages:

| column | used as |
|---|---|
| `adj[7]` | resonator table offset for the F1 branch (`frame.c:256`) |
| `adj[8]` | a frequency ceiling, compared against `sample_rate / 2` |
| `adj[9]` | resonator table offset for the nasal branch (`frame.c:240`) |
| `adj[10]` | index into the jitter table `g_tab_5648` |
| `adj[11]` | index into the shimmer/gain table `g_tab_5688` |
| `adj[12]` | added to track 2, clamped to 0x6b |
| `adj[13]` | written straight into track 18 |
| `adj[14]` | written straight into track 19 |

The voice index is read from the high nibble of parameter track 21, which is a *track*: it travels with the frames, so a voice change takes effect frame by frame rather than utterance by utterance.

## The other per-voice tables

These tables are laid out back to back after the adjustment block, one `int32` per voice:

| symbol | address (EN) | what it does |
|---|---|---|
| `g_synth_breath` | `0x100b52c0` | a one-tap tilt on the output (see below) |
| `g_voice_nasal_rate` | `0x100b52e8` | nasal pole shift |
| `g_voice_p18..p21` | `0x100b5310`.. | starting values for tracks 18-21 |
| `g_voice_pitch` | `0x100b5350` | base pitch |
| `g_voice_rate_index` | `0x100b5378` | rate class |
| `g_voice_speed` | `0x100b53a0` | words per minute |
| `g_voice_f4` | `0x100b53c8` | F4 offset |
| `g_voice_nasal_max` | `0x100b53f0` | ceiling on the nasal target |
| `g_voice_pitch_scale` | `0x100b5440` | Q15 scale on the pitch range |

In the American English DLL several of these are uniform across all ten voices: `g_voice_nasal_rate` and `g_voice_f4` are zero throughout, and `g_voice_pitch_scale` is 32766 (1.0 in Q15) throughout.  The per-voice machinery exists; English simply does not use those axes.  `g_voice_speed` and `g_voice_rate_index` vary for exactly one voice, the elderly one, which is the quickest way to confirm that a speaker list lines up with the table rows: voice 5 is Grandpa Amos in English and, helpfully, "Opa" in German.  Both sit at voice 5, which is another way to check that a name list has been put in the right order.

`g_voice_pitch` tracks what the names suggest once the voices are in the right order: Deep Douglas is the lowest of the male voices at 73, Wanda and Julia the highest at 208 and 152.  So it reads as a frequency rather than the period track 17 holds, though that has not been confirmed by measurement.

## Rate is 26 rows, not a number

`g_voice_speed` is a words-per-minute figure, but the engine does not use it as one.  `Engine_SetSpeed` (`src/engine/engine.c:97`) turns it straight into a table index:

```c
int32_t idx = (int32_t)((uint32_t)(wpm - 46) >> 3);
```

and `idx` subscripts `g_dur_rate` (`0x100ee630`) and `g_pause_rate` (`0x100ee698`).  Those two addresses are `0x68` apart, which is 26 `int32`, so there are 26 rows and the engine has 26 speeds: 46 to 253 words per minute in steps of eight, and nothing in between or outside.

Both ends fail rather than clamp, and both were confirmed against `CGRM_EN.DLL` itself:

* Below 46 the unsigned subtraction wraps, so 45 gives `idx` 0x1fffffff and a wild read.  The original segfaults at 10, 20, 30, 40 and 45, and so does the port, identically.  46 is the lowest value that works.
* Above 253, `idx` passes 25 and the engine reads whatever follows the table.  The same sentence is 38,544 bytes at 253 and 391,864 at 254: ten times longer for asking it to go faster.  Oracle and port agree byte for byte at 260, 275, 300, 350 and 400, so this is the original's behaviour and not a decompilation fault.

The boundaries are the same for all ten voices, which follows from the index being computed before the voice is consulted at all.  46..76 map to rows 0..3, which hold the same duration, so the four slowest settings are indistinguishable.

This is what `TVTTS_RATE_MIN` and `TVTTS_RATE_MAX` in `include/tvtts.h` are.  The library goes past them with `TVTTS_EXT_RATE` and `TVTTS_EXT_FINE`, which are on by default, and the NVDA driver's rate slider moves in speed, which `tvtts_rate_of_speed` turns into words a minute for each voice.

## The 22 tracks

`src/engine/synth.c` groups the tracks like this:

```
 0..8   amplitudes and source controls
 9..12  formant frequencies F1..F4
13..17  bandwidths, and 17 the pitch period
18..21  source parameters; 21 also carries the voice index
```

Each track has its own maximum and its own factory default, in `g_param_max` (`0x100f83e0`) and `g_default_params` (`0x100f8530`); both are enforced by the escape command below, in `src/engine/preformat.c:284`.

## Driving the parameters from the text stream

The raw tracks are exposed:

```
ESC[<index>;<value>l        index 0..21, clamped to g_param_max[index]
ESC[<index>l                reset that track to g_default_params[index]
```

`Preformat_Run` clamps and records it in `Engine.cfg_bytes`; `Engine_RunControl` (`src/engine/control.c:150`) writes it into `Engine.s3_param_raw`.

`ESC[<n>g` holds `s3_param_raw` (the tracks as these commands set them, not the phoneme before), so the three lines below render the same audio with the extensions on or off.

**Setting a track this way does not affect running speech.**  `s3_param_raw` is read only by the held-frame path in `Stage3_Hold` (`src/engine/stage3.c:328`), because ordinary speech rewrites all 22 targets from the phoneme tables at every phoneme.  Sending `ESC[9;180l` before a sentence gives byte-identical audio.  Paired with the hold command it works, and the three lines below render three different waveforms:

```
ESC[0;60l ESC[9;100l               ESC[100g
ESC[0;60l ESC[9;200l               ESC[100g
ESC[0;60l ESC[9;100l ESC[10;200l   ESC[100g
```

So the engine will act as a bare formant-frame synthesizer on demand (you can place the resonators by hand and hold them), but there is no way to modulate live speech through this interface.

### Driving it from C instead, which is the way to drive a voice

The escapes are fine for a handful of frames and are not a way to synthesize anything long.  They travel as control nodes through a pipeline sized for speech: past about ten of them the queue stops delivering what was asked, and a run of bare `ESC[<n>g` holds after a change sequence replays that sequence rather than holding its last frame.  Rendering in short pieces and splicing the audio works, but every splice restarts the glottal phase: measured across one 0.8 s utterance, the joins stepped up to 46% of local peak, which is heard.

`tvtts_speak_frames` writes the frames where `Stage3_Hold` would have written them and lets the synthesizer run straight through, so nothing is spliced:

```c
uint8_t frames[N * TVTTS_FRAME_TRACKS];   /* 22 tracks per 10 ms frame */
tvtts_speak_frames(s, frames, N, on_event, NULL);
```

Stages 0 to 3 are bypassed completely (nothing is read and no phoneme is looked up), so this is how to synthesize something the front end has no notion of.  It is English only, as the phoneme entry points are.

The frames to start from can be the engine's own: `tvtts_phonemes_to_frames` hands over every frame the synthesizer reads for a phoneme string, with where each phoneme begins, and spoken back they are the same audio byte for byte.  `tvtts_speak_frames_periods` takes a period for each frame to a 256th of a sample, far finer than track 17 can say it, and keeps the voice's jitter on it.  docs/LIBRARY.md, "Frames", has both.

### What a track value means in hertz

The track numbers above say which formant; they do not say what the byte is worth.  Each one carries its own scaling, and `g_default_params` decodes to a neutral vowel, which is how to read them:

| track | scaling | reach | default | that is |
| --- | --- | --- | --- | --- |
| 9 `F1` | value x 4 | 1020 Hz | 100 | 400 Hz |
| 10 `F2` | value x 8 **+ 500** | 2540 Hz | 113 | 1404 Hz |
| 11 `F3` | value x 16 | 4080 Hz | 144 | 2304 Hz |
| 12 `F4` | value x 16 | 4080 Hz | 206 | 3296 Hz |
| 13..15 `B1..B3` | value x 2 | 408 Hz | 50, 50, 70 | 100, 100, 140 Hz |

400 / 1404 / 2304 / 3296 with bandwidths 100 / 100 / 140 is a neutral vowel, which is what the hold command sustains when nothing has told it otherwise.

The scalings were also checked by measurement.  Holding each value and recovering the formants by LPC from the held frames gives 408 / 1411 / 2293 / 3283 at the defaults, and across a sweep the predictions land within a few hertz:

| track | set to | predicted | measured |
| --- | --- | --- | --- |
| 10 `F2` | 60, 110, 160, 210 | 980, 1380, 1780, 2180 | 978, 1396, 1780, 2181 |
| 11 `F3` | 60, 110, 160, 210 | 960, 1760, 2560, 3360 | 938, 1758, 2559, 3362 |

Three limits fall out of the scalings, and they matter when placing a resonator by hand.  `F2` cannot go below 500 Hz, because the offset is added before anything else.  `F1` stops at 1020 Hz, which is above any vowel this engine is asked for, including after a voice with a positive `adj[0]` scales it up.  And `F4` is held off `F3` from below: with `F3` at its default 2293, setting track 12 to 60, 110 or 160 all came back at 2591, and only 210 moved it.

## Speaking phonemes directly

```
ESC[1I   <phonemes>   ESC[0I
```

`ESC[<0|1>I` sets `mode_I` (`src/engine/preformat.c:210`), and inside it the text stream is read as the engine's own phoneme alphabet rather than as words.  This is not the bracket mode in `phonetic.c`, which spells ARPABET names like `[HH AH L OW]`; it takes the compact one-character-per-phoneme form (`HeLO1` for "hello") that the `w_212c` trace emits.

The source for this is `TV_ENG32.DLL`, the 5.1 build of the same engine that exposes Centigram's flat C API instead of COM (see "The other English builds" at the end).  Its `tts_SpeakPhoneme` is a nine-line wrapper: it allocates `strlen(arg) + 0x28`, copies the literal at `0x100ff380` in front of the caller's string and the one at `0x100ff378` after it, and hands the result to `tts_Speak`.  Those two literals are `ESC[1I` and `ESC[0I`.  Its companion `tts_Phoneme` goes the other way: text in, phoneme string out, with a size-probe convention (`buf` may be NULL to ask for the length, and `0xfc07` comes back when the buffer was too small).

So the alphabet is a documented input, not just an internal trace, and the round trip closes.  Measured against `CGRM_EN.DLL`, which supports the same escape, "hello" and its phonemes give the same audio:

```
hello              -> 24024 bytes
ESC[1I HeLO1 ESC[0I -> 24024 bytes, byte for byte identical
```

Oracle and port agree byte for byte on phoneme input, so the path is covered by the decompilation as well as the text path is.  A leading `&` or `%` is ignored; a trailing `.` adds the sentence-final pause, about 8,580 bytes of it at the default rate.  The correspondence is not exact for every word: "hi" against `HI1` matches in length and differs by at most 192 of a full-scale 32,768, which is a small difference in the final fall rather than a different word.  So the trace is very close to, but not provably identical with, what the text path feeds the synthesizer.

Nothing else exposes any of it.  `ENGLISH.INI` is COM registration and nothing more, and SAPI surfaces only pitch, speed, volume and the voice index.

## Voices of OpenTV's own

The engine reads every per-voice table as `TABLE[voice]`, and carries the voice in four bits of track 21 (`stage3.c` ORs it in there and `frame.c` takes it back out), which is room for sixteen where ten are defined.  The other four bits of the track are 0 in every one of Centigram's voices, so from the sixteenth voice on they count further (`TV_V_TRACK`), and a number can go up to thirty.  The last twelve of those are for voices that a caller makes (below).  Only two things stood in the way of using the rest: the tables stop at ten, and `Engine_SetVoice` refuses anything past them.

`src/engine/voices.c` fills the gap.  Every read site in the engine now goes through an accessor that answers from the DLL's tables below `TV_STOCK_VOICES` and from definitions in that file above it; for a stock voice an accessor is exactly the subscript it replaced, which is why the corpus is unaffected.  `Engine_SetVoice`'s bound moves out to however many are defined, and a number past *those* is still ignored, as it always was.

A definition gives only what it changes.  `TV_V_INHERIT` takes the value from the stock voice it is based on, so no table from the original binary is copied into source: a voice here is a description of how it differs from one of Centigram's, which is also how the voices it is ported from were described.

### Frank, and why it is Frank

Frank, the first of OpenTV's own voices, is a deep male one from MindMaker's TextAssist, which put Centigram's front end in front of a synthesizer of its own and shipped each voice as a plain-text file of Klatt-style parameters.  `Frank.tav` is twenty-three of them, and a pulse, and against Bill (that product's name for voice 0, which is Peter) eleven of the twenty-three differ:

| | Bill | Frank | here |
| --- | --- | --- | --- |
| `F0Def` | 100 | **72** | the voice's pitch, in hertz |
| `IntonLevel` | 1.0 | **0.7** | `inton`; see **IntonLevel** below |
| `HeadSize` | 1.0 | **1.1** | -9 on the formant and bandwidth columns |
| `Rich` | 0.5 | 0.65 | tracks 18 and 19, the glottal pulse |
| `LBoostFreq`, `LBoostGain` | 50, 1.0 | 100, 9.79 | the output tilt, as far as it goes |
| `HBoostFreq`, `HBoostGain` | 2750, 1.0 | 3506, 9.25 | two bandwidths, likewise |
| `Breath` | 0.0 | 0.1 | nothing |
| `FricRate` | 0.508666 | 0.7 | nothing |
| `SingF0Rate` | 1.0 | 0.508666 | nothing: it is for singing |

TextAssist does not speak through Centigram's synthesizer.  Its eight voices are MindMaker's, spoken by a synthesizer of MindMaker's, and what it has of Centigram's is the front end.  That was found by running its parts, unregistered, from a small host, and it is what each of these settings can now be measured against:

* each hundredth of a second the engine has forty coefficients ready for its filters, for voice 0 at voice 0's own pitch, and TextAssist takes those;
* turns them back into frequencies, bandwidths and amplitudes;
* changes them to suit the voice (`TTSVoice.dll`): formants and bandwidths over `HeadSize`, the pitch moved, `Breath` of the voicing handed to the noise, and the fifth formant put at 2500 Hz and 2048 wide whatever it was;
* and speaks them in floating point (`TTSKlatt.dll`), with a pulse out of the voice's file or Klatt's own, and the two shelves after it.

So a .tav file is not a description of a voice in this engine's terms, and Frank here is a translation.  Three of the settings translate exactly.  A *longer* tract puts every formant down by the reciprocal of its length, 1/1.1 is 0.9091, and the bandwidths go with them: -9 in all seven columns.  `F0Def` and `IntonLevel` are the pitch, and come to within two hertz of TextAssist's in every frame.  Both were wrong before this: 72 was taken for a pitch in this engine's units, where Peter's 85 is what TextAssist calls 100, and Frank spoke 14 Hz too high.

The rest is the source and the shelves, and those are chosen by measurement: the spectrum of every frame against TextAssist's for the same frames, in 28 mel bands, over six sentences, and then over two that had no part in the choosing.

| | six sentences | two others |
| --- | --- | --- |
| as Frank was: -9, Peter's pulse, aspiration at 76 | 6.45 dB | 6.11 dB |
| without the aspiration | 4.92 | 4.78 |
| track 18 at 13 and 19 at 6 | 4.62 | 4.39 |
| and the output tilted by -40 | 4.37 | 4.20 |
| and the fourth and fifth formants' bandwidths 500 and 350 | **4.33** | **4.17** |

Left to itself the search puts the first formant down by a fifth, which is a way of making up for the bass and is not where his vowels are, so the formants were held.  The other columns made no difference worth having.

What is left is mostly bass.  A shelf of 20 dB at 100 Hz lifts the first harmonics of a voice at 72, and nothing in this engine reaches under the first formant, so he is 11 dB short at 116 Hz and 6 at 176.  Above that he is within 2 dB up to 2.5 kHz, with 7 too many around 3.

Frank's source level was wrong as well.  The English engine multiplies the source by a number for the voice, `g_tab_5418[voice]`, and Frank's was read from past the end of the ten: 32766, where Peter's is 17368.  He was 5.5 dB too loud, and gets Peter's now.

Frank came first because he was the one of the eight that asks the filter bank for *less* than Peter does.  Five of the others ask for a good deal more, and tore; "What a short vocal tract costs" has why, and what was done about it.

### The rest of TextAssist's

Kit, Harry, Johnny, Rita, Timmy and Wendy come after Frank in every language; this is what they are in American English.  Bill is left out, since he is Peter.  What their files change, of what this engine has a place for:

| | `F0Def` | `F0Min`, `F0Max` | `IntonLevel` | `HeadSize` | formants here | `Breath` |
| --- | --- | --- | --- | --- | --- | --- |
| Kit | 250 | | 1.0 | 0.77 | +30% | |
| Harry | 88 | | 1.0 | 1.0 | 0 | 0.1 |
| Johnny | 308 | | 0.63 | 0.68 | +47% | |
| Rita | 239 | 202 and up | 0.55 | 0.81 | +23% | |
| Timmy | 298 | up to 462 | 0.83 | 0.77 | +30% | |
| Wendy | 188 | 100 to 300 | 1.0 | 0.81 | +23% | 0.5 |

Those are carried over as they are, all but `Breath`, which "Breathiness" below has.  `F0Min` and `F0Max` hold a voice's pitch between two limits, and here they go with the pitch the voice is set to, so that Rita set to half her own has half her floor.  Without them Rita falls to 179 Hz in a sentence, where TextAssist stops her at 202.

Kit is the nearest to a plain translation, as his file has neither shelves nor a pulse of its own.  Johnny, Rita, Timmy and Wendy have shelves that lift one end of the spectrum over another by 10 to 24 dB, and Harry, Johnny and Rita each have a pulse.  As with Frank, the kind of pulse, how long it is open, the tilt of the output and the width of the fourth formant were searched for what comes nearest to TextAssist, over six sentences and at both rates together, with everything in the table above held.  Two more sentences had no part in it:

| | 11 kHz, six sentences | two others | 8 kHz, six sentences | two others |
| --- | --- | --- | --- | --- |
| Rita | 3.58 dB | 3.56 | 4.15 | 4.18 |
| Harry | 3.67 | 3.58 | 4.11 | 4.04 |
| Kit | 3.83 | 3.79 | 4.78 | 4.69 |
| Timmy | 4.09 | 4.11 | 4.85 | 4.83 |
| Johnny | 4.36 | 4.14 | 4.97 | 4.71 |
| Wendy | 5.35 | 5.16 | 4.95 | 4.83 |

Wendy's is the furthest because half of her is noise, and one noise is never like another a frame at a time.  A longer or a shorter tract than the file's makes Kit worse either way, 4.10 dB at +25% and 3.83 at +35% against 3.75 before his settings were rounded, so the formants are where they should be.

`gain` makes each of them as loud as Peter: 80 for Kit, 100 for Harry, 76 for Johnny, 107 for Rita, 68 for Timmy and 166 for Wendy, who gives a quarter of her voice to the noise.

### In the other languages

| American English | German | French | Spanish | Italian | British English | Mandarin |
| --- | --- | --- | --- | --- | --- | --- |
| Kit | Karsten | Sébastien | Juanito | Rico | Robin | Xiao Kai |
| Harry | Hans | Michel | Humberto | Umberto | Harold | Han |
| Johnny | Jonas | Jeannot | Pepito | Gianni | Jack | Xiao Bao |
| Rita | Rita | Margot | Rita | Rita | Moira | Li |
| Timmy | Timo | Timothée | Timoteo | Timoteo | Toby | Xiao Tian |
| Wendy | Wendy | Nadia | Wendy | Wendy | Gwen | Wen |

DECtalk has voices called Kit, Harry, Rita and Wendy too, and their German, French and Spanish names here are the ones it gives them, all but Rita's in French, since that is Jacqueline and the DLL has a Jacqueline.  Margot is the French for her name, as both are short for Margaret.

British English and Mandarin are spoken by the American engine, so the voices there are the American ones.  Mandarin's noise is stronger than English's, and `zh_quieter` takes off what is too much for a voice.  These have their friction in voice 0's filters, and so only Harry and Rita need any taken off.

The four engines of 1995 build a frame as the 1997 one does, with less that goes by the voice: the fifth formant is the same for everybody, and the output has no tilt.  `src/tv_own.h` has what these voices need of an engine, once for the four: friction in filters of its own, the fifth formant left out, the noise, the limits to the pitch and the tilt.  It also has their settings, one set for all four, which are the American ones but for Harry's and for how loud they are.  Searching again found nothing better than a tenth of a decibel for Kit, Johnny, Rita and Timmy.  At 11 kHz, over four sentences in each language:

| | Spanish | Italian | German | French |
| --- | --- | --- | --- | --- |
| Harry | 3.79 dB | 3.59 | 4.27 | 4.03 |
| Kit | 3.83 | 3.79 | 4.19 | 3.95 |
| Rita | 3.93 | 3.67 | 3.86 | 3.94 |
| Timmy | 4.10 | 3.79 | 4.46 | 3.91 |
| Johnny | 4.61 | 4.36 | 4.34 | 3.97 |
| Wendy | 5.03 | 4.66 | 5.66 | 5.01 |

TextAssist speaks only English, so what these are held to is its synthesizer given the frames of each engine's own voice 0.  French's voice 0 is at 75 Hz where the others' are at 85, and that is allowed for, so that a voice is as high in French as anywhere.

A formant that is raised by nearly half can leave the tables if it was high to begin with, as some of Mandarin's are, so `tv_v_within` holds them inside.

### The Voice Editor's six sliders, and where each one lives

TextAssist's help screen shows its Voice Editor with Bill loaded, and that screenshot is what pins the `.tav` keys to what they mean.  Its General tab reads Volume 100, Head size 100, Frication rate 50, Richness 50, Breathiness 0, Creakiness 0, against `Bill.tav`'s `Volume` 1.0, `HeadSize` 1.0, `FricRate` 0.508666, `Rich` 0.5, `Breath` 0.0 and `Larynx` 0.0.  So each slider maps to a key:

| slider | `.tav` key | Frank | where it lives here |
| --- | --- | --- | --- |
| Volume | `Volume` | 100 | the utterance volume |
| Head size | `HeadSize` | **110** | `adjust[0..6]`, the formant percentages |
| Frication rate | `FricRate` | 70 | `fric`, which Frank does without |
| Richness | `Rich` | 65 | `adjust[13]` and `[14]`, with the pulse |
| Breathiness | `Breath` | 10 | `noise`, which he also does without; see below |
| **Creakiness** | `Larynx` | **0** | `adj[10]` and `adj[11]` |

### Creakiness: jitter and shimmer, which Frank does not want

Two of the fifteen adjustment columns drive cycle-to-cycle perturbation, and `frame.c` applies both the same way, with a depth from the voice and a magnitude from a random draw:

| column | table | what it perturbs | range |
| --- | --- | --- | --- |
| `adj[10]` | `g_tab_5648` | the pitch period, `filt_coef[30]`/`[31]` (**jitter**) | 0 to 0.504 |
| `adj[11]` | `g_tab_5688` | the source amplitude, `filt_coef[34]`/`[35]` (**shimmer**) | 0 to 0.729 |

Each table has sixteen evenly spaced steps, index 0 being off, with `g_tab_56c8` supplying the draw: 0.161 once, 0.121 three times, 0.081 six times, 0.040 six times, so most perturbations are small.  Each is drawn twice per frame, once for each of a pair of consecutive periods, which is the structure that makes creak rather than hiss.  Centigram's ten voices use these steps:

| voice | jitter | shimmer |
| --- | --- | --- |
| **Peter** | **0** | **0** |
| Eager Eddie, Deep Douglas, Biff, Wanda | 1 | 1 |
| Sidney, Julia | 1 | 2 |
| Melvin, Alex | 2 | 2 |
| Grandpa Amos | 5 | 3 |

Peter is the only one of the ten with both switched off, so any voice based on him inherits a larynx that never wavers.  Frank inherited exactly that, and the first instinct was to give him Grandpa Amos's amounts, which measures as periodicity 0.769 dropping to 0.593.

That was wrong, and the screenshot is why.  `Larynx` is 0.0 in all eight of the TextAssist `.tav` files, so not one of those voices asks for creak, and Frank has the least need of it, since what makes him sound as he does is the glottal wave below.  So jitter and shimmer stay at Peter's zero here.  The columns are named in the definition anyway, because they are exactly what a voice of one's own would want and there is no other way to reach them.

### Breathiness, and why `adj[12]` is not it

`adj[12]` is added to track 2, the aspiration amplitude, and Centigram's ten use it: Peter and Melvin 0, Deep Douglas and Biff 5, Grandpa Amos 6, Eager Eddie 7, Alex 12, Julia 13, Sidney and Wanda 15.  It looks like the breathiness control and it is not, because of this curve:

    g_tab_1239bc[0..13]  =  0

Track 2 runs through that curve, which is flat zero for its first fourteen entries and then climbs about a decibel a step to 32612 at the 0x6b clamp.  An *offset* of ten on a vowel, whose track 2 is 0, therefore still asks for exactly nothing.  What `adj[12]` does is lift the sounds that are aspirated already and leave the vowels alone: a real parameter, but not the slider's.

Breathiness in the sense people mean is noise under the voice throughout, so `aspir` is a floor rather than an offset, applied while `p[0]` (the voicing amplitude) is non-zero, which also leaves the silence test below it intact.  A stock voice asks for 0 and the code does not run.

The units are track 2's own, so the useful range is narrow and high:

| `aspir` | table value | energy above 2 kHz | peak | clipped samples |
| --- | --- | --- | --- | --- |
| 0 | 0 | 0.00271 | 24872 | 0 |
| 68 | 365 | 0.00306 | 25480 | 0 |
| 72 | 579 | 0.00357 | 25768 | 0 |
| 76 | 919 | 0.00478 | 26408 | 0 |
| 80 | 1456 | 0.00751 | 27080 | 0 |
| 84 | 2308 | 0.01287 | 28616 | 0 |
| 88 | 3659 | 0.02105 | 32767 | 3 |

Nothing is audible below about 68 and 88 clips, so a voice wanting more than about 84 should come down on `gain` to pay for it.

Frank asks for 10 of 100 where Wendy asks 50, and was put at the gentle end, 76.  That was by ear and against nothing.  Against TextAssist's own Frank it is the worst thing about him: put back at 76 it takes him from 4.33 dB away to 6.06, at 64 to 4.48, and by 56 it is too quiet to matter.  A tenth of the voicing handed to the noise is a *tenth*, going up and down with the voice, and a floor is not.  So he has none, and `aspir` is for a voice of one's own that wants it.

`noise` is the tenth.  It takes so many hundredths off the voice and gives them to the aspiration, and so it rises and falls with the voice.  Wendy has 24 and Harry 8.  The distance between two spectra is no guide to it, because it counts two noises as different however alike they are in strength, and left to itself it has Wendy without any.  So what was matched is how alike one period of a vowel is to the next, in four bands, where 1 is a pure tone and 0 is noise:

| Wendy | up to 1000 Hz | 1000 to 2000 | 2000 to 3500 | 3500 and up |
| --- | --- | --- | --- | --- |
| TextAssist | 0.859 | 0.449 | 0.330 | 0.264 |
| TextAssist, with `Breath` at 0 | 0.971 | 0.821 | 0.742 | 0.664 |
| here | 0.854 | 0.459 | 0.322 | 0.209 |

The number is not her file's 50, as it depends on the pulse the noise is heard beside.

### The one thing that is not carried: the glottal wave

`Frank.tav` has a section `Bill.tav` does not: a COM-embedded array of 225 doubles called `Wave`, a glottal pulse shape of its own.  Four of the eight TextAssist voices carry one:

| has a `Wave[225]` | does not |
| --- | --- |
| Frank, Harry, Johnny, Rita | Bill, Kit, Timmy, Wendy |

This engine has exactly one pulse shape, `g_synth_pulse`, read 0..255 and reflected about 0x80, global to all voices.  So there are two obstacles rather than one: the table would have to become per-voice, and the array is data out of MindMaker's product rather than a description of it, which is the line this project has drawn everywhere else (see NOTICE).  It is therefore not reproduced, and a pulse shape remains something a voice here cannot change.

TextAssist stretches it over the part of the period that `Rich` says the glottis is open and reads it at the pitch.  Here what can be had is the nearest of this engine's own pulses: tracks 18 and 19 say which of them and how much of the period it takes.  Centigram's ten have 1 to 17 for the one and 8 to 15 for the other, Peter 17 and 8; Frank has 13 and 6.

### The tilt that is called breath

The name of `g_synth_breath[voice]` misleads, and this document previously described it wrongly as scaling a noise source.  What `generate.c` does with it is:

    out = si - breath / 100 * previous_out

That is a one-tap filter on the output, so it is a spectral tilt and nothing to do with aspiration.  Negative darkens, positive brightens; the ten span -85 to +26 and Peter is 0.  `Frank.tav`'s `Breath` of 0.1 is aspiration mixed into the source in a different synthesizer, so there is no conversion between the two.  The tilt is what there is of TextAssist's shelves here, and Frank's is -40.  The 1995 engines have the column and nothing that reads it, so OpenTV applies it itself, to its own voices and, in French, to all that `TVTTS_EXT_SPEAKERS` covers.

### What a short vocal tract costs

With their formants raised and nothing else done, the voices with short tracts tear.  This counts adjacent samples that jump more than 32000, which speech does not do, over six sentences at 11 kHz, as the causes are taken away one after another:

| | formants | at first | source level read right | friction in voice 0's filters | no fifth formant |
| --- | --- | --- | --- | --- | --- |
| Johnny | +47% | 61236 | 30149 | 25584 | 0 |
| Timmy | +30% | 14882 | 9306 | 4345 | 0 |
| Kit | +30% | 13137 | 8417 | 3504 | 0 |
| Rita | +23% | 1848 | 935 | 24 | 0 |
| Wendy | +23% | 1687 | 974 | 44 | 0 |
| Harry | 0 | 0 | 0 | 0 | 0 |

The source level is the number that was read past the end of its table, as "Frank, and why it is Frank" has above, and made every one of them 5.5 dB too loud.

Friction is the noise of an s or an f.  The engine has one set of filters for both the voice and the friction, and works out how loud the friction is through each of them from how far apart the formants are.  With the formants up by nearly a third, the friction through the fourth is three times as loud.  In TextAssist the friction of every voice goes through voice 0's filters, whatever the voice's own formants are, and `FricRate` is how loud it is.  `fric` does the same here: `own_friction` in `frame.c` makes a second set of filters out of the tracks before the voice's percentages, and `generate.c` gives them to the parallel branch; in the engines of 1995 it is `own_frame`, in `src/tv_own.h`.

The source and the friction have to be told apart to see this.  With the source at one per cent Kit still jumps 4987 times, which looks as if something other than the source were filling the cascade; but 4949 of those are in friction, which the source has no part in, and 37 are in vowels.

The fifth formant is the last of it.  Kit's fourth is at about 4260 Hz, and the engine keeps the fifth at least 400 above the fourth, so two narrow formants meet just under the top of the band and whistle.  TextAssist puts the fifth at 2500 Hz and 2048 wide for every voice, where it only takes the top down.  The engine leaves out a fifth formant that is past the top of the band, so `adjust[8]` at 5990 leaves it out; the fourth is made 680 to 716 wide for all five of them but Rita, and the tilt does the rest.

At 8 kHz it is the fourth formant that is past the top, and that one the engine does not leave out.  It puts it at 3990 Hz, where Kit's six sentences jump 16193 times.  A voice of OpenTV's own with a shorter tract has it left out, from 3500 Hz at that rate and from 5168 at 11 kHz, and that leaves 170, all of them friction.

Over 22 minutes of the test corpus at 11 kHz, as the voices are now, Kit reaches the limit of 16 bits once and Wendy jumps by more than 26000 once, and the other four do neither.  On the same text Eager Eddie reaches the limit 514 times and Wanda 258.

`build/check/voicediag.exe [voice]` reports the widest value every filter state reaches, which is the first thing to look at in a new voice.  It is built with `TV_DIAG`, which is the only thing that compiles its counters in.

### What MindMaker changed, which is the synthesizer

MindMaker's `Syn.dll` carries Centigram's synthesis tables byte for byte: tables 5, 6, 7 and 8 at both rates, the pulse table, and table 9, all found by content rather than by address.  `Clapi.dll` beside it carries Centigram's ten-voice adjustment table, equally unchanged.  What is spoken has only the filters' coefficients in it, as "Frank, and why it is Frank" has above.  MindMaker's own synthesizer is in floating point, with friction in filters of its own and a fifth formant that is the same for everybody, and it was the last two of those that this engine needed to speak as Johnny.

### IntonLevel

IntonLevel is how far a voice's contour moves, as a percentage, and the second field OpenTV adds to a voice definition.  A stock voice leaves it to be inherited and nothing is done, so this costs the corpus nothing.

TextAssist has the engine speak as voice 0 at voice 0's pitch, and what it makes of each pitch that comes out is

    F0 = F0Def * (1 + IntonLevel * (pitch / 100 - 1))        from 50 to 500 Hz

which takes in all the engine does to a pitch, the fixed numbers of hertz as well: the glide from 100 a phrase begins on, the 155 a question goes up to, the 55 that come off the end.  So it is done here in the same two halves.  `tv_v_contour` gives stage 2 Peter's pitch to build on, and `tv_v_pitched` does the sum where `Synth_Frame` reads track 17, with the pitch the voice is set to for `F0Def`.  The limits are TextAssist's and also this engine's own, so Frank is held to what every voice is.  A voice whose file has closer ones, as Rita's, Timmy's and Wendy's do, is held to those first.  It stays on the track's grid of two hertz, and `tvtts_phonemes_to_frames` hands over what comes of it, so a frame of Frank's says its pitch as a frame of anybody's does.

`api_test` checks every frame of a sentence against the sum, at five pitches.  Before this `IntonLevel` narrowed the contour about its middle, as `rate_pitch_pct` does for fast speech, which is the same idea about the wrong point and left all of the fixed numbers at their full size.

`api_test` checks it through the audio, and needed a better instrument to do it.  The autocorrelation tracker the contour and rate checks use is sound for comparing a voice against itself, but it halves a doubled lag and never corrects one picked an octave high, so harmonic picks sit in its tails, and how many depends on the formants.  Against Frank and Peter it could not tell them apart at *any* percentile band from 5/95 to 40/60.  `yin_spread` is the replacement, YIN's cumulative mean normalized difference in integer arithmetic so the freestanding 32-bit build still needs no maths library.

YIN picks the right lag far more often, but not always, and the deciles are the wrong place to be wrong: one frame in ten that landed on a harmonic, or on `YIN_HI` because the voice dipped below sixty hertz, moves a decile further than any contour does.  So the deciles are taken from the frames within a factor of 1.6 of the median period, and the two things that factor has to separate are far enough apart to leave it a wide choice.  An octave error sits at 2.0 or 0.5.  A real decile sits much closer in: across all 22 voices, each saying a sentence with four contours in it, the furthest any decile strays from its own median is 1.40 (Isabel's, upwards), and the next furthest is Josefa's 1.38.  1.6 is between them with room either side.

Francisco is what showed this up.  Measured across every frame he reads 5250 parts per thousand where Pedro reads 1296, and the engine moves him *less* far than Pedro; a deep, breathy voice is where YIN is least sure, and that is what Francisco was when this was measured.  He has no breathiness now (see "Breathiness, and why `adj[12]` is not it", above).

With the window, Frank and Peter come out at 362 and 545 parts per thousand above monotone, a ratio of 0.66.  The window moves those two by under four per cent, which is the other half of the check: it takes the outliers off without taking anything else with them.

### Francisco: the same voice, in the other engine

`Francisco` is Frank's definition on the 1995 Spanish engine, over Pedro rather than Peter, and the first voice of OpenTV's own there.  The two generations take the same fifteen-wide row and the same pitch units, so the formants, the pitch and its rule carry over unchanged, and so does the pulse; the tilt and the two bandwidths have nothing to read them.  There is no TextAssist in Spanish to measure against, but its synthesizer does not know one language's coefficients from another's, and given this engine's frames of Pedro it makes a Francisco to compare with: over four sentences to each of the 1995 languages, the old definition was 6.39 dB away from that and this one is 4.39.

The mechanism is mirrored, not shared: Spanish has its own `lang/spa/engine/voices.c`, because the 1995 engine keeps its per-voice data in differently named tables.  [SPANISH.md](SPANISH.md#a-voice-of-its-own-francisco) has what differed and where each of the three added fields had to be put.

He is called Francisco rather than Frank so that he is a Spanish name among Spanish names.  `Franco`, the obvious form, is taken: it is what the Italian DLL calls its Alex.  Federico is the Italian one, in French he is Fabrice (François is one of the DLL's own), who with `TVTTS_EXT_SPEAKERS` has Frank's tilt and both bandwidths too, and in German he is Frank again, which is a German name already.

## Voices that a caller makes

`tvtts_define_voice` makes a voice out of one of the library's, and the voice manager in the NVDA add-on is made on it.  Such a voice is a definition like Frank's, filled in from twenty-two settings.  The code is `src/tv_custom.h`, which every engine's `voices.c` includes, so that a setting means the same in all five; the names and the ranges are in `src/port/custom.c`.

The numbers go on from the library's own: 19 to 30 in track 21, four for each language, as the 1997 engine speaks for three.

| key | range | what it does |
| --- | --- | --- |
| `pitch` | 50 to 500 Hz | the voice's own pitch, where a pitch slider starts |
| `intonation` | 0 to 200% | how far the pitch moves about that; 0 is a monotone |
| `head` | 60 to 150% | the size of the head: every formant and its width divided by it, the fifth formant included |
| `breathiness` | 0 to 100% | how much of the voice is taken off it and given to noise (`noise`); past 25 the noise grows more slowly than the voice goes, so that a whisper is about as loud as the voice was |
| `aspiration` | 0 to 30 | `adj[12]`, which makes an H and the breath after a P, a T or a K louder, and leaves vowels alone |
| `brightness` | -90 to 90 | the tilt that is called breath: below 0 is darker and above it brighter |
| `friction` | 0 to 200% | how loud the noise of an S or an F is (`fric`) |
| `loudness` | 25 to 200% | the gain |
| `pulse` | 1 to 24 | track 18, which of the engine's glottal pulses it has |
| `open` | 1 to 16 | track 19, how many sixteenths of a period the pulse takes |
| `jitter`, `shimmer` | 0 to 15 | how uneven the periods are in length and in strength, which together are a creak |
| `f1` to `f4` | -50 to 50% | how far each formant is from where voice 0 has it |
| `f5` | 2500 to 6000 Hz | where the fifth formant is |
| `b1` to `b3` | -50 to 100% | how much wider each of the first three is than voice 0's |
| `b4`, `b5` | 150 or 100 to 716 Hz | how wide the fourth and the fifth are |

`head` is 100 for every voice in the library, whatever its formants, because it is a proportion of the head that the voice has already.

The ranges take in every voice there is.  They stop short of what the numbers could hold where more only made a voice howl or tear.

Four things are done for a voice that has been changed, and for no other:

* Its friction stays in the formants of the voice it was made from.  "What a short vocal tract costs", above, has why.
* The third formant is held to 25/32 of the band, the fourth is left out when it has been raised past the top of it, and the fifth is moved up out of the way of a raised fourth.
* A pulse that comes out shorter than any the engine has a table for gets the shortest of them.
* The source level and the sums in the filters are held to 16 bits where the original lets them turn over.  In a stock voice that is a click once in a long while, and in one with narrow formants near to each other it can feed itself and go on as a howl.

A voice with nothing changed has none of that, so it is its original exactly, clicks included.  Three voices have a moment that the last two would alter: Mauro, whose source level turns over at 11 kHz, and François and OpenTV's own Umberto, whose pulse is too short at 8 kHz when they are high and fast.

## The other language DLLs

All five are decompiled: American English, German, French, Latin American Spanish and Italian.  All five share the *voice* layout, and `tools/voicedump.py` reads them all, but English is not the same engine as the other four, and French is not quite the same as the other three.

### English is a different generation

| dll | linked | .text | .data | .bss |
|---|---|---|---|---|
| CGRM_DE | 1995-11-04 | 0x2bed0 | 0x1ef60 | 0x18398 |
| CGRM_FR | 1995-11-10 | 0x3188c | 0x198c0 | 0x19758 |
| CGRM_ES | 1995-11-29 | 0x2c248 | 0x24920 | 0x19628 |
| CGRM_IT | 1995-11-29 | 0x2cc80 | 0x25550 | 0x19948 |
| **CGRM_EN** | **1997-10-16** | **0x8a3f6** | **0xbbf50** | none |

The other four are all November 1995, within a month of each other, around 180 KB of code, and carry `.bss` and `.edata` sections.  English is two years later, three times the code, and has neither: it got a rewrite the others never received.

They confirm it by what they share.  Of the functions this project annotates in `CGRM_EN.DLL`, only 12-16% appear verbatim in `CGRM_ES.DLL`, and by module the figure is zero for every stage: stage 0 through 3, `synth.c`, `generate.c`, `engine.c` and `preformat.c` all score 0/n.  The four 1995 engines, on the other hand, share 40-47% of their code *with each other*, which is the same signature as two builds of one source: they are one family, compiled separately per language.  (That counts the runtime and the SAPI 4 plumbing.  Of the engine itself French shares the least by far, and has more in common with the 1997 one than they do; see [FRENCH.md](FRENCH.md#an-older-line).)

### What is shared is the synthesizer

The back end is common ground.  These are byte-identical between the 1997 English engine and the 1995 Spanish one:

* `g_syn8k_*` and `g_syn11k_*`, the resonator tables
* `g_param_max` and `g_default_params`, the 22 tracks' ceilings and defaults
* `g_hold_atten`

while `g_dur_rate`, `g_pause_rate` and the voice adjustment table are not.  So the Klatt cascade and its parameter model are the same design across both generations (the formulas in "The resonator tables are formulas" below describe either), and what differs is the language front end and the prosody and timing tables on top of it.

Adding Spanish therefore means decompiling the 1995 engine, not feeding Spanish data to this one.  It is a smaller engine than the English 1997 build by about two thirds, and the synthesizer understanding carries over, but the `Engine` struct layout, every address annotation and the whole front end would be new work.  (It was thought that one decompilation would cover all four, since they are one family.  It took four.)  Each has its own speaker names, and the roles line up by index: 0 is the baseline adult male, 5 is the one that is slowed (Grandpa Amos in English, "Opa" in German), and the last two are the female voices (Wanda and Julia, Petra and Marga, Madeleine and Jacqueline, Josefa and Isabel, Grazia and Licia).

| | voice 0 | voices | adjustment table |
|---|---|---|---|
| English | Peter | 10 | the baseline |
| German | Dieter | 10 | English, 3 rows changed |
| Italian | Piero | 10 | English, 3 rows changed |
| Spanish | Pedro | 10 | byte-identical to Italian |
| French | Didier | 10 | independently tuned |

German has a voice nobody was offered.  All ten are in `CGRM_DE.DLL`, but the function that makes the list of modes SAPI is shown goes round the names by the remainder after division by nine, where Italian and Spanish have ten, so the last one, Marga, is never put on it, and no SAPI 4 program could choose her.  `ESC[9V` in the text reaches her.  OpenTV offers her with the rest, under `TVTTS_EXT_VOICE`; see [GERMAN.md](GERMAN.md#what-the-dll-is).

How much they share matters when drawing conclusions from any one of them.  German, Italian and Spanish differ from the English adjustment table in exactly three of ten rows (6, 8 and 9); the other seven are byte-identical, and Italian and Spanish are identical to each other throughout.  French is the only one that was genuinely retuned.  Only two of its ten rows match any English row: the all-zero baseline, and Jérôme, who is Deep Douglas unchanged.  Its speed table also differs (160 wpm against 150, and 150 for the elderly voice against 120).  `TVTTS_EXT_SPEAKERS` puts the American numbers in its place, and docs/FRENCH.md has both.  It does the same for the three rows of the others, and has all four use the tilt and the fifth formant that their engines leave unread.  (It was put down here as having eight voices, because `tools/voicedump.py` took a name to be ASCII, and Jérôme's and François's are not.)

### What the 1995 engine kept, and what it reads

Now that Spanish is decompiled the comparison can go further than the adjustment table.  `python tools/voicedump.py --compare TruVoice/CGRM_EN.DLL TruVoice/CGRM_ES.DLL` walks the whole block field by field, and 277 of the 280 per-voice values are identical.  The layout is identical too: the same fourteen tables in the same order at the same offsets.

The three differing rows differ in exactly one of their fifteen columns each:

| voice | column | EN | ES | and so |
|---|---|---|---|---|
| 6, Melvin / Rogelio | `p19` | 8 | 10 | `par[19] = adj[14]`, written outright |
| 8, Wanda / Josefa | `p2+` | 15 | 21 | 6 more on track 2, to the same `0x6b` clamp |
| 9, Julia / Isabel | `F3%` | 21 | 17 | Isabel's third formant scales 4 points less |

Track 2 is the aspiration amplitude: `lang/spa/engine/prosody.c` turns it into `filt_coef[16]` through `g_par0_a`, and `lang/spa/engine/generate.c` mixes it in as `((noise * coef[16]) >> 15) + t`.  So of the three, the audible one is that Josefa is breathier than Wanda.  All thirteen tables after the adjustment block are byte-identical.

Three of those thirteen are also *dead*.  Every absolute address in a DLL's code carries a base relocation, and in both DLLs every relocation pointing into the voice block points at a table's first element.  Nothing reaches the block through a base pointer, and nothing outside `.text` points into it at all, so the relocations settle which tables the code reads:

| table | refs in CGRM_EN | refs in CGRM_ES |
|---|---|---|
| `breath` | 1 | **0** |
| `f4max` | 2 | **0** |
| `pitch_scale` | 2 | **0** |

`breath`, `f4max` and `pitch_scale` sit in CGRM_ES holding the English values and are read by nothing.  The 1995 engine was handed the voice block wholesale and wires up eleven of its fourteen tables.  Two cost nothing, being uniform even in English: `f4max` is 4090 for all ten voices and `pitch_scale` 32766.  `breath` is the real loss: it is the one of the three that varies by voice (0, 2, -80, -22, 11, -42, 26, -85, -85, -36, the same in both DLLs), so the Spanish voices are missing a spectral tilt that their own data describes (see "The tilt that is called breath").

### The resonator tables are formulas

`Synth_InitFilters` picks between two sets of resonator tables, one for 8 kHz and one for 11.025, and three tables of each set turn out to be computable.  Tables 6, 7 and 8 are a Klatt two-pole section in Q13:

```
t6[i] = round( 8192 * exp(-4*pi*i/Fs) )     pole radius r, i = bandwidth/4 Hz
t7[i] = round( 8192 * exp(-8*pi*i/Fs) )     the r^2 term
t8[i] = round(16384 * cos(2*pi*8*i/Fs) )    2*cos(theta), i = frequency/8 Hz
```

Those reproduce all 2120 values of both sets exactly, in CGRM_EN and in CGRM_ES, whose twenty tables and six resonator constants are byte-identical to English's anyway.  The zero crossing of table 8 lands on Fs/4 at both rates, which is what pins the 8 Hz step.

The tables do not cover three things.  `filt_coef[12]`, `[13]` and `[33]` are a fixed resonator, at 242 Hz with a 102 Hz bandwidth, that `Synth_Frame` never rewrites, and `syn_2038` implies the same 102 Hz independently.  Tables 0 to 5 are not per-rate but wideband against narrowband (the 8 kHz set substitutes in its first few entries), and tables 3, 4 and 5 and the constants `syn_203c`/`syn_2040` are set and never read at all.  Table 9 is mildly rate-dependent, 0.25% across the octave, with no exact formula found.

All of this was worked out for a 16 kHz rate that OpenTV computed from these formulas and then removed, after listeners found it did not sound good.  The generator that checked the formulas against both DLLs, `tools/gen_synth_hifi.py`, went with it and is in the history.

Measured since, the reason is that nothing but the resonators had been moved.  The last stage of the output, the tilt of a voice and the noise were all still tuned for 11 kHz, which left 3 to 5 kHz, where speech is clearest, 7 to 8 dB weaker than at 11 kHz.  The rates over 11 kHz that there are now leave the engine at 11025: docs/LIBRARY.md, "The wide-band filter".

## The other English builds

Three builds of the English engine exist, and they are two product lines rather than three versions:

| file | version | linked | interface |
|---|---|---|---|
| `CGRM_EN.DLL` | 5.0.0.51 | Oct 1997 | COM, SAPI 4, two exports |
| `TV_ENG32.DLL` | 5.1.0.16 | May 1997 | flat C, 24 `tts_*` exports |
| `TV_EN32P.DLL` | 5.1.0.15 | Feb 1997 | flat C, the same 24 |

`CGRM_EN.DLL` is this project's reference and is the newest by date despite the lower version: 5.0.x is the SAPI-wrapped line, 5.1.x Centigram's own.

The engine data is shared.  With relocations masked, 152 of the 208 data symbols this project names are byte-identical in `TV_ENG32.DLL`, and every one tested at its exact declared size matches: the voice adjustment table, `g_voice_pitch`, `g_voice_speed`, `g_dur_rate`, `g_pause_rate`, `g_param_max`, `g_default_params`, `g_hold_atten`, `g_stop_rel_kind` and the `g_pt_a*` phoneme parameter targets.  Where those last ones appear to differ it is only in their first four bytes, a self-link shifted by the relocation delta; the payload is untouched.  The code was recompiled and relaid out, so addresses are unrelated, but about half the functions this project annotates are still byte-identical once relocations are masked.

The flat-API builds lack two things: the COM entry points, so the harness cannot load them without new code, and the speaker names.  None of Sidney, Eager Eddie, Grandpa Amos, Wanda or Julia appears in either, in ANSI or UTF-16.  Those strings exist only in the SAPI build, which needs them for the mode-info block.  The ten voices and their parameters are identical regardless.

The flat API is good for documentation: `tts_SpeakPhoneme` is how the `ESC[1I` phoneme mode above was found, and the rest of the 24 name the operations the COM build hides behind interface slots.
