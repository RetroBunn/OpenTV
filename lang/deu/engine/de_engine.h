/*
 * The German engine object.
 *
 * CGRM_DE.DLL is the fourth decompilation and the third of the 1995 family: it
 * was built on 4 November 1995, three and a half weeks before CGRM_IT.DLL and
 * CGRM_ES.DLL, from the same source tree.  This header began as
 * lang/ita/engine/it_engine.h with the addresses that tools/xport.py could
 * carry across, and what had no German counterpart was taken out.  It holds two
 * kinds of declaration:
 *
 *   - annotated with an address: where the function is in CGRM_DE.DLL, checked
 *     by tools/xport.py or tools/xsame.py showing the two engines compiled to
 *     the same code, or by the corpus and tools/fuzz.py, and usually both;
 *   - annotated, and defined in lang/deu/port rather than here: the C runtime's
 *     and the host's, which the hook build calls in the DLL and the library
 *     brings its own of.
 *
 * Field names such as s3_448 carry Spanish offsets, because the Spanish C is
 * what they were named in; d2_88fc and s1_87b0 carry German ones, and are
 * fields the others have not got.  The offsets themselves are in
 * lang/deu/engine/engine.fields.  docs/GERMAN.md is the working record.
 *
 * Address annotations (/ * @0x1001b0f0 * /) name the function's address in
 * CGRM_DE.DLL, which is what tools/gen_hookmap.py binds for the hook build.
 */
#ifndef TV_DE_ENGINE_H
#define TV_DE_ENGINE_H

#include "tv_common.h"
/* Stored addresses in the engine's data are four bytes whatever a pointer is
 * on the host, so every table of them is a table of tv_ref.  See src/tv_ref.h. */
#include "tv_ref.h"
#include "tv_rate.h"
#include "tv_own.h"
#include "tv_top.h"

#include "de_engine_struct.h" /* generated from lang/deu/engine/engine.fields */

/* in_ring and mid_ring are 0x1000; pre_ring is 0x100 (Preformat_Run masks
 * its index with 0xff). */
#define TV_DE_RING_SIZE 0x1000

/* ---- the character rings (ring.c) ---------------------------------------- */

/* @0x1001b0f0 */
int32_t TV_THISCALL Engine_InFree(Engine *self);
/* @0x1001b110 */
int32_t TV_THISCALL Engine_InGet(Engine *self);
/* @0x1001b150 */
uint8_t TV_THISCALL Engine_InUnget(Engine *self);
/* @0x1001b180 */
uint8_t TV_THISCALL Engine_InPut(Engine *self, uint8_t c);
/* @0x1001b1d0 */
uint8_t TV_THISCALL Engine_InPutEnd(Engine *self);
/* @0x1001b040 */
int32_t TV_THISCALL Engine_MidFree(Engine *self);
/* @0x1001b060 */
int32_t TV_THISCALL Engine_MidGet(Engine *self);
/* @0x1001b0a0 */
uint8_t TV_THISCALL Engine_MidPut(Engine *self, uint8_t c);

/* ---- moving input onward (flush.c) --------------------------------------- */

/* @0x100228b0 */
void TV_THISCALL Engine_Flush(Engine *self, int32_t new_item);

/* ---- the preformatter (preformat.c) -------------------------------------- */

/* @0x10008170 */
void TV_THISCALL Preformat_PutChar(Engine *self, uint8_t c);

/* ---- the input stage (input.c) ------------------------------------------ */

/* Node types: the low three bits of Node.flags. */
#define NODE_TYPE_MASK 7u
#define NODE_CONTROL   0u
#define NODE_TYPE(n)   ((n)->flags & NODE_TYPE_MASK)
#define NODE_FREE      6u
#define NODE_SENTINEL  7u

/* Engine_ResetNodes links 0x26a of them, and 618 * 0x1c from 0x928 ends
 * exactly where in_ring begins. */
#define TV_DE_NODE_POOL 618

/* @0x1001ade0 */
uint8_t TV_THISCALL Engine_InputStage(Engine *self);
/* Takes one TextData item from the host into the input ring, cutting it into
 * lines and closing each as a sentence when the PreFormat option is on. */
/* @0x100224b0 */
void TV_THISCALL Engine_Feed(Engine *self, const char *text, uint32_t len,
                             uint32_t *ppos);

/* ---- the node pool (node.c) ---------------------------------------------- */

/* @0x10008d10 */
Node *TV_THISCALL Engine_NodeAlloc(Engine *self, Node *ref, int32_t after,
                                   int32_t type, uint8_t value);
/* @0x10008ca0 */
Node *TV_THISCALL Engine_AppendNode(Engine *self, int32_t type, int32_t value);
/* @0x10008f00 */
Node *TV_THISCALL Engine_NodeFree(Engine *self, Node *n, int32_t forward);

/* ---- list surgery (list.c) ----------------------------------------------- */

/* @0x10009260 */
Node *TV_THISCALL Engine_Unlink(Engine *self, Node *n);
/* @0x10009010 */
Node *TV_THISCALL Engine_InsertBefore(Engine *self, Node *n, Node *before);

/* ---- the escape parser (escape.c) ---------------------------------------- */

/* @0x100078b0 */
void TV_THISCALL Preformat_Run(Engine *self);
void Engine_ZeroDwordIfMinus1(Engine *self, uint32_t off32);

/* ---- leaf utilities (util.c) --------------------------------------------- */

/* @0x1001f250 */
int32_t TV_CDECL Bits_Test(int32_t bit, const uint32_t *bits);
/* @0x1001f290 */
uint32_t TV_CDECL Bits_Set(int32_t bit, uint32_t *bits);
/* @0x1001f2c0 */
uint32_t TV_CDECL Bits_Clear(int32_t bit, uint32_t *bits);
/* @0x1001f2f0 */
int32_t TV_CDECL Bits_Next(int32_t bit, const uint32_t *bits);
/* @0x100142b0 */
Node *TV_THISCALL Node_PrevBoundary(Engine *self, Node *n);
/* @0x10014340 */
Node *TV_THISCALL Node_NextWord(Engine *self, Node *n);
/* @0x100142f0 */
uint8_t TV_STDCALL Phone_TestMask(Node *n, int32_t mask, int32_t neg);
/* @0x1000b130 */
int32_t TV_STDCALL Synth_MulShr12(int32_t a, int32_t b, int32_t *hi);
/* @0x1000b150 */
int32_t TV_STDCALL Synth_MulQ15(int32_t a, int32_t b);

/* @0x1000b120 */
int32_t TV_STDCALL Synth_MulShr11(int32_t a, int32_t b);
/* @0x1001b5d0 */
uint8_t TV_THISCALL Synth_Gate(Engine *self, int32_t op);
/* @0x1001f360 */
int32_t TV_CDECL Bits_AllIn(const uint32_t *need, const uint32_t *have);
/* @0x1001f390 */
int32_t TV_CDECL Bits_AnyIn(const uint32_t *want, const uint32_t *have);
/* @0x10017580 */
int32_t TV_STDCALL Synth_ScaleParam(int32_t index, uint8_t raw);

/* Latin-1 in, the letter under the accent out, and the mark it carried left
 * in the caller's byte so the next read picks it up. */
/* @0x1000fed0 */
uint8_t TV_CDECL Accent_Split(uint8_t *p);
/* The same for the other table pair, keeping the letter's case. */
/* @0x1001ed70 */
uint8_t TV_CDECL Accent_Fold(uint8_t *p);

/* ---- the TextIn tokenizer (textin.c) -------------------------------------- */

/* @0x1001f410 */
int32_t TV_THISCALL TextIn_GetChar(TextIn *self);
/* @0x1001f450 */
int32_t TV_THISCALL TextIn_Unget(TextIn *self);
/* @0x1001f470 */
int32_t TV_THISCALL TextIn_PutString(TextIn *self, const char *s);
/* @0x1001f3c0 */
int32_t TV_CDECL AllocString(char **p, int32_t n);
/* @0x1001f160 */
Token *TV_THISCALL TextIn_RemoveToken(TextIn *self, Token *t, int32_t dir);
/* @0x1001ef40 */
Token *TV_THISCALL TextIn_InsertAfter(TextIn *self, Token *ref);
/* @0x1001efc0 */
Token *TV_THISCALL TextIn_InsertBefore(TextIn *self, Token *ref);
/* @0x1001f050 */
Token *TV_THISCALL TextIn_Reattach(TextIn *self, Token *ref, int32_t dir);
/* @0x1001cc20 */
int32_t TV_THISCALL TextIn_Tokenize(TextIn *self);
/* @0x1001cb70 */
int32_t TV_THISCALL TextIn_Flush(TextIn *self, int32_t final);
/* @0x1001e1f0 */
int32_t TV_THISCALL TextIn_Unmatched(TextIn *self, Token *t);

/* ---- the C runtime the engine calls --------------------------------------
 * Statically linked into CGRM_DE.DLL, so the hook build binds these to the
 * DLL's own copies and memory from its heap is always freed by its heap. */

/* @0x1002368e */
void *TV_CDECL tv_malloc(size_t n);
/* @0x10023605 */
void TV_CDECL tv_free(void *p);
/* @0x10023261 */
void *TV_CDECL tv_new(size_t n);
/* @0x1002cea6 */
char *TV_CDECL tv_itoa(int32_t value, char *buf, int32_t radix);
/* @0x10023440 */
char *TV_CDECL tv_strchr(const char *s, int32_t c);
/* @0x10024125 */
int32_t TV_CDECL tv_atoi(const char *s);
/* @0x10024090 */
int32_t TV_CDECL tv_atol(const char *s);
/* @0x10024134 */
char *TV_CDECL tv_strstr(const char *s, const char *sub);
/* @0x100237d9 */
char *TV_CDECL tv_strlwr(char *s);

/* the tokenizer proper */
/* @0x1001ccb0 */
int32_t TV_THISCALL TextIn_ReadToken(TextIn *self, Token **out);
/* @0x1001d530 */
int32_t TV_THISCALL TextIn_Split(TextIn *self, Token **t);
/* The same tokenizer over a string rather than the input ring, splitting each
 * token as it goes; `mark` puts flag 3 on every one of them. */
/* @0x1001cfe0 */
int32_t TV_THISCALL TextIn_TokenizeText(TextIn *self, const char *text,
                                        int32_t mark);
/* @0x1001d740 */
int32_t TV_THISCALL TextIn_Mode4(TextIn *self, Token *t);
/* Puts a string into the list as a new token's replacement text, before the
 * token given when dir is -1 and after it otherwise. */
/* @0x1001f0d0 */
int32_t TV_THISCALL TextIn_InsertText(TextIn *self, Token *ref,
                                      const char *text, int32_t dir);
/* @0x10022860 */
uint8_t TV_THISCALL Engine_CreateTextIn(Engine *self);
/* @0x1001ca50 */
TextIn *TV_THISCALL TextIn_Construct(TextIn *self, int32_t mode);
/* @0x1001cb20 */
int32_t TV_THISCALL TextIn_Reset(TextIn *self);
/* @0x1001f8c0 */
int32_t TV_THISCALL TextIn_Advance(TextIn *self);
/* Reads one ESC[ sequence into a token of its own, or puts the characters
 * back when it is not one. */
/* @0x1001d360 */
int32_t TV_THISCALL TextIn_ReadEscape(TextIn *self, const char *base,
                                      int32_t *ppos, int32_t no_mode4);
/* Reads one line into a buffer, giving the index of its first space. */
/* @0x10023070 */
int32_t TV_THISCALL TextIn_ReadLine(TextIn *self, char *buf,
                                    int32_t *first_space);
/* Reads the headers of a mail message, when mode 4 says the text is one. */
/* @0x10022930 */
int32_t TV_THISCALL TextIn_Mode4Reset(TextIn *self);
/* The three headers mode 4 speaks.  Mode4_Header takes 1 for Subject, 2 for Cc
 * and 3 for Bcc, and refuses anything else.  Both of the others write into the
 * text they are given. */
/* @0x10022cb0 */
int32_t TV_THISCALL Mode4_From(TextIn *self, char *text);
/* @0x10022e50 */
int32_t TV_THISCALL Mode4_Header(TextIn *self, const char *text,
                                 int32_t which);
/* @0x10022f50 */
int32_t TV_THISCALL Mode4_Date(TextIn *self, char *text);
/* Which rule tables a token's flags select, and the ESC[nX mode change. */
/* @0x1001f950 */
int32_t TV_THISCALL Rule_Select(TextIn *self, Token *t, int32_t *bits,
                               int16_t **tables);
/* Tells the SAPI object the tokenizer's mode. */
/* @0x1001f4c0 */
void TV_THISCALL TextIn_PublishMode(TextIn *self);
/* @0x1001fc70 */
int32_t TV_THISCALL Rule_Run(TextIn *self, Token **t);
/* @0x10020e60 */
int32_t TV_THISCALL TextIn_Emit(TextIn *self, int32_t final);
/* @0x1001ac70 */
void TV_THISCALL Queue_Push(void *queue, void *data, int32_t len);

/* ---- the engine object's life (engine.c) ---------------------------------- */

/* @0x1000dfb0 */
Engine *TV_THISCALL Engine_Construct(Engine *self);
/* @0x100087b0 */
int32_t TV_THISCALL Engine_Init(Engine *self);
/* @0x10008830 */
int32_t TV_THISCALL Engine_Reset(Engine *self);
/* @0x1001ad90 */
void TV_THISCALL Engine_ResetRings(Engine *self);
/* @0x10009030 */
void TV_THISCALL Engine_ResetNodes(Engine *self);
/* @0x10008900 */
int32_t TV_THISCALL Engine_Step(Engine *self);

/* the reset chain and the stages */
/* @0x10007830 */
void TV_THISCALL Preformat_Reset(Engine *self);
/* @0x100162c0 */
void TV_THISCALL Synth_ResetTracks(Engine *self);
/* @0x1001b240 */
void TV_THISCALL Synth_InitFilters(Engine *self);
/* @0x1000afa0 */
void TV_THISCALL Output_Reset(Engine *self, int16_t rate);
/* @0x1001bbe0 */
void TV_THISCALL Prosody_Reset(Engine *self);
/* @0x100174d0 */
void TV_THISCALL Stage3_ResetParams(Engine *self);
/* @0x10014260 */
void TV_THISCALL Stage2_Reset(Engine *self);
/* @0x1001a360 */
void TV_THISCALL Stage1_Reset(Engine *self);
/* @0x1000e7f0 */
uint8_t TV_THISCALL Stage0_Run(Engine *self);
/* @0x1001a680 */
uint8_t TV_THISCALL Stage1_Run(Engine *self);
/* Looks the word between stage 1's cursors up in the exception lexicon and
 * replaces it when it is there. */
/* @0x10001040 */
uint8_t TV_THISCALL Stage1_Lexicon(Engine *self);
/* Appends one byte to a growable byte list; the host's, not the engine's. */
/* @0x1000e100 */
uint8_t TV_THISCALL ByteList_Add(void *list, int32_t byte);
/* @0x10016410 */
int32_t TV_THISCALL Stage3_Run(Engine *self);
/* @0x10007850 */
uint8_t TV_THISCALL Synth_Step(Engine *self);
/* the frame generator and the parameter-list builder it sits between;
 * neither is written yet.  sub_1001bc00 is the one the surviving trace
 * string calls ParL. */
/* @0x10009e30 */
void TV_THISCALL Synth_Generate(Engine *self, uint16_t rate,
                                const int16_t *coef);
/* @0x1001bc00 */
void TV_THISCALL Prosody_Build(Engine *self);
/* @0x10016360 */
uint8_t TV_THISCALL Tracks_Op(Engine *self, int32_t op, int32_t arg);

/* ---- stage windows (stage.c) --------------------------------------------- */

/* @0x10009170 */
uint8_t TV_THISCALL Engine_TypeSelected(Engine *self, Node *n);
/* @0x10008de0 */
Node *TV_THISCALL Engine_StagePrev(Engine *self, Node *n);
/* @0x10008fe0 */
Node *TV_THISCALL Engine_StageNext(Engine *self, Node *n);
/* @0x100091a0 */
uint8_t TV_THISCALL Engine_StageBegin(Engine *self, StageCtx *st);
/* @0x10008e10 */
uint8_t TV_THISCALL Engine_StageEnd(Engine *self);

/* ---- control nodes (control.c) -------------------------------------------- */

/* @0x1001b640 */
uint8_t TV_THISCALL Engine_RunControl(Engine *self);

/* ---- stage 0 helpers (stage0.c) ------------------------------------------ */

/* @0x1000e7a0 */
void TV_THISCALL Stage0_Reset(Engine *self);
/* @0x1000f5a0 */
uint8_t TV_THISCALL Stage0_CharClass(Engine *self, int32_t cls, uint8_t c);
/* @0x1000f500 */
uint8_t TV_THISCALL Stage0_MatchWord(Engine *self, uint8_t list, uint8_t fold_case);
/* @0x1000f420 */
uint8_t TV_THISCALL Stage0_Finish(Engine *self, uint8_t done);
/* As in Italian, with no counterpart in Spanish: the sweep Stage0_Finish runs
 * over a finished window, and the test it applies to each node. */
/* @0x10009280 */
int32_t TV_THISCALL Stage0_IsStray(Engine *self, uint8_t value, int32_t type);
/* @0x100092c0 */
int32_t TV_THISCALL Stage0_Sweep(Engine *self);
/* Appends one node to stage 0's output, in front of the control node while
 * there is one and on the end of the work list once there is not. */
/* @0x1000f4a0 */
void TV_THISCALL Stage0_Emit(Engine *self, int32_t type, uint8_t value);
/* Whether a character is one the rules can name: not C, F, I, N or x. */
/* @0x1000f670 */
uint8_t TV_STDCALL Stage0_IsPlain(uint8_t c);

/* ---- stage 4 and the parameter tracks (stage4.c) ------------------------- */

/* @0x10004820 */
void TV_THISCALL Stage4_Reset(Engine *self);
/* @0x10004830 */
int32_t TV_THISCALL Stage4_Run(Engine *self);
/* @0x1000e4c0 */
void TV_STDCALL Track_Fill(uint8_t *buf, int32_t pos, int32_t n, uint8_t value);
/* @0x1000b2b0 */
void TV_THISCALL Track_BlendFwd(Engine *self, uint8_t *buf, int32_t pos,
                                int32_t shape, int32_t n, uint8_t target);
/* @0x1000b230 */
void TV_THISCALL Track_BlendBack(Engine *self, uint8_t *buf, int32_t pos,
                                 int32_t shape, int32_t n, uint8_t target);

/* ---- the parameter setters and the diagnostics (params.c) ---------------- */

/* @0x10008b70 */
void TV_THISCALL Engine_SetPitch(Engine *self, int32_t pitch);
/* @0x10008ba0 */
void TV_THISCALL Engine_SetSpeed(Engine *self, int32_t wpm);
/* @0x10008bd0 */
void TV_THISCALL Engine_SetVolume(Engine *self, uint32_t vol);
/* @0x10008c50 */
void TV_THISCALL Engine_SetVoice(Engine *self, uint32_t voice);
/* Both stubbed out in the shipping build; see the note in params.c. */
/* @0x10008c80 */
void TV_CDECL Engine_Trace(void *obj, const char *fmt, ...);
/* @0x10008c90 */
void TV_THISCALL Engine_Error(Engine *self, int32_t code);

/* ---- the rule interpreter's helpers (rule.c) ----------------------------- */

/* @0x10021690 */
int32_t TV_STDCALL Rule_TestBits(const uint32_t *want, Token *t, int32_t any);
/* @0x10021660 */
int32_t TV_THISCALL Rule_SetTrail(TextIn *self, Token *t, uint32_t v);
/* @0x10021630 */
int32_t TV_THISCALL Rule_MatchTrail(TextIn *self, Token *t);
/* digits must be writable: above three digits the formatter truncates it in
 * place as it recurses and puts it back before returning.  See rule.c. */
/* @0x10021bf0 */
int32_t TV_THISCALL Rule_SayGroupedNumber(TextIn *self, Token **first,
                                          uint32_t v, int32_t force_space);
/* @0x1001edf0 */
int32_t TV_THISCALL Rule_Acronym(TextIn *self, Token *t, uint32_t v);
/* Returns the value it parsed, which Rule_SayGroupedNumber stores back
 * into Token.num; every other caller ignores it. */
/* and the six-argument formatter behind it, which recurses on itself */
/* @0x10022350 */
int32_t TV_THISCALL Rule_SpellOut(TextIn *self, Token *t,
                                  uint32_t v, int32_t all);
/* @0x100216d0 */
int32_t TV_THISCALL Rule_InsertWord(TextIn *self, Token *ref,
                                    uint32_t v, int32_t dir);
/* @0x10020f60 */
int32_t TV_THISCALL Rule_Scan(TextIn *self, const uint32_t *want, Token *t,
                              int32_t dir, int32_t count, int32_t check);
/* @0x1001f1f0 */
Token *TV_THISCALL TextIn_Detach(TextIn *self, Token *t);
/* @0x1001f4e0 */
int32_t TV_THISCALL TextIn_Error(TextIn *self, int32_t code);

/* ---- the rule interpreter (interp.c) ------------------------------------- */

/* @0x1001fdb0 */
int32_t TV_THISCALL Rule_Eval(TextIn *self, Token **cursor, Token **anchor,
                              uint32_t v);

/* Three named for the opcode that called them in Spanish, which is where they
 * were first read; see rule.c for what they do. */
/* @0x10021090 */
int32_t TV_THISCALL Rule_Op60(TextIn *self, const uint32_t *want, Token *t,
                              int32_t dir);
/* @0x10021560 */
int32_t TV_THISCALL Rule_Op64(TextIn *self, Token *t, uint32_t v, int32_t n,
                              int32_t flag);
/* @0x10021ac0 */
int32_t TV_THISCALL Rule_Op80(TextIn *self, Token *t, uint32_t v);

/* ---- the lexicon and abbreviation indexes (tables.c) --------------------- */

/* @0x1001f510 */
int32_t TV_CDECL Abbrev_Init(void);
/* The same search over the abbreviation table. */
/* @0x1001f550 */
int32_t TV_CDECL Abbrev_Find(const char *word, int32_t *first);
/* Looks the token up in the abbreviation table and, when one of the records
 * fits, copies it onto the token. */
/* @0x1001f640 */
int32_t TV_CDECL Rule_MatchAbbrev(Token *t);
/* Flags a numeric token as a plain number, an ordinal, a day, a month, a year,
 * an hour or minutes, from what follows it and what came before. */
/* Counts what the token's characters are and turns the counts into flags: all
 * capitals, all punctuation, a Roman numeral, a dotted abbreviation, a number.
 * Always returns 1. */

/* ---- stage 2 and stage 3 helpers (stage2.c, stage3.c) -------------------- */

/* @0x100143e0 */
uint8_t TV_THISCALL Stage2_Scan(Engine *self, int32_t dir, int32_t count,
                                int32_t mask1, int32_t mask2, int32_t mode);
/* Caches the control node's class bits and its two neighbours. */
/* Finds the end of the window: a sentence, or as much of one as will fit. */
/* Puts pauses into it where it needs them. */
/* One phoneme, from latching its length to writing it back. */
/* @0x10014380 */
void TV_THISCALL Stage2_Word(Engine *self);
/* Its stress, its pitch and its length. */
/* Inserts the pause a punctuation mark is worth. */
/* Latches the control node's length and level, or writes them back. */
/* @0x10014510 */
void TV_THISCALL Stage2_Adjust(Engine *self, int32_t apply);
/* @0x10016f00 */
void TV_THISCALL Stage3_Reset(Engine *self);
/* One phoneme's worth of stage 3: every correction pass in turn, then the
 * 22 tracks.  Stage3_Run calls it once per phoneme. */
/* @0x10017400 */
Node *TV_THISCALL Stage3_Insert(Engine *self, Node *ref, int32_t mode);
/* One pause's worth of samples: builds a 22-byte parameter frame from
 * `mode` and writes it into every track buffer until `count` or the
 * buffers' `room` runs out, returning what is still owed. */
/* @0x10016930 */
int32_t TV_THISCALL Stage3_FillFrames(Engine *self, uint8_t mode,
                                     int32_t count, int32_t room,
                                     uint8_t rebuild);
/* Advances every track by the duration it was given and republishes
 * trk_0c and trk_10 as the earliest and latest cursor. */
/* @0x100175f0 */
void TV_THISCALL Track_Commit(Engine *self);
/* One call's worth of a pause: takes the length off the node, then hands
 * the tracks as much of it as they have room for, and returns what is still
 * owed. */
/* @0x10016850 */
int32_t TV_THISCALL Stage3_Fill(Engine *self);
/* Looks ahead for what ends the current run and inserts the pause that goes
 * with it; returns the node stage 3 should scan from next. */
/* @0x100176b0 */
Node *TV_THISCALL Stage3_Pause(Engine *self);

/* Glides a track from `to` back to `from` over `tcon` samples and holds
 * at `from` for the rest of the `n` bytes.  Arith.c's Extend(). */
/* @0x1000b170 */
void TV_THISCALL Extend(Engine *self, uint8_t *buf, int32_t start,
                        int32_t tcon, int32_t n, int32_t to,
                        int32_t from);
/* Emits one track's pending shape into its buffer, choosing among the two
 * blends and Extend by the mode in trk_param[track][0]. */
/* Blends a track backward by a fixed delta rather than toward a target. */
/* @0x1000e4f0 */
void TV_THISCALL Track_BlendDelta(Engine *self, uint8_t *buf, int32_t mode,
                                  int32_t pos, int32_t tcon, int32_t n,
                                  int32_t delta);
/* Winds tracks 0 and 2 back by s3_458 and redraws the vacated run. */
/* Emits a run of fixed values into tracks 0, 2 and 13 and accounts for it. */
/*
 * OpenTV's extensions, each off unless the library turns it on: see tvtts.h.
 * Pitch lifts Stage2_Contour's ceiling of 400 to the 500 that everything after
 * it allows; contour keeps the intonation from shrinking as the pitch goes up;
 * floor lets the voice below 60 Hz; rate makes sense of speeds above the
 * engine's tables; and voice lets a host choose the last of the ten voices.
 */
extern int tv_de_ext_pitch;
extern int tv_de_ext_floor;
extern int tv_de_ext_rate;
extern int tv_de_ext_fine;
extern int tv_de_ext_glide;
extern int tv_de_ext_exclaim;
extern int tv_de_ext_limit;
extern int tv_de_ext_long;
extern int tv_de_ext_clarity;
extern int tv_de_ext_words;
extern int tv_de_ext_rhythm;
extern int tv_de_ext_speakers;
extern int tv_de_ext_vowels;
int32_t tv_de_formant(int32_t track, int32_t c);        /* phone.c */
extern const TvRateCurve tv_de_rate_curve;
extern int tv_de_ext_voice;
/* (400 - 46) >> 3; the row Engine_SetSpeed will not go past. */
#define DE_RATE_ROW_MAX 44

/*
 * OpenTV: voices of our own, past the ten the DLL carries.  The mechanism is
 * the English engine's mirrored for this one; see lang/deu/engine/voices.c.
 */
#define DE_STOCK_VOICES 10
#define DE_V_INHERIT    (-0x7fffffff)

typedef struct {
    const char *name;
    int32_t     base;           /* the stock voice anything unset comes from */
    int32_t     adjust[15];     /* the fifteen-wide row, or DE_V_INHERIT */
    int32_t     pitch, speed, rate_index;
    int32_t     p18, p19, p20, p21;
    int32_t     voice_c;
    int32_t     gain;           /* OpenTV's own: source level, per cent */
    int32_t     inton;          /* OpenTV's own: contour depth, per cent; and
                                 * then `pitch` is in hertz (src/engine.h) */
    int32_t     aspir;          /* OpenTV's own: breathiness floor */
    TvOwn       own;            /* and the rest of it: src/tv_own.h */
    int32_t     range;          /* OpenTV's own, for one without `inton`: how far the
                                 * contour moves about the pitch, per cent, or 0 for as
                                 * the engine has it (src/tv_custom.h) */
} DeVoiceDef;

extern const int32_t de_extra_voice_count;
const char *de_extra_voice_name(int32_t v);
const int32_t *de_v_adjust(int32_t v);
int32_t de_v_gain(int32_t voice, int32_t v);
int32_t de_v_aspir(int32_t voice);
/* What a voice of our own has that the engine does not, or NULL for a stock one; and the
 * stock voice it is based on. */
const TvOwn *de_v_own(int32_t v);
int32_t de_v_american(int32_t v);
int32_t de_v_base(int32_t v);
/* The pitch stage 2 builds a contour on, which for a stock voice is the one it is
 * set to speak at; and what a voice set to `set` makes of a frame's track 17. */
int32_t de_v_contour(const StageCtx *st);
int32_t de_v_pitched(int32_t v, int32_t set, int32_t track);
/* The row a voice speaks a rate at, which without TVTTS_EXT_FINE is the rate's. */
int32_t de_v_rate_row(int32_t v, int32_t row, int32_t wpm);
/* And the ones a caller makes, for which see src/tv_custom.h. */
int32_t de_v_defined(int32_t v);
int32_t de_v_like(int32_t v);
int32_t de_v_changed(int32_t v);
int32_t de_v_moved(int32_t v);
int32_t de_v_raised(int32_t v);
int32_t de_v_pulsed(int32_t v);
const int32_t *de_v_hiss(int32_t v);
int32_t de_v_value(int32_t v, int32_t param);
void de_v_define(int32_t v, int32_t like, const int32_t *x);
int32_t de_v_pitch(int32_t v);
int32_t de_v_rate_index(int32_t v);
int32_t de_v_speed(int32_t v);
int32_t de_v_p18(int32_t v);
int32_t de_v_p19(int32_t v);
int32_t de_v_p20(int32_t v);
int32_t de_v_p21(int32_t v);
int32_t de_v_voice_c(int32_t v);

/* @0x10014810 */
void TV_THISCALL Stage2_Breaks(Engine *self, int32_t why);
/* @0x10015b30 */
void TV_THISCALL Stage2_Break(Engine *self, Node *n);
/* @0x10015b80 */
int32_t TV_STDCALL Stage2_WhichBreak(int32_t at, int32_t other);
/* @0x10013c10 */
int32_t TV_THISCALL Stage2_Next(Engine *self);
/* @0x10014bc0 */
void TV_THISCALL Stage2_MergeBack(Engine *self);
/* @0x100158a0 */
void TV_THISCALL Stage2_Phoneme(Engine *self);
/* @0x100159c0 */
void TV_THISCALL Stage2_Punctuation(Engine *self);
/* @0x10013dc0 */
int32_t TV_THISCALL Stage2_ScanWord(Engine *self);
/* @0x100146a0 */
void TV_THISCALL Stage2_Cache(Engine *self);
/* @0x10015bb0 */
void TV_THISCALL Stage2_Contour(Engine *self);
/* @0x10015520 */
void TV_THISCALL Stage2_Context(Engine *self);
/* @0x10014c80 */
uint8_t TV_THISCALL Stage2_Length(Engine *self);
/* @0x100151f0 */
void TV_THISCALL Stage2_SetLength(Engine *self);
/* @0x10015830 */
int32_t TV_THISCALL Stage2_Count(Engine *self, Node *n, int32_t mask,
                                 int32_t stop, int32_t limit);
/* @0x10013b00 */
uint8_t TV_THISCALL Stage2_Run(Engine *self);
void de_split_vowel(Engine *self, Node *n);
extern int tv_de_ext_contour;

/* @0x10021190 */
int32_t TV_THISCALL Rule_SayRecord(TextIn *self, Token *t, uint32_t key,
                                   int32_t ending);
/* @0x10021780 */
int32_t TV_THISCALL Rule_SayNumber(TextIn *self, Token *t, uint32_t v);
/* @0x10021870 */
int32_t TV_THISCALL Rule_SayNumberText(TextIn *self, Token *t, uint32_t v);
/* @0x100221c0 */
int32_t TV_THISCALL Rule_Op77(TextIn *self, Token *t, uint32_t v);
/* @0x1001eb00 */
int32_t TV_THISCALL Rule_Op78(TextIn *self, Token **tp, uint32_t v);
/* @0x1001e8d0 */
int32_t TV_THISCALL Rule_Op82(TextIn *self, Token *t, uint32_t v);
/* @0x10021fa0 */
int32_t TV_THISCALL Rule_Op85(TextIn *self, Token *t, uint32_t v);
/* @0x1001eed0 */
int32_t TV_CDECL Word_IsAcronym(const char *s);
/* @0x1001e8a0 */
int32_t TV_CDECL Number_Words(char *digits, char *out, int32_t kind,
                              int32_t mode);
/* @0x1001e420 */
int32_t TV_CDECL Number_WordsEx(char *digits, char *out, int32_t kind,
                                int32_t mode, int32_t depth);
/* @0x1001da10 */
int32_t TV_THISCALL Rule_ClassifyToken(TextIn *self, Token *t);
/* @0x1001e200 */
int32_t TV_STDCALL Rule_ClassifyNumber(Token *t);
/* @0x1000e240 */
void TV_THISCALL Track_Emit(Engine *self, int32_t track);
/* @0x1000e590 */
void TV_THISCALL Track_Shorten(Engine *self);
/* @0x1000e720 */
void TV_THISCALL Track_Trill(Engine *self, uint8_t *buf, int32_t pos, int32_t n,
                             int32_t depth);
/* @0x10016b10 */
void TV_THISCALL Stage3_LoadPhone(Engine *self);
/* @0x10017870 */
void TV_THISCALL Track_AdjustVoice(Engine *self);
/* @0x10017970 */
void TV_THISCALL Track_AdjustVoiced(Engine *self);
/* @0x10017a30 */
void TV_THISCALL Track_AdjustPause(Engine *self);
/* @0x10017b60 */
void TV_THISCALL Track_AfterStop(Engine *self);
/* @0x10017c10 */
void TV_THISCALL Track_SetShapes(Engine *self);
/* @0x10017d20 */
void TV_THISCALL Track_AdjustBoundary(Engine *self);
/* @0x10017e00 */
void TV_THISCALL Stage3_Segment(Engine *self);
/* @0x10018080 */
void TV_THISCALL Track_AdjustSonorant(Engine *self);
/* @0x100183b0 */
void TV_THISCALL Track_AdjustBurst(Engine *self);
/* @0x10019070 */
void TV_THISCALL Track_AdjustGap(Engine *self);
/* @0x10019240 */
void TV_THISCALL Track_SetModes(Engine *self);
/* @0x100192f0 */
void TV_THISCALL Stage3_StopClosure(Engine *self);
/* @0x100194b0 */
void TV_THISCALL Track_AdjustNasal(Engine *self);
/* @0x100195b0 */
void TV_THISCALL Track_AdjustTransition(Engine *self);
/* @0x10019970 */
void TV_THISCALL Track_AdjustLoci(Engine *self);
/* @0x10019ac0 */
void TV_THISCALL Track_Adjust(Engine *self);
/* @0x10019d80 */
void TV_THISCALL Track_Average(Engine *self);
/* @0x10019f50 */
void TV_THISCALL Track_EmitPause(Engine *self);
/* @0x10016f80 */
void TV_THISCALL Stage3_Build(Engine *self);
/* @0x1001aad0 */
void TV_THISCALL Stage1_Marks(Engine *self);
/* @0x1001a970 */
uint8_t TV_THISCALL Stage1_Word(Engine *self);
/* @0x1001a890 */
void TV_THISCALL Stage1_Shift(Engine *self);
/* @0x1001a760 */
Node *TV_THISCALL Stage1_Finish(Engine *self);
/* @0x1001a3a0 */
Node *TV_THISCALL Stage1_Allophone(Engine *self, Node *n);
/* @0x1001c610 */
void TV_THISCALL Stage1_Cuts(Engine *self);
/* @0x10013850 */
void TV_THISCALL Stage1_Spell(Engine *self);
/* the library's: better.c, under TVTTS_EXT_WORDS */
int tv_de_cut_here(const Node *n, const Node *start, const Node *end);
void tv_de_cuts(Engine *self);
int tv_de_ending(Engine *self, const Cell *c, int32_t n, uint8_t kind);
uint8_t tv_de_prefix(Engine *self, Cell *c, int32_t n, uint8_t kind, uint8_t was);
void tv_de_sounds(Engine *self);
void tv_de_stress(Engine *self);
/* ... and words.c: the word at stage 1's cursors, and its sounds put in place of the rules' */
#define TV_DE_WORD 40
int tv_de_word(Engine *self, char *word);
int tv_de_own(Engine *self, const char *word);
void tv_de_parts(Engine *self);         /* and the same for the parts of a longer word */

/* OpenTV: TVTTS_EXT_RHYTHM, the timing of German (rhythm.c). */
int32_t TV_THISCALL de_rhythm_length(Engine *self);
void TV_THISCALL de_rhythm_pause(Engine *self);
uint32_t de_rhythm_frames(const Engine *self, int32_t ms);     /* length.c */
/* @0x10010450 */
void TV_THISCALL Stage1_Stress(Engine *self);
/* @0x100125d0 */
void TV_THISCALL Letters_Word(Engine *self);
/* @0x10012190 */
void TV_THISCALL Letters_Final(Engine *self);
/* @0x10010e70 */
uint8_t TV_THISCALL Cond_All(Engine *self, const uint8_t *p,
                             const uint8_t *end);
#endif /* TV_DE_ENGINE_H */
