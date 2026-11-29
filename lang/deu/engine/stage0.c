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
#include "de_engine.h"

/* The rule bytecode the interpreter walks. */
/* @0x10047eb0 */
extern const uint8_t g_stage0_rules[];

/*
 * Put one node into stage 0's output.
 *
 * Two places it can go.  While the stage still has a control node it goes in
 * front of that, and while it does not it goes on the end of the work list
 * and becomes stage 0's last node -- and its first, if there was none.
 *
 * Spanish's takes a third argument that marks the new node as stressed.
 * This one, like Italian's, has none: stress is stage 1's business here.
 */
/* @0x1000f4a0 */
void TV_THISCALL Stage0_Emit(Engine *self, int32_t type, uint8_t value)
{
    StageCtx *st = &self->stage_ctx[0];

    if (st->ctl != NULL) {
        Engine_NodeAlloc(self, st->ctl, 0, type, value);
        return;
    }
    st->last = Engine_NodeAlloc(self, self->work_tail->prev, 1, type, value);
    if (st->first == NULL)
        st->first = st->last;
}

/*
 * Is this character in that class?  Sixteen class numbers, six tests.
 *
 * The letter class takes a '`' as well, but only one that follows a letter:
 * that is the mark Accent_Split leaves after an accented vowel.  To see the
 * character before, this one needs the engine, which is why it is a member
 * here and a plain function in Spanish.
 *
 * The original compares signed throughout, which comes to the same thing for
 * every byte value except in the control test, where the sign is the point.
 */
/* @0x1000f5a0 */
uint8_t TV_THISCALL Stage0_CharClass(Engine *self, int32_t cls, uint8_t c)
{
    (void)self;
    switch (cls) {
    case 4:
        /* the seven-bit German set: umlauts and eszett stand where brackets,
         * braces and the tilde do */
        return (c >= 'a' && c <= '~') || (c >= 'A' && c <= ']') || c == 0x27;
    case 5:
        return c >= '0' && c <= '9';
    case 6:
        return c >= 'a' && c <= '~';
    case 7:
        return c >= 'A' && c <= ']';
    case 14:
        return (int8_t)c < 0x20;
    case 19:
        return c == '.';
    default:
        return 0;
    }
}

/* @0x1000e7a0 */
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

/* Which characters a node may carry out of stage 0: bit 0 for a node of type
 * 2 and bit 1 for one of type 3.  Both sets are the letters of either case
 * with ` ~ @ space ! & , . : ; ? and the digits 1 to 3; type 2 has 4 and 5 as
 * well, and type 3 has % instead. */
/* @0x1004e4f0 */
extern const uint8_t g_s0_allowed[0x80];

/* Word lists, one list per list number, each a run of stored addresses ending
 * in a zero.  Each string is the word, a NUL, and then the replacement text the
 * rule uses.  Two levels of stored address, so two levels of tv_ref: see
 * src/tv_ref.h, and Lts_MatchAffix in src/engine/stage1.c, which reads
 * English's equivalent the same way. */
/* @0x10047e70 */
extern const tv_ref g_stage0_words[16];

/* Does the window start with any word from this list?  On a match,
 * s0_word_data is left pointing just past the word's terminator, which is
 * where the rule finds what to say instead. */
/* @0x1000f500 */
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
            /* up to ']', for the three umlauts the seven-bit set keeps there */
            if (fold_case == 1 && c >= 'A' && c <= ']')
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
/* @0x10009280 */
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
/* @0x100092c0 */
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
/* @0x1000f420 */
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

/* The punctuation a rule's "is this a word character" test accepts. */
/* @0x10047ea0 */
extern const char g_s0_punct[16];
/* Strings the rules emit, addressed by a 16-bit offset from here. */
/* @0x100489b8 */
extern const char g_s0_text[];
extern const uint32_t g_bit_mask[16];
/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];

static int32_t s0_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

/*
 * The letter-to-sound rule interpreter.
 *
 * One call runs the machine until the window it was given is used up, and the
 * machine is a loop over two halves.  The first, taken when s0_need_test is
 * up, evaluates one *test* opcode -- twenty-one of them, asking about the
 * host's flags, the character under the cursor, a word list, one of the
 * interpreter's twelve byte registers -- and the byte after it holds two
 * nibbles: how many *action* bytes follow for a match and how many for a
 * miss.  The one that does not apply is skipped.
 *
 * The second half runs those action bytes: twenty-four opcodes that emit
 * characters, move and remove nodes, set a register, call Engine_RunControl,
 * or return from a rule.  A byte with bit 7 set is not an opcode but a jump --
 * 0x80 for a plain one and 0xc0 for a call, which pushes the return address,
 * the action count and the skip onto a twenty-deep stack.
 *
 * s0_ip walks g_stage0_rules throughout.  The three places that give up --
 * running out of window, running out of list, and the 'return from the
 * outermost rule' opcode -- all hand over with Stage0_Finish.
 *
 * This is the machine Italian has; lang/ita/engine/stage0.c says how that
 * differs from Spanish's.  What is German's own: letters run to ']' and to '~',
 * for the umlauts and the eszett in the seven-bit set; there are eight
 * registers of eight flags, which test 19 reads and actions 23 and 24 set and
 * clear; the stage's condition word has a second half; and two actions put a
 * category on a word's mark, 10 for one with a capital where a noun would have
 * it, and whatever the word list says for one that is in it.
 */
/* @0x1000e7f0 */
uint8_t TV_THISCALL Stage0_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[0];

    if (!Engine_StageBegin(self, st))
        return 0;
    if (st->d14 == NULL)
        st->d14 = st->ctl;

    for (;;) {
        const uint8_t *ip;
        uint8_t nib;

        if (self->s0_need_test != 0) {
            uint8_t matched = 0;

            ip = self->s0_ip;
            switch (*ip) {
            case 0:
                if (st->p_1c == 1)
                    matched = 1;
                break;
            case 1:
                if (st->p_20 == 0)
                    matched = 1;
                break;
            case 2:
                self->s0_ip = ++ip;
                if (*ip < 0x10) {
                    if (st->p_34 & (int32_t)g_bit_mask[*ip])
                        matched = 1;
                } else if (st->p_38 & (int32_t)g_bit_mask[*ip - 0x10]) {
                    matched = 1;
                }
                break;
            case 3: {
                uint8_t c = st->scan->value;

                if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '1' && c <= '3')) {
                    matched = 1;
                } else {
                    int32_t i = 0;

                    while (g_s0_punct[i] != 0) {
                        if ((uint8_t)g_s0_punct[i] == c) {
                            matched = 1;
                            break;
                        }
                        i++;
                    }
                }
                break;
            }
            case 4:
                if (Stage0_CharClass(self, 4, st->scan->value))
                    matched = 1;
                break;
            case 5:
                if (Stage0_CharClass(self, 5, st->scan->value))
                    matched = 1;
                break;
            case 6:
                if (Stage0_CharClass(self, 6, st->scan->value))
                    matched = 1;
                break;
            case 7:
                if (Stage0_CharClass(self, 7, st->scan->value))
                    matched = 1;
                break;
            case 8: {
                /* look ahead up to twenty nodes for one the class accepts */
                int32_t k = 0;

                st->d18 = st->scan;
                for (;;) {
                    Node *n;

                    if (st->last == st->d18)
                        return Stage0_Finish(self, 0);
                    n = st->d18->next;
                    st->d18 = n;
                    if ((n->flags & 7) == 0) {
                        if (Stage0_IsPlain(n->value)) {
                            k++;
                        } else {
                            if (Stage0_CharClass(self, self->s0_ip[1], 'a'))
                                matched = 1;
                            self->s0_ip++;
                            goto tested;
                        }
                    } else if (Stage0_CharClass(self, self->s0_ip[1],
                                                n->value)) {
                        matched = 1;
                        self->s0_ip++;
                        goto tested;
                    } else if (st->d18->value == ' ' ||
                               st->d18->value == '~' ||
                               st->d18->value == '`') {
                        k++;
                    } else {
                        self->s0_ip++;
                        goto tested;
                    }
                    if (k >= 0x14) {
                        self->s0_ip++;
                        goto tested;
                    }
                }
            }
            case 9:
                self->s0_ip = ++ip;
                {
                    uint8_t r = self->s0_reg[*ip];

                    self->s0_ip = ++ip;
                    if (*ip == r)
                        matched = 1;
                }
                break;
            case 10:
                self->s0_ip = ++ip;
                {
                    uint8_t r = self->s0_reg[*ip];

                    self->s0_ip = ++ip;
                    if (*ip < r)
                        matched = 1;
                }
                break;
            case 11:
                self->s0_ip = ++ip;
                if ((int32_t)(int8_t)st->scan->value == (int32_t)*ip)
                    matched = 1;
                break;
            case 12:
                self->s0_ip = ++ip;
                matched = Stage0_MatchWord(self, *ip, 1);
                break;
            case 13:
                if (st->last == st->scan)
                    return Stage0_Finish(self, 0);
                st->scan = Engine_StageNext(self, st->scan);
                if (!(st->scan->flags & 7))
                    matched = 1;
                break;
            case 14:
                if (st->scan == NULL)
                    return Stage0_Finish(self, 0);
                if (!(st->scan->flags & 7))
                    matched = 1;
                break;
            case 15:
                matched = 1;
                break;
            case 16:
                if (Stage0_IsPlain(st->scan->value))
                    matched = 1;
                break;
            case 17: {
                const char *p;

                self->s0_ip = ++ip;
                {
                    uint32_t hi = *ip;

                    self->s0_ip = ++ip;
                    p = g_s0_text + ((hi << 8) | *ip);
                }
                if (*p != 0) {
                    uint8_t c = st->scan->value;

                    while ((uint8_t)*p != c) {
                        p++;
                        if (*p == 0)
                            break;
                    }
                    if ((uint8_t)*p == c)
                        matched = 1;
                }
                break;
            }
            case 18:
                self->s0_ip = ++ip;
                matched = Stage0_MatchWord(self, *ip, 0);
                break;
            case 19:
                self->s0_ip = ++ip;
                {
                    uint8_t r = self->s0_reg[*ip];

                    self->s0_ip = ++ip;
                    if (*ip & r)
                        matched = 1;
                }
                break;
            default:
                break;
            }

        tested:
            self->s0_need_test = 0;
            ip = self->s0_ip + 1;
            self->s0_ip = ip;
            nib = *ip;
            if (matched) {
                self->s0_nact = (uint8_t)(nib >> 4);
                self->s0_skip = (uint8_t)(nib & 0xf);
            } else {
                self->s0_skip = 0;
                self->s0_nact = (uint8_t)(nib & 0xf);
                ip += nib >> 4;
            }
            self->s0_ip = ip + 1;
        }

        /* --- the actions ------------------------------------------------- */
        while (self->s0_nact != 0) {
            uint8_t op;

            ip = self->s0_ip;
            op = *ip;
            if (op & 0x80) {
                uint32_t hi;

                if ((op & 0xc0) != 0x80) {
                    self->s0_sp->ip = ip;
                    self->s0_sp->nactions = self->s0_nact;
                    self->s0_sp->skip = self->s0_skip;
                    self->s0_sp++;
                    ip = self->s0_ip;
                }
                hi = (uint32_t)(*ip & 0x3f);
                self->s0_ip = ++ip;
                self->s0_ip = g_stage0_rules + ((hi << 8) | *ip);
                self->s0_nact = 1;
                self->s0_skip = 0;
                break;
            }

            switch (op) {
            case 0:
            case 1: {
                const char *p;
                uint32_t hi;

                self->s0_ip = ++ip;
                hi = *ip;
                self->s0_ip = ++ip;
                p = g_s0_text + ((hi << 8) | *ip);
                while (*p != 0) {
                    Stage0_Emit(self, self->s0_ip[-2] == 0 ? 2 : 3,
                                (uint8_t)*p);
                    p++;
                }
                self->s0_nact = (uint8_t)(self->s0_nact - 2);
                break;
            }
            case 2:
                goto advance_all;
            case 3:
                /* a capital with a small letter after it: the word is marked
                 * as a noun may be */
                if (st->scan != st->ctl) {
                    uint8_t c = st->ctl->value;

                    if (c >= 'A' && c <= ']') {
                        c = st->ctl->next->value;
                        if (c >= 'a' && c <= '~')
                            st->ctl->prev->b15 = 0xa;
                    }
                }
                for (;;) {
                    Node *n = st->ctl;
                    uint8_t c = n->value;

                    if (c == 0x27)
                        n->value = '@';
                    else if (c >= 'a' && c <= '~')
                        n->value = (uint8_t)(c - 0x20);
                    st->ctl->flags = (st->ctl->flags & ~5u) | 2u;
                    if (st->scan == st->ctl)
                        break;
                    st->ctl = st->ctl->next;
                }
                goto advance_all;
            case 4:
                for (;;) {
                    st->ctl->flags = (st->ctl->flags & ~4u) | 3u;
                    if (st->scan == st->ctl)
                        break;
                    st->ctl = st->ctl->next;
                }
                goto advance_all;
            case 5:
                /* a word the table has may begin with its category, as
                 * "c&": that goes on the word's mark */
                if (self->s0_word_data[0] != '0' && self->s0_word_data[1] == '&') {
                    self->s0_word_data++;
                    Stage0_Emit(self, 3, *self->s0_word_data);
                    st->ctl->prev->b15 = (uint8_t)(self->s0_word_data[-1] - 0x60);
                    self->s0_word_data++;
                }
                while (*self->s0_word_data != 0) {
                    Stage0_Emit(self, 3, *self->s0_word_data);
                    self->s0_word_data++;
                }
                break;
            case 6: {
                uint8_t r;

                self->s0_ip = ++ip;
                r = *ip;
                self->s0_ip = ++ip;
                self->s0_reg[r] = *ip;
                self->s0_nact = (uint8_t)(self->s0_nact - 2);
                break;
            }
            case 7:
                self->s0_ip = ++ip;
                self->s0_reg[*ip]++;
                self->s0_nact--;
                break;
            case 8:
                self->s0_ip = ++ip;
                self->s0_reg[*ip]--;
                self->s0_nact--;
                break;
            case 9:
                st->d14 = st->ctl;
                st->scan = st->ctl;
                break;
            case 10:
                st->scan = Engine_StageNext(self, st->scan);
                break;
            case 11:
                if (st->scan == NULL)
                    st->scan = st->last;
                else
                    st->scan = st->scan->prev;
                break;
            case 12:
                if (st->scan == st->ctl) {
                    Node *n = Engine_StageNext(self, st->ctl);

                    st->d14 = n;
                    st->ctl = n;
                }
                st->scan = Engine_NodeFree(self, st->scan, 1);
                break;
            case 13: {
                Node *n;

                if (st->scan != st->ctl)
                    do {
                        st->ctl = Engine_NodeFree(self, st->ctl, 1);
                    } while (st->scan != st->ctl);
                n = Engine_NodeFree(self, st->ctl, 1);
                st->ctl = n;
                st->d14 = n;
                st->scan = n;
                break;
            }
            case 14:
                Engine_NodeAlloc(self, st->scan, 1, 2, ip[1]);
                st->scan = st->scan->next;
                self->s0_ip++;
                self->s0_nact--;
                break;
            case 15:
                self->s0_ip = ++ip;
                st->scan->value = *ip;
                self->s0_nact--;
                break;
            case 16:
                self->s0_ip = ++ip;
                Stage0_MatchWord(self, *ip, 1);
                self->s0_nact--;
                break;
            case 17:
                if (self->s0_1b3d == 0) {
                    self->s0_1b3d = 1;
                    return Stage0_Finish(self, 1);
                }
                self->s0_1b3d = 0;
                break;
            case 18:
                Engine_RunControl(self);
                break;
            case 19: {
                S0Frame *f;

                if (self->s0_sp == self->s0_stack)
                    Engine_Error(self, 0x18);
                self->s0_sp--;
                f = self->s0_sp;
                self->s0_ip = f->ip + 1;
                self->s0_skip = f->skip;
                self->s0_nact = (uint8_t)(f->nactions - 1);
                break;
            }
            case 20:
            case 21: {
                int32_t num[2];
                int32_t *at;
                uint8_t c;

                if (op == 20)
                    st->ctl->flags |= 0x80u;
                if (*self->s0_ip == 0x15)
                    st->ctl->flags &= ~0x80u;

                num[0] = -1;
                num[1] = -1;
                at = &num[0];
                st->d18 = st->ctl->next;
                for (;;) {
                    Node *n = st->d18->next;

                    st->d18 = n;
                    c = n->value;
                    if (c >= '0' && c <= '9') {
                        if (*at < 0)
                            *at = (int32_t)(int8_t)c - 0x30;
                        else
                            *at = *at * 10 + (int32_t)(int8_t)c - 0x30;
                        if (*at <= 0xff)
                            continue;
                    }
                    if (c == ';') {
                        at++;
                        if (at < &num[2])
                            continue;
                    }
                    break;
                }
                if (num[0] < 0)
                    num[0] = 0;
                else if (num[0] == 0)
                    num[0] = 2;
                if (num[1] < 0)
                    num[1] = 0;

                if (c == '!' && num[0] <= 0x12c &&
                    ((num[1] <= 0xa0 && num[1] >= 0x28) || num[1] == 0) &&
                    (g_10048f08[s0_cls0(st->ctl->value)] & 0x80)) {
                    if (num[0] != 0)
                        st->ctl->b15 = (uint8_t)((num[0] - 100) >> 1);
                    if (num[1] != 0)
                        st->ctl->arg = (uint32_t)(num[1] - 100);
                    break;
                }
                if (c == '/' && (num[0] >= 0x32 || num[0] <= 2) &&
                    num[0] <= 0xc8 && num[1] <= 0x3c &&
                    (g_10048f08[s0_cls0(st->ctl->value)] & 0x80)) {
                    st->ctl->b15 = (uint8_t)(num[0] >> 1);
                    st->ctl->arg = (uint32_t)num[1];
                }
                break;
            }
            case 22:
                st->d14 = st->scan;
                break;
            case 23: {
                uint8_t r;

                self->s0_ip = ++ip;
                r = *ip;
                self->s0_ip = ++ip;
                self->s0_reg[r] |= *ip;
                self->s0_nact = (uint8_t)(self->s0_nact - 2);
                break;
            }
            case 24: {
                uint8_t r;

                self->s0_ip = ++ip;
                r = *ip;
                self->s0_ip = ++ip;
                self->s0_reg[r] &= (uint8_t)~*ip;
                self->s0_nact = (uint8_t)(self->s0_nact - 2);
                break;
            }
            default:
                break;
            }
            goto next_action;

        advance_all:
            {
                Node *n = Engine_StageNext(self, st->scan);

                st->scan = n;
                st->d14 = n;
                st->ctl = n;
            }
        next_action:
            self->s0_ip++;
            self->s0_nact--;
        }

        self->s0_need_test = 1;
        self->s0_ip += self->s0_skip;
    }
}

/* @0x1000f670 */
uint8_t TV_STDCALL Stage0_IsPlain(uint8_t c)
{
    switch (c) {
    case 'C':
    case 'F':
    case 'I':
    case 'N':
    case 'x':
        return 0;
    default:
        return 1;
    }
}
