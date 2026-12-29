# Mandarin: the sources, and what each one settles

Started 2026-11-30. Decided that day: Shi (1990) is the primary source, and the language
is Putonghua, the mainland standard. What is unsettled is in `open_questions.md`.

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
  2026-11-30.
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
| durations, running speech | Feng 1985 as quoted in Shi, p. 212 | decided |
| the third tone before another tone | Xu 1997: no rise, 111/115 of a fourth | decided |
| the four tones, neutral tone, sandhi, coarticulation | Shi 1990, §5.4 and §5.5 | decided |
| intonation and pauses | Shi 1990, §5.6 | decided |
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
each of these; the licences were read at the source on 2026-11-30:

| what | source | licence |
| --- | --- | --- |
| words, and their readings with tones | CC-CEDICT, 125,497 entries | CC BY-SA 4.0, in its own header |
| readings of single characters | Unihan, `kHanyuPinlu` and then `kMandarin` | Unicode's terms of use |
| how common a word is, to find words by | jieba's dictionary | MIT |
| what a character alone is most often; which of a word's readings | counted in g2pM's training sentences | Apache 2.0 |
| how a character alone is read by its neighbors | learned from g2pM's training sentences and AISHELL-3's training transcripts | both Apache 2.0 |
| which thirds change, from word to word | AISHELL-3's transcripts, of what its speakers said | Apache 2.0 |

The file is CC BY-SA 4.0 and is built into the library; NOTICE has the credits. Not used: `phrase-pinyin-data`, MIT by its licence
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
