# Mandarin: the sources, and what each one settles

Started 2026-11-30. Decided that day: Shi (1990) is the primary source, and the language
is Putonghua, the mainland standard. What is unsettled is in `open_questions.md`.

Since 2026-12-28 words and sentences are measured on recordings, AISHELL-3's, which has a
section below. Shi is the source of the sounds and of a syllable alone.

There is no Mandarin TruVoice to decompile, so this is built from the literature, as
Japanese was. Japanese went wrong in a particular way: some two dozen papers, each on its
own speakers and in its own condition, and a number taken from whichever had one. The
rules below are about that. The papers themselves are not in the repository; only this
file and `open_questions.md` are tracked.

## The rules

1. **One source for each kind of number, named before its numbers are read.** The table
   below says which. A paper goes into this folder only when it has a row there.
2. **The primary source wins.** A second one may fill a blank that the first leaves. It
   may not correct it, and it is never averaged with it.
3. **What crosses from one speaker to another is a relation, never a value.** If a second
   source has to be used, it is a ratio or a difference within that source that is taken.
4. **Every number carries its speaker, sex, condition and page.** Isolated syllables and
   sentences are different conditions; so are a male speaker and an average of both.
5. **Every number carries what kind of thing it is.** A target that is approached, a value
   that is reached, and a locus that is only pointed at are not interchangeable. Japanese
   /t/ was wrong for mixing two of them.
6. **What the papers do not say, Centigram's own engines do.** Levels, bursts, bandwidths
   and the voice source were settled five times over by the people whose synthesizer this
   is. That was not available to Japanese, which came before most of the decompilations.
7. **What a listening test has passed outranks what has only been measured.**
8. **No number is taken from a scan's text layer.** Tables come out of it with their rows
   shuffled. They are read off the page.

## The primary source

**Bo Shi (1990), *A Speech Synthesis-by-Rule System for Modern Standard Chinese*,
PhD thesis, University College London.** 395 pages, hosted by the university at
<https://discovery.ucl.ac.uk/id/eprint/10107628/>. Copyright is the author's.

It is the whole of what is wanted by one author: a formant synthesizer driven by rule, in
Holmes, Mattingly and Shearme's form, which is a target, a share of the boundary, and a
transition length inside and outside for each parameter of each sound. Appendix A prints
the table for every sound.

- Segments: one native male speaker (PCT), all 1,265 syllables, in isolation (§4.2.1),
  then adjusted by ear against his recordings.
- Tone and intonation: a second native male speaker (CJ), words and sentences (§5.3.4).
- Durations, of a syllable alone: PCT again (Tables 4.2.3-2 and 5.2.2-3, and the citation
  length on p. 247). This is what the thesis's own system uses, for everything.
- Durations in running speech: the initials are Feng's (1985), six speakers saying words of
  two syllables in a sentence (Table 5.2.2-1, p. 212). The finals are the citation length
  made shorter by what Feng's initials are shorter than PCT's, 2401 ms to 3155. That is a
  ratio, by rule 3. Svantesson's finals (p. 216), in a sentence too, come to the same length.

  The first prototype had the lengths of syllables alone in words and sentences, against
  rule 4, and this page said it was Feng's that were used. They were heard to be too long on
  2026-11-30. None of the three is used any more: see AISHELL-3.
- Tested: ten listeners, open response (Table 7.2-1, p. 297). Wrong: 10.9% of initials, 3.7%
  of finals, no tones. Real speech in the same room: 3.0% and 3.4% (p. 296). He puts the
  errors down mostly to nasal endings and aspirated affricates (p. 319).

So it is three speaker groups and not one, but each has a job of its own and they meet
only where the author made them meet, in a system that was then tested.

What it does not settle:

- **Amplitudes.** His are for a parallel synthesizer, in which each formant has a level of
  its own. Frequencies, durations and transitions carry over; levels are rule 6.
- **Aspirated affricates and nasal endings**, his own weak points. See Wu and Xu below.
- **Characters.** His input is Pinyin.

Appendix A is transcribed in `shi1990_appendix_a.txt`, which is not tracked: it is his
table, whole. What the engine has a use for is in `lang/cmn/data/elements.txt`, which is. All 105 elements were read off the page images, and the 5,355 numbers then
counted page by page against the scan's text layer. The two never give different values;
some numbers are missing from the text layer, or have lost a digit, where the scan is
smudged.

Appendix E lists his programs. Where the prose leaves something open they settle it; where
the two differ the prose is followed, being the later, and `open_questions.md` says so.

## Which source for what

| what | source | standing |
| --- | --- | --- |
| vowels, finals, initials: formants and transitions | Shi 1990, ch. 4 and app. A | decided |
| durations, a syllable alone | Shi 1990, §5.2.2, §5.4.1 | decided |
| durations, running speech | AISHELL-3, `speech.txt` | decided 2026-12-28 |
| the four tones and the neutral one, a syllable alone | Shi 1990, §5.4 | decided |
| tones, coarticulation and intonation in sentences | AISHELL-3, `speech.txt` | decided 2026-12-28 |
| formants of 26 finals in running speech | AISHELL-3, its men, `spoken.txt` | decided 2026-12-28 |
| how strong one consonant's noise is against another's | AISHELL-3, its men | decided 2026-12-28, for 13 elements |
| pauses | Centigram's, and Shi's proportion for a comma | decided |
| words in Latin letters: which sound for which | Xinhua's table, and the nearest sound where it has none | decided 2026-12-28 |
| the tones of those words | stress to tone, Wu 2006 and Glewwe 2021 | decided 2026-12-28 |
| the names of letters and their tones | Ding et al. 2017 for A, B, H, N, O and T | decided 2026-12-28 |
| aspiration of stops and affricates | Wu & Xu 1987 | decided; fills a blank |
| levels, bursts, bandwidths, voice source | Centigram's engines | decided |
| characters to Pinyin | see below | decided |
| which reading is standard | the 1985 *Putonghua yidu ci shenyin biao* | proposed |

**Wu Zong-ji & Xu Yi (1987)**, "Aspirated vs. nonaspirated stops and affricates in Standard
Chinese", ICPhS 11, vol. 5, 209-212. Read in full on 2026-11-30. One male and one female
Beijing speaker. Mostly figures, so it is used for a rule and not for values, and the rule
was tested on listeners with a synthesizer: before an open vowel an aspirated affricate is
its own friction and then an /h/; before its own high vowel it is the friction made longer.

**Xu Yi (1997)**, "Contextual tonal variations in Mandarin", *Journal of Phonetics* 25, 61-83,
<https://www.homepages.ucl.ac.uk/~uclyyix/yispapers/Xu_JP97.pdf>. Eight male speakers, born
and raised in Beijing; /mama/ in sentences. Used for one thing, the third tone before
another tone, which the thesis leaves out. It agrees with the thesis where both speak: the
four tones alone last 247, 273, 349 and 214 ms, which against the fourth are 1.15, 1.28,
1.63 and 1, where Shi's formulas have 1.10, 1.29, 1.70 and 1.

It is not used now, since the sentences measured on AISHELL-3 have it: a third inside a phrase
falls and stays down in them too.

## AISHELL-3

Shi, Bu, Xu, Zhang and Li (2020), "AISHELL-3: A Multi-speaker Mandarin TTS Corpus and the
Baselines", <https://arxiv.org/abs/2010.11567>, from <https://www.openslr.org/93/>. By Beijing
Shell Shell Technology, under the Apache License 2.0. 85 hours at 44.1 kHz, 218 speakers, with
what each syllable was said as. Read, and not talked; no punctuation is given.

It is one source for one condition, a sentence that is read, and it has nothing to say of a
syllable alone. The sentences used are 7,706 of its test part, by 130 of the speakers that it
calls northern: 85,119 syllables with a pitch, 86,969 with lengths.

- **Edges**: the Montreal Forced Aligner 3 with its Mandarin model (CC BY 4.0), given syllables
  and not words, and then found again to 5 ms by models of each sound trained on the first cut.
- **Lengths**: the logarithm of each is a sum of what each thing adds, by least squares, with
  every speaker's speed taken out. On sentences that were left out the sums have a correlation
  of 0.75 with initials and 0.68 with finals; what OpenTV had was 0.52 and 0.26.
- **Pitch**: Praat's, in semitones from the middle of each speaker's voice and divided by the
  speaker's own spread, at seven points of each final, fitted in the same way. 0.78 on sentences
  left out. Where a last fourth or light tone goes into creak it is put at the speaker's lowest.
  The range is 3.1 semitones, which is that of a lively speaker; the median has 2.6 and what
  OpenTV had was 4.1.
- **Questions**: 95 that end in *ma* have their last syllable 1.9 semitones up, 837 with a
  question word have theirs 0.7 down. A question that only its mark says is one cannot be told
  in a corpus with no marks, and is taken to be like *ma*.
- **Formants**: the 20 men, 6,882 syllables in 619 sentences, beside OpenTV saying the same
  sentences, both by Praat, so that what the measuring does wrong it does wrong in both. The
  finals' parts were moved until the two agreed. *Ong* has only its timing from them, *o* and
  *uen* go a third of the way, and the middle of *ing* was set by hand at what was measured,
  since the fit reached for it by a target that no vowel has.
- **Noise**: the same recordings, in four bands. By rule 3 it is only how each consonant stands
  to the same speaker's *sh* (or *s*, for *c*, since what is above 5.5 kHz cannot be had here).
  All of OpenTV's noise is stronger against its vowels than the speakers' is, by 15 dB or so.
  That is Centigram's way with every language, and it is kept. The breath of *t*, *p*, *c*,
  *ch* and *h* is 6 dB under what this gave, which hissed more than before and was no clearer.

**What decided** where the measured value and the one that was there differed was whether it was
understood: two recognizers of other people's making, sherpa-onnx's small Zipformer and
SenseVoice, heard some hundreds of sentences with each, and what did not help was left as it was.
So the formants of *ong*, *u*, *er* and the vowel of *shi* are Shi's, where measuring formants
through a nose or round lips goes wrong, and so is the noise of *x*, *q*, *j*, *k*, *b* and *d*.
Neither recognizer nor recordings are here.

What it came to, in characters that they got wrong. The 680 sentences are from the text of the
corpus's training part, which nothing here was fitted to or chosen on, in all 17 voices. The
speakers are for comparison, with 255 other sentences, since theirs were not to hand:

| | the first | the second |
| --- | --- | --- |
| what was there, 3.5 syllables a second | 15.1% | 12.1% |
| the same, as fast as what is here now | 21.8% | 13.8% |
| what is here now, 4.3 a second | 12.5% | 12.2% |
| the speakers | 3.0% | 3.7% |

A point either way is chance. So the first understands it better, and the second as well as
before, a quarter faster. Neither says how natural it is. The pitch and the lengths were not
chosen by them, but by how near they come to the speakers.

## Words in Latin letters

Decided on 2026-12-28: they are not the English engine's to say, since its voices are the same
speakers and could not be told from these. They have Mandarin's sounds, and these say which:

- **Xinhua's table** for writing English names in characters (*Names of the World's Peoples*, as
  given in Wikipedia's "Transcription into Chinese characters", read 2026-12-28). It can use only
  the syllables that have a character, so it has *ji* for *kee* and *di* for *tee*. Where it goes
  that way, `latin.txt` keeps the consonant and the vowel that are nearest, which the front end
  can put together. It also gives every consonant a vowel, *si* for an *s* at the end, and
  `latin.txt` does not.
- **Stress**: a stressed syllable has a high tone, and a falling one at the end of a word: Wu
  (2006), and the experiment of Glewwe (2021), "The phonological determinants of tone in English
  loanwords in Mandarin", *Phonology*, <https://doi.org/10.1017/S0952675721000154>. Only the abstracts were to be had. What they have for
  syllables with no stress was not, and those are light here.
- **Letters**: Ding, Zhang, Liu and Huang (2017), "A Preliminary Phonetic Investigation of
  Alphabetic Words in Mandarin Chinese", Interspeech, <http://dx.doi.org/10.21437/Interspeech.2017-876>.
  16 speakers from Shandong said A, N and O in the first tone every time in Chinese sentences and
  T 84% of the time, B in the fourth 99%, and H mostly in two syllables. The other letters were
  not asked about: they are what English calls them in Mandarin's sounds, in the first tone.

What was decided by a recognizer, SenseVoice, on 125 English words said alone by Wei, by how many
it wrote down exactly: with a vowel after every consonant 4%, without 13%, with the nearest sounds
in place of the table's 19 to 22%. The English engine has 66%. Of 36 words that end in an *l*
sound it had 39% with Mandarin's own *l*, and 3% with *er*, which is the custom in writing.

## Read, and not proposed as a source of values

**Yang Shun-an (1987)**, "An articulatory dynamic model for diphthongs and triphthongs in
Chinese", ICPhS 11, vol. 1, 239-242. Read in full on 2026-11-30. It is the right kind of
thing, from a cascade formant synthesizer, and says how 13 compound vowels follow from six
targets. But no speaker is named, and its targets do not agree with Shi's: /a/ has an F1 of
1070 Hz, where his has 800 (p. 343), and 1070 is above what this engine can be
asked for (1020). Taking both is the Japanese mistake exactly. Its curve is a candidate if
the engine's own transitions turn out not to do; its targets are not.

Not read: Yang & Xu (1988), *Speech Communication* 7, 317-325, the same system in full;
Yang's book (1994), *Mianxiang shengxue yuyinxue de putonghua yuyin hecheng jishu*; and Wu
Zong-ji ed. (1986), the spectrographic album of Standard Chinese syllables. These three
are one laboratory's, and would be the **alternative primary** if Shi's will not do. They
would replace it and not be added to it.

Not read: Shih & Sproat (1996), on Bell Labs' Mandarin system. A scan with no text layer.

## Characters

The thesis begins at Pinyin. The dictionary, `lang/cmn/data/lexicon.bin`, has one job for
each of these; the licenses were read at the source on 2026-11-30:

| what | source | license |
| --- | --- | --- |
| words, and their readings with tones | CC-CEDICT, 125,497 entries | CC BY-SA 4.0, in its own header |
| readings of single characters | Unihan, `kHanyuPinlu` and then `kMandarin` | Unicode's terms of use |
| how common a word is, to find words by | jieba's dictionary | MIT |
| what a character alone is most often; which of a word's readings | counted in g2pM's training sentences | Apache 2.0 |
| how a character alone is read by its neighbors | learned from g2pM's training sentences and AISHELL-3's training transcripts | both Apache 2.0 |
| which thirds change, from word to word | AISHELL-3's transcripts, of what its speakers said | Apache 2.0 |

The file is CC BY-SA 4.0 and is built into the library; NOTICE has the credits. Not used: `phrase-pinyin-data`, MIT by its license
file but made in part from CC-CEDICT and from zdic.net; and Android's Pinyin dictionary,
Apache 2.0, which has no tones.

Measured on g2pM's test sentences, which each ask one character that has more than one
reading, mostly rare ones: 96.72% of 10,254, where it was 96.17% before the neighbors were
asked.

**AISHELL-3** (Shi and others, 2020, <https://www.openslr.org/93/>) is 88,035 sentences read
by 218 native speakers, with every syllable written as it was said, after the tones have
changed. On its test part, 254,718 syllables, 3.8% are not what the speakers said, where it
was 5.4%. That does not go to nothing, and it is not meant to: a third of what is left is
light syllables that the standard has and these speakers give a tone (*yi ge*, *shihou*,
*xihuan*), and the standard is what decides. The transcripts choose only between readings
that the dictionary has.

## What Centigram's was to be

Not known. An article said that Centigram showed Mandarin among its new technology; it
published no research and no samples, and nothing of it has surfaced.
