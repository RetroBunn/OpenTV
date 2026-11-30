# Open questions: Mandarin

What is not settled. When something is, it goes from here into the place it belongs.
Page numbers are the thesis's own; the PDF's are two more.

## The thesis against itself

Each is one source disagreeing with itself, so there is no second paper to ask. What the
prototype (`tools/cmn_proto.py`) does is given first.

- **I7, third formant, fixed contribution**: 1250. Printed 2250 (p. 348), which would put
  the boundary at 3500 Hz; every element like it has half of its target.
- **/uan/**: 2/10, 5/10, 3/10. Printed 2/10, 5/10, 2/10 (p. 108), which is nine tenths.
- **Pitch in hertz**, (5.4.1-3), p. 247: 25 * 2^((x+1)/16). Printed with a +0.5 inside the
  exponential, which makes 138 Hz of the x he gives as 84. Outside it is his rounding.
- **Closures of p, t, k**: 9, 8, 8 (Table 4.2.3-2, p. 110), which agrees with the totals of
  Table 5.2.2-3. Table 4.5.1-2 (p. 142) has 5, 6, 5, and 4.5.1-1 has 11 for d where the
  others have 10.
- **Citation register**: L 27, R 23 (p. 247). His programs have 28 and 20.
- **Tone 2's period**: 3.20 d (p. 246). The programs have 2.8 d, which ends the tone higher:
  at the top of the register and not at tone 1's height.
- **Tone 3's lowest point**: 25/28 of d (p. 246). The programs have 22/28. With the prose's
  values for both, the four tones of *ma* alone were heard on 2026-11-30 and are distinct.
  That is not yet tones in words.
- **Prominence**: 4-2 in two syllables, 3-5-2 in three (p. 261). The programs have 3-1 and
  2-4-1: the same shapes, one or two levels up, so longer and wider.
- **Pauses**: 340 ms between sentences, measured in Centigram's English, and two thirds of
  that at a comma. The programs have 1.2 and 0.8 seconds and the prose (p. 275) 120 and 80
  milliseconds, so what they agree on is the proportion. To be heard.
- **The last syllable of a sentence**: not lengthened, as in the programs. The prose has
  125% (p. 275). With it, words were too long to the ear.
- **Compensation for the initial** (rule 3, p. 275) is named and not given. Not done. Table
  5.2.4-1 has the proportions.

## The engine

- **/sh/**: the engine cannot put as much noise at 1800 Hz as he asks. Set by hand between
  that and Centigram's own /sh/.
- **/h/, /k/**: his noise follows the vowel's second formant. Centigram's German has both
  kinds of /ch/, which is another place to look if this will not do.
- **Nasal endings** are his weak point too. Bandwidths and the nasal zero are Centigram's
  for /m/ and /n/; nothing nasalizes the vowel before one. Heard on 2026-11-30: *-n* and
  *-ng* differ.
- **Bandwidths** of vowels are a rule fitted by eye to Centigram's English frames. The
  vowels were heard on 2026-11-30 and are right, so a change to this has to keep them.
- **Frames or an engine**: the prototype drives the 1997 synthesizer frame by frame, as
  Japanese did. Whether Mandarin should be an engine of its own in the 1995 family's shape
  is not decided.

## Language

- **Er-coloured finals** (-r) are described (p. 64), without values. The prototype puts the
  end of his /er/ where an ending is driven out. Provisional, and a source is wanted.
- **Thirds in a row** across words: a third before a third changes where one of the two words
  is a syllable by itself. The thesis has it within words, and says of sentences only that
  it goes by the syntax (p. 265).
- **Latin words** are the English engine's, in the same voice. Numbers are not: whatever they
  stand beside they are Chinese, and so are dates, times, money, units and Pinyin with its
  tones (`cmn_num.c`). Heard on 2026-11-30: numbers beside Latin were English, which was
  wrong. Still open: 一 or 幺 in a room number, 5-3 without spaces, 24/7.
- **Questions and exclamations** are described (pp. 269-274); only the statement has
  formulas.
- **The lengths of the tones in a sentence** are the citation ones made shorter all alike.
  Xu (1997, table V) has them nearly equal there: 118, 122, 111, 115 ms. The words and
  sentences were heard to be right as they are on 2026-11-30, so this is not changed.
- *yo*, *m*, *n*, *ng* as syllables: not in the tables.
