# French

French is the fifth decompilation and the last of the 1995 family.  Every engine function that any input has been seen to run is written and byte-exact, and the language is in the library.  This file records what is French's own.  For the 1995 engine it leans on docs/SPANISH.md, and for the tools and the method on docs/ITALIAN.md.

## What the DLL is

`CGRM_FR.DLL` is "French TruVoice", version 2.0.0.12, LANGID 0x040c, which is France.  Its PE timestamp is 1995-11-10 01:28:44, six days after the German engine's and nineteen before the Italian and Spanish ones', and it has 846 functions.

It has ten voices and offers all of them.  Their names are in `.data` at 0x1004e71c, in code page 1252, and in the order of the voice tables they are:

| voice | name | wpm | pitch | the English voice in that slot |
| --- | --- | --- | --- | --- |
| 0 | Didier | 160 | 75 | Peter |
| 1 | Gustave | 160 | 65 | Sidney |
| 2 | Guillaume | 160 | 85 | Eager Eddie |
| 3 | Jérôme | 160 | 88 | Deep Douglas |
| 4 | Nicolas | 160 | 100 | Biff |
| 5 | Gaston | 150 | 85 | Grandpa Amos |
| 6 | Henri | 160 | 75 | Melvin |
| 7 | François | 160 | 96 | Alex |
| 8 | Madeleine | 160 | 194 | Wanda |
| 9 | Jacqueline | 160 | 175 | Julia |

`tools/voicedump.py` had said eight, because it took a name to be ASCII and two of these are not.  The English column only matches slot numbers.  Of the ten rows of adjustments, just two are an English voice's: Didier's, which is all noughts, and Jérôme's, which is Deep Douglas's.  In Italian, Spanish and German, seven are.  These are the DLL's own numbers, and OpenTV speaks with the American ones unless it is told not to; see [The speakers](#the-speakers).

## An older line

French shares less with the other three than they do with each other, and what it has instead is partly the 1997 English engine's.

| against | SAME or LAYOUT | DIFF | NONE |
| --- | --- | --- | --- |
| Italian | 73 functions, 8,428 bytes | 73, 40,371 | 145, 54,302 |
| German | 58, 8,373 | 90, 40,221 | 143, 54,507 |
| Spanish | 63, 6,624 | 69, 40,261 | 156, 56,148 |

That is out of 292 functions and 103,125 bytes.  More than half of French has no partner in any of them, where Italian had a partner in Spanish for all but a few functions and in German for two thirds.  What is its own:

  * Stage 1 is English's: `Lts_TestFeatures`, `Lts_MatchLeft`, `Lts_TestContext`, `Lts_MatchAffix`, `Stage1_Mark`.  A letter rule is a record of a left context, an output, a program of conditions and two masks of features.  The rules are tried in order, each leaving features for the next, and there are lists of endings and beginnings that a word is tried without.  None of the other engines of 1995 has any of it, and the 1997 English engine has all of it.
  * The tracks are written at one place.  Every other engine, English included, keeps a cursor for each of the twenty-two.  Here a track remembers how far back it may still be bent, and a record of twelve fields says how it is drawn for a phoneme (`struct Track`, `Tracks_Draw`).
  * Stage 0's registers belong to the process, not to the engine.
  * Stage 3 is a function for each phoneme, or for a pair of them, a hundred in all, where the others have tables.

French's text rules are also the source of two of the others'.  The words that the rules put in a token's place are in French's order in Spanish's table and in Italian's, and where a word was never translated it is French: *tiret* and *minutes* in both, and *à* as well in Italian.  French's table in turn has *milliarde* where Italian has *milliardi*, and *Apostroph*, *Paragraph* and *Promille* among the names of the characters, all of which are German.  So the text rules went from German to French and from French to Italian and Spanish, while the stages that turn words into sound are a line of their own, with the 1997 engine at the end of it.  None of this shows whether French was *begun* first, but it does show that French was finished before Italian and Spanish.

## The object

The engine object is Spanish's with the tracks in front, and they take 0x1b28 bytes, so whatever Spanish has below its tracks is that much higher here, and more as the scalars of stages 1 to 3 go by.  Stage 2's scratch state runs from 0x8a34 to 0x98aa, and the object ends at 0x98cb.  `lang/fra/engine/es_fr.shift`, `it_fr.shift` and `de_fr.shift` are the maps.  A `StageCtx`, a `Token` and a `TextIn` are Spanish's.

Fields keep the names the Spanish C gave them.  What only French has is named by its French offset: `d2_8ae4`, `s3_98aa`.

The token flags are numbered differently again, and the phoneme flag table is five rows of 128 at 0x100506f0.

## From letters to sounds

A phoneme is one character: `@AEIOQUaeoqu` and the nasal `bcdi`, `BDGKPT`, `CFJSVZr`, `LMNRn~`, `WYh`; then `x`, what comes out of a stop when it is let go, and `w`, what is left of a vowel after a consonant at the end of a word.

Stage 0 leaves an accented letter as the letter and a digit (1 acute, 2 grave, 3 circumflex, 4 diaeresis, 5 cedilla), and an apostrophe as `@`.  A word is tried against these, in order:

  * the exception lexicon, which as shipped is empty;
  * a dictionary of 1,179 words, packed five bits to a letter, with the accents as the five codes after Z, and six bits to a phoneme; 80 of them have no sounds and say only where the stress is;
  * the same, without an elided word in front (*l'*, *qu'*) or one of a dozen prefixes, twenty-one beginnings in all;
  * the dictionary again, without one of eighteen endings;
  * 224 rules, for whatever is left.

A word also gets a category, such as article, pronoun, preposition or verb ending, and the categories are most of what the dictionary is for.  `Stage1_Finish` settles the categories of two words together, once the second has been read, and `Stage1_Phoneme` then goes over the first.  A `_` after a final consonant marks one that is only spoken if the next word begins with a vowel, and is then spoken at the front of that word.  A schwa goes in where three consonants would otherwise be left together, and what is counted settles the final consonants of *six*, *dix*, *sept* and *neuf*.

## Stage 2

Stage 2 is `stage2.c`, `length.c` and `contour.c`.  A word is accented or not by its category.  In a run of fourteen words or more a comma goes in about the middle, before a word that its category and its neighbours' allow, and a run of twenty-five gets two.

A consonant's length depends on the cluster it is in, and first the cluster is divided between two syllables: sixty-six pairs and eighteen triples can begin one.

The pitch is in hertz, as in Spanish: a line that falls by 36 across the phrase, up 8 at the last vowel of an accented word and 3 at the others.  A question climbs from its last accented word on.  The ceiling is 240.

## What the original does by accident

These are reproduced:

  * the recording depends on what was on the stack.  The engine object is a local of the thread that runs it, and four things in it are read before anything sets them.  One, at 0x8ae0, says the sentence is a question, and is set when the end of the sentence is seen.  A long sentence is begun before that, with whatever the last one left, or, for the first, whatever was there.  `French.wav` can only be reproduced with it set to begin with (`tvh -m 0x8ae0=1`), and then it is exact, 111,980 frames.  Here it begins as nought, so the beginning of a first long sentence is spoken as a statement;
  * the length of the pause at a full stop or a comma is meant to be looked up by the speed, and is looked up by the length itself: 42, 8 and 19 hundredths always, until the speed is so high that it is something else;
  * a test on the category of a sentence's first word compares a byte with -1;
  * a *t* is looked for in the rules of a word's own mark;
  * the code for what an R does before a vowel is an empty function, called from two places.

One lesson had been learned three times, that `je` and `jne` are not to be trusted to memory, and this time it was acted on: stages 1 and 3 were written from pseudo-C in which a tool had spelled every condition out.

## What was put right

Three things differ from the original, because what the original does with them is not defined.  The comparisons below show them as differences or keep them out of the inputs:

  * letters that are all Roman numerals but are not a numeral (*IL*, *DVD*, *MIDI*), and a numeral with an e after it (*XXe*), get nothing put into the buffer that their number is said from, and are spoken as whatever is on the stack.  *De* after a king's name, as in *Louis De Funès*, is another case, and so is an empty token.  Here the first are words, the second are ordinals, and *Le*, *Ce*, *De* and *Me* are themselves;
  * phonemes can be written after `ESC[1I`, and a byte over 127 or an X among them gets through by accident, which is fatal at either end of a word.  Here they are left out;
  * in the same place, a 2 after a space stresses the space, which then looks like a pause that was put in, and the silence goes on for ever.  Here it stops.

`TVTTS_EXT_CAMEL` reads camel case as words, and makes *XI Xe* of *XIXe*, and NVDA does the same before a driver is given the text.  The French layer puts such a word back together.

## Where the original falls over

| input | in the original | here |
| --- | --- | --- |
| a pitch of nought, which `ESC[;p` asks for | divided by | not divided by |
| a phrase with no vowel in it | the number of them is divided by | likewise |
| a speed above 253 wpm | reads a length out of a floating-point number, and waits for ever for room for it | `TVTTS_EXT_RATE` |
| an accented letter or an X at the end of a word of phonemes | walks off the list | left out |
| a number or a `#` as a phoneme | indexes past a table, into stored addresses | the table's first row |
| a long number, or the words of one over a fraction or a decimal | the words overrun a buffer and the return address | bigger buffers |
| skim mode, `ESC[6f`, that drops a word, and an escape after the last pause | takes the next word from the list of free ones, and falls over | goes on from what is left |
| an escape sequence of twenty characters or more | the twentieth lands on the return address | a bigger buffer |

## The harness

The harness has `abi_fr` in `harness/tvh.c`, picked when the image holds the name `Didier`.  `-m` puts a byte, or a range of them, into the engine object before it is constructed.  With the whole object filled with 1 or with 0xaa, all but the two bytes that say what class of phoneme the last one was (they index a table), the C and the original still agree, so what the resets leave alone is the same in both.

## What it was tested on

    difftest --lang fr --full             236/236 hooked
    difftest --lang fr --full --port      235/235, and --port64 the same
    tvh_hook_fr.exe -H none -U all        537/537
    reftest --lang fr                     111,980 frames, the same
    fuzz --lang fr, 8,500 inputs          no differences; 61 it cannot say itself
    fuzz --hook tv64.exe or tv.exe, 4,700 five differ: a # among phonemes, as above

The corpus is 34 inputs in `tests/corpus_fr/`.  `tools/fuzz.py` takes its French words from the dictionary and puts endings on them, and its abbreviations are the DLL's own 654.  It now leaves `#` out of phonemes.

Over all 292 functions, 103,125 bytes, the corpus runs 5,909 of 7,324 blocks, and the two together 6,674.  Five functions have never been entered by anything: `Track_FillMarked`, which only a tone with no frequency of its own asks for, `Rule_Op77` and `Rule_Op82`, which no rule in the tables uses, `TextIn_PublishMode` and `TextIn_Error`.

## In the library

French is code `fr`, voices 34 to 50, SAPI LCID 40c.  `lang/fra/data/engine.tvdata` is its data, `lang/fra/port/` the layer that owns an engine, and `harness/build.sh` compiles it all with every name prefixed `fr_`.  The names of the voices are the first that are not ASCII, and `tvtts_voice_name` answers in UTF-8.

The eleventh voice, Fabrice, is Frank: the same definition, over Didier.  The name would have been François, but that is one of the DLL's own.  Sébastien, Michel, Jeannot, Margot, Timothée and Nadia come after him, the rest of TextAssist's voices; docs/VOICES.md has who they are.

Of OpenTV's extensions, the rate one uses the last of the twenty-six rows there are and then shortens what comes of it, least lengths and all, down to two frames, and the fine one fills in between (docs/LIBRARY.md).  The pitch one lifts the ceiling from 240 to 500, and the contour and floor ones are Spanish's.  Each is off in the comparisons above.

## The melody

`TVTTS_EXT_MELODY` replaces the engine's own contour, which is the one under "Stage 2" above.  The code is `lang/fra/engine/melody.c` and `tune.c`, and docs/LIBRARY.md says what is heard.  With the flag off, and in the hook build, none of it runs.

**What was wrong.**  Traced phoneme by phoneme, the engine puts an accented word's highest pitch on its first syllable and has no rise at the end of a group.  It ends a comma 2 to 4 semitones above the voice's pitch, which is where the middle of a sentence is.  A pause is drawn at 100 Hz, from `g_param_init`, whatever pitch stage 2 gave it, so that Didier, at 75, went up 3 semitones after a full stop and Madeleine, at 194, dropped 7.

**The groups.**  French is accented by the group of words and not by the word, with an accent on the last full syllable of the group and an optional one near its beginning (Jun and Fougeron).  The words are divided by the categories that stage 1 leaves on them.  An article, a pronoun, a preposition or an auxiliary belongs with what comes after, *pas* and the *vous* of *habitez-vous* with what comes before, and a group ends after a word of content if there are two or three syllables in it already.  The dictionary gives no category to *vers*, *entre*, *pendant* or the numbers, so `melody.c` has a list of those.  It also keeps the engine's own comma from landing inside *pendant que*, and a window that is too long is cut between two groups and not after whichever word is the fiftieth phoneme.

**The tunes.**  Rules give every group of a kind the same tune, and give each vowel one pitch that it stays on.  That is what made the engine sound mechanical, and a first version of this flag still did both, with better notes.  So the tunes are now a reader's.

They come from the SIWIS French Speech Synthesis Database, in which a professional reader says sentences from parliament and from novels.  For 3,337 of them the engine said the same sentence, the two were matched in time, and the reader's pitch was read off near the beginning, in the middle and near the end of every vowel.  2,147 were matched well enough to use.  `lang/fra/data/fr_tunes.txt` has the 2,561 groups that turned out to be of use, and no sound or text.  `tune.c` looks for groups that were in a place like the one wanted: as many syllables, the same kind of end, the same place in the phrase and in the sentence, words that begin at the same syllables.  From the sixteen nearest for each group it takes the ones that follow on from one another best over the whole phrase.  Nothing is left to chance, so a text is said the same way each time.

`track.c` then draws the pitch as a curve through those points, where the engine has a level for each sound and a short slope between two.  B, D and G pull the pitch down by a semitone and a half or so as they are said, and V, J and Z by one, which are also the reader's.  Where a word begins with the vowel that the last one ended in, as in *a appelé*, the engine drops the pitch by thirty hertz for a moment, and that is now a dip of two semitones.

A few things are still by rule.  The reader does not make much of a question, so a yes-or-no question has a low syllable and then a rise of its own on the last one, as Di Cristo and Hirst measured, and a question with a question word begins high and comes down: where the word is not at the end a fall is as common as a rise, and *Où habitez-vous ?* takes the fall.  A single syllable has a tune of its own, and a word by itself is said with a little less range.

| the end of | with the flag | without |
| --- | --- | --- |
| a statement | falls by 3 semitones within the last vowel, to 2 to 5 below the voice's pitch, and stays there | from 5 above to 7 below, by the voice |
| a phrase at a comma | 2 to 7 above, and most often going up | 2 to 4 above |
| a group | as the reader had it, up or down | nothing of its own |
| *Vous venez demain ?* | level with the pitch, then up to 10 above within the last syllable | a climb over the last word |
| *Où habitez-vous ?* | 9 above on *où*, then down to 2 below | the same climb |

**The loudness.**  The reader's voice sinks as a sentence ends, and the last vowel is 4 dB under the others, where the engine's is 1.  Before a comma it is 1 under, where the engine's is 1 over.  With the flag the last phrase loses 2 dB on the way and its last vowel 3 more, and a last vowel before a comma loses 3.  A question that rises keeps its level.

**How near it is.**  The engines said 420 sentences of the reader's that had been left out of the table for this, and the last group of each sentence is not counted.  "Before" is the first version of this flag, which went by rule.

| | the reader | with the flag | before | without |
| --- | --- | --- | --- | --- |
| groups that end a semitone or more above how they began | 44% | 46% | 99% | 27% |
| groups that end a semitone or more below it | 33% | 26% | 0% | 12% |
| how much one vowel differs from the last, in semitones | 3.1 | 2.8 | 2.8 | 1.2 |

The first two lines are what was wrong with the rules.  French is said to go up at the end of a group, and the reader does so less than half the time.  Doing it every time is a tune that repeats.

Measured on the sound, with the voice made as fast as the reader, the pitch is still 13% of the time in the recordings, 18% with the flag and 26% without.  It moves at 20, 15 and 11 semitones a second.  What is missing is mostly tremor inside single sounds: the reader's own pitch drawn through three points a vowel moves at 14.

The table cannot say which tune the reader would have taken for a given group, because that goes by what the sentence means.  Vowel by vowel, the changes in pitch follow the reader's with a correlation of 0.13, against 0.06 before and 0.08 without the flag.  What is chosen is something the reader did somewhere like it.

**The lengths.**  A vowel at the end of a group is about one and a half times a plain one, and at a comma or a full stop a little over twice.  The engine has 1.3, 2.0 and 1.75.  The other vowels are 5 hundredths shorter than they were.  Beaugendre and Lacheret-Dujour have 1.4 to 1.9 for the ends of groups, by how strong the boundary is, and 2.1 at the end of a sentence.  With `TVTTS_EXT_RHYTHM` on, the lengths are the ones under "The timing" below, and the melody gives only the pitch.

The sources are:

  * P.-E. Honnet, A. Lazaridis, P. N. Garner and J. Yamagishi, "The SIWIS French Speech Synthesis Database: design and recording of a high quality French database for speech synthesis", Idiap, 2017, under CC BY 4.0: <https://datashare.ed.ac.uk/handle/10283/2353>
  * F. Beaugendre and A. Lacheret-Dujour, "Automatic generation of French intonation based on a perceptual study and morpho-syntactic information", Eurospeech 1993: <https://www.isca-archive.org/eurospeech_1993/beaugendre93_eurospeech.html>
  * S.-A. Jun and C. Fougeron, "Realizations of accentual phrase in French intonation", Probus 14, 2002: <https://sunahjun.humspace.ucla.edu/pdf/Probus-French.pdf>
  * A. Di Cristo and D. Hirst, "Prosodic regularities in the surface structure of French questions", Lund 1993: <https://journals.lub.lu.se/LWPL/article/download/17208/15585/43766>
  * "Pragmatic effects on the sentence-final intonation of answered wh-in-situ questions in French", Journal of French Language Studies, for the questions that a word asks: <https://www.cambridge.org/core/product/F61DD67C99B5E8F83907628F0E41093F/core-reader>
  * P. Delattre, "Les dix intonations de base du français", The French Review 40, 1966, by way of the papers above

## The timing

`TVTTS_EXT_RHYTHM` replaces the lengths that `length.c` gives.  It is in `lang/fra/engine/rhythm.c`, and uses the same groups of words as the melody, whether or not the melody is on.  An exclamation is timed by it as well, though its pitch is its own.  With the flag off, and in the hook build, none of it runs.

**What was wrong.**  The engine works from the accent of each word, as English does.  A consonant that begins an accented syllable was about a third longer than the same one elsewhere, where in French speech the difference is 12 ms (Tzoukermann and Soumoy).  S, F and CH lasted half as long again as the vowels beside them.  The moment of silence after a T, a K or an S was taken out of the vowel that follows, so that vowel was the shorter for it.  And every silent *e* inside a word was spoken, so that *maintenant* and *samedi* had three syllables.  All of it was slow besides: 3.8 syllables a second at a voice's own rate, with the pauses left out, where the English engine says 4.9.

**The reader's lengths.**  They are from the recordings of "The tunes" above.  The Montreal Forced Aligner, with its French model, marked where every sound begins and ends in 3,337 sentences, given the sounds that the engine says in each.  In 3,137 of them its sounds and the engine's could be put side by side, which is 114,000 sounds with their lengths.

A length is a base of 79 ms, changed by what the sound is, by the sound on either side, by the kinds of the two after it and the two before it, by the place of its syllable in the group of words, by whether it begins or ends a word, by how many vowels the word still has, and by the place in the phrase.  Each of these has a number, 4,255 in all, and they were fitted together by least squares in the logarithm.  `lang/fra/data/fr_lengths.txt` has them, and no sound or text.  Fitted to four fifths of the sentences and tried on the rest, they account for 67% of how the reader's lengths vary, with a correlation of 0.82.  Decision trees, which can find what a sum cannot, did no better: 62% against 61% in an earlier form of the same test.

`rhythm.c` looks a phrase over before any of it is said, and gives each sound its sum.  Then:

  * Everything is 1.32 times as long as the reader has it, which is how slow the engine was, and is then played 1.55 times as fast ("The speed" below).
  * The numbers are averages, and averages differ less than what they are taken from.  So they are made a fifth larger, which leaves the correlation where it was.
  * No sound is longer than nineteen in twenty of the reader's of its kind.  The sum for a letter by itself would be, and the reader never says one.
  * Phrases of one, two and three vowels are quicker than others, by 28, 18 and 8 hundredths.  Most of them are the words of a menu.
  * An *e* has 52 hundredths of what the table has for it and the consonant before it together.  The aligner does not part the two well.
  * What is less than a frame is carried to the next sound, so that the total is right at every speed.

These are milliseconds at 150 words a minute, and how much they vary as a percentage of that, over 349 sentences.  The last two columns are the correlation with the reader, sound by sound, of the engine without the flag and with it:

| sound | without the flag | with it | the reader | | |
| --- | --- | --- | --- | --- | --- |
| vowels | 111, 36% | 79, 50% | 88, 52% | 0.46 | 0.76 |
| nasal vowels | 125, 37% | 102, 36% | 110, 37% | 0.44 | 0.71 |
| P, T, K | 107, 28% | 69, 28% | 78, 40% | 0.29 | 0.66 |
| B, D, G | 96, 29% | 65, 34% | 75, 40% | 0.41 | 0.76 |
| S, F, CH | 155, 23% | 114, 23% | 119, 31% | 0.38 | 0.69 |
| Z, V, J | 110, 33% | 83, 32% | 90, 37% | 0.49 | 0.75 |
| M, N, GN | 104, 28% | 65, 34% | 75, 46% | 0.43 | 0.72 |
| L | 90, 30% | 65, 47% | 74, 50% | 0.45 | 0.74 |
| R | 114, 26% | 70, 35% | 78, 38% | 0.26 | 0.72 |
| glides | 77, 28% | 53, 46% | 64, 50% | 0.39 | 0.81 |

All together the correlation goes from 0.49 to 0.78.  These sentences are among the ones that the table was fitted to.  Neighbouring vowels differed by 34 hundredths and now do by 39, and the reader's by 44.  What is left over is not tied to the pitch of the same vowel, which explains 1% of it, and most of it is likely to be how the reader happened to say that sentence.

**The stops.**  The reader is silent for 50 ms or more 1,840 times where there is no comma, for 130 ms in the middle.  How likely that is depends on what comes next and on how long it has been.  Before a verb or what goes with one, *et*, *mais*, *qui* or *que*, with seven syllables or more since the last stop and four or more to come, it is more than half, 56%, and nowhere else that can be told from the text does it come to half.  Those places have a stop of 120 ms, one in about every six of these sentences.  The sounds beside it have the lengths that the reader's have beside one.  A consonant that is lent across a place like that keeps it from having one.  At a comma the engine was silent for 290 ms, and is now for 190, where the reader is for 220.

**The speed.**  Published figures for people from Paris are 5.66 syllables a second in conversation and 6.15 reading aloud, with the pauses left out (in Avanzi, Dubosson and Schwab, who quote both).  The SIWIS reader is slower, at 5.2.  A French voice at its own rate now says 5.65, and with its pauses 210 words a minute, where an English one says 215 and the reader 200.

It is done as `TVTTS_EXT_FINE` makes fast speech (`src/tv_retime.h`): the same sounds are made and gone through 1.55 times as fast, pauses included, with the pitch and the formants where they were.  The other way is to have every sound made shorter.  Both were laid over the reader's recordings of 183 sentences, sound by sound, and the spectrum of the first is the more like the reader's: a correlation of 0.37 against 0.35, with a standard error of 0.006 on the difference.  Going through it that fast averaged the burst of a P with the silence before it, and little was left, so at this pace the loudest of what goes into a frame is kept.  Every consonant is within 1 dB of what it was at the slower one.

Every rate is as much faster than the voice's own as it was, so all of them are 1.55 times as fast as without the flag.  Below 120 the slow end is spread as in the other languages, so that 10 is still 10 words a minute.  Without `TVTTS_EXT_FINE` nothing can be gone through faster, so there the sounds and the pauses are made shorter, by as much.  Then, from about 270 words a minute, every sound is as short as the engine can have one.  Words by themselves are about a third quicker than without the flag, and take about as long as a menu's words do in English.

**The silent e.**  An *e* inside a word goes if one consonant is before it: *samedi*, *maintenant*, *développement*, *acheter*.  It stays in the first syllable (*petit*), after two consonants (*vendredi*, *appartement*), before L, R or N and a Y (*atelier*), and between two R's (*il adorera*).  Where two in a row could go, the second does (*devenir*).  *Parce que*, and *ce* and *je* after a hyphen (*est-ce que*, *puis-je*), lose theirs too.  An *e* that is written in phonemes is always spoken.

It was checked against the pronunciations in the French Wiktionary, by way of WikiPron, for the 2,851 words that have such an *e* and are in both lists.  1,374 of the ones that go are never spoken there and 101 may be either way; 13 are always spoken, *enregistrement* and *placebo* among them.  1,414 of the ones that stay are always spoken there, and 11 never.

The sources are:

  * M. Avanzi, P. Dubosson and S. Schwab, "Effects of dialectal origin on articulation rate in French", Interspeech 2012: <https://www.isca-archive.org/interspeech_2012/avanzi12b_interspeech.pdf>
  * M. McAuliffe, M. Socolof, S. Mihuc, M. Wagner and M. Sonderegger, "Montreal Forced Aligner: trainable text-speech alignment using Kaldi", Interspeech 2017, and its French model, `french_mfa`: <https://montreal-forced-aligner.readthedocs.io>
  * E. Tzoukermann and O. Soumoy, "Segmental duration in French text-to-speech synthesis", Eurospeech 1995: <https://www.isca-archive.org/eurospeech_1995/tzoukermann95_eurospeech.html>
  * WikiPron, French, broad transcription: <https://github.com/CUNY-CL/wikipron>

## The consonants

`TVTTS_EXT_CONSONANTS` changes how much noise twelve consonants have, and where it is, and stops the R from being rolled.  The noise is in `lang/fra/engine/noise.c` and the R in `sonorant.c`.  With the flag off, and in the hook build, none of it runs.

**What was wrong.**  The noise comes from one generator, which is the same code in every engine, and goes through six filters, from one at the second formant to one at about 4,900 Hz, with a way past them all.  Each phoneme has a level for the noise and one for each filter.  In the English, German, Italian and Spanish tables S, Z, T and D have the most in the filter at the top.  In the French ones it is off for them, and for everything else that is not CH or J, so nothing is left of an S but its lowest part.  The DLL does the same.  An engine for the telephone would have levels like these, since a telephone has no sound over 3,400 Hz to lose, but nothing in the files says that this is where they are from.

The stops were quiet for another reason too.  T and K are followed by a short phoneme, `x`, that has the burst and the breath after it.  `stop.c` has a case for a P with every vowel after it, and `Stage2_Releases` never puts an `x` after a P in front of a vowel, so none of them was reached.

**With the flag.**  These are the loudest 20 ms of each consonant between vowels, in decibels under the vowel, all frequencies together:

| consonant | the other engines | the engine's | with the flag |
| --- | --- | --- | --- |
| S | 3 | 22 | 3 |
| F | 16 | 19 | 17 |
| CH | 7 | 12 | 7 |
| T | 12 | 26 | 13 |
| K | 16 | 26 | 16 |
| P | 18 | 25 | 17 |
| Z | 8 | 8 | 8 |
| V | 11 | 13 | 10 |
| J | 12 | 8 | 12 |
| B | 10 | 21 | 13 |
| D | 16 | 23 | 18 |
| G | 14 | 15 | 12 |

"The other engines" is the average of the English, German, Italian and Spanish ones, of those that have the sound.  A Z has as much as it had, but 9 dB under the vowel at the top where it had 40.  No other engine but the English has a J, so its spectrum is half way from that of a French CH.  What the engine does to a level for the sounds beside it, such as less for a T before an *é*, it does to these.

A person's S is not this strong below 5,500 Hz, which is all that the synthesizer has.  In the recordings of "The tunes" above it is 19 under the vowel there, and has most of itself higher up.  The other engines put that part between 4,000 and 5,500 Hz, where it can be heard, and so does this.  An R after a P, a T or a K was 24 under, and is 16 now that what is before it has its noise; the reader's is 16.

Fabrice and the voices from TextAssist have a filter for hiss of their own, and it is applied to these levels as it is in the other languages.

**The R.**  The engine rolls an R that comes before a vowel.  `Phone_R` asks for it and `Track_Trill` does it: two frames as they are and two with the voice 18 parts in a hundred lower, which is some 10 dB, for as long as the R lasts.  That is 25 beats a second, a tongue's.  A French R is made at the back of the mouth, and the formants that the engine has for it are for that place.

With the flag there are no beats.  In *Marie* the R went up and down between 51 and 56 dB, and is now between 57 and 59.  Over nine words the most that it swelled was 8 to 12 dB in each voice, and is now under 4.

What was left was a dip of 12 dB for a twentieth of a second with little in it, which is how a tap of the tongue sounds.  In the SIWIS recordings an R between vowels is 7 dB under the vowel after it, and at the end of a syllable 9.  So one that is voiced is 4 dB louder than it was, or 2 after B, D and G, with its first formant at 500 Hz in place of 388 and its second half as wide.  It is now 9 dB under in both places.  After a P, a T, a K or another sound without voice, and at the beginning of a phrase, it only stops being rolled.

## The vowels

`TVTTS_EXT_VOWELS` changes what `Phone_Targets` reads for the formants of thirteen vowels and two glides.  The engine's own numbers are in the table at 0x10055c58, and `fr_vowel_formant` in `lang/fra/engine/vowel.c` has the ones that replace them.  All are in hertz, for a man's voice.

| sound | as in | the engine's F1, F2, F3 | with the flag | what was wrong |
| --- | --- | --- | --- | --- |
| `I` | si | 248 2372 2688 | 248 2164 3008 | F3 was next to F2, as in English; in French it is up by F4, which goes from 3600 to 3440 |
| `Y` | hier | 240 2348 2576 | 240 2204 2960 | the same |
| `U` | tu | 300 1668 2288 | 300 1780 2144 | F2 and F3 were 620 apart, and are nearly together in French |
| `h` | huit | 328 1548 2144 | 300 1764 2144 | it is `U`, but shorter |
| `e` | sept | 568 1900 2496 | 528 1780 2544 | too far forward |
| `A` | patte | 700 1468 2496 | 704 1420 2496 | a little too far forward |
| `Q` | deux | 500 1548 2096 | 388 1420 2256 | nearly as open as `q` |
| `q` | neuf | 572 1468 2368 | 520 1412 2384 | a little too open |
| `@` | le | 468 1316 2064 | 456 1420 2336 | F2 and F3 too low |
| `O` | dos | 448 796 2288 | 404 804 2304 | a little too open |
| `o` | note | 572 900 2336 | 520 1012 2400 | too far back, and by 200 more before an R |
| `i` | vin | 548 1700 2400 | 584 1548 2448 | too close to `e` |
| `d` | un | 500 1500 2496 | 604 1404 2400 | too close to `Q` |
| `b` | dans | 600 1196 2240 | 680 1004 2448 | too far forward |
| `c` | bon | 548 796 2192 | 476 756 2240 | too open, and too close to `o` |

The numbers with the flag are chosen from between the sources, which differ among themselves, and moved apart where two vowels would have come too close.  This is how far they are from each source on average, in bark, over F1, F2 and a third of F3:

| source | the engine's | with the flag |
| --- | --- | --- |
| Calliope's women, times 0.85 | 0.66 | 0.43 |
| Gendrot and Adda-Decker's men | 0.86 | 0.53 |
| the table in Wikipedia | 0.86 | 0.54 |
| Delvaux's nasal vowels | 1.52 | 0.73 |

*Un* and *vin* are as near to each other as they are for most speakers now.  Spoken by Didier and measured in the audio by linear prediction, the vowels have the formants that they were given.

A nasal vowel is still made with wide bandwidths and no nasal resonance of its own, which is how the engine makes it.

The sources are:

  * L. Georgeton, N. Paillereau, S. Landron, J. Gao and T. Kamiyama, "Analyse formantique des voyelles orales du français en contexte isolé", JEP 2012, which prints Calliope's values of 1989 for women, and says which formants come together in *i* and *u*: <https://aclanthology.org/F12-1019.pdf>
  * C. Gendrot and M. Adda-Decker, "Impact of duration on F1/F2 formant values of oral vowels", Interspeech 2005
  * V. Delvaux, "Timbre et nasalité vocalique : le cas du français", 2007, for the nasal vowels: <https://orbi.umons.ac.be/bitstream/20.500.12907/11641/1/DelvauxSubmission_11_2007.pdf>
  * "Formant" in the French Wikipedia, for its table of vowels, the schwa and the glides among them

## The speakers

`TVTTS_EXT_SPEAKERS` gives the ten voices the numbers of the American voices in their slots.  They are in `src/tv_own.h`, copied from `CGRM_EN.DLL`, and `g_american` in `lang/fra/engine/voices.c` puts them in order:

| voice | name | is now | pitch, was | pitch, is | wpm, was | wpm, is |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Didier | Peter | 75 | 85 | 160 | 150 |
| 1 | Gustave | Sidney | 65 | 50 | 160 | 150 |
| 2 | Guillaume | Eager Eddie | 85 | 125 | 160 | 150 |
| 3 | Jérôme | Deep Douglas | 88 | 73 | 160 | 150 |
| 4 | Nicolas | Biff | 100 | 129 | 160 | 150 |
| 5 | Gaston | Grandpa Amos | 85 | 89 | 150 | 120 |
| 6 | Henri | Melvin | 75 | 117 | 160 | 150 |
| 7 | François | Alex | 96 | 203 | 160 | 150 |
| 8 | Madeleine | Wanda | 194 | 208 | 160 | 150 |
| 9 | Jacqueline | Julia | 175 | 152 | 160 | 150 |

All fifteen columns of the adjustment row are the American ones: the formants and their widths, the roughness of the voice, its breath, and the shape of its pulse.  All 22 settings that `tvtts_get_voice_params` answers with are the same as the American voice's.

The French DLL also has three American numbers for each voice that its engine never reads: the tilt of the output, which docs/VOICES.md calls `breath`, and the place and the width of the fifth formant.  The engine of 1995 has one fifth formant for everybody, at 4380 Hz.  With the flag these are used as well, in the way that OpenTV's own voices use them, so Didier's fifth formant is Peter's, at 3970.

Over ten minutes of text each voice is as loud as the American one to within 2.5 dB.  Guillaume, Gaston, François and Madeleine would go past 16 bits now and then, as Alex does in English, and `TVTTS_EXT_LIMIT` holds them.

Fabrice has all of Frank's numbers with the flag.  Without it he has no tilt, where Frank's is -40, and his fourth and fifth formants are as the engine has them, where Frank's are 500 and 350 Hz wide and the fifth is at 3970 Hz.

Sébastien, Michel, Jeannot, Margot, Timothée and Nadia keep their own numbers, which were fitted to this engine from TextAssist's, and speak at 150 words a minute as they do in English.

## The words

`TVTTS_EXT_WORDS` puts right the words that the engine misreads.  It is in `lang/fra/engine/words.c` and `lang/fra/port/symbols_fr.c`, with its lists in `lang/fra/data/`.  With the flag off everything is the original's.

The faults were found by holding what stage 1 makes of the 60,000 commonest words against Lexique 3.83, and leaving out shades of a vowel, which speakers differ in.  The engine had 3,076 of them wrong and has 1,332 wrong with the flag.  Most of the rest are English words, foreign names and spellings that nobody expects an engine of 1995 to know.

**Verbs in *-ent*.**  The letter rules leave the ending silent after a pronoun, or after a word that lost an S to the liaison, and say it like *vent* otherwise.  *Les gens peuvent*, *les prix augmentent* and *ceux qui pensent* were all wrong.  A word in *-ent* is now a verb unless it is one of the two hundred in `fr_ent.txt`, and one in *-ment* is a noun or an adverb unless it is one of the hundred verbs there.  *Couvent*, *président* and some twenty more can be either, and are left to what the engine does.

**Words in *-ente*.**  An ending comes off before a word is looked up, and the dictionary has *vent*, *lent* and *différent* with no T, since it is silent.  So *vente*, *lente* and *différente* had none either, and *la vente est lente* was "la van est lan".  The T is put back when an E follows it.

**Single words.**  `fr_words.txt` has some 1,300 words and forms of verbs.  They include all of *venir* and *tenir* in *-ient*, the futures of *devoir* and *recevoir*, *fatigué* with a G, *secret* and *dessous* with a schwa, *quelque* with an open vowel, *peut* and *veut* with a close one, and the *-tions* and *-tiez* that are verbs.  A word there comes before the dictionary, and keeps the category that the dictionary gives it.  Computer words are there too, as French speakers say them.

**Tous.**  Its S is sounded when it means all of them, as in *ils sont tous là* and *merci à tous*, and not before what it counts, as in *tous les jours*.  The words around it decide: it is sounded at the end of a phrase, after *nous*, *vous*, *eux*, *être*, *avoir* or a verb that has a pronoun in front, and never before an article or a number.  *Les gens veulent tous partir* has no pronoun and is still missed.

**Smaller things.**  *Tel* and *app* are in the table of abbreviations, as *téléphone* and *appartement*, with no full stop asked for.  They are words now unless a number or a colon follows.  The letter œ was passed over, so that *cœur* was "cur", and is now o and e.  *Dix-huit* has a Z, *vingt-cinq* has a T and *quatre-vingt-cinq* has none, *vis-à-vis* has a Z, and *est* is the East after a hyphen, *à*, *de*, *dans* or *vers*.

**Signs.**  The engine is older than the euro and left its sign out, so *12,50 €* was "douze virgule cinquante".  *n° 5* was "enne o cinq" and *M. Dupont* "emme Dupont".  `lang/fra/port/symbols_fr.c` writes them out before the engine has the text.  A sum may have its sign on either side, its thousands apart, and k, M or Md before the sign, and what follows a stroke is "par": *15 €/h* is "quinze euros par heure".

*M.* can also be a letter at the end of a sentence.  It is *monsieur* before a name, before another initial, before *le* or *l'*, and before *et Mme*.  *C'est M. Il part.* keeps its letter, since *il* begins sentences, but *M. Le Pen* does not, since a second capital follows.  A sentence that ends in M before one that begins with a name is read wrong, and so is a middle initial, as in *John M. Smith*.  Without its point an M is always a letter, unless *et Mme* follows, because of *taille M*.

French is typed with a no-break space before ? ! : and ; and inside a number such as *12 500*.  The engine does not take it for a space, so *vous venez* had an S in the middle and *12 500* was "douze cinq cents".  It gets a plain one.

Lexique is by Boris New, Christophe Pallier and colleagues, <http://www.lexique.org>, under CC BY-SA 4.0.  The lists were written by checking against it, and the database itself is not in this repository.

After a change to a list, run `python tools/gen_words.py` and build.

## Rerunning it

    python tools/extract_data.py TruVoice/CGRM_FR.DLL \
                          lang/fra/data/engine.tvdata lang/fra/engine,lang/fra/port
    python tools/covrun.py --lang fr --full --decompiled
    python tools/reftest.py --lang fr
    python tools/fuzz.py --lang fr -n 5000
    python tools/fuzz.py --lang fr -n 5000 --hook build/check/tv64.exe
