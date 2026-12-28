/*
 * The French engine object.
 *
 * CGRM_FR.DLL is the fifth decompilation and the fourth of the 1995 family.  This
 * header began as lang/ita/engine/it_engine.h with the addresses of what
 * tools/xport.py and tools/xsame.py showed to be the same code, and what had no
 * French counterpart was taken out.  It holds two kinds of declaration:
 *
 *   - annotated with an address: where the function is in CGRM_FR.DLL, checked by
 *     the corpus and tools/fuzz.py;
 *   - annotated, and defined in lang/fra/port rather than here: the C runtime's
 *     and the host's, which the hook build calls in the DLL and the library
 *     brings its own of.
 *
 * Field names such as s3_628 carry Spanish offsets, because the Spanish C is what
 * they were named in.  The offsets themselves are French, and are in
 * lang/fra/engine/engine.fields; what only French has is named by its French
 * offset, as d2_8ae4.  docs/FRENCH.md is the working record.
 *
 * Address annotations (/ * @0x10018c10 * /) name the function's address in
 * CGRM_FR.DLL, which is what tools/gen_hookmap.py binds for the hook build.
 */
#ifndef TV_FR_ENGINE_H
#define TV_FR_ENGINE_H

#include "tv_common.h"
/* Stored addresses in the engine's data are four bytes whatever a pointer is
 * on the host, so every table of them is a table of tv_ref.  See src/tv_ref.h. */
#include "tv_ref.h"
#include "tv_rate.h"
#include "tv_own.h"
#include "tv_top.h"

#include "fr_engine_struct.h" /* generated from lang/fra/engine/engine.fields */

/* in_ring and mid_ring are 0x1000; pre_ring is 0x100 (Preformat_Run masks
 * its index with 0xff). */
#define TV_FR_RING_SIZE 0x1000

/* ---- the character rings (ring.c) ---------------------------------------- */

/* @0x10018c10 */
int32_t TV_THISCALL Engine_InFree(Engine *self);
/* @0x10018c30 */
int32_t TV_THISCALL Engine_InGet(Engine *self);
/* @0x10018c70 */
uint8_t TV_THISCALL Engine_InUnget(Engine *self);
/* @0x10018ca0 */
uint8_t TV_THISCALL Engine_InPut(Engine *self, uint8_t c);
/* @0x10018cf0 */
uint8_t TV_THISCALL Engine_InPutEnd(Engine *self);
/* @0x10018b60 */
int32_t TV_THISCALL Engine_MidFree(Engine *self);
/* @0x10018b80 */
int32_t TV_THISCALL Engine_MidGet(Engine *self);
/* @0x10018bc0 */
uint8_t TV_THISCALL Engine_MidPut(Engine *self, uint8_t c);

/* ---- moving input onward (flush.c) --------------------------------------- */

/* @0x10028270 */
void TV_THISCALL Engine_Flush(Engine *self, int32_t new_item);

/* ---- the preformatter (preformat.c) -------------------------------------- */

/* @0x100080f0 */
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
#define TV_FR_NODE_POOL 618

/* @0x10018900 */
uint8_t TV_THISCALL Engine_InputStage(Engine *self);
/* Takes one TextData item from the host into the input ring, cutting it into
 * lines and closing each as a sentence when the PreFormat option is on. */
/* @0x10027e70 */
void TV_THISCALL Engine_Feed(Engine *self, const char *text, uint32_t len,
                             uint32_t *ppos);

/* ---- the node pool (node.c) ---------------------------------------------- */

/* @0x10008c90 */
Node *TV_THISCALL Engine_NodeAlloc(Engine *self, Node *ref, int32_t after,
                                   int32_t type, uint8_t value);
/* @0x10008c20 */
Node *TV_THISCALL Engine_AppendNode(Engine *self, int32_t type, int32_t value);
/* @0x10008e80 */
Node *TV_THISCALL Engine_NodeFree(Engine *self, Node *n, int32_t forward);

/* ---- list surgery (list.c) ----------------------------------------------- */

/* @0x100091e0 */
Node *TV_THISCALL Engine_Unlink(Engine *self, Node *n);
/* @0x10008f90 */
Node *TV_THISCALL Engine_InsertBefore(Engine *self, Node *n, Node *before);

/* ---- the escape parser (escape.c) ---------------------------------------- */

/* @0x10007820 */
void TV_THISCALL Preformat_Run(Engine *self);
void Engine_ZeroDwordIfMinus1(Engine *self, uint32_t off32);

/* ---- leaf utilities (util.c) --------------------------------------------- */

/* @0x10024a10 */
int32_t TV_CDECL Bits_Test(int32_t bit, const uint32_t *bits);
/* @0x10024a50 */
uint32_t TV_CDECL Bits_Set(int32_t bit, uint32_t *bits);
/* @0x10024a80 */
uint32_t TV_CDECL Bits_Clear(int32_t bit, uint32_t *bits);
/* @0x10024ab0 */
int32_t TV_CDECL Bits_Next(int32_t bit, const uint32_t *bits);
/* @0x10011500 */
Node *TV_THISCALL Node_PrevBoundary(Engine *self, Node *n);
/* @0x10011530 */
Node *TV_THISCALL Node_NextWord(Engine *self, Node *n);
/* @0x1000b0a0 */
int32_t TV_STDCALL Synth_MulShr12(int32_t a, int32_t b, int32_t *hi);
/* @0x1000b0c0 */
int32_t TV_STDCALL Synth_MulQ15(int32_t a, int32_t b);

/* @0x1000b090 */
int32_t TV_STDCALL Synth_MulShr11(int32_t a, int32_t b);
/* @0x100190f0 */
uint8_t TV_THISCALL Synth_Gate(Engine *self, int32_t op);
/* @0x10024b20 */
int32_t TV_CDECL Bits_AllIn(const uint32_t *need, const uint32_t *have);
/* @0x10024b50 */
int32_t TV_CDECL Bits_AnyIn(const uint32_t *want, const uint32_t *have);
/* @0x100171d0 */
int32_t TV_STDCALL Synth_ScaleParam(int32_t index, uint8_t raw);

/* A Roman numeral's value, or -1 when the string is not one. */
/* @0x10027880 */
int32_t TV_CDECL Roman_Value(const char *s);
/* Latin-1 in, the letter under the accent out, and the mark it carried left
 * in the caller's byte so the next read picks it up. */
/* @0x10010060 */
uint8_t TV_CDECL Accent_Split(uint8_t *p);
/* The same for the other table pair, keeping the letter's case. */
/* @0x10023360 */
uint8_t TV_CDECL Accent_Fold(uint8_t *p);

/* ---- the TextIn tokenizer (textin.c) -------------------------------------- */

/* @0x10024bd0 */
int32_t TV_THISCALL TextIn_GetChar(TextIn *self);
/* @0x10024c10 */
int32_t TV_THISCALL TextIn_Unget(TextIn *self);
/* @0x10024c30 */
int32_t TV_THISCALL TextIn_PutString(TextIn *self, const char *s);
/* @0x10024b80 */
int32_t TV_CDECL AllocString(char **p, int32_t n);
/* @0x10024920 */
Token *TV_THISCALL TextIn_RemoveToken(TextIn *self, Token *t, int32_t dir);
/* @0x10024700 */
Token *TV_THISCALL TextIn_InsertAfter(TextIn *self, Token *ref);
/* @0x10024780 */
Token *TV_THISCALL TextIn_InsertBefore(TextIn *self, Token *ref);
/* @0x10024810 */
Token *TV_THISCALL TextIn_Reattach(TextIn *self, Token *ref, int32_t dir);
/* @0x10023910 */
int32_t TV_THISCALL TextIn_Tokenize(TextIn *self);
/* @0x10023860 */
int32_t TV_THISCALL TextIn_Flush(TextIn *self, int32_t final);
/* @0x100224c0 */
int32_t TV_THISCALL TextIn_Unmatched(TextIn *self, Token *t);

/* ---- the C runtime the engine calls --------------------------------------
 * Statically linked into CGRM_FR.DLL, so the hook build binds these to the
 * DLL's own copies and memory from its heap is always freed by its heap. */

/* @0x1002904a */
void *TV_CDECL tv_malloc(size_t n);
/* @0x10028fc1 */
void TV_CDECL tv_free(void *p);
/* @0x10028c1d */
void *TV_CDECL tv_new(size_t n);
/* @0x10032862 */
char *TV_CDECL tv_itoa(int32_t value, char *buf, int32_t radix);
/* @0x10028dfc */
char *TV_CDECL tv_strchr(const char *s, int32_t c);
/* @0x10029ae1 */
int32_t TV_CDECL tv_atoi(const char *s);
/* @0x10029a4c */
int32_t TV_CDECL tv_atol(const char *s);
/* @0x10029af0 */
char *TV_CDECL tv_strstr(const char *s, const char *sub);
/* @0x10029195 */
char *TV_CDECL tv_strlwr(char *s);

/* the tokenizer proper */
/* @0x100239a0 */
int32_t TV_THISCALL TextIn_ReadToken(TextIn *self, Token **out);
/* @0x10024220 */
int32_t TV_THISCALL TextIn_Split(TextIn *self, Token **t);
/* The same tokenizer over a string rather than the input ring, splitting each
 * token as it goes; `mark` puts flag 3 on every one of them. */
/* @0x10023cd0 */
int32_t TV_THISCALL TextIn_TokenizeText(TextIn *self, const char *text,
                                        int32_t mark);
/* @0x10024430 */
int32_t TV_THISCALL TextIn_Mode4(TextIn *self, Token *t);
/* Puts a string into the list as a new token's replacement text, before the
 * token given when dir is -1 and after it otherwise. */
/* @0x10024890 */
int32_t TV_THISCALL TextIn_InsertText(TextIn *self, Token *ref,
                                      const char *text, int32_t dir);
/* @0x10028220 */
uint8_t TV_THISCALL Engine_CreateTextIn(Engine *self);
/* @0x10023750 */
TextIn *TV_THISCALL TextIn_Construct(TextIn *self, int32_t mode);
/* @0x10023810 */
int32_t TV_THISCALL TextIn_Reset(TextIn *self);
/* @0x10025090 */
int32_t TV_THISCALL TextIn_Advance(TextIn *self);
/* Reads one ESC[ sequence into a token of its own, or puts the characters
 * back when it is not one. */
/* @0x10024050 */
int32_t TV_THISCALL TextIn_ReadEscape(TextIn *self, const char *base,
                                      int32_t *ppos, int32_t no_mode4);
/* Reads one line into a buffer, giving the index of its first space. */
/* @0x10028a30 */
int32_t TV_THISCALL TextIn_ReadLine(TextIn *self, char *buf,
                                    int32_t *first_space);
/* Reads the headers of a mail message, when mode 4 says the text is one. */
/* @0x100282f0 */
int32_t TV_THISCALL TextIn_Mode4Reset(TextIn *self);
/* The three headers mode 4 speaks.  Mode4_Header takes 1 for Subject, 2 for Cc
 * and 3 for Bcc, and refuses anything else.  Both of the others write into the
 * text they are given. */
/* @0x10028670 */
int32_t TV_THISCALL Mode4_From(TextIn *self, char *text);
/* @0x10028810 */
int32_t TV_THISCALL Mode4_Header(TextIn *self, const char *text,
                                 int32_t which);
/* @0x10028910 */
int32_t TV_THISCALL Mode4_Date(TextIn *self, char *text);
/* Which rule tables a token's flags select, and the ESC[nX mode change. */
/* @0x10025120 */
int32_t TV_THISCALL Rule_Select(TextIn *self, Token *t, int32_t *bits,
                               int16_t **tables);
/* Tells the SAPI object the tokenizer's mode. */
/* @0x10024c80 */
void TV_THISCALL TextIn_PublishMode(TextIn *self);
/* @0x10025450 */
int32_t TV_THISCALL Rule_Run(TextIn *self, Token **t);
/* @0x100266c0 */
int32_t TV_THISCALL TextIn_Emit(TextIn *self, int32_t final);
/* @0x10018790 */
void TV_THISCALL Queue_Push(void *queue, void *data, int32_t len);

/* ---- the engine object's life (engine.c) ---------------------------------- */

/* @0x1000dda0 */
Engine *TV_THISCALL Engine_Construct(Engine *self);
/* @0x10008730 */
int32_t TV_THISCALL Engine_Init(Engine *self);
/* @0x100087b0 */
int32_t TV_THISCALL Engine_Reset(Engine *self);
/* @0x100188b0 */
void TV_THISCALL Engine_ResetRings(Engine *self);
/* @0x10008fb0 */
void TV_THISCALL Engine_ResetNodes(Engine *self);
/* @0x10008880 */
int32_t TV_THISCALL Engine_Step(Engine *self);

/* the reset chain and the stages */
/* @0x100077a0 */
void TV_THISCALL Preformat_Reset(Engine *self);
/* @0x10018d60 */
void TV_THISCALL Synth_InitFilters(Engine *self);
/* @0x1000af10 */
void TV_THISCALL Output_Reset(Engine *self, int16_t rate);
/* @0x10019700 */
void TV_THISCALL Prosody_Reset(Engine *self);
/* @0x1000ed60 */
uint8_t TV_THISCALL Stage0_Run(Engine *self);
/* Looks the word between stage 1's cursors up in the exception lexicon and
 * replaces it when it is there. */
/* @0x10001040 */
uint8_t TV_THISCALL Stage1_Lexicon(Engine *self);
/* Appends one byte to a growable byte list; the host's, not the engine's. */
/* @0x1000def0 */
uint8_t TV_THISCALL ByteList_Add(void *list, int32_t byte);
/* @0x100077c0 */
uint8_t TV_THISCALL Synth_Step(Engine *self);
/* the frame generator and the parameter-list builder it sits between */
/* @0x10009db0 */
void TV_THISCALL Synth_Generate(Engine *self, uint16_t rate,
                                const int16_t *coef);
/* @0x10019720 */
void TV_THISCALL Prosody_Build(Engine *self);

/* ---- stage windows (stage.c) --------------------------------------------- */

/* @0x100090f0 */
uint8_t TV_THISCALL Engine_TypeSelected(Engine *self, Node *n);
/* @0x10008d60 */
Node *TV_THISCALL Engine_StagePrev(Engine *self, Node *n);
/* @0x10008f60 */
Node *TV_THISCALL Engine_StageNext(Engine *self, Node *n);
/* @0x10009120 */
uint8_t TV_THISCALL Engine_StageBegin(Engine *self, StageCtx *st);
/* @0x10008d90 */
uint8_t TV_THISCALL Engine_StageEnd(Engine *self);

/* ---- control nodes (control.c) -------------------------------------------- */

/* @0x10019160 */
uint8_t TV_THISCALL Engine_RunControl(Engine *self);

/* ---- stage 0 helpers (stage0.c) ------------------------------------------ */

/* @0x1000ed10 */
void TV_THISCALL Stage0_Reset(Engine *self);
/* @0x1000fa50 */
uint8_t TV_CDECL Stage0_CharClass(int32_t cls, uint8_t c);
/* @0x1000f9b0 */
uint8_t TV_THISCALL Stage0_MatchWord(Engine *self, uint8_t list, uint8_t fold_case);
/* @0x1000f880 */
uint8_t TV_THISCALL Stage0_Finish(Engine *self, uint8_t done);
/* The sweep Stage0_Finish runs over a finished window, and the test it applies to
 * each node. */
/* @0x10009200 */
int32_t TV_THISCALL Stage0_IsStray(Engine *self, uint8_t value, int32_t type);
/* @0x10009240 */
int32_t TV_THISCALL Stage0_Sweep(Engine *self);
/* Appends one node to stage 0's output, in front of the control node while
 * there is one and on the end of the work list once there is not. */
/* @0x1000f900 */
void TV_THISCALL Stage0_Emit(Engine *self, int32_t type, uint8_t value);
/* Whether a character is one the rules can name: not C, F, I, N or x. */
/* @0x1000fb00 */
uint8_t TV_CDECL Stage0_IsPlain(uint8_t c);

/* ---- stage 4 and the parameter tracks (stage4.c) ------------------------- */

/* @0x10004830 */
void TV_THISCALL Stage4_Reset(Engine *self);
/* @0x10004840 */
int32_t TV_THISCALL Stage4_Run(Engine *self);

/* ---- the parameter setters and the diagnostics (params.c) ---------------- */

/* @0x10008af0 */
void TV_THISCALL Engine_SetPitch(Engine *self, int32_t pitch);
/* @0x10008b20 */
void TV_THISCALL Engine_SetSpeed(Engine *self, int32_t wpm);
/* @0x10008b50 */
void TV_THISCALL Engine_SetVolume(Engine *self, uint32_t vol);
/* @0x10008bd0 */
void TV_THISCALL Engine_SetVoice(Engine *self, uint32_t voice);
/* Both stubbed out in the shipping build; see the note in params.c. */
/* @0x10008c00 */
void TV_CDECL Engine_Trace(void *obj, const char *fmt, ...);
/* @0x10008c10 */
void TV_THISCALL Engine_Error(Engine *self, int32_t code);

/* ---- the rule interpreter's helpers (rule.c) ----------------------------- */

/* @0x10026c60 */
int32_t TV_STDCALL Rule_TestBits(const uint32_t *want, Token *t, int32_t any);
/* @0x10026c30 */
int32_t TV_THISCALL Rule_SetTrail(TextIn *self, Token *t, uint32_t v);
/* @0x10026c00 */
int32_t TV_THISCALL Rule_MatchTrail(TextIn *self, Token *t);
/* digits must be writable: above three digits the formatter truncates it in
 * place as it recurses and puts it back before returning.  See rule.c. */
/* @0x100270d0 */
int32_t TV_THISCALL Rule_SayGroupedNumber(TextIn *self, Token **first,
                                          uint32_t v, int32_t force_space);
/* @0x100269f0 */
int32_t TV_THISCALL Rule_SayRecord(TextIn *self, Token *t,
                                   uint32_t key, int32_t plural);
/* @0x100235b0 */
int32_t TV_CDECL Word_IsAcronym(const char *s);
/* @0x100233e0 */
int32_t TV_THISCALL Rule_Acronym(TextIn *self, Token *t, uint32_t v);
/* Returns the value it parsed, which Rule_SayGroupedNumber stores back
 * into Token.num; every other caller ignores it. */
/* @0x10022e80 */
int32_t TV_CDECL Number_Words(char *digits, char *out,
                              int32_t style, int32_t mode);
/* and the six-argument formatter behind it, which recurses on itself */
/* @0x10022720 */
int32_t TV_CDECL Number_WordsEx(char *digits, char *out,
                                int32_t style, int32_t mode, int32_t a, int32_t b);
/* @0x10026d50 */
int32_t TV_THISCALL Rule_SayNumber(TextIn *self, Token *t, uint32_t v);
/* @0x10026e40 */
int32_t TV_THISCALL Rule_SayNumberText(TextIn *self, Token *t, uint32_t v);
/* @0x10027d10 */
int32_t TV_THISCALL Rule_SpellOut(TextIn *self, Token *t,
                                  uint32_t v, int32_t all);
/* @0x10026ca0 */
int32_t TV_THISCALL Rule_InsertWord(TextIn *self, Token *ref,
                                    uint32_t v, int32_t dir);
/* @0x100267c0 */
int32_t TV_THISCALL Rule_Scan(TextIn *self, const uint32_t *want, Token *t,
                              int32_t dir, int32_t count, int32_t check);
/* @0x100249b0 */
Token *TV_THISCALL TextIn_Detach(TextIn *self, Token *t);
/* @0x10024ca0 */
int32_t TV_THISCALL TextIn_Error(TextIn *self, int32_t code);

/* ---- the rule interpreter (interp.c) ------------------------------------- */

/* @0x10025590 */
int32_t TV_THISCALL Rule_Eval(TextIn *self, Token **cursor, Token **anchor,
                              uint32_t v);

/* The eight handlers the corpus never reaches, still bound to the DLL.  They
 * are named for the opcode that calls them, which is the only thing
 * established about them; nothing here claims to know what they do. */
/* @0x100268f0 */
int32_t TV_THISCALL Rule_Op60(TextIn *self, const uint32_t *want, Token *t,
                              int32_t dir);
/* @0x10026b30 */
int32_t TV_THISCALL Rule_Op64(TextIn *self, Token *t, uint32_t v, int32_t n,
                              int32_t flag);
/* @0x100276f0 */
int32_t TV_THISCALL Rule_Op77(TextIn *self, Token *t, uint32_t v);
/* @0x10023110 */
int32_t TV_THISCALL Rule_Op78(TextIn *self, Token **t, uint32_t v);
/* @0x10026f80 */
int32_t TV_THISCALL Rule_Op80(TextIn *self, Token *t, uint32_t v);
/* @0x10023050 */
int32_t TV_THISCALL Rule_Op82(TextIn *self, Token *t, uint32_t v);
/* @0x100274b0 */
int32_t TV_THISCALL Rule_Op85(TextIn *self, Token *t, uint32_t v);

/* ---- the lexicon and abbreviation indexes (tables.c) --------------------- */

/* @0x10024cd0 */
int32_t TV_CDECL Abbrev_Init(void);
/* The same search over the abbreviation table. */
/* @0x10024d10 */
int32_t TV_CDECL Abbrev_Find(const char *word, int32_t *first);
/* Looks the token up in the abbreviation table and, when one of the records
 * fits, copies it onto the token. */
/* @0x10024e00 */
int32_t TV_CDECL Rule_MatchAbbrev(Token *t);
/* Flags a numeric token as a plain number, an ordinal, a day, a month, a year,
 * an hour or minutes, from what follows it and what came before. */
/* @0x100224d0 */
int32_t TV_STDCALL Rule_ClassifyNumber(Token *t);
/* Counts what the token's characters are and turns the counts into flags: all
 * capitals, all punctuation, a Roman numeral, a dotted abbreviation, a number.
 * Always returns 1. */
/* @0x10022040 */
int32_t TV_THISCALL Rule_ClassifyToken(TextIn *self, Token *t);

/*
 * OpenTV's extensions, each off unless the library turns it on: see tvtts.h.
 * Pitch lifts Stage2_Pitch's ceiling of 240 to 500; contour keeps the intonation
 * from shrinking as the pitch goes up; floor lets the voice below 60 Hz; and rate
 * makes sense of speeds above the engine's table.
 */
extern int tv_fr_ext_pitch;
extern int tv_fr_ext_contour;
extern int tv_fr_ext_floor;
extern int tv_fr_ext_rate;
extern int tv_fr_ext_fine;
extern int tv_fr_ext_glide;
extern int tv_fr_ext_exclaim;
extern int tv_fr_ext_limit;
extern int tv_fr_ext_long;
extern int tv_fr_ext_clarity;
extern int tv_fr_ext_melody;
extern int tv_fr_ext_vowels;
extern int tv_fr_ext_words;
extern int tv_fr_ext_speakers;
extern int tv_fr_ext_rhythm;
extern int tv_fr_ext_consonants;

/* OpenTV: the words the engine gets wrong (words.c); see tvtts.h. */
const char *TV_THISCALL tv_fr_own(Engine *self);
void TV_THISCALL tv_fr_put(Engine *self, const char *pron);
int TV_THISCALL tv_fr_silent_ent(Engine *self);
int TV_THISCALL tv_fr_ente(const Engine *self);
int tv_fr_not_abbrev(const Token *t);
int TV_THISCALL tv_fr_is_tous(const Engine *self);
int TV_THISCALL tv_fr_all_of_them(const Engine *self, int ends);
extern const TvRateCurve tv_fr_rate_curve;
extern const TvRateCurve tv_fr_rate_curve_paced;
const TvRateCurve *tv_fr_curve(void);   /* which of them goes with the timing */
/* (400 - 46) >> 3; the row Engine_SetSpeed will not go past. */
#define FR_RATE_ROW_MAX 44

/*
 * OpenTV: voices of our own, past the ten the DLL carries.  The mechanism is
 * the English engine's mirrored for this one; see lang/fra/engine/voices.c.
 */
#define FR_STOCK_VOICES 10
#define FR_V_INHERIT    (-0x7fffffff)

typedef struct {
    const char *name;
    int32_t     base;           /* the stock voice anything unset comes from */
    int32_t     adjust[15];     /* the fifteen-wide row, or FR_V_INHERIT */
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
} FrVoiceDef;

extern const int32_t fr_extra_voice_count;
const char *fr_extra_voice_name(int32_t v);
const int32_t *fr_v_adjust(int32_t v);
int32_t fr_v_gain(int32_t voice, int32_t v);
int32_t fr_v_aspir(int32_t voice);
/* What a voice of our own has that the engine does not, or NULL for a stock one; and the
 * stock voice it is based on. */
const TvOwn *fr_v_own(int32_t v);
int32_t fr_v_base(int32_t v);
int32_t fr_v_american(int32_t v);
/* The pitch stage 2 builds a contour on, which for a stock voice is the one it is
 * set to speak at; and what a voice set to `set` makes of a frame's track 17. */
int32_t fr_v_contour(const StageCtx *st);
int32_t fr_v_pitched(int32_t v, int32_t set, int32_t track);
/* The row a voice speaks a rate at, which without TVTTS_EXT_FINE is the rate's. */
int32_t fr_v_rate_row(int32_t v, int32_t row, int32_t wpm);
/* And the ones a caller makes, for which see src/tv_custom.h. */
int32_t fr_v_defined(int32_t v);
int32_t fr_v_like(int32_t v);
int32_t fr_v_changed(int32_t v);
int32_t fr_v_moved(int32_t v);
int32_t fr_v_raised(int32_t v);
int32_t fr_v_pulsed(int32_t v);
const int32_t *fr_v_hiss(int32_t v);
int32_t fr_v_value(int32_t v, int32_t param);
void fr_v_define(int32_t v, int32_t like, const int32_t *x);
int32_t fr_v_pitch(int32_t v);
int32_t fr_v_rate_index(int32_t v);
int32_t fr_v_speed(int32_t v);
int32_t fr_v_p18(int32_t v);
int32_t fr_v_p19(int32_t v);
int32_t fr_v_p20(int32_t v);
int32_t fr_v_p21(int32_t v);
int32_t fr_v_voice_c(int32_t v);

/* @0x10022eb0 */
int32_t TV_THISCALL Number_Liaison(TextIn *self, const char *digits, char *words,
                                   int32_t mode, Token *t);

/* ---- letters to phonemes ---- */

/* One rule for a letter.  The rules for a letter follow each other in memory and
 * are tried in order. */
typedef struct LtsEntry {
    tv_ref left;        /* 0x00 left-context letters, matched backwards */
    tv_ref out;         /* 0x04 the phonemes to emit */
    tv_ref cond;        /* 0x08 the context condition program */
    tv_ref want;        /* 0x0c the two feature masks the rule needs */
    tv_ref set;         /* 0x10 the two feature masks it leaves behind */
} LtsEntry;

/* What may be put on the front of a word, or on its end. */
typedef struct LtsRule {
    tv_ref text;        /* 0x00 the letters, in match order */
    tv_ref cond;        /* 0x04 the context condition program */
    uint8_t b08;        /* 0x08 look the word up again without it */
    uint8_t b09;        /* 0x09 the category it gives the word */
    uint8_t b0a;        /* 0x0a an elided word */
    uint8_t b0b;
    tv_ref next;        /* 0x0c the list to try after it */
} LtsRule;

/* ---- stage 2 ---- */
/* @0x10011100 */
int32_t TV_THISCALL Stage2_ScanWord(Engine *self);
/* @0x100118b0 */
void TV_THISCALL Stage2_Breaks(Engine *self, int32_t why);
/* @0x10011de0 */
int32_t TV_THISCALL Stage2_Consonants(Engine *self);
/* @0x10011e30 */
int32_t TV_THISCALL Stage2_WordVowels(Engine *self);
/* @0x10011e80 */
int32_t TV_THISCALL Stage2_PhraseVowels(Engine *self, Node *n);
/* @0x10011ee0 */
uint8_t TV_THISCALL Stage2_LastAccent(Engine *self);
/* @0x10011f40 */
uint8_t TV_THISCALL Stage2_AfterUnvoiced(Engine *self);
/* @0x10011fc0 */
uint8_t TV_THISCALL Stage2_AccentEnds(Engine *self);
/* @0x10010f50 */
int32_t TV_THISCALL Stage2_Next(Engine *self);
/* @0x10010e50 */
uint8_t TV_THISCALL Stage2_Run(Engine *self);
/* @0x100114b0 */
void TV_THISCALL Stage2_Reset(Engine *self);
/* @0x10011760 */
void TV_THISCALL Stage2_Context(Engine *self);
/* @0x10015510 */
void TV_THISCALL Stage2_Releases(Engine *self);
/* @0x10015860 */
void TV_THISCALL Stage2_Phoneme(Engine *self);
/* @0x100115d0 */
void TV_THISCALL Stage2_Adjust(Engine *self, int32_t after);
/* @0x10011560 */
void TV_THISCALL Stage2_Word(Engine *self);
/* @0x10011d20 */
void TV_THISCALL Stage2_BeginLine(Engine *self, uint8_t ask);
/* @0x100120b0 */
void TV_THISCALL Stage2_Space(Engine *self);
/* @0x10012170 */
void TV_THISCALL Stage2_Pitch(Engine *self);
/* @0x10015b20 */
void TV_THISCALL Stage2_Pause(Engine *self);

/* OpenTV: the melody of French (melody.c); see tvtts.h. */
#define MEL_NONE (-1000)                /* the pause has the pitch it had */
uint8_t tv_fr_ends_in(Engine *self, Node *n);
void TV_THISCALL fr_melody_plan(Engine *self, Node *n, int32_t line);
int32_t TV_THISCALL fr_melody_comma(Engine *self, Node *const *marks, int32_t i);
Node *TV_THISCALL fr_melody_cut(Engine *self, Node *n, Node *end);
void TV_THISCALL fr_melody_mark(Engine *self);
void TV_THISCALL fr_melody_reset(Engine *self);
void TV_THISCALL fr_melody_pitch(Engine *self, int32_t *tone);
uint8_t TV_THISCALL fr_melody_soft(const Engine *self);
void TV_THISCALL fr_melody_length(Engine *self);
int32_t TV_THISCALL fr_melody_groups(Engine *self, Node *n, uint8_t *place);
int TV_THISCALL fr_melody_ending(const Engine *self);

/* OpenTV: a group of words, for its tune (tune.c): its vowels, and where it is in the phrase
 * as fr_tunes.txt counts it. */
#define FR_TUNE_GROUPS 140
typedef struct {
    int32_t from, last;                 /* its first vowel, and the one with the accent */
    int32_t end, before, first, left, opens;
} FrTuneGroup;
int32_t fr_tune_tone(int32_t t);
int32_t fr_tune_pick(const FrTuneGroup *g, int32_t groups, const uint8_t *kind,
                     int32_t was, int16_t *tune);

/* OpenTV: the timing of French (rhythm.c); see tvtts.h.  Where a vowel is: in the middle of
 * its group, in a small word, in the first syllable of a word that the group is about, or at
 * the group's end, and then how much is made of it in hundredths. */
enum { RHY_MIDDLE, RHY_SMALL, RHY_FIRST, RHY_ENDS };
#define RHY_PACE 155                    /* how much faster the tracks are read, in hundredths */
#define RHY_LENT 0x100u                 /* of a node: a consonant that is lent to a word */
void TV_THISCALL fr_rhythm_elide(Engine *self);
void TV_THISCALL fr_rhythm_plan(Engine *self, Node *n);
void TV_THISCALL fr_rhythm_length(Engine *self);
int TV_THISCALL fr_rhythm_stops(const Engine *self, const Node *n);
void TV_THISCALL fr_rhythm_stop(Engine *self, Node *n);
int32_t TV_THISCALL fr_length_at_speed(Engine *self, int32_t ms, int32_t least);
/* @0x100131a0 */
int32_t TV_THISCALL Cluster_Index(Engine *self, int32_t n, uint8_t a, uint8_t b,
                                  uint8_t c, uint8_t d);
/* @0x10012770 */
void TV_THISCALL Stage2_InitClusters(Engine *self);
/* @0x10013040 */
void TV_THISCALL Stage2_InitLengths(Engine *self);
/* @0x10013310 */
void TV_THISCALL Cluster_Divide(Engine *self);
/* @0x10013630 */
void TV_THISCALL Cluster_Begin(Engine *self);
/* @0x100136f0 */
void TV_THISCALL Length_AfterVowel(Engine *self, uint8_t p);
/* @0x100137a0 */
void TV_THISCALL Length_Coda(Engine *self, uint8_t a, uint8_t p);
/* @0x10013a10 */
void TV_THISCALL Length_Onset(Engine *self, uint8_t a, uint8_t q);
/* @0x10013ba0 */
void TV_THISCALL Length_OnsetFirst(Engine *self, int32_t n);
/* @0x10013e80 */
void TV_THISCALL Length_OnsetRest(Engine *self, int32_t left, int32_t n);
/* @0x100142f0 */
void TV_THISCALL Length_CodaFirst(Engine *self);
/* @0x100144c0 */
void TV_THISCALL Length_CodaRest(Engine *self, int32_t n);
/* @0x100147b0 */
void TV_THISCALL Length_Consonant(Engine *self);
/* @0x100148a0 */
void TV_THISCALL Length_Vowel(Engine *self);
/* @0x10014b60 */
void TV_THISCALL Length_Toward(Engine *self, int32_t k, int32_t len, int32_t *pct);
/* @0x10014b90 */
void TV_THISCALL Length_Place(Engine *self);
/* @0x10014f20 */
void TV_THISCALL Length_Phrase(Engine *self);
/* @0x100152b0 */
void TV_THISCALL Stage2_Length(Engine *self);

/* ---- stage 3 and the tracks ---- */
/* @0x1000e030 */
void TV_THISCALL Track_Fill(Engine *self, int32_t track, int32_t pos, int32_t n,
                            uint8_t value);
/* @0x1000e070 */
void TV_THISCALL Track_FillMarked(Engine *self, int32_t track, int32_t pos,
                                  int32_t n, uint8_t value);
/* @0x1000e0d0 */
void TV_THISCALL Track_Glide(Engine *self, int32_t track, int32_t pos, int32_t n,
                             int32_t glide, uint8_t from, uint8_t to);
/* @0x1000e2f0 */
void TV_THISCALL Track_BlendBack(Engine *self, int32_t track, int32_t pos,
                                 int32_t n, uint8_t to);
/* @0x1000e540 */
void TV_THISCALL Track_BlendDelta(Engine *self, int32_t track, int32_t pos,
                                  int32_t n, int32_t delta);
/* @0x1000e630 */
void TV_THISCALL Track_Trill(Engine *self, int32_t track, int32_t pos, int32_t n);
/* @0x1000e6a0 */
void TV_THISCALL Tracks_Draw(Engine *self, int32_t dur);
/* @0x10015ea0 */
void TV_THISCALL Synth_ResetTracks(Engine *self);
/* @0x10015f70 */
void TV_THISCALL Tracks_Want(Engine *self, int32_t frames);
/* @0x10015f80 */
uint8_t TV_THISCALL Tracks_Op(Engine *self, int32_t op, int32_t arg);
/* @0x10016b10 */
void TV_THISCALL Stage3_Reset(Engine *self);
/* @0x10017100 */
Node *TV_THISCALL Stage3_Insert(Engine *self, Node *ref, int32_t after);
/* @0x100164e0 */
Node *TV_THISCALL Stage3_Look(Engine *self, Node *n);
/* @0x100165e0 */
int32_t TV_THISCALL Stage3_FillFrames(Engine *self, uint8_t mode, int32_t count,
                                      int32_t room, uint8_t rebuild);
/* @0x10016490 */
int32_t TV_THISCALL Stage3_End(Engine *self, int32_t how);
/* @0x10016040 */
int32_t TV_THISCALL Stage3_Run(Engine *self);
/* @0x100167a0 */
void TV_THISCALL Phone_Targets(Engine *self);
/* @0x1001b550 */
void TV_THISCALL Phone_Pause(Engine *self);
/* @0x1001b900 */
void TV_THISCALL Phone_Tone(Engine *self);
/* @0x1001a110 */
int32_t TV_CDECL Phone_Between(int32_t a, int32_t b, int32_t less);
/* @0x1001a140 */
void TV_THISCALL Phone_Meet(Engine *self);
/* @0x1001a3b0 */
void TV_THISCALL Phone_Join(Engine *self, uint8_t slow);
/* @0x1001a630 */
void TV_THISCALL Phone_JoinVoiced(Engine *self, uint8_t nasal);
/* @0x10016b70 */
void TV_THISCALL Phone_Draw(Engine *self);
/* @0x1001ab20 */
void TV_THISCALL Phone_Devoice(Engine *self);
/* @0x1001ab50 */
void TV_THISCALL Nasal_Locus(Engine *self);
/* @0x1001abb0 */
void TV_THISCALL Phone_Nasal(Engine *self);
/* @0x1001efc0 */
void TV_THISCALL Son_VelarLocus(Engine *self);
/* @0x1001eff0 */
void TV_THISCALL Son_Stop(Engine *self);
/* @0x1001f020 */
void TV_THISCALL Son_AfterGlide(Engine *self);
/* @0x1001f040 */
void TV_THISCALL Son_AfterNasal(Engine *self);
/* @0x1001f0a0 */
void TV_THISCALL Son_AfterRelease(Engine *self);
/* @0x1001f0f0 */
void TV_THISCALL Son_AfterStop(Engine *self);
/* @0x1001f110 */
void TV_THISCALL R_Before(Engine *self);
/* @0x1001f120 */
void TV_THISCALL R_Slow(Engine *self);
/* @0x1001f140 */
void TV_THISCALL R_AfterStop(Engine *self);
/* @0x1001f160 */
void TV_THISCALL R_AfterFricative(Engine *self);
/* @0x1001f180 */
void TV_THISCALL Son_AfterNg(Engine *self);
/* @0x1001f1d0 */
void TV_THISCALL R_AfterVowel(Engine *self);
/* @0x1001f2f0 */
void TV_THISCALL Phone_L(Engine *self);
/* @0x1001f690 */
void TV_THISCALL Phone_R(Engine *self);
/* @0x1001fa70 */
void TV_THISCALL Phone_W(Engine *self);
/* @0x1001fdd0 */
void TV_THISCALL Phone_H(Engine *self);
/* @0x10020020 */
void TV_THISCALL Phone_Y(Engine *self);
/* @0x1001bab0 */
void TV_THISCALL Vowel_FromPause(Engine *self);
/* @0x1001bad0 */
void TV_THISCALL Vowel_OwnBands(Engine *self);
/* @0x1001baf0 */
void TV_THISCALL Vowel_AfterRelease(Engine *self);
/* @0x1001bb10 */
void TV_THISCALL Vowel_AfterFricative(Engine *self);
/* @0x1001bb50 */
void TV_THISCALL Vowel_AfterFricativeRelease(Engine *self);
/* @0x1001bb80 */
void TV_THISCALL Vowel_AfterStop(Engine *self);
/* @0x1001bbc0 */
void TV_THISCALL Vowel_QuickF1(Engine *self);
/* @0x1001bbe0 */
void TV_THISCALL Vowel_VelarLocus(Engine *self);
/* @0x1001bc40 */
void TV_THISCALL Vowel_AfterR(Engine *self);
/* @0x1001bc60 */
void TV_THISCALL Vowel_AfterGlide(Engine *self);
/* @0x1001bc80 */
void TV_THISCALL Vowel_AfterL(Engine *self);
/* @0x1001bcb0 */
void TV_THISCALL Vowel_AfterGn(Engine *self);
/* @0x1001bce0 */
void TV_THISCALL Vowel_AfterNasal(Engine *self);
/* @0x1001bd40 */
void TV_THISCALL Vowel_AfterNg(Engine *self);
/* @0x1001bd90 */
void TV_THISCALL Phone_Vowel(Engine *self);
/* @0x1001c220 */
void TV_THISCALL Phone_BackVowel(Engine *self);
/* @0x1001c550 */
void TV_THISCALL Phone_I(Engine *self);
/* @0x1001c880 */
void TV_THISCALL Phone_Final(Engine *self);
/* @0x1001cb40 */
void TV_THISCALL Phone_NasalVowel(Engine *self);
/* @0x1001cf80 */
void TV_THISCALL Fric_Breathe(Engine *self);
/* @0x1001d010 */
void TV_THISCALL Fric_VoicedAfterNasal(Engine *self);
/* @0x1001d080 */
void TV_THISCALL Fric_AfterNasal(Engine *self);
/* @0x1001d100 */
void TV_THISCALL Fric_AfterFricative(Engine *self);
/* @0x1001d160 */
void TV_THISCALL Fric_VoicedAfterFricative(Engine *self);
/* @0x1001d1d0 */
void TV_THISCALL Fric_AfterVoiced(Engine *self);
/* @0x1001d220 */
void TV_THISCALL Fric_AfterStop(Engine *self);
/* @0x1001d2b0 */
void TV_THISCALL Fric_Short(Engine *self);
/* @0x1001d340 */
void TV_THISCALL Fric_VoicedShort(Engine *self);
/* @0x1001d3d0 */
void TV_THISCALL Fric_AfterVowel(Engine *self);
/* @0x1001d3f0 */
void TV_THISCALL Fric_Voice(Engine *self);
/* @0x1001d410 */
void TV_THISCALL Phone_C(Engine *self);
/* @0x1001d7e0 */
void TV_THISCALL Phone_F(Engine *self);
/* @0x1001dbf0 */
void TV_THISCALL Phone_J(Engine *self);
/* @0x1001e050 */
void TV_THISCALL Phone_Rr(Engine *self);
/* @0x1001e3c0 */
void TV_THISCALL Phone_S(Engine *self);
/* @0x1001e740 */
void TV_THISCALL Phone_V(Engine *self);
/* @0x1001ebc0 */
void TV_THISCALL Phone_Z(Engine *self);
/* @0x1001af80 */
void TV_THISCALL Locus_Fricative(Engine *self);
/* @0x1001afc0 */
void TV_THISCALL Release_AfterFricative(Engine *self);
/* @0x1001b000 */
void TV_THISCALL Release_Front(Engine *self);
/* @0x1001b050 */
void TV_THISCALL Locus_Stop(Engine *self);
/* @0x1001b090 */
void TV_THISCALL Release_AfterStop(Engine *self);
/* @0x1001b0d0 */
void TV_THISCALL Release_Labial(Engine *self);
/* @0x1001b140 */
void TV_THISCALL Pause_Breathe(Engine *self);
/* @0x1001b190 */
void TV_THISCALL Pause_AfterNasal(Engine *self);
/* @0x1001b200 */
void TV_THISCALL Pause_VelarLocus(Engine *self);
/* @0x1001b260 */
void TV_THISCALL Phone_Release(Engine *self);
/* @0x100202d0 */
void TV_THISCALL Stop_Widen(Engine *self);
/* @0x100202f0 */
void TV_THISCALL Stop_RaiseF1(Engine *self);
/* @0x10020310 */
void TV_THISCALL Stop_Breathe(Engine *self);
/* @0x10020350 */
void TV_THISCALL Stop_Burst(Engine *self);

/* OpenTV: TVTTS_EXT_CONSONANTS; see noise.c. */
void TV_THISCALL fr_noise(Engine *self);
int32_t fr_noise_was(int track, uint8_t v);
/* @0x10020420 */
void TV_THISCALL Stop_AfterVoice(Engine *self);
/* @0x10020450 */
void TV_THISCALL Stop_AfterFricative(Engine *self);
/* @0x10020470 */
void TV_THISCALL Stop_AfterNoVoice(Engine *self);
/* @0x100204b0 */
void TV_THISCALL Stop_AfterVowel(Engine *self);
/* @0x100204f0 */
void TV_THISCALL Stop_Voice(Engine *self);
/* @0x10020510 */
void TV_THISCALL Phone_B(Engine *self);
/* @0x10020890 */
void TV_THISCALL Phone_D(Engine *self);
/* @0x10020b50 */
void TV_THISCALL Phone_G(Engine *self);
/* @0x10021160 */
void TV_THISCALL Phone_K(Engine *self);
/* @0x10021780 */
void TV_THISCALL Phone_P(Engine *self);
/* @0x10021c20 */
void TV_THISCALL Phone_T(Engine *self);

/* ---- stage 1 ---- */
/* @0x10017240 */
void TV_THISCALL Stage1_Reset(Engine *self);
/* @0x10017970 */
uint8_t TV_THISCALL Stage1_Run(Engine *self);
/* @0x10017d20 */
void TV_THISCALL Stage1_Shift(Engine *self);
/* @0x10017d60 */
uint8_t TV_THISCALL Stage1_Ahead(Engine *self);
/* @0x10017df0 */
uint8_t TV_THISCALL Stage1_Word(Engine *self);
/* @0x10018110 */
void TV_THISCALL Stage1_Marks(Engine *self);
/* @0x10018610 */
void TV_THISCALL Stage1_Mark(Engine *self, Node *n);
/* @0x100181f0 */
uint8_t TV_THISCALL Stage1_Lookup(Engine *self);
/* @0x100101a0 */
uint8_t TV_THISCALL Stage1_Dict(Engine *self);
/* @0x10010970 */
uint8_t TV_THISCALL Lts_TestFeatures(Engine *self, const LtsEntry *r);
/* @0x100109f0 */
uint8_t TV_THISCALL Lts_MatchLeft(Engine *self, const LtsEntry *r);
/* @0x10010a40 */
uint8_t TV_THISCALL Lts_TestContext(Engine *self, const uint8_t *cond, Node *n,
                                    int32_t dir);
/* @0x100184e0 */
tv_ref TV_THISCALL Lts_MatchAffix(Engine *self, Node *a, Node *b,
                                  const tv_ref *set, int32_t dir);
/* @0x100105e0 */
void TV_THISCALL Stage1_Letters(Engine *self);
/* @0x10010d60 */
void TV_THISCALL Stage1_Stress(Engine *self);
/* @0x10017280 */
Node *TV_THISCALL Stage1_Phoneme(Engine *self, Node *node);
/* @0x10017a50 */
Node *TV_THISCALL Stage1_Finish(Engine *self);
#endif /* TV_FR_ENGINE_H */
