# Italian

The third decompilation, and the second of the 1995 family.  This file is the
working record: what has been established, how, and what is left.  It leans on
docs/SPANISH.md throughout, because nearly everything said there about the
1995 engine is true of this one too, and says only what is different.

## What the DLL is

`CGRM_IT.DLL` is "Italian TruVoice", version 2.0.0.12, LANGID 0x0410.  Its PE
timestamp is 1995-11-29 01:04:34 -- fifty-nine minutes before `CGRM_ES.DLL`,
which is version 3.0.0.10.  Same linker, same seven sections in the same order
at nearly the same addresses, a `.bss` at 0x1002e000 in both, 778 functions
where Spanish has 766.

Its ten voices are in `.data` at 0x100496ec, in the same ANSI-then-UTF-16 form
as every other engine's.  In the order the engine registers them, which is the
order `tools/voicedump.py` prints:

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

The pitch and speed tables are value for value Spanish's, and Armando is the
one who speaks at 120, as Ezequiel is there.

## How much of it is Spanish

docs/SPANISH.md expected a great deal: "the same 1995 build as Spanish with the
layout displaced in blocks".  `tools/xport.py` was written to measure that
rather than assume it, and the answer is less than hoped and more interesting.

`xport` pairs the functions of two engines and then compares each pair exactly,
with only what a relink changes taken out: relocated addresses compare as "an
address", calls out as "a call out", branches by the instruction they land on.
Of Spanish's 766 functions:

| level | functions | bytes | |
| --- | --- | --- | --- |
| SAME | 564 | 66,457 | instruction for instruction identical |
| LAYOUT | 49 | 9,856 | identical but for a struct offset or a table size |
| REGS | 3 | 68 | identical but for which registers were used |
| DIFF | 97 | 56,011 | a partner, but not the same code |
| NONE | 53 | 37,836 | no partner |

That looks like a lot of SAME, and it is the wrong 564: the C runtime, and the
SAPI layer nobody has decompiled.  Counting only the 225 functions Spanish has
*written*:

| level | functions | bytes |
| --- | --- | --- |
| SAME, LAYOUT or REGS | 96 | 12,549 (14%) |
| DIFF | 77 | 43,420 (47%) |
| NONE | 52 | 36,532 (39%) |

So one byte in seven of the Spanish C is Italian C as it stands.

**The same source, compiled differently.**  The first comparison scored
`Engine_NodeAlloc` -- 200 bytes in both, 77 instructions in both -- as
unrelated.  Side by side it is the same function with `this` in `esi` where
Spanish has it in `ebx`, and one `pop` scheduled an instruction earlier.  That
is not what a relink does; it is what a compiler does to source that differs
somewhere, and it is everywhere.  `Preformat_PutChar` tests `rd != wr` in one
engine and `wr != rd` in the other.  `Phone_TestMask` is a member function in
Spanish (`ret 0xc`) and a plain one in Italian (`ret`, and the caller cleans
up).  Italian's `Stage0_Finish` makes a call Spanish's does not.  The two were
built the same night from trees that are not the same tree.  Which is the
older is not settled: Italian's version number is the lower, 2.0.0.12 against
3.0.0.10, but where the two differ in calling convention it is Italian that
agrees with the 1997 English engine, and Italian's mode 4 announcements are
translated where Spanish's are still in German.

`xport` therefore measures similarity with the register choice and the frame
offsets taken out, and `REGS` exists as a level.  Thirty-six of the functions
the corpus runs then score 0.95 or better against Spanish C that is already
written -- 22 KB -- and in nine of those the matcher can see no difference at
all once the registers are taken out.

**What is Italian's own** is what one would guess: stage 1's spelling rules,
stage 2's durations and intonation, the parameter tracks of stage 3, the
number grammar.  Sixty-five Italian functions have no Spanish partner at all.

## The object

Spanish's, with twelve more bytes.  Every `Engine` field from Spanish's 0x448
up to the end of the parameter tracks is 0xc higher in Italian, and nothing
below 0x448 moved: every LAYOUT pair agrees.  The twelve bytes went in
between 0x438 and 0x448, among stage 3's scalars.  Past the tracks the two part company entirely -- Spanish's stage 2
keeps its scratch state from 0x8788 to 0x8838, Italian's own runs to 0x8a24 --
and Italian also uses gaps Spanish leaves alone (0x388 to 0x3b8, 0x404 to
0x424).

`lang/ita/engine/engine.fields` is Spanish's file put through that rule, with
the 45 fields past the tracks left out until Italian's stage 2 is read.  The
field names still carry Spanish offsets (`s3_448` is at 0x454), because the
Spanish C is what named them.

`TextIn`, `Token`, `Node`, `StageCtx` and the SAPI central object have not been
seen to differ.

**Token flags are numbered differently.**  The 96-bit flag set a token
carries is the same idea in both engines and a different enumeration: where
Spanish's code sets flag 0x51, Italian's sets 0x58.  It is not a shift.  Read
off the calls the two engines make in step to `Bits_Test`, `Bits_Set` and
`Bits_Clear`:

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

Those are the ones seen at two sites or more, or as the cases of a switch; a
dozen more have been seen once, in functions not yet read through, and are
left out until they have been.  Every flag in a function carried across is
rewritten site by site from the Italian instruction that pushes it, not from
this table; the table is what the sites add up to.  The rule tables are numbered by the same flags, so Italian's
`g_rules_08` is the table its `Rule_Select` picks for flag 8, and has nothing
to do with Spanish's `g_rules_08`, which does not exist.

**The phoneme flag table is longer, and laid out differently.**  Spanish's is
four rows of 0x80 at 0x10058618; Italian's is six at 0x100546c8, and a
question is not asked of the same row or the same bit.  "Does this punctuation
restart the synthesiser" is bit 0x80 of row 3 in Spanish and true of `, . ?`;
in Italian it is bit 8 of row 4 and true of `! . : ?`.  Each use has to be read
at its own instruction, and `xsame` shows each, as a constant that differs.

**Some functions changed calling convention.**  `Phone_TestMask` and
`Synth_ScaleParam` are stdcall in Spanish and plain cdecl in Italian, as they
are in the 1997 English engine; `Ramp_Fill`, `Stage0_Emit` and
`Stage0_CharClass` pop a different number of bytes, so their prototypes differ
too.  A prototype carried across unread would unbalance the stack of every C
function that calls it, so these are checked for every pair before a
declaration is trusted.

## The harness, and the recording

`harness/tvh.c` has a third row, `abi_it`, and picks it when the image holds
the name `Piero`.  Every value in it is Spanish's put through the two maps
`xport` writes -- functions and data -- and the 0xc rule.  `Engine_Init` was
the one address that had to be found by eye: the disassembler ends it at the
`jmp` into its second half, so it comes out 84 bytes long in one image and 300
in the other and no measure of similarity pairs them.

`Italian.wav`, in the repository root and not in the repository, is the real
engine recorded through Balabolka saying *Salve. Questo è un esempio di
sintesi vocale in italiano con TruVoice.*  `tools/it_reftest.py` reproduces
it sample for sample -- 74,250 frames -- as two `TextData` items, each spoken
by an engine in its starting state.  One engine fed the whole line is 3,080
frames short, and a CRLF leading the second item, which is what the Spanish
recording needed, is 3,410 too many: Balabolka cut this one at the sentence.
That is the oracle validated for Italian on the first input it was tried with,
which says the address row is right.

## The tree

`lang/ita/engine/` began as the 84 definitions `tools/port_sibling.py` kept
from `lang/spa/engine/`: the ones at SAME, LAYOUT or REGS.  It rewrites each
address through the maps, removes every other definition, and turns the
annotation of anything it cannot place into a note, so that a reference to an
unplaced symbol fails at link time instead of binding to a Spanish address in
an Italian image.  The header says which of its declarations can be trusted.

`harness/build.sh` builds `build/check/tvh_hook_it.exe` from it, and
`python tools/difftest.py --lang it --full` compares that against the original
over `tests/corpus_it/`, which is `tests/corpus_es/` case for case in Italian:
205 configurations.

The first run was 170 of 205, and the failures were all numbers, symbols and
abbreviations.  Enabling one hook at a time named `Abbrev_Init` and
`Abbrev_Find`: Spanish has 506 abbreviations and Italian has 731, and a table
size is exactly what LAYOUT lets differ.  `xport` lists such differences, and
those two functions were the only ones carried across that had one.

A tree that has been started is never regenerated.  `port_sibling.py --add`
brings one definition across at a time, with whatever it leans on at the top
level of its file; `--prune` takes out what no annotated function reaches,
which is how a file started from Spanish's sheds Spanish's OpenTV extensions;
and `--rebind` annotates declarations the map has since become sure of.

## Reading one function through the other

A similarity score finds the pairs.  It cannot say that two functions do the
same thing, and taking the registers out of the comparison -- which is what
finds the pairs -- also takes out the one thing that tells `a - b` from
`b - a`.  `tools/xsame.py` puts it back.  It lines two paired functions up and
follows four things through every stretch that lines up:

  * **registers**: which register of one engine holds what which register of
    the other does.  A register that is written starts a new pairing; one that
    is read has to be read through the pairing it was given.  A renaming
    passes and a swapped operand does not.
  * **the frame**: every `[esp+n]` as an offset from the stack pointer on
    entry, so an argument is the same argument however many registers were
    pushed first, and locals have to pair off one to one.
  * **constants** of 0x100 or more that differ, less what the 0xc rule
    explains.  Smaller ones are never hidden from the alignment at all.
  * **where it goes**: calls, addresses, branches and the byte tables of
    switches have to lead to each other's partner.

What does not line up is printed as it stands, and those are the places to
read.  Two things it had to learn before it was any use, both of them ways the
two compilers differ without the code differing: `[ebp + edi]` is `[edi + ebp]`,
and two instructions that do not depend on each other -- two loads of two
arguments, `add esi, 4` and `add ecx, 4` -- come out in either order.  It
re-pairs look-alike neighbours where that makes a disagreement go away, and
only when the two could legitimately cross.

It is calibrated the only way such a thing can be: every pair `xport` calls
identical passes with nothing found, `Abbrev_Find` is reported for its one
constant, and `Preformat_PutChar` for writing `rd != wr` the other way round.
Of the nine functions the matcher scored 1.00 without calling identical, eight
pass outright and the ninth, `Bits_AnyIn`, has the two sides of an `&` the
other way round.

**A likeness is not an address.**  `Rule_Select` is a switch of twenty-one
cases, each storing a different rule table.  The one case with a test in it
comes fifth in Italian's and sixth in Spanish's, so the two lined up one case
out, and the address map faithfully recorded twenty tables each paired with
its neighbour's partner.  Nothing had
used them yet.  The maps now say how each entry was established -- `sure`
where two identical functions use it in step, `checked` where `xsame --confirm`
has read a differing pair through and found no register or frame slot out of
place, or the 64 bytes at the two addresses are the same bytes, and otherwise a
likeness -- and `port_sibling.py` binds only the first two.  Forty-six
declarations in the tree lost their annotation when that went in.

The same pass pairs functions that share no code at all.  Five functions that
line up cleanly all call Spanish's `Number_Words` at one point and Italian's
`sub_1001f230` at the same point: Spanish's is a 33-byte wrapper and Italian's
is 392 bytes of its own, the similarity between them is 0.13, and they are the
same routine.

## The thirty-six

All thirty-six functions that scored 0.95 or better against Spanish C are
written, and with them `Synth_ScaleParam`, which one of them calls, and two of
Italian's own.  What each needed:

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

`Stage2_Adjust` is Spanish's with three things missing.  It does not keep the
previous `s2_378`, it cuts a space at 0xff rather than 0x32, and on the way back
it does not give a space with no level a level of 0x32.  Its three scratch
fields are the first of Italian's stage 2 state to be placed, at 0x87f4 to
0x87fc.

`Stage3_Pause` asks the flag table its question in Italian's row and bit, and
calls `Engine_StagePrev` where Spanish has the same test written out inline.

`Stage0_Finish` makes a call Spanish's does not, to a function Spanish does not
have.  `Stage0_Sweep` goes through what stage 0 has finished and frees every
node of type 2 or 3 whose character a 128-entry table does not allow, then a
lone `&` if that is all that is left.  `Stage0_IsStray` is the test, and it
indexes the table with the character sign-extended, so a character of 0x80 or
more is answered by whatever bytes stand in front of the table.

`Synth_Generate` is the one `xsame` could not follow: 4 KB of fixed point in
which one compiler kept in a register what the other kept on the stack, fifty
places that do not line up and no way to read one through the other.  It is
tested the way Spanish's is instead.  `harness/unit_synth.h` is the suite
`harness/unit_es.c` used to hold, moved out so that both harnesses include it;
it drives the original and the C with the same coefficients and compares the
samples and the whole object afterwards.

    tvh_hook_it.exe -H none -U synth      537/537 identical
    difftest --lang it --full             205/205, 123 functions hooked

## What the corpus can and cannot see

Eleven of the edits above were undone one at a time, back to what Spanish does,
to see whether the corpus noticed:

| put back to Spanish's | configurations still identical |
| --- | --- |
| `Abbrev_Find` searching 506 entries | 170 of 205 |
| `Stage0_Finish` without its sweep | 169 |
| `Stage0_IsStray` never true | 169 |
| `Stage3_Pause` testing bit 0x80 | 201 |
| a voice change keeping the old rate row | 201 |
| `Rule_MatchAbbrev`'s exact-text bit as 0x45 | 202 |
| `Stage2_Adjust` cutting a space at 0x32 | **205** |
| `Stage2_Adjust` giving a levelless space 0x32 | **205** |
| the rule walk's transparent flag as 0x51 | **205** |
| `Rule_Select` picking flag 9's table for flag 8 | **205** |
| the number rules setting flag 0x31 for 0x36 | **205** |

So the hooks are installed, they run, and the test can tell -- and for five of
the eleven it cannot.  Those five stand on the reading alone: each is a
constant taken from the Italian instruction it belongs to, which is good
evidence, and it is not the same thing as a test.  Over all 123 hooked
functions the corpus runs 1,341 of the 1,991 blocks in the 63 that have a block
it misses, and never enters eight of them.

Closing that is its own piece of work, and there are two tools for it already:
`tools/covgen.py`, which grows a corpus by keeping only generated lines that
reach new blocks, and unit suites, of which Italian has the one.

## What is left

Counting what the corpus executes, the C runtime excluded (it begins at
0x10023e92): **209 functions, 89,514 bytes.  115 functions and 32,703 bytes of
that are written, 36.5%.**

| what | functions | bytes |
| --- | --- | --- |
| similar to Spanish C (0.80 to 0.95) | 14 | 10,546 |
| has a Spanish partner, but different | 22 | 9,698 |
| Italian's own | 58 | 36,567 |

The first row is `Prosody_Build`, `Stage3_Run`, the two tokenizers,
`Rule_ClassifyToken`, `Stage3_LoadPhone`, `Stage1_Lexicon`, `Track_Emit` and
six smaller ones.  The second is led by `Stage0_Run` and `Stage3_Build`.  The
third is reading 37 KB of disassembly cold, the way Spanish's stages were.

Not started, and each needed before Italian can be in the library: the rest of
a unit suite, the data file `lang/ita/data/engine.tvdata`, the C runtime shims,
and a row in `src/port/api.c`.  OpenTV's own eleventh voice will be Federico:
`Franco`, the obvious Italian for Frank, is the DLL's name for its Alex.

Rerun the measurements with

    python tools/xport.py TruVoice/CGRM_ES.DLL work/cgrm_es \
                          TruVoice/CGRM_IT.DLL work/cgrm_it \
                          --names lang/spa/engine,lang/spa/port --out work/es_it
    python tools/xsame.py TruVoice/CGRM_ES.DLL work/cgrm_es \
                          TruVoice/CGRM_IT.DLL work/cgrm_it work/es_it --confirm
    python tools/covrun.py --lang it --full --decompiled

and read any pair with

    python tools/xsame.py TruVoice/CGRM_ES.DLL work/cgrm_es \
                          TruVoice/CGRM_IT.DLL work/cgrm_it work/es_it \
                          --names lang/spa/engine,lang/spa/port Stage3_Run
