/*
 * Stage 0 helpers.
 *
 * Stage 0 is the letter-to-sound pass: a bytecode interpreter walking the
 * rule table, with a call stack of twenty frames, matching the characters in
 * its window against word lists and character classes.  The interpreter
 * itself is `Stage0_Run`, at the end of the file; the rest is what resets it,
 * how it classifies a character, how it matches a word, how it places the
 * stress and how it hands its work to stage 1.
 */
#include "it_engine.h"

/* The rule bytecode the interpreter walks. */
/* @0x1004d138 */
extern const uint8_t g_stage0_rules[];

/* Word lists, one list per list number, each a run of stored addresses ending
 * in a zero.  Each string is the word, a NUL, and then the replacement text the
 * rule uses.  Two levels of stored address, so two levels of tv_ref: see
 * src/tv_ref.h, and Lts_MatchAffix in src/engine/stage1.c, which reads
 * English's equivalent the same way. */
/* @0x1004d0f0 */
extern const tv_ref g_stage0_words[16];

/* @0x10019110 */
void TV_THISCALL Stage0_Reset(Engine *self)
{
    self->s0_sp = self->s0_stack;
    self->s0_1b3d = 0;
    self->s0_1c1c = 0;
    self->stage_ctx[0].type_mask = 0x17; /* types 0, 1, 2 and 4 */
    self->s0_ip = g_stage0_rules;
    self->s0_need_test = 1;
    self->s0_pending_ptr = &self->s0_pending;
}

/* Does the window start with any word from this list?  On a match,
 * s0_word_data is left pointing just past the word's terminator, which is
 * where the rule finds what to say instead. */
/* @0x10019df0 */
uint8_t TV_THISCALL Stage0_MatchWord(Engine *self, uint8_t list, uint8_t fold_case)
{
    StageCtx *st = &self->stage_ctx[0];
    const tv_ref *words = TV_REF(tv_ref, g_stage0_words[list]);
    const char *w;
    Node *n;

    for (;;) {
        if (!TV_REF_OK(*words))
            return 0;
        w = TV_REF(char, *words);
        words++;
        n = st->d14;
        for (;;) {
            uint8_t c;
            st->d18 = n;
            n = st->d18;
            c = n->value;
            if (fold_case == 1 && c >= 'A' && c <= 'Z')
                c += 0x20;
            if (NODE_TYPE(n) == 1 && (uint8_t)*w == c) {
                w++;
                if (*w != 0 && st->scan != n) {
                    n = n->next;
                    continue;
                }
            }
            break;
        }
        if (*w == 0 && st->scan == st->d18) {
            self->s0_word_data = (const uint8_t *)(w + 1);
            /* English also raises s0_1c1c for lists 1, 0xd and 0xe here.
             * This engine does not. */
            return 1;
        }
        w++;
    }
}

/* Which characters a node may carry out of stage 0: bit 0 for a node of type
 * 2 and bit 1 for one of type 3.  Both sets are the letters of either case
 * with ` ~ @ space ! & , . : ; ? and the digits 1 to 3; type 2 has 4 and 5 as
 * well, and type 3 has % instead. */
/* @0x1005b570 */
extern const uint8_t g_s0_allowed[0x80];

/*
 * True for a node of type 2 or 3 whose character the table does not allow;
 * no other type is ever stray.
 *
 * The character is sign-extended to index the table, so one of 0x80 or more
 * reads up to 128 bytes in front of it.  What stands there is the end of a
 * table of addresses, and the answer for such a character is whichever of the
 * low two bits those bytes happen to have.  That is the original's behaviour,
 * and the same reach in front of a table that g_phone_attr has.
 */
/* @0x10009050 */
int32_t TV_THISCALL Stage0_IsStray(Engine *self, uint8_t value, int32_t type)
{
    int32_t bit;

    (void)self;
    if (type == 2)
        bit = 1;
    else if (type == 3)
        bit = 2;
    else
        return 0;
    return ((int32_t)(int8_t)g_s0_allowed[(int8_t)value] & bit) == 0;
}

/*
 * Free every stray node in what stage 0 has finished, from the start of its
 * window up to its cursor, moving the start of the window along when the node
 * that goes is the one it stood on.  Then, if all that is left before the
 * cursor is a single '&' -- a word boundary with no word -- that goes too.
 * Returns whether anything is left.
 *
 * Spanish has neither this nor Stage0_IsStray: its Stage0_Finish hands on
 * whatever stage 0 produced.
 */
/* @0x10009090 */
int32_t TV_THISCALL Stage0_Sweep(Engine *self)
{
    StageCtx *st;
    Node *n = self->stage->first;

    while (self->stage->cur != n) {
        int32_t at_first = self->stage->first == n;

        if (Stage0_IsStray(self, n->value, (int32_t)(n->flags & 7))) {
            n = Engine_NodeFree(self, n, 1);
            if (at_first)
                self->stage->first = n;
        } else {
            n = Engine_StageNext(self, n);
        }
    }

    st = self->stage;
    if (st->first != NULL && Engine_StageNext(self, st->first) == st->cur) {
        st = self->stage;
        if (st->first->value == '&')
            st->first = Engine_NodeFree(self, st->first, 1);
    }
    return self->stage->cur != self->stage->first;
}

/* Close the stage: decide how far it got and pass that to stage 1.  When the
 * stage ran to its control node, the window is swept of stray nodes first. */
/* @0x10019d10 */
uint8_t TV_THISCALL Stage0_Finish(Engine *self, uint8_t done)
{
    StageCtx *st = &self->stage_ctx[0];

    if (done) {
        st->cur = st->ctl;
        Stage0_Sweep(self);
    } else {
        st->cur = st->first;
        if (st->ctl != st->first) {
            for (;;) {
                Node *n = st->cur;
                uint32_t t = NODE_TYPE(n);
                if (t != 0 && (t != 3 || n->value != ']'))
                    break;
                st->cur = Engine_StageNext(self, n);
                if (st->cur == st->ctl)
                    break;
            }
        }
    }
    if (Engine_StageEnd(self))
        done = 1;
    return done;
}

/* The characters a rule can ask about by name: everything but C, F, I, N and
 * x, which mean something else to the interpreter. */
/* @0x1001a0c0 */
uint8_t TV_CDECL Stage0_IsPlain(uint8_t c)
{
    static const char SPECIAL[] = "CFINx";
    int i;

    for (i = 0; SPECIAL[i] != 0; i++)
        if ((uint8_t)SPECIAL[i] == c)
            return 0;
    return 1;
}
