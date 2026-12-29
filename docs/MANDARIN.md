# Mandarin

Mandarin is OpenTV's own.  An article said that Centigram showed Mandarin among its new technology; it published no research and no samples, and no copy has surfaced, so there is nothing to decompile.  What is here is built from the literature, and where that is silent, from Centigram's other engines.  The language is Putonghua, the mainland standard.

[`lang/cmn/research/sources.md`](../lang/cmn/research/sources.md) says what each number is from and the rules that keep the sources from contradicting each other, which is what went wrong with Japanese.  [`open_questions.md`](../lang/cmn/research/open_questions.md) is what is not settled.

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

Mandarin has no engine of its own.  A Mandarin synth is an English one with another way of speaking, as a British one is, so the rate, the pitch, the volume, the voices and the sample rates are the 1997 engine's.  Text becomes frames, 22 parameters every hundredth of a second, and the engine says them.

A word in Latin letters is English's to say, in the same voice, and there is no gap where the two meet: its frames are taken from the English engine and go into the same stream, so the synthesizer never stops.  A number is never English's: whatever stands beside it, it is said in Chinese, and so are dates, times, money, percentages, fractions, ranges, scores, telephones, units and sums.

A line of text that ends without a mark is a sentence if it is short, as in the other languages, which end one of fewer than forty characters with a full stop; and an empty line ends what is before it.  Their forty is in bytes, where a character of Chinese was two, and so it is twenty of them here.  A longer line goes on in the next, and between two characters of Chinese there is nothing where a space would be in English, since it is as often as not a word that is divided.

## The speech

Bo Shi's thesis (UCL, 1990) is a whole system by rule for a formant synthesizer, and most of this is that.  A syllable is an initial and a final, each a few *elements* in a row, 105 in all; an element has a target for each parameter, and where two meet, the one of higher rank says what the value is at the boundary and how long it takes to get there.  Tones are pieces of a cosine over the final.  How wide and how high goes by the prominence of the syllable in its word and by its place in the phrase.

These parts are not his:

* The bandwidths, the nasal zero and the loudness of noise are Centigram's.  Where Shi and Centigram describe the same sound they agree: his /s/ has its third formant's noise 25 dB under the top of the spectrum, and Centigram's English /s/ 23.  `tools/cmn_calibrate.py` solves for the engine's levels by measurement.
* The noise is at Peter's levels, and the engine gives the other voices more of it, in places where Mandarin's noise is and English's is not: their x, q and j were 2 to 7 dB over the same speaker's English sh, and the breath of p, t, k, c, ch and h the same over Peter's margin.  `tools/cmn_voices.py` measures them against English and looks for what brings each voice down to it, which is `zh_quieter` in `tvtts_cmn.c`.
* Lengths in a word or a sentence: his are of syllables said alone, and in words they are too long.  The initials are Feng's (1985), in sentences, which he quotes, and the finals are made shorter by as much.
* The third tone before another tone falls and does not rise, after Xu (1997).
* Pauses are Centigram's between sentences, and two thirds of that at a comma.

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
