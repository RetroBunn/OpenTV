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
- **Pauses**: 340 ms between sentences, measured in Centigram's English, and two thirds of
  that at a comma. Where AISHELL-3's speakers stop inside a sentence it is for 250 ms. The programs have 1.2 and 0.8 seconds and the prose (p. 275) 120 and 80
  milliseconds, so what they agree on is the proportion.

## The engine

- **/sh/**: the engine cannot put as much noise at 1800 Hz as he asks. Set by hand between
  that and Centigram's own /sh/.
- **/t/, /k/, /p/ and /c/** are what recognizers still get wrong the most, about a quarter of
  the time. For the first three, longer or shorter breath, more of it in the cascade, and
  a longer burst were tried on 2026-12-28 and none was better.
- **Nasal endings** are his weak point too. Bandwidths and the nasal zero are Centigram's
  for /m/ and /n/; nothing nasalizes the vowel before one. Heard on 2026-11-30: *-n* and
  *-ng* differ. *ing* and *eng* are the finals most often mistaken.
- **Bandwidths** of vowels are a rule fitted by eye to Centigram's English frames. The
  vowels were heard on 2026-11-30 and are right, so a change to this has to keep them.
- **Frames or an engine**: the prototype drives the 1997 synthesizer frame by frame, as
  Japanese did. Whether Mandarin should be an engine of its own in the 1995 family's shape
  is not decided.

## Language

- **Er-coloured finals** (-r) are described (p. 64), without values. The prototype puts the
  end of his /er/ where an ending is driven out. Provisional, and a source is wanted.
- **Latin words** have Mandarin's sounds since 2026-12-28 (`latin.txt`), and were the English
  engine's before. Pinyin without its tones is read as if it were English, but for the voices'
  own names. The tones of most letters are the usual one and were not measured.
- **Numbers** are Chinese whatever they stand beside, and so are dates, times, money, units and
  Pinyin with its tones (`cmn_num.c`). Still open: 一 or 幺 in a room number, 5-3 without spaces, 24/7.
- **一 beside its noun**: whether it is the first of its kind (first tone) or one of them is
  known for a few nouns and learned for the rest. *Yi qi* and *yi ceng* can be either.
- **Exclamations** are described (pp. 269-274), without formulas, and AISHELL-3 marks none.
- **A question with no word for it** (*You're going?*) has *ma*'s melody, for want of any that
  could be found and measured.
- *yo*, *m*, *n*, *ng* as syllables: not in the tables.
