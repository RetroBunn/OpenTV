# Mandarin

Mandarin is OpenTV's own.  An article said that Centigram showed Mandarin among its new technology; it published no research and no samples, and no copy has surfaced, so there is nothing to decompile.  What is here is built from the literature and from recordings of 130 speakers, and where those are silent, from Centigram's other engines.  The language is Putonghua, the mainland standard.

[`lang/cmn/research/sources.md`](../lang/cmn/research/sources.md) says what each number is from and the rules that keep the sources from contradicting each other.  [`open_questions.md`](../lang/cmn/research/open_questions.md) is what is not settled.

## What it is made of

| | |
|---|---|
| `lang/cmn/port/cmn_num.c` | numbers into characters, and Pinyin with its tones into syllables |
| `lang/cmn/port/cmn_text.c` | characters into words, words into syllables, and the tones that change in company |
| `lang/cmn/port/cmn_front.c` | syllables into the synthesizer's frames |
| `lang/cmn/port/tvtts_cmn.c` | a language of the library: pieces of text, escapes, marks, voices |
| `lang/cmn/port/cmn_tab.c` | tables, generated |
| `lang/cmn/data/lexicon.bin` | the dictionary, compiled, and built into the library |
| `lang/cmn/data/context.txt` | how a character with several readings is read by its neighbors, which goes into the dictionary |
| `lang/cmn/data/elements.txt` | the phonetic elements, which `cmn_tab.c` is made from |
| `lang/cmn/data/speech.txt` | how long the sounds are in a sentence and where the pitch goes, measured |
| `lang/cmn/data/spoken.txt` | the finals as they are in running speech, measured |
| `lang/cmn/data/latin.txt` | the sounds that words in Latin letters are said with, and the names of letters |

Mandarin has no engine of its own.  A Mandarin synth is an English one with another way of speaking, as a British one is, so the rate, the pitch, the volume, the voices and the sample rates are the 1997 engine's.  Text becomes frames, 22 parameters every hundredth of a second, and the engine says them.

A word in Latin letters is said with Mandarin's own sounds, and has no gap before or after it, since it is a word like any other to the front end.  It is not English, and is not meant to be: the voices have the same speakers as the American ones, and if they said English words with the English engine, *Peter* and *Wei* would be the same voice to anyone going through the list.  Text that is marked as English is said in English when a screen reader's automatic language switching is on.

How a word is pronounced is still asked of the English engine, as phonemes and not as audio, so its dictionary, its spelling rules and the words that you have added all count.  Each phoneme then becomes the nearest sound that Mandarin has.  A stressed syllable has the first tone, or the fourth at the end of a word, and the others are light.  A consonant that no vowel comes after is said by itself, without the short vowel that it is given when a name is written in characters.  Letters have the names that Mandarin speakers give them, and the voices' names have their tones.

A number is said in Chinese whatever stands beside it, and so are dates, times, money, percentages, fractions, ranges, scores, telephones, units and sums.

A line of text that ends without a mark is a sentence if it is short, as in the other languages, which end one of fewer than forty characters with a full stop; and an empty line ends what is before it.  Their forty is in bytes, where a character of Chinese was two, and so it is twenty of them here.  A longer line goes on in the next, and between two characters of Chinese there is nothing where a space would be in English, since it is as often as not a word that is divided.

## The speech

Bo Shi's thesis (UCL, 1990) is a whole system by rule for a formant synthesizer, and most of this is that.  A syllable is an initial and a final, each a few *elements* in a row, 105 in all; an element has a target for each parameter, and where two meet, the one of higher rank says what the value is at the boundary and how long it takes to get there.  A syllable said alone is all his, with its tone a piece of a cosine over the final.

These parts are not his:

* The bandwidths, the nasal zero and the loudness of noise are Centigram's.  Where Shi and Centigram describe the same sound they agree: his /s/ has its third formant's noise 25 dB under the top of the spectrum, and Centigram's English /s/ 23.  `tools/cmn_calibrate.py` solves for the engine's levels by measurement.
* The noise is at Peter's levels, and the engine gives the other voices more of it, in places where Mandarin's noise is and English's is not: their x, q and j were 2 to 7 dB over the same speaker's English sh, and the breath of p, t, k, c, ch and h the same over Peter's margin.  `tools/cmn_voices.py` measures them against English and looks for what brings each voice down to it, which is `zh_quieter` in `tvtts_cmn.c`.
* Pauses are Centigram's between sentences, and two thirds of that at a comma.

Words and sentences are measured, on AISHELL-3, which is 85 hours of Mandarin read by 218 people and free to use (Apache 2.0).  7,706 sentences by 130 speakers of a northern accent were cut into their sounds, 85,119 syllables, and these come from them:

* Lengths.  Each initial and final has a length of its own, and it is made longer or shorter by its neighbors, its tone, its place in the word and how near the end of the phrase it is.  The last syllable of a phrase is the longest.  At the voice's own rate OpenTV says 4.3 syllables a second, where the speakers say 4.4.
* Pitch.  Each tone has its shape at seven points of the final, which changes with the tone before it and the one after, and the whole sinks through the phrase.  A third tone inside a phrase is low and does not rise.
* Questions.  One that ends in *ma* has its end raised by some two semitones, and so has any other question that nothing else marks.  One with a question word in it, or with a verb and its negative, or that ends in *ba*, is not raised, since the speakers do not raise those.
* Finals in running speech.  The *i* and *u* that a final begins with go by much faster than in a syllable said alone.  26 finals follow the 20 men among the speakers in this, and most of those in their resonances too; the others did not gain by it and are Shi's.
* Consonants.  How strong the noise of *ch*, *c*, *t*, *p*, *zh* and *h* is, against the same voice's *sh* or *s*, and where the burst of *g* is.  The breath after *ch*, *c*, *t* and *p*, and *h* itself, are 6 dB softer than was measured, because they hissed.

For the finals and the consonants, speech recognizers helped to decide.  They heard several hundred sentences in all the voices with each change that the measurements asked for, and one that made syllables harder to understand was not kept.

## The dictionary

The dictionary has 112,609 words and 26,728 characters in 871 KB: CC-CEDICT's words and readings, with Unihan's for characters, and jieba's frequencies to find the words by.  Traditional characters are made simplified first, one by one, which is enough for all but 2,474 of the 73,214 words that differ, and those are in it as they come out.

On g2pM's test sentences, each of which asks one character that has several readings and most of them rare, it is right 96.72% of the time (10,254 sentences; nothing was tuned on them).

A character that stands alone and has several readings is read by the two characters before it and the two after.  What each of them is worth was learned from labeled sentences by `tools/cmn_context.py`, for the 37 characters where that is right more often than the commonest reading; *tune* and *adjust*, which are one character, went from 17 right of 73 to 62.

Tones change in company.  *One* and *not* change before the tone after them, except where *one* is a digit or means the first of its kind, and both are light between a verb and itself, as in *have a look*.  A third tone before a third becomes a second, in each word first and then from word to word through the phrase.

Against what 218 speakers said in the 24,773 test sentences of AISHELL-3, 96.2% of syllables are the same, sounds and tones.  Much of the rest is light syllables, which the standard has and many speakers give a tone; the standard decides those.

`lexicon.bin` is CC BY-SA 4.0, as CC-CEDICT is, and not MIT.  See NOTICE.

## The Python, and the checks

`tools/cmn_ref.py` and `tools/cmn_proto.py` are the same front end in Python, where it was listened to first.  `tests/cmn_check.py` holds the C to them: syllable for syllable and byte for byte, at both word widths.  `tests/zh_test.py` is the library as a host calls it.

    python tests/cmn_check.py
    python tests/zh_test.py

To make the dictionary again, the sources go in `work/dict` (`tools/cmn_text.py` says which) and then

    python tools/cmn_learn.py
    python tools/gen_cmn_dict.py
    python tools/cmn_context.py
    python tools/gen_cmn_dict.py
    python tools/gen_cmn_tab.py

`cmn_context.py` needs scikit-learn, and the dictionary to find the words with, which is why that is made twice.

They make the same files every time.
