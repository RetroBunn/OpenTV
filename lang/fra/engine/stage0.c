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
#include "fr_engine.h"

/* The rule bytecode the interpreter walks. */
/* @0x1004ee90 */
extern const uint8_t g_stage0_rules[];

/* Word lists, one list per list number, each a run of stored addresses ending
 * in a zero.  Each string is the word, a NUL, and then the replacement text the
 * rule uses.  Two levels of stored address, so two levels of tv_ref: see
 * src/tv_ref.h, and Lts_MatchAffix in src/engine/stage1.c, which reads
 * English's equivalent the same way. */
/* @0x1004ee30 */
extern const tv_ref g_stage0_words[16];

/* @0x1000ed10 */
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
/* @0x1000f9b0 */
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
            return 1;
        }
        w++;
    }
}

/* Which characters a node may carry out of stage 0: bit 0 for a node of type
 * 2 and bit 1 for one of type 3.  Both sets are the letters of either case
 * with ` ~ @ space ! & , . : ; ? and the digits 1 to 3; type 2 has 4 and 5 as
 * well, and type 3 has % instead. */
/* @0x100539a8 */
extern const uint8_t g_s0_allowed[0x80];

/*
 * True for a node of type 2 or 3 whose character the table does not allow;
 * no other type is ever stray.
 *
 * OpenTV: two things are stray here that are not in the original.  It indexes the
 * table with the character sign-extended, so that one of 0x80 or more reads up to
 * 128 bytes in front of it, and thirteen of them find there what lets them
 * through; and an X is let through as a phoneme, which it is not.  Either can only
 * come of writing phonemes, after ESC[1I, and at either end of a word the original
 * falls over on it.
 */
/* @0x10009200 */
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
    if (value >= 0x80 || (type == 3 && value == 'X'))
        return 1;
    return (g_s0_allowed[value] & bit) == 0;
}

/*
 * Free every stray node in what stage 0 has finished, from the start of its
 * window up to its cursor, moving the start of the window along when the node
 * that goes is the one it stood on.  Then, if all that is left before the
 * cursor is a single '&' -- a word boundary with no word -- that goes too.
 * Returns whether anything is left.
 */
/* @0x10009240 */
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
/* @0x1000f880 */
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
/* @0x1000fb00 */
uint8_t TV_CDECL Stage0_IsPlain(uint8_t c)
{
    static const char SPECIAL[] = "CFINx";
    int i;

    for (i = 0; SPECIAL[i] != 0; i++)
        if ((uint8_t)SPECIAL[i] == c)
            return 0;
    return 1;
}

/* Strings the rules emit, addressed by a 16-bit offset from here. */
/* @0x1004fd28 */
extern const char g_s0_text[];
/* @0x1004e888 */
extern const uint32_t g_bit_mask[32];
/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];
/* The characters of a word: a bit for each. */
/* @0x1004ee80 */
extern const uint8_t g_s0_word_set[32];

/* The rules' registers.  The original has one set of them for the process. */
#if defined(TV_HOOK_BUILD)
/* @0x1004a8a0 */
extern uint8_t g_s0_reg[16];
#define S0_REG  g_s0_reg
#else
#define S0_REG  (self->s0_regs)
#endif

static int32_t s0_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

/*
 * Is this character in that class?  Sixteen class numbers, six tests.  The
 * original compares signed throughout, which comes to the same thing for every
 * byte value except in the control test, where the sign is the point.
 */
/* @0x1000fa50 */
uint8_t TV_CDECL Stage0_CharClass(int32_t cls, uint8_t c)
{
    switch (cls) {
    case 4:
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == 0x27;
    case 5:
        return c >= '0' && c <= '9';
    case 6:
        return c >= 'a' && c <= 'z';
    case 7:
        return c >= 'A' && c <= 'Z';
    case 14:
        return (int8_t)c < 0x20;
    case 19:
        return c == '.';
    default:
        return 0;
    }
}

/*
 * Put one node into stage 0's output: in front of the control node while there
 * is one, and on the end of the work list once there is not.  Among phonemes a
 * '#' or a '*' is a '&' of a certain category.
 */
/* @0x1000f900 */
void TV_THISCALL Stage0_Emit(Engine *self, int32_t type, uint8_t value)
{
    StageCtx *st = &self->stage_ctx[0];
    uint8_t mark = ' ';
    Node *n;

    if ((value == '#' || value == '*') && type == 3) {
        mark = value;
        value = '&';
    }
    if (st->ctl != NULL) {
        n = Engine_NodeAlloc(self, st->ctl, 0, type, value);
        if (tv_fr_ext_exclaim && type == 3 && value == '.' && st->ctl->value == '!')
            n->tv_shout = 1;            /* OpenTV */
    } else {
        n = Engine_NodeAlloc(self, self->work_tail->prev, 1, type, value);
        st->last = n;
        if (st->first == NULL)
            st->first = n;
    }
    if (mark != ' ')
        n->b15 = mark == '#' ? 0xe : 0x11;
}

/*
 * The rule interpreter.  It is the machine the other engines of 1995 have; what is
 * French's own is that its registers are the process's, that the characters of a
 * word are a table of bits, and that a hyphen in a word is taken out and the word
 * marked.
 */
/* @0x1000ed60 */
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
                if (st->p_34 & (int32_t)g_bit_mask[*ip & 0x1f])
                    matched = 1;
                break;
            case 3: {
                uint8_t c = st->scan->value;

                if (g_s0_word_set[c >> 3] & (1 << (c & 7)))
                    matched = 1;
                break;
            }
            case 4:
                if (Stage0_CharClass(4, st->scan->value))
                    matched = 1;
                break;
            case 5:
                if (Stage0_CharClass(5, st->scan->value))
                    matched = 1;
                break;
            case 6:
                if (Stage0_CharClass(6, st->scan->value))
                    matched = 1;
                break;
            case 7:
                if (Stage0_CharClass(7, st->scan->value))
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
                            if (Stage0_CharClass(self->s0_ip[1], 'a'))
                                matched = 1;
                            self->s0_ip++;
                            goto tested;
                        }
                    } else if (Stage0_CharClass(self->s0_ip[1], n->value)) {
                        matched = 1;
                        self->s0_ip++;
                        goto tested;
                    } else if (st->d18->value == ' ' ||
                               st->d18->value == '~') {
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
                    uint8_t r = S0_REG[*ip];

                    self->s0_ip = ++ip;
                    if (*ip == r)
                        matched = 1;
                }
                break;
            case 10:
                self->s0_ip = ++ip;
                {
                    uint8_t r = S0_REG[*ip];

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
                if (S0_REG[2] != 0)
                    st->first->flags |= 0x40u;
                for (;;) {
                    Node *n = st->ctl;
                    uint8_t c = n->value;

                    if (c == 0x27) {
                        n->value = '@';
                    } else if (c == '-') {
                        /* a hyphen goes, the word ends before it, and is
                         * marked as having had one */
                        st->first->flags |= 0x80u;
                        n = Engine_NodeFree(self, n, 0);
                        st->ctl = n;
                        st->scan = n;
                        if (n == NULL)      /* the original falls over */
                            return Stage0_Finish(self, 0);
                    } else if (c >= 'a' && c <= 'z') {
                        n->value = (uint8_t)(c - 0x20);
                    }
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
                S0_REG[r] = *ip;
                self->s0_nact = (uint8_t)(self->s0_nact - 2);
                break;
            }
            case 7:
                self->s0_ip = ++ip;
                S0_REG[*ip]++;
                self->s0_nact--;
                break;
            case 8:
                self->s0_ip = ++ip;
                S0_REG[*ip]--;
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
                    (g_100506f0[s0_cls0(st->ctl->value)] & 0x80)) {
                    if (num[0] != 0)
                        st->ctl->b15 = (uint8_t)((num[0] - 100) >> 1);
                    if (num[1] != 0)
                        st->ctl->arg = (uint32_t)(num[1] - 100);
                    break;
                }
                if (c == '/' && (num[0] >= 0x32 || num[0] <= 2) &&
                    num[0] <= 0xc8 && num[1] <= 0x3c &&
                    (g_100506f0[s0_cls0(st->ctl->value)] & 0x80)) {
                    st->ctl->b15 = (uint8_t)(num[0] >> 1);
                    st->ctl->arg = (uint32_t)num[1];
                }
                break;
            }
            case 22:
                st->d14 = st->scan;
                break;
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
