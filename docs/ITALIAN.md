# Italian

Italian is the third decompilation and the second of the 1995 family.  Every engine function that any input has been seen to run is written and byte-exact, and the language is in the library.  This file records what was established, and how.  It leans on docs/SPANISH.md throughout, because nearly everything said there about the 1995 engine is true of this one too, and it says only what is different.

## What the DLL is

`CGRM_IT.DLL` is "Italian TruVoice", version 2.0.0.12, LANGID 0x0410.  Its PE timestamp is 1995-11-29 01:04:34, fifty-nine minutes before `CGRM_ES.DLL`, which is version 3.0.0.10.  The two have the same linker and the same seven sections in the same order at nearly the same addresses, with a `.bss` at 0x1002e000 in both, and Italian has 778 functions where Spanish has 766.

Its ten voices are in `.data` at 0x100496ec, in the same ANSI-then-UTF-16 form as every other engine's.  In the order the engine registers them, which is the order `tools/voicedump.py` prints, they are:

| voice | name | wpm | pitch | the English voice in that slot |
| --- | --- | --- | --- | --- |
| 0 | Piero | 150 | 85 | Peter |
| 1 | Sergio | 150 | 50 | Sidney |
| 2 | Giorgio | 150 | 125 | Eager Eddie |
| 3 | Mauro | 150 | 73 | Deep Douglas |
| 4 | Massimo | 150 | 129 | Biff |
| 5 | Armando | 120 | 89 | Grandpa Amos |
| 6 | Enzo | 150 | 117 | Melvin |
| 7 | Franco | 150 | 203 | Alex |
| 8 | Grazia | 150 | 208 | Wanda |
| 9 | Licia | 150 | 152 | Julia |

The pitch and speed tables are value for value Spanish's, and Armando is the one who speaks at 120, as Ezequiel is there.

## How much of it is Spanish

docs/SPANISH.md expected a great deal: "the same 1995 build as Spanish with the layout displaced in blocks".  `tools/xport.py` was written to measure that instead of assuming it, and the answer is less than hoped and more interesting.

`xport` pairs the functions of two engines and then compares each pair exactly, with only what a relink changes taken out: relocated addresses compare as "an address", calls out as "a call out", and branches by the instruction they land on.  Of Spanish's 766 functions:

| level | functions | bytes | |
| --- | --- | --- | --- |
| SAME | 564 | 66,457 | instruction for instruction identical |
| LAYOUT | 49 | 9,856 | identical but for a struct offset or a table size |
| REGS | 3 | 68 | identical but for which registers were used |
| DIFF | 97 | 56,011 | a partner, but not the same code |
| NONE | 53 | 37,836 | no partner |

That looks like a lot of SAME, but it is the wrong 564: the C runtime, and the SAPI layer nobody has decompiled.  Counting only the 225 functions Spanish has *written*:

| level | functions | bytes |
| --- | --- | --- |
| SAME, LAYOUT or REGS | 96 | 12,549 (14%) |
| DIFF | 77 | 43,420 (47%) |
| NONE | 52 | 36,532 (39%) |

So one byte in seven of the Spanish C is Italian C as it stands.

Many pairs are the same source, compiled differently.  The first comparison scored `Engine_NodeAlloc` (200 bytes in both, 77 instructions in both) as unrelated.  Side by side it is the same function with `this` in `esi` where Spanish has it in `ebx`, and one `pop` scheduled an instruction earlier.  A relink does not do that.  A compiler does, to source that differs somewhere, and it happens everywhere.  `Preformat_PutChar` tests `rd != wr` in one engine and `wr != rd` in the other.  `Phone_TestMask` is a member function in Spanish (`ret 0xc`) and a plain one in Italian (`ret`, and the caller cleans up).  Italian's `Stage0_Finish` makes a call Spanish's does not.  The two were built the same night from trees that are not the same tree.  Which is older is not settled.  Italian's version number is the lower, 2.0.0.12 against 3.0.0.10, but where the two differ in calling convention it is Italian that agrees with the 1997 English engine, and Italian's mode 4 announcements are translated where Spanish's are still in German.

So `xport` measures similarity with the register choice and the frame offsets taken out, and `REGS` exists as a level.  Thirty-six of the functions the corpus runs then score 0.95 or better against Spanish C that is already written (22 KB), and in nine of those the matcher can see no difference at all once the registers are taken out.

What is Italian's own is what one would guess: stage 1's spelling rules, stage 2's durations and intonation, the parameter tracks of stage 3, and the number grammar.  Sixty-five Italian functions have no Spanish partner at all.

## The object

The engine object is Spanish's, with twelve more bytes.  Every `Engine` field from Spanish's 0x448 up to the end of the parameter tracks is 0xc higher in Italian, and nothing below 0x448 moved: every LAYOUT pair agrees.  The twelve bytes went in between 0x438 and 0x448, among stage 3's scalars.  Past the tracks the two part company entirely.  Spanish's stage 2 keeps its scratch state from 0x8788 to 0x8838, and Italian's own runs to 0x8a24.  Italian also uses gaps Spanish leaves alone (0x388 to 0x3b8, 0x404 to 0x424).

`lang/ita/engine/engine.fields` was Spanish's file put through that rule, with everything past the tracks left out, and then filled in as Italian's stages 1 and 2 were read.  The field names still carry Spanish offsets (`s3_448` is at 0x454), because the Spanish C is what named them, except past the tracks, where they are Italian's own.

`TextIn`, `Token`, `Node`, `StageCtx` and the SAPI central object have not been seen to differ.

Token flags are numbered differently.  The 96-bit flag set a token carries is the same idea in both engines and a different enumeration: where Spanish's code sets flag 0x51, Italian's sets 0x58.  It is not a shift.  Read off the calls the two engines make in step to `Bits_Test`, `Bits_Set` and `Bits_Clear`, they are:

| Spanish | Italian | | Spanish | Italian | | Spanish | Italian |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0x02 | 0x02 | | 0x31 | 0x36 | | 0x49 | 0x4e |
| 0x07 | 0x07 | | 0x39 | 0x40 | | 0x4a | 0x52 |
| 0x0f | 0x0d | | 0x3e | 0x45 | | 0x50 | 0x57 |
| 0x13 | 0x12 | | 0x43 | 0x48 | | 0x51 | 0x58 |
| 0x14 | 0x13 | | 0x44 | 0x49 | | 0x52 | 0x59 |
| 0x18 | 0x17 | | 0x45 | 0x4a | | 0x53 | 0x5a |
| 0x19 | 0x18 | | 0x46 | 0x4b | | 0x54 | 0x5b |
| | | | 0x47 | 0x4c | | | |

Those are the ones seen at two sites or more, or as the cases of a switch.  A dozen more have been seen once, in functions not yet read through, and are left out until they have been.  Every flag in a function carried across is rewritten site by site from the Italian instruction that pushes it, not from this table; the table is what the sites add up to.  The rule tables are numbered by the same flags, so Italian's `g_rules_08` is the table its `Rule_Select` picks for flag 8, and has nothing to do with Spanish's `g_rules_08`, which does not exist.

The phoneme flag table is longer, and laid out differently.  Spanish's is four rows of 0x80 at 0x10058618, Italian's is six at 0x100546c8, and a question is not asked of the same row or the same bit.  "Does this punctuation restart the synthesizer" is bit 0x80 of row 3 in Spanish and true of `, . ?`; in Italian it is bit 8 of row 4 and true of `! . : ?`.  Each use has to be read at its own instruction, and `xsame` shows each, as a constant that differs.

Some functions changed calling convention.  `Phone_TestMask` and `Synth_ScaleParam` are stdcall in Spanish and plain cdecl in Italian, as they are in the 1997 English engine, and `Ramp_Fill`, `Stage0_Emit` and `Stage0_CharClass` pop a different number of bytes, so their prototypes differ too.  A prototype carried across unread would unbalance the stack of every C function that calls it, so these are checked for every pair before a declaration is trusted.

## The harness, and the recording

`harness/tvh.c` has a third row, `abi_it`, and picks it when the image holds the name `Piero`.  Every value in it is Spanish's put through the two maps `xport` writes (functions and data) and the 0xc rule.  `Engine_Init` was the one address that had to be found by eye: the disassembler ends it at the `jmp` into its second half, so it comes out 84 bytes long in one image and 300 in the other, and no measure of similarity pairs them.

`Italian.wav`, which sits in the repository's root folder but is not committed, is the real engine recorded through Balabolka saying *Salve. Questo è un esempio di sintesi vocale in italiano con TruVoice.*  `tools/reftest.py` reproduces it sample for sample (74,250 frames) as two `TextData` items, each spoken by an engine in its starting state.  One engine fed the whole line is 3,080 frames short, and a CRLF leading the second item, which is what the Spanish recording needed, gives 3,410 too many: Balabolka cut this one at the sentence.  So the oracle was validated for Italian on the first input it was tried with, which says the address row is right.

## The tree

`lang/ita/engine/` began as the 84 definitions `tools/port_sibling.py` kept from `lang/spa/engine/`: the ones at SAME, LAYOUT or REGS.  It rewrites each address through the maps, removes every other definition, and turns the annotation of anything it cannot place into a note, so that a reference to an unplaced symbol fails at link time instead of binding to a Spanish address in an Italian image.  The header says which of its declarations can be trusted.

`harness/build.sh` builds `build/check/tvh_hook_it.exe` from it, and `python tools/difftest.py --lang it --full` compares that against the original over `tests/corpus_it/`, which is `tests/corpus_es/` case for case in Italian: 205 configurations.

The first run passed 170 of 205, and the failures were all numbers, symbols and abbreviations.  Enabling one hook at a time named `Abbrev_Init` and `Abbrev_Find`: Spanish has 506 abbreviations and Italian has 731, and a table size is exactly what LAYOUT lets differ.  `xport` lists such differences, and those two functions were the only ones carried across that had one.

A tree that has been started is never regenerated.  `port_sibling.py --add` brings one definition across at a time, with whatever it leans on at the top level of its file.  `--prune` takes out what no annotated function reaches, which is how a file started from Spanish's sheds Spanish's OpenTV extensions, and `--rebind` annotates declarations the map has since become sure of.

## Reading one function through the other

A similarity score finds the pairs.  It cannot say that two functions do the same thing, and taking the registers out of the comparison, which is what finds the pairs, also takes out the one thing that tells `a - b` from `b - a`.  `tools/xsame.py` puts it back.  It lines two paired functions up and follows four things through every stretch that lines up:

  * registers: which register of one engine holds what which register of the other does.  A register that is written starts a new pairing, and one that is read has to be read through the pairing it was given.  A renaming passes, and a swapped operand does not.
  * the frame: every `[esp+n]` as an offset from the stack pointer on entry, so an argument is the same argument however many registers were pushed first, and locals have to pair off one to one.
  * constants of 0x100 or more that differ, less what the 0xc rule explains.  Smaller ones are never hidden from the alignment at all.
  * where it goes: calls, addresses, branches and the byte tables of switches have to lead to each other's partner.

What does not line up is printed as it stands, and those are the places to read.  It had to learn two things before it was any use, both of them ways the two compilers differ without the code differing.  `[ebp + edi]` is `[edi + ebp]`, and two instructions that do not depend on each other (two loads of two arguments, `add esi, 4` and `add ecx, 4`) come out in either order.  It re-pairs look-alike neighbours where that makes a disagreement go away, and only when the two could legitimately cross.

It is calibrated the only way such a thing can be: every pair `xport` calls identical passes with nothing found, `Abbrev_Find` is reported for its one constant, and `Preformat_PutChar` for writing `rd != wr` the other way round.  Of the nine functions the matcher scored 1.00 without calling identical, eight pass outright, and the ninth, `Bits_AnyIn`, has the two sides of an `&` the other way round.

Two functions that look alike do not make two addresses the same.  `Rule_Select` is a switch of twenty-one cases, each storing a different rule table.  The one case with a test in it comes fifth in Italian's and sixth in Spanish's, so the two lined up one case out, and the address map faithfully recorded twenty tables each paired with its neighbour's partner.  Nothing had used them yet.  The maps now say how each entry was established.  It is `sure` where two identical functions use it in step, and `checked` where `xsame --confirm` has read a differing pair through and found no register or frame slot out of place, or where the 64 bytes at the two addresses are the same bytes.  Anything else is only a likeness, and `port_sibling.py` binds only the first two.  Forty-six declarations in the tree lost their annotation when that went in.

The same pass pairs functions that share no code at all.  Five functions that line up cleanly all call Spanish's `Number_Words` at one point and Italian's `sub_1001f230` at the same point.  Spanish's is a 33-byte wrapper and Italian's is 392 bytes of its own, the similarity between them is 0.13, and they are the same routine.

## The thirty-six

All thirty-six functions that scored 0.95 or better against Spanish C are written, and with them `Synth_ScaleParam`, which one of them calls, and two of Italian's own.  What each needed:

| | functions |
| --- | --- |
| nothing: a renaming, or instructions in another order | 14 |
| a comparison written the other way round, same meaning | 2 |
| token flags renumbered, and nothing else | 11 |
| a switch on a flag: other cases, another byte table | 2 |
| a calling convention, its own or a callee's | 3 |
| a real difference in what it does | 3 |
| too differently scheduled for `xsame`; tested directly instead | 1 |

The three that really differ:

`Stage2_Adjust` is Spanish's with three things missing.  It does not keep the previous `s2_378`, it cuts a space at 0xff instead of 0x32, and on the way back it does not give a space with no level a level of 0x32.  Its three scratch fields are the first of Italian's stage 2 state to be placed, at 0x87f4 to 0x87fc.

`Stage3_Pause` asks the flag table its question in Italian's row and bit, and calls `Engine_StagePrev` where Spanish has the same test written out inline.

`Stage0_Finish` makes a call Spanish's does not, to a function Spanish does not have.  `Stage0_Sweep` goes through what stage 0 has finished and frees every node of type 2 or 3 whose character a 128-entry table does not allow, then a lone `&` if that is all that is left.  `Stage0_IsStray` is the test, and it indexes the table with the character sign-extended, so a character of 0x80 or more is answered by whatever bytes stand in front of the table.

`Synth_Generate` is the one `xsame` could not follow: 4 KB of fixed point in which one compiler kept in a register what the other kept on the stack, with fifty places that do not line up and no way to read one through the other.  It is tested the way Spanish's is instead.  `harness/unit_synth.h` is the suite `harness/unit_es.c` used to hold, moved out so that both harnesses include it.  It drives the original and the C with the same coefficients and compares the samples and the whole object afterwards.

    tvh_hook_it.exe -H none -U synth      537/537 identical
    difftest --lang it --full             205/205, 123 functions hooked

## The fourteen

The functions between 0.80 and 0.95 came next: `Prosody_Build`, `Stage3_Run`, the two tokenizers, `Rule_ClassifyToken`, `Stage3_LoadPhone`, `Stage1_Lexicon`, `Track_Emit` and six smaller ones.  `Stage3_LoadPhone` was written by hand from the listing, because its tables are laid out otherwise, and the rest were carried across and mended.  Nine inputs aimed at what they do went into the corpus with them, 26 to 34, which makes 232 configurations.

## What is Italian's own

The rest was read cold.

Stage 1 (`word.c`, `stress.c`, `letters.c`, `stage1.c`) shares nothing with Spanish's, which is one switch on the letter.  A word is looked up in two packed dictionaries, of 1,593 function words and 1,156 stems.  They are packed five bits to a letter, three letters to two bytes, with the stem's final vowel taken off and kept as its ending class.  If neither knows the word, it is looked up in a list of 682 words by where their stress falls, mostly imperatives with a pronoun on the end.  Then come rules for the stress, and 278 spelling rules written as strings: `1S,C,E,R,V=ts` is the C of -scerv-.  An entry can be a word with two readings, and which is taken depends on the categories of the two words before.  The exception lexicon, which Spanish ships full, is empty.

In stage 2 (`stage2.c`, `length.c`, `contour.c`), words carry a category, and the categories of neighbours decide which of them lose their stress.  Lengths are products of percentages, one for each rule that applies, over the part of a phoneme's length above its least.  Word-initial consonants are doubled where the word before asks for it (*raddoppiamento sintattico*), by 20 to 85 percent as the letter goes.  Pitch is in tenths of a semitone over a line that falls across the sentence, with a small state machine for the tones.  It is nothing like Spanish's one formula, which is why Spanish's contour extension has nothing to do here.

Stage 3 (`adjust.c`, `pair.c`) begins by looking the pair of phonemes up in a bit matrix.  A pair that is in it has numbers of its own and skips the general corrections.

The rules and the numbers (`rule.c`, `number.c`) turn numbers into words, make ordinals from cardinals the way Italian makes them, and handle fractions, dates with nothing between their parts, and abbreviations that agree with what they stand beside.

Two things came up in reading that are easy to get wrong twice.  `Stage2_Phoneme` tests an uninitialised stack slot.  What is there is always the same return address, so it reads a byte of its own code, and the answer is always no.  And `je` and `jne` are not to be trusted to memory: seven mistakes were found in stages 2 and 3 by running them, and every one was one of those read as the other.

## What the corpus can and cannot see

Thirty-two of the edits that make a function Italian's instead of Spanish's were undone one at a time, to see whether the corpus noticed.  It noticed eighteen.  The others are a constant taken from the instruction it belongs to, which is good evidence but not a test, or something with no effect that can be heard.

So there is a second test.  `tools/fuzz.py` makes its own inputs out of the engine's own dictionaries, with numbers, dates, abbreviations, stray bytes, escapes, mail headers and odd settings mixed in, and says each with the original and with the C.  The first 24,000 found the last of the seven, an inverted test that 232 configurations of the corpus had never reached:

    difftest --lang it --full             232/232 hooked
    difftest --lang it --full --port      231/231, and --port64 the same
    tvh_hook_it.exe -H none -U synth      537/537
    fuzz, 38,000 inputs since             no differences

The library's comparisons leave out one input, which adds to the user lexicon, and the library offers that only for English.

Over all the functions written, the corpus runs 5,400 of 6,759 blocks, and the two together 6,097.  Four functions have never been entered by anything: `Rule_Op77` and `Rule_Op85`, which no rule in the tables asks for, `TextIn_PublishMode` and `TextIn_Error`.

One difference is known between the library and the harness, and the harness is the one that differs from the original.  `ESC[nc` sets a context value, and `harness/tvh.c` puts it back to the host's after every step, which is what the 1997 SAPI layer does and the 1995 one does not.  The library keeps it.  Both 1995 engines are the same here.

## Where the original falls over

Three in a hundred of the fuzzer's inputs crash `CGRM_IT.DLL`.  A screen reader can be handed any of them, so the C does not crash on them, and this is what it does instead:

| input | in the original | here |
| --- | --- | --- |
| more than fifteen items between commas | the sixteenth's first word overwrites a count, and `Stage2_Breaks` walks off the list | the window ends before it |
| some words, *backspace* among them | a word category past the end of a table, and a wild pointer | in no group |
| a grave accent after an accented vowel, or more than twelve vowels after one | the spelling rules of the thirty-second letter | passed over |
| a fraction of a few dozen digits | the words overrun a 256-byte buffer | a bigger buffer |
| a 20-character escape sequence | its last byte lands on the return address | a bigger buffer |
| a long *From:* line in mode 4 | can overrun a 276-byte buffer | likewise |
| a word of more than 52 phonemes | overwrites stage 2's state; no effect that has been seen | a buffer of its own |

## What was put right

### The consonants of eight voices

Stage 2 has three percentages that go by the voice: two for a consonant and one for the vowel with the strongest stress (`g_len_voice_a`, `_b` and `_c`).  Piero has 100 for all three and Sergio 116, 156 and 79.  The other eight, from Giorgio to Licia, have 0, as if nobody had come back to fill them in.  A length is a least one and a percentage of what is above that, so those voices said most consonants as short as they can be said: a K was 30 ms where Piero's is 90, and a double B 50 where his is 150.  A sentence that takes Piero 4.9 seconds took them 3.9.

With `TVTTS_EXT_RHYTHM` a voice that has 0 has Piero's numbers, and takes as long as he does.  See `IT_V_LENGTH` in `lang/ita/engine/voices.c`.

### The timing: `lang/ita/engine/rhythm.c`

The engine has a length and a least length for each sound and takes percentages off for its place.  `TVTTS_EXT_RHYTHM` puts the lengths of people who read aloud in their place.  The melody is not touched: over 464 texts no sound, no stress and no pitch target differs with it on.

The measurements are of Multilingual LibriSpeech, which is LibriVox's volunteers reading books: 50 readers, eight minutes of each, six hours of speech without the pauses.  The Montreal Forced Aligner put the engine's own sounds on the recordings, and the boundaries were then looked for again near where it had them.  Double consonants were checked in a second way, by how long the sound between two vowels is quiet: a P, a T and a K came to 70 to 80 ms and the double ones to 110 to 125, within 10 ms of what the aligner said.

The readers say 5.3 syllables a second between pauses, in the middle, and half of them are between 4.5 and 5.7.  The engine said 5.1 at 150 words a minute and says 5.2, so its speed is what it was.  What it had wrong is how the time is shared out.  In the middle, in milliseconds, over 257 sentences that the model was not fitted to:

| sound | readers | was | is |
|---|---|---|---|
| vowel with the stress | 100 | 130 | 120 |
| vowel without it | 55 | 100 | 60 |
| P, T, K | 80 | 70 | 90 |
| the same, double | 120 | 170 | 140 |
| B, D, G | 60 | 70 | 70 |
| F, S and the sound of *scena* | 125 | 80 | 140 |
| the sounds of *ciao* and *gelo* | 115 | 130 | 120 |
| the same, double | 147 | 190 | 155 |
| L | 50 | 70 | 60 |
| M, N and L, double | 90 | 140 | 100 |
| the sounds of *sogno* and *figlio* | 120 | 160 | 130 |
| R | 40 | 40 | 40 |

The lengths of single sounds had a correlation of 0.38 with the readers', and now have 0.64.  A sound's length comes from what it is, the two sounds on either side of it, the stress of its word, and its place in the word and in the phrase.  `lang/ita/data/it_lengths.txt` has the numbers and says what each line is, and `tools/gen_lengths.py` makes the table that is compiled.  The model averages logarithms, which made an S too long and an E too short, so the number of each sound was then set to bring its average to the readers', over the same 257 sentences.

Three things are still the engine's:

* After *a*, *è*, *che* or a word with the stress on its last vowel, the next word's first consonant is held, as in *a casa*.  `Stage2_Doubling` makes it up to 85% longer.  The readers do hold it, by about a fifth, so half of what that function adds is kept.
* Sergio's consonants are longer than the others', and half of that is kept as well, which is what the engine's rules made of it.
* The rates.  A percentage is taken of what is above the least length, so fast speech is not as short as the percentage says.  A sound here changes with the rate as the engine's do, within three hundredths from 46 to 253 words a minute.

### The stress: `lang/ita/engine/better.c`

Italian writes an accent only on a last vowel.  Stage 1 has a dictionary of phonemes, a dictionary of stems, a list of 682 words and rules that go by the ending, and three things went wrong after those.

`Stage1_VerbEnding` works out where an infinitive, a gerund or an imperative with a pronoun has its stress, and its caller then tests the answer for being negative, which it never is.  So *mettersi* was "mettèrsi" and *andarsene* "andarsène".  `with_pronoun` does that work again, and its answer is used.  It has a short list of the verbs in *-ere* with the stress on the ending, and leaves a word alone that could be something else, such as *diversi* and *offerti*.

The rules count vowels from the end and take every vowel letter for one.  *Chiudi*, *squalo* and *audio* had the stress on a letter that only colours the sound beside it.  `tv_it_beside` moves it to that sound, but not in *paura* and *baule*, where the U is a vowel.

And many words simply have to be known.  `lang/ita/data/it_endings.txt` has the endings and words where the engine's rules are wrong, with a capital letter for the vowel that has the stress.  An ending is there if it puts right much more than it spoils, counted by how often each word is said.

The numbers here come from comparing the engine's phonemes with the pronunciations in Wiktionary, for the 20,000 of the 50,000 most frequent words that have one there.  Nothing was copied from it.  By how often each is said, 96.4% of them were right and 98.9% are; of different words, 86% and 98%.  Of all 81,000 words that have a pronunciation there, most of them rare, 79% were right and 92% are.

### Open and closed vowels

An E and an O with the stress are each two sounds, and no letter says which: *pesca* is a peach with one and fishing with the other.  `Stage1_Letters` has about twenty endings that make one open, and all else is closed, which was wrong in 10,200 of the 32,200 words of Wiktionary that have such a vowel.  Now it is in 1,500.  Some 1,000 endings and words in `it_endings.txt` settle it, and the longest that fits wins.  Without one the vowel is open when two or more syllables follow it (*telefono*, *medico*) or after the first letter of *uo* and *ie*, and closed otherwise.  The endings were found by counting.  Speakers from different parts of Italy differ on this, and what is here is the standard of the dictionaries.

Between two vowels the engine voices an S, *casa* with a Z, as the north does.  Dictionaries differ word by word, so that is left alone, except in words such as *reggiseno* where the S begins a part.

### Words: `lang/ita/data/it_words.txt`

These are mostly English words as Italians say them, and English names.  A pronunciation is written nearly as Italian is, and `tools/gen_words.py` makes the engine's phonemes of it.  A word is looked up after the engine's own dictionaries, because they also say what kind of word it is, and the melody goes by that.

### Numbers and signs: `lang/ita/port/symbols_it.c`

This runs on the text before the engine has it, and writes out what the engine read wrong:

* *1* before a noun is "un", "uno", "una" or "un'".
* The figures of a decimal after a comma, versions and addresses such as *192.168.1.1*, dates in figures, times after *ore* and *alle*, and fractions.
* Sums in euros, dollars and pounds, with their cents.
* Units, and degrees, which the engine took for ordinals: *20 °C*.
* Roman numerals before *secolo* and *guerra* and after a king.
* Abbreviations that the engine does not have, such as *S.p.A.*
* The sign and the points in an e-mail address and in the name of a file, *www*, *e-mail* and *Wi-Fi*, and the *.it* at the end of an address, which was "italiano".
* Short words in capitals.  The engine spells them, or finds the code of a province in them: *COME VA* ended in "Varese".  *TV* and *PC* are Treviso and Piacenza only in parentheses or after a comma.

The abbreviation table also has *sa* as the initials of a company, so "lui sa" ended in two letters.  `Rule_MatchAbbrev` passes over that one.

## In the library

Italian is code `it`, voices 68 to 84, SAPI LCID 410.  `lang/ita/data/engine.tvdata` is its data, `lang/ita/port/` the layer that owns an engine, and `harness/build.sh` compiles it all with every name prefixed `it_`.

The eleventh voice, Federico, is Frank's definition over Piero.  `Franco`, the obvious Italian for Frank, is the DLL's name for its Alex.  Italian has three tables by voice that Spanish does not, in stage 2, of which only the first two of ten entries are not zero, and he takes Piero's.  So do Rico, Umberto, Gianni, Rita, Timoteo and Wendy, who come after him, the rest of TextAssist's voices; docs/VOICES.md has who they are.

Of OpenTV's extensions, the rate one holds the row to the 26 there are and scales lengths past it, to 40% at 400 wpm, where the original reads a bit pattern as a percentage at 254 and all but stops.  The pitch one lifts the falling line's ceiling from 400 to the 500 that everything else allows.  The floor one is Spanish's.  Each is off in the comparisons above.

## Rerunning it

    python tools/xport.py TruVoice/CGRM_ES.DLL work/cgrm_es \
                          TruVoice/CGRM_IT.DLL work/cgrm_it \
                          --names lang/spa/engine,lang/spa/port \
                          --pins lang/ita/engine/xport.pins --out work/es_it
    python tools/xsame.py TruVoice/CGRM_ES.DLL work/cgrm_es \
                          TruVoice/CGRM_IT.DLL work/cgrm_it work/es_it --confirm
    python tools/covrun.py --lang it --full --decompiled
    python tools/fuzz.py --lang it -n 5000
    python tools/fuzz.py --lang it -n 5000 --hook build/check/tv64.exe

and read any pair with

    python tools/xsame.py TruVoice/CGRM_ES.DLL work/cgrm_es \
                          TruVoice/CGRM_IT.DLL work/cgrm_it work/es_it \
                          --names lang/spa/engine,lang/spa/port Stage3_Run
