# French

The fifth decompilation, and the last of the 1995 family.  Every engine function
that any input has been seen to run is written and byte-exact, and the language is
in the library.  This file is the record.  It leans on docs/SPANISH.md for the 1995
engine and docs/ITALIAN.md for the tools and the method, and says only what is
French's.

## What the DLL is

`CGRM_FR.DLL` is "French TruVoice", version 2.0.0.12, LANGID 0x040c, which is
France.  Its PE timestamp is 1995-11-10 01:28:44, six days after the German
engine's and nineteen before the Italian and Spanish ones', and it has 846
functions.

It has ten voices and offers all of them.  Their names are in `.data` at
0x1004e71c, in code page 1252, and in the order of the voice tables they are:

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

`tools/voicedump.py` had said eight, because it took a name to be ASCII and two of
these are not.  The slots are a coincidence of numbering here: of the ten rows of
adjustments only two are any English voice's, Didier's, which is all noughts, and
Jérôme's, which is Deep Douglas's.  Italian, Spanish and German have seven.

## An older line

French shares less with the other three than they do with each other, and what it
has instead is partly the 1997 English engine's.

| against | SAME or LAYOUT | DIFF | NONE |
| --- | --- | --- | --- |
| Italian | 73 functions, 8,428 bytes | 73, 40,371 | 145, 54,302 |
| German | 58, 8,373 | 90, 40,221 | 143, 54,507 |
| Spanish | 63, 6,624 | 69, 40,261 | 156, 56,148 |

of 292 functions, 103,125 bytes.  More than half of French has no partner in any of
them, where Italian had a partner in Spanish for all but a few and German for two
thirds.  What is its own:

  * **Stage 1 is English's.**  `Lts_TestFeatures`, `Lts_MatchLeft`,
    `Lts_TestContext`, `Lts_MatchAffix`, `Stage1_Mark`: rules for letters as
    records of a left context, an output, a program of conditions and two masks of
    features, tried in order and each leaving features for the next, and lists of
    endings and beginnings that a word is tried without.  None of the other
    engines of 1995 has any of it, and the 1997 English has all of it.
  * **The tracks are written to at one place.**  Every other engine, English
    included, has a cursor for each of the twenty-two.  Here what a track remembers
    is how far back it may still be bent, and how it is to be drawn for a phoneme
    is a record of twelve fields (`struct Track`, `Tracks_Draw`).
  * **Stage 0's registers are the process's**, and not the engine's.
  * **Stage 3 is a function to a phoneme, or to a pair of them**, a hundred in all,
    where the others have tables.

And its text rules are the source of two of the others'.  The words that rules put
in a token's place are, in Spanish's table and Italian's, in the order French has
them, and where a word was never translated it is French: *tiret* and *minutes* in
both, *à* as well in Italian.  French's in turn has *milliarde* where Italian has
*milliardi*, and *Apostroph*, *Paragraph* and *Promille* among the names of the
characters, all of which are German.  So the text rules went from German to French
and from French to Italian and Spanish; and the stages that turn words into sound
are a line of their own, with the 1997 engine at the end of it.  That French was
*begun* first is not shown by any of this, and is not contradicted by it; that it
was finished before Italian and Spanish is.

## The object

Spanish's, with the tracks in front and 0x1b28 bytes long; what Spanish has below
its tracks is that much higher, and more as the scalars of stages 1 to 3 go by.
Stage 2's scratch state is from 0x8a34 to 0x98aa and the object ends at 0x98cb.
`lang/fra/engine/es_fr.shift`, `it_fr.shift` and `de_fr.shift` are the maps.  A
`StageCtx`, a `Token` and a `TextIn` are Spanish's.

Fields keep the names the Spanish C gave them.  What only French has is named by its
French offset: `d2_8ae4`, `s3_98aa`.

**The token flags are numbered differently again**, and the phoneme flag table is
five rows of 128 at 0x100506f0.

## From letters to sounds

A phoneme is one character: `@AEIOQUaeoqu` and the nasal `bcdi`, `BDGKPT`,
`CFJSVZr`, `LMNRn~`, `WYh`; then `x`, what comes out of a stop when it is let go, and
`w`, what is left of a vowel after a consonant at the end of a word.

Stage 0 leaves an accented letter as the letter and a digit -- 1 acute, 2 grave, 3
circumflex, 4 diaeresis, 5 cedilla -- and an apostrophe as `@`.  A word is tried
against, in order:

  * the exception lexicon, which as shipped is empty;
  * a dictionary of 1,179 words, packed five bits to a letter, with the accents as
    the five codes after Z, and six bits to a phoneme; 80 of them have no sounds and
    say only where the stress is;
  * the same, without an elided word in front (*l'*, *qu'*) or one of a dozen
    prefixes, twenty-one beginnings in all;
  * the dictionary again, without one of eighteen endings;
  * 224 rules, for whatever is left.

A word also gets a category -- article, pronoun, preposition, verb ending -- which is
most of what the dictionary is for.  `Stage1_Finish` settles the categories of two
words together, once the second has been read, and `Stage1_Phoneme` then goes over
the first: a `_` after a final consonant is one that is only spoken if the next word
begins with a vowel, and then at the front of that word; a schwa goes where three
consonants would not be left together; and the consonants that end *six*, *dix*,
*sept*, *neuf* are settled by what is counted.

## Stage 2

`stage2.c`, `length.c`, `contour.c`.  A word is accented or not by its category.  In a
run of fourteen words or more a comma goes in about the middle, before a word that
its category and its neighbours' allow, and in one of twenty-five, two.

A consonant's length depends on the cluster it is in, and first the cluster is
divided between two syllables: sixty-six pairs and eighteen triples can begin one.

The pitch is in hertz, as in Spanish: a line that falls by 36 across the phrase, up 8
at the last vowel of an accented word and 3 at the others.  A question climbs from its
last accented word on.  The ceiling is 240.

## What the original does by accident

These are reproduced:

  * **the recording depends on what was on the stack.**  The engine object is a local
    of the thread that runs it, and four things in it are read before anything sets
    them.  One, at 0x8ae0, says the sentence is a question, and is set when the end
    of the sentence is seen; a long sentence is begun on before that, with whatever
    the last one left, or, for the first, whatever was there.  `French.wav` can only
    be reproduced with it set to begin with (`tvh -m 0x8ae0=1`), and then is exact,
    111,980 frames.  Here it begins as nought, so the beginning of a first long
    sentence is spoken as a statement;
  * the length of the pause at a full stop or a comma means to be looked up by the
    speed, and is looked up by the length itself: 42, 8 and 19 hundredths always,
    until the speed is so high that it is something else;
  * a test on the category of a sentence's first word compares a byte with -1;
  * a *t* is looked for in the rules of a word's own mark;
  * the code for what an R does before a vowel is an empty function, called from two
    places.

The one lesson that was learned three times, that `je` and `jne` are not to be
trusted to memory, was acted on: stages 1 and 3 were written from pseudo-C in which a
tool had spelled every condition out.

## What was put right

Three things are not as the original has them, and are in the comparisons below as
differences or kept out of the inputs, because what the original does is not defined:

  * **letters that are all Roman numerals and are not one** -- *IL*, *DVD*, *MIDI* --
    and **a numeral with an e after it** -- *XXe* -- have nothing put into the buffer
    their number is said from, and are spoken as whatever is on the stack.  *De* after
    a king's name is another, *Louis De Funès*, and an empty token.  Here the first are
    words, the second are ordinals, and *Le*, *Ce*, *De* and *Me* are themselves;
  * phonemes can be written, after `ESC[1I`, and a byte over 127 or an X among them
    gets through by accident; at either end of a word that is fatal.  Here they are
    left out;
  * in the same place, a 2 after a space stresses the space, which then looks like a
    pause that was put in, and silence goes on for ever.  Here it stops.

`TVTTS_EXT_CAMEL` reads camel case as words, and makes *XI Xe* of *XIXe*; NVDA does so
itself before a driver is given the text.  The French layer puts such a one together
again.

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

`abi_fr` in `harness/tvh.c`, picked when the image holds the name `Didier`.  `-m`
puts a byte, or a range of them, into the engine object before it is constructed; with
the whole object filled with 1 or with 0xaa -- all but the two bytes that say what
class of phoneme the last one was, which index a table -- the C and the original still
agree, so what the resets leave alone is the same in both.

## What it was tested on

    difftest --lang fr --full             236/236 hooked
    difftest --lang fr --full --port      235/235, and --port64 the same
    tvh_hook_fr.exe -H none -U all        537/537
    reftest --lang fr                     111,980 frames, the same
    fuzz --lang fr, 8,500 inputs          no differences; 61 it cannot say itself
    fuzz --hook tv64.exe or tv.exe, 4,700 five differ: a # among phonemes, as above

The corpus is 34 inputs in `tests/corpus_fr/`.  `tools/fuzz.py`'s French words are out of
the dictionary, with endings put on them, and its abbreviations are the DLL's own 654.  It leaves
`#` out of phonemes now.

Over all 292 functions, 103,125 bytes, the corpus runs 5,909 of 7,324
blocks and the two together 6,674.  Five functions have never been entered by anything: `Track_FillMarked`,
which only a tone with no frequency of its own asks for, `Rule_Op77` and `Rule_Op82`,
which no rule in the tables does, `TextIn_PublishMode` and `TextIn_Error`.

## In the library

French is code `fr`, voices 22 to 32, SAPI LCID 40c.
`lang/fra/data/engine.tvdata` is its data, `lang/fra/port/` the layer that owns an engine,
and `harness/build.sh` compiles it all with every name prefixed `fr_`.  The names of the
voices are the first that are not ASCII, and `tvtts_voice_name` answers in UTF-8.

**Fabrice** is the eleventh voice, and is Frank: the same definition, over Didier.
François would have been the name, and is one of the DLL's own.

Of OpenTV's extensions, the rate one uses the last of the twenty-six rows there are and
then shortens what comes of it, least lengths and all, down to two frames, and the fine
one has what is in between (docs/LIBRARY.md); the pitch one
lifts the ceiling from 240 to 500; and the contour and floor ones are Spanish's.  Each is
off in the comparisons above.

## Rerunning it

    python tools/extract_data.py TruVoice/CGRM_FR.DLL \
                          lang/fra/data/engine.tvdata lang/fra/engine,lang/fra/port
    python tools/covrun.py --lang fr --full --decompiled
    python tools/reftest.py --lang fr
    python tools/fuzz.py --lang fr -n 5000
    python tools/fuzz.py --lang fr -n 5000 --hook build/check/tv64.exe
