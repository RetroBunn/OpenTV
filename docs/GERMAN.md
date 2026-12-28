# German

German is the fourth decompilation and the third of the 1995 family.  Every engine function that any input has been seen to run is written and byte-exact, and the language is in the library.  This file records what is German's own.  For the 1995 engine it leans on docs/SPANISH.md, and for the tools and the method on docs/ITALIAN.md.

## What the DLL is

`CGRM_DE.DLL` is "German TruVoice", version 2.0.0.14, LANGID 0x0407.  Its PE timestamp is 1995-11-04 03:35:05, three and a half weeks before the Italian and Spanish engines, and it has 834 functions where they have 778 and 766.

It has ten voices and offers nine.  Their names are in `.data` at 0x1004783c, and in the order of the voice tables they are:

| voice | name | wpm | pitch | the English voice in that slot |
| --- | --- | --- | --- | --- |
| 0 | Dieter | 150 | 85 | Peter |
| 1 | Horst | 150 | 50 | Sidney |
| 2 | Willi | 150 | 125 | Eager Eddie |
| 3 | Helmut | 150 | 73 | Deep Douglas |
| 4 | Klaus | 150 | 129 | Biff |
| 5 | Opa | 120 | 89 | Grandpa Amos |
| 6 | Heinz | 150 | 117 | Melvin |
| 7 | Fritz | 150 | 203 | Alex |
| 8 | Petra | 150 | 152 | Julia |
| 9 | Marga | 150 | 208 | Wanda |

The women are the other way round from the other engines, which have the higher of the two first.

Marga is not on offer.  The function that makes the list of modes SAPI is shown, at 0x10008350, has a case for each of the ten names, but goes round them by the remainder after division by *nine*, where Italian and Spanish divide by ten.  So the tenth case is never reached, and no SAPI 4 program ever sees Marga.  `Engine_SetVoice` agrees, and ignores any number above eight, where the others' ignore any above nine.  Everything else of the voice is there: name, pitch, speed, and a row of adjustments that differs from Italian's Grazia in one number of fifteen.  `ESC[9V` in the text reaches it.  Because the higher of the two women comes last here, she is the one who was cut.

`TVTTS_EXT_VOICE` puts the voice on offer.  With that flag alone, choosing it in the library is byte for byte what `ESC[9V` says in the original.

## How much of it is Italian

German owes less to Italian than Italian owed to Spanish.  Of the 277 functions written, against the Italian engine's:

| level | functions | bytes |
| --- | --- | --- |
| SAME or LAYOUT | 61 | 7,735 (9%) |
| DIFF: a partner, but not the same code | 112 | 52,296 (58%) |
| NONE: no partner | 104 | 30,014 (33%) |

Against Spanish, SAME or LAYOUT is 60 functions and 6,905 bytes.  Some of the DIFF ones are the same source compiled differently, which `xsame` read through as it did between Italian and Spanish.  The rest, with all of stages 1 and 2, the adjustments of stage 3 and the number grammar, were read cold.

## The object

The engine object is Spanish's, with the parameter tracks moved to the front.  The twenty-two track buffers are at offset nought, and everything else Spanish has below its tracks is 0x19ac higher, four less or four more as the stage contexts go by, because a `StageCtx` is 0x48 here and 0x44 in Spanish.  Stage 2's scratch state is at 0x1d34 and from 0x8854 to the end, stage 1's starts at 0x87b0, and the object is 0x895c bytes.  `lang/deu/engine/es_de.shift` and `it_de.shift` are the maps, which `tools/xport.py --shift` and `tools/xsame.py --shift` learned to read.

A `Token` is 0x40, four more than elsewhere, for two int16 fields at the end; a `TextIn` is 0xb0, with a word put in at 0x58.

Fields keep the names the Spanish C gave them.  What only German has is named by its German offset: `d2_88fc`, `s1_87b0`.

The token flags are numbered differently again, and the phoneme flag table is six rows at 0x10048f08 with its own assignment of rows and bits.  Each use was read at its own instruction.

The letters are seven bits wide.  German text is folded into the old German variant of ASCII before anything looks at it: `[ \ ]` are Ä Ö Ü, `{ | }` ä ö ü, and `~` is ß, with `^` beside it.  So a test for a capital runs to `]` and one for a small letter to `~`, throughout, and a bracket or brace in the text itself is dropped, because it would be read as a letter.

## Stage 1: taking words to pieces

Stage 1 is `word.c`, `morph.c` and `letters.c`.  A word is tried against these, in order:

  * the exception lexicon, which as shipped is empty;
  * a list of 1,614 whole words, packed five bits to a letter by first letter and length, with their sounds packed six bits each (`Word_Find`);
  * the same list, with an ending taken off;
  * dictionaries of 235 prefixes and first parts, 154 suffixes and 52 endings (`Morph_Split`), between which the word is cut wherever a syllable can begin, by 32 rows of consonants that can begin one and 80 that can end one;
  * rules, letter by letter, for whatever is left.

An entry in a dictionary of morphs carries its sounds and a little program of conditions on what stands before and after it: these letters, a vowel, the edge of a syllable, an onset that the dictionary allows.  `Cond_Step` runs it.  Before any of that, seven lists of words put a cut where the dictionaries would get it wrong: `ang-`, `ein-g`, and then what may come before -st- and -sp- and before a vowel (`Stage1_Cuts`).

Stress comes last.  Each part of a compound is prefixes, a stem and suffixes, and the high bits of a prefix's or suffix's entry say how it behaves: it takes the stress, sends it to the stem, or pulls it to the syllable before.  The first part gets the strongest.

The array a word is taken apart in is a global in the DLL, so two engines in one process could not spell at once.  Here it is the caller's.

## Stage 2

Stage 2 is `stage2.c`, `length.c` and `contour.c`.  Lengths are products of percentages, as in Italian, but with other percentages.  The pitch is in hertz, as in Spanish: a line that falls by 30 across the sentence, accents of 50, 30 or 20 on it, and after the last of them a fall in steps or a climb of 30 or 40.  So `TVTTS_EXT_CONTOUR` has the same work to do as in Spanish.  A vowel with the strongest stress is said as two.

## The rest

Stage 3's adjustments (`adjust.c`) are one function apiece on the three phonemes the stage holds.  Numbers (`number.c`) run together, as German's do: *dreiundzwanzig*, *zweitausendsechsundzwanzig*, in the seven-bit spelling, and the spelling rules say them.  Stage 0 is Italian's machine, with eight registers of flags that its rules set and test.

## The harness

The harness has `abi_de` in `harness/tvh.c`, picked when the image holds the name `Dieter`.  `German.wav`, which sits in the repository's root folder but is not committed, is the real engine recorded through Balabolka saying *Hallo. Dies ist ein Beispiel für Sprachsynthese auf Deutsch mit dem TruVoice-System.*  `tools/reftest.py` reproduces it sample for sample, 66,990 frames, as two `TextData` items.

Two registers are pinned.  `Stage2_Breaks` reads a table of rows past its end when the speech is slow.  What is there is its caller's saved EBP and EDI, which hold whatever the host had in them, since nothing in between touches either.  So the oracle's audio depended on how the compiler of *this* file used its registers.  The harness now calls `Engine_Step` with both as nought, which is as right as anything, and the C adds nothing.  The other languages are the same either way.

## What the original does by accident

These are reproduced:

  * a morph of one letter has no room for the count that says which of its vowels is stressed, and `Stress_Set` takes a byte off the stack instead.  What is there is the top byte of the register `Stage1_Spell` kept the word's last letter in, which is nought, unless that letter was ä, ö, ü or ß: then it is an address, 0x10 at the top, and the part of the word loses its stress;
  * the rule for *ch* means to look at the letter three along for a t, and looks at the next one;
  * the rule for *y* loses the wrong one of two pointers at the end of a word;
  * the fraction *eine halbe* writes its *eine* into a buffer that is then started again;
  * `Stage1_Allophone` asks a question of a field of the node that nothing writes, so a pause it would put in is never put in.

A lesson was learned here for the third time: `je` and `jne` are not to be trusted to memory.  Every mistake found in the logic of what had been read cold was one read as the other.

## What it was tested on

    difftest --lang de --full             236/236 hooked
    difftest --lang de --full --port      235/235, and --port64 the same
    tvh_hook_de.exe -H none -U all        537/537
    reftest --lang de                     66,990 frames, the same
    fuzz --lang de, 12,000 inputs         three differ: the stress byte above
    fuzz --lang de, 11,500 since          no differences
    fuzz --hook tv64.exe, 6,000           no differences

The corpus is 34 inputs in `tests/corpus_de/`.  The library's comparisons leave out one of them, which adds to the user lexicon, and the library offers that only for English.  `tools/fuzz.py` is Italian's fuzzer with German words, taken from the packed list and the dictionaries of morphs and joined the way German joins them.

Over all 277 functions, 90,045 bytes, the corpus runs 5,436 of 6,768 blocks, and the two together 5,947.  Five have never been entered by anything: `Rule_Op78`, `Rule_Op85` and `Rule_SayNumber`, which no rule in the tables asks for, `TextIn_PublishMode` and `TextIn_Error`.

## Where the original falls over

Fewer than one in a thousand of the fuzzer's inputs crash `CGRM_DE.DLL`.  A screen reader can be handed any of them, so the C does not crash on them, and this is what it does instead:

| input | in the original | here |
| --- | --- | --- |
| 240 phonemes and no end of a word among them | stage 2's window ends at nothing, and it walks off the list | the window ends there |
| a window that ends on a stress mark that is then taken out | its end is never met, and it walks off the list | the end moves back by one |
| a long number, or the words of one over a fraction or a decimal | the words overrun a buffer and the return address | bigger buffers |
| a long *From:* line in mode 4 | overruns a 276-byte buffer | likewise |
| an escape sequence of twenty characters or more | the twentieth lands on the low byte of the return address | a bigger buffer |
| a word of the list longer than its letters | the array of letters, 50 of them, is written past | 96 |

The escape is kept out of the fuzzer's inputs, because the original does not always crash on it: sometimes it goes on from somewhere else.

## What it said wrong

German's rules take a word to pieces, by lists of beginnings, endings and parts of 1995, and then read the pieces by letter.  Measured against a dictionary of German with its pronunciations, by how often each word is said in film subtitles, 93.5% of the words had the right sounds and the right stress.  With `TVTTS_EXT_WORDS` 98.5% have.  Of words picked at random, most of them long and rare, it was 70% and is 78%.  With the flag off the engine is what it was.

### Rules: `lang/deu/engine/better.c`

| what | was | is |
|---|---|---|
| holt, hört, plant, sucht | a short vowel, by the two consonants | cut before the T, and long |
| Kopfstütze, Hilfstür | *st* and *sp* cut in the wrong place | cut where the second word begins |
| abgeben, Absicht | an unstressed and long *ab-* | short, with the stress |
| passieren, Studierende, telefoniert | the stress on the first syllable | on *-ier-* |
| technischen, politisch, italienisch | the same | before *-isch* |
| B, D and G before an ending | hard in some words that keep them soft | by what follows |
| S between vowels, CHS, CH after another consonant | by position alone | by the word's parts |

A cut in the wrong place spoils a word that was right, so every rule has a list of the beginnings that it leaves alone.  Of 24,000 random words about eighty got worse, nearly all of them rare compounds, and 2,100 better.

### Words: `lang/deu/data/de_words.txt`

The list has the word, the kind of endings it can take and its phonemes.  A star is a noun or an adjective, a plus a verb, so `handy*` has *Handys* in it and `passier+` *passierte*.  `tv_de_word` looks a word up by its letters and `tv_de_own` puts the sounds in place of what the rules made of it.  The rules are asked all the same, because they also know which kind of word it is, and with that how much of the melody it gets.  They leave marks for the parts of a word and for a second stress, and those stay where the sounds allow it.

German makes most of its words by putting two together, so a word of the list also counts where it is a part of a longer one, as *Status* is in *Statusanzeige* (`tv_de_parts`).  That is only done where the rules have a cut on both sides of it, for words of four letters or more, and never for the English words that are also German ones, such as *Date* and *Star*.  The words of NVDA's German translation were checked too, and what was wrong there is in the list: *Fokus*, *Grafik*, *Überschrift*, *Braille*.

To add a word, write it with its phonemes, run `python tools/gen_words.py` and build.  The list was written for OpenTV by hand and checked against the dictionary, which is not in the repository.

### Numbers and signs: `lang/deu/port/symbols_de.c`

| text | was | is |
|---|---|---|
| Seite 1, 1 Datei | ein, ein Datei | eins, eine Datei |
| in 1 Stunde | in ein Stunde | in einer Stunde |
| 1 Million | ein Million | eine Million |
| 0,5 and 3,14 | Komma fünf, drei Komma vierzehn | null Komma fünf, drei Komma eins vier |
| am 24.12.2026 | three numbers | am vierundzwanzigsten Dezember 2026 |
| 24.12. | 24 Uhr 12 | vierundzwanzigster Dezember |
| 3. Oktober, beginning a line | drei, a full stop | dritter Oktober |
| das 3. Kapitel | das dritter Kapitel | das dritte Kapitel |
| 5,50 € | fünf Komma fünfzig | fünf Euro fünfzig |
| 20 °C, 10 m² | zwanzig C, zehn M | zwanzig Grad Celsius, zehn Quadratmeter |
| 20-30, 5 x 3 | two numbers, the letter X | bis, mal |
| 1.2.3, www.beispiel.de | no points | with "Punkt" |
| Ludwig XIV., Kapitel IV | letters, or a word | der Vierzehnte, vier |
| u. a., i. d. R., o. Ä., MwSt. | letters | the words |
| DER MANN IST DA | three words spelled | the words |

A *1* agrees with the noun after it, by its ending and by lists.  After a word that it names, such as *Seite* or *Kapitel*, and where no noun follows, it is "eins".  A number with a point at the beginning of a line is an ordinal only before a month or a word that is usually numbered, such as *Kapitel* or *Klasse*, because it is more often the number of an item in a list.  Years, times, fractions and the abbreviations that the engine knows are left to it.

## The timing

The engine has a length and a least length for each sound and takes percentages off for its place.  `TVTTS_EXT_RHYTHM` puts the lengths of people who read aloud in their place (`lang/deu/engine/rhythm.c`).  The melody is not touched: over 429 sentences no sound, no stress and no pitch target differs with it on.

The measurements are of Multilingual LibriSpeech, which is LibriVox's volunteers reading books: 90 readers, eight minutes of each, nine hours of speech without the pauses.  The Montreal Forced Aligner put the engine's own sounds on the recordings.  Its German model lets a V, an H, a D, an R and the sound of *ach* be a single step of 10 ms, and most of these except the D came out at that, which no one can say.  So the boundaries were looked for again within 120 ms of where it had them, with 25 ms or more to a sound.  Those then came to between 45 and 100 ms, and the boundaries between all the other sounds stayed where they were, in the middle, and moved 12 ms on average.

The readers say 4.9 syllables a second between pauses, in the middle, and half of them are between 4.5 and 5.5.  The engine says 5.0 at 150 words a minute.  So nothing is made faster here, as it is in French and Spanish.  What the engine had wrong is how the time is shared out.  In the middle, in milliseconds, over 472 sentences that the numbers were not made from:

| sound | readers | was | is |
|---|---|---|---|
| long vowel with the stress | 120 | 120 | 130 |
| long vowel without it | 70 | 110 | 70 |
| short vowel with the stress | 80 | 90 | 80 |
| short vowel without it | 55 | 70 | 60 |
| diphthong with the stress | 150 | 110 | 170 |
| the last vowel of *bitte* | 40 | 60 | 40 |
| the last vowel of *Vater* | 75 | 120 | 70 |
| P, T, K | 70 | 110 | 70 |
| F, S, *sch*, *ch* | 110 | 70 | 120 |
| Z | 120 | 160 | 140 |
| L | 45 | 80 | 40 |

The lengths of single sounds had a correlation of 0.34 with the readers', and now have 0.70.  A sound's length comes from what it is, the two sounds on either side of it, the stress of its word, and its place in the word and in the phrase.  `lang/deu/data/de_lengths.txt` has the numbers and says what each line is, and `tools/gen_lengths.py` makes the table that is compiled.  Pauses are what they were.

## The vowels and the R

The recordings that the timing is from also say where the vowels are.  Forty of the readers are men, and their first two formants were measured in the middle of each vowel by linear prediction, and Dieter's in the same way.  All of Dieter's but the long *ö* are within two standard deviations of theirs (the long *u* only where it is steady, because it takes long to get there after a consonant), and the first formant is mostly within 15%.  In Hz, in the middle of the forty:

| vowel | readers | Dieter |
|---|---|---|
| *ie* | 290, 2174 | 325, 1997 |
| long *e* | 376, 2013 | 357, 1903 |
| long *a* | 721, 1276 | 659, 1170 |
| long *o* | 400, 843 | 390, 888 |
| long *ü* | 303, 1736 | 285, 1593 |
| long *ö* | 375, 1508 | 370, 1321, and now 1511 |

The table has the second formant of the long *ö* at 1,300 Hz.  `TVTTS_EXT_VOWELS` puts it at 1,500 and the third at 2,224 (`tv_de_formant` in `lang/deu/engine/phone.c`).  The rest are left alone.

So is the R.  `Track_Trill` makes it flutter, as it does in French, where that was taken out.  Here it swells by 2 to 4 dB, and in the middle reader more than a third of the R's of 60 ms or longer have two beats or more in them.

## In the library

German is code `de`, voices 17 to 33, SAPI LCID 407.  `lang/deu/data/engine.tvdata` is its data, `lang/deu/port/` the layer that owns an engine, and `harness/build.sh` compiles it all with every name prefixed `de_`.

The eleventh of them is called Frank here too, because Frank is already a German name, where Francisco, Bernard and Federico had to be found.  So the library has two Franks, told apart by their language: a name is unique within a language but not across languages.  The German Frank is the same definition, over Dieter.  Karsten, Hans, Jonas, Rita, Timo and Wendy come after him, the rest of TextAssist's voices; docs/VOICES.md has who they are.

Of OpenTV's extensions, the rate one holds the row to the 26 there are and scales lengths past it, and the pitch one lifts the line's ceiling from 400 to the 500 that everything else allows.  The contour and floor ones are Spanish's, and the voice one is for Marga.  Each is off in the comparisons above.

## Rerunning it

    python tools/extract_data.py TruVoice/CGRM_DE.DLL \
                          lang/deu/data/engine.tvdata lang/deu/engine,lang/deu/port
    python tools/covrun.py --lang de --full --decompiled
    python tools/reftest.py --lang de
    python tools/fuzz.py --lang de -n 5000
    python tools/fuzz.py --lang de -n 5000 --hook build/check/tv64.exe
