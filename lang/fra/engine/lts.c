/*
 * Letters to phonemes.
 *
 * The rules for a letter are tried in order until one fits: the letters before it
 * in the word, what is around those, and what is known of where in the word it is,
 * which each rule leaves for the next.  The word is read from its end.  All of it
 * is the 1997 English engine's, which src/engine/lts.c has; what is French's is
 * the rules.
 */
#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F100(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x100]

/* The rules for each letter, from '1' to '['. */
/* @0x10055638 */
extern const tv_ref g_lts_rules[43];

/* Letter-class descriptors: which row of the flag table, and which bits. */
/* @0x10050630 */
extern const uint32_t g_lts_class[48];

/* Does the letter have the features this rule wants?  Bit 0x8000 of the first
 * mask means "none of these", of the second "any of these"; otherwise all the
 * bits must be present. */
/* @0x10010970 */
uint8_t TV_THISCALL Lts_TestFeatures(Engine *self, const LtsEntry *r)
{
    uint32_t lo = TV_REF(uint32_t, r->want)[0];
    uint32_t hi = TV_REF(uint32_t, r->want)[1];

    if (!(lo & 0x8000) && !(hi & 0x8000))
        return (uint8_t)((self->lts_feat_lo & lo) == lo &&
                         (self->lts_feat_hi & hi) == hi);
    if (lo & 0x8000)
        return (uint8_t)(!(self->lts_feat_lo & lo) && !(self->lts_feat_hi & hi));
    return (uint8_t)((self->lts_feat_lo & lo) != 0 || (self->lts_feat_hi & hi) != 0);
}

/* Match the rule's left context backwards against the letters before the cursor,
 * moving lts_back as it goes. */
/* @0x100109f0 */
uint8_t TV_THISCALL Lts_MatchLeft(Engine *self, const LtsEntry *r)
{
    const uint8_t *s = TV_REF(uint8_t, r->left);
    Node *n;

    for (; *s != 0; s++) {
        n = Engine_StagePrev(self, self->lts_back);
        self->lts_back = n;
        if (n == NULL || n->value != *s || (n->flags & 7) != 2)
            return 0;
    }
    return 1;
}

/* Is it what this item of a list stands for? */
static int lts_is(uint8_t item, uint8_t v)
{
    uint32_t cls;

    if (!(item & 0x80))
        return item == v;
    item &= 0x7f;
    cls = item < 48 ? g_lts_class[item] : 0;
    return (g_100506f0[((cls & 0xff00) >> 1) | (uint32_t)(int32_t)(int8_t)v] &
            cls & 0xff) != 0;
}

/* Does the context around n satisfy the rule's condition program?  The program is
 * a sequence of NUL-terminated conditions, one of which must hold, each starting
 * with a flags byte: bits 5-7 are the kind, and for a letter list bit 4 marks it
 * as covering several letters (bits 0-1 give how many, plus two) and bits 2-3 are
 * the match mode. */
/* @0x10010a40 */
uint8_t TV_THISCALL Lts_TestContext(Engine *self, const uint8_t *cond, Node *n,
                                    int32_t dir)
{
    const uint8_t *p = cond, *start;
    uint8_t result = 0, on_match = 0, flags, c;
    uint32_t kind, mode;
    int32_t wide, count, iter;
    Node *cur, *q;

    if (*p == 0)
        return 1;
    do {
        flags = *p;
        kind = flags & 0xe0u;
        cur = n;
        result = 0;
        if (kind == 0x40 || kind == 0x60) {
            /* a mark somewhere before the next vowel back */
            for (;;) {
                cur = Engine_StagePrev(self, cur);
                if (cur == NULL || (F100(cur->value) & 2))
                    break;
                if (F0(cur->value) & 8)
                    result = 1;
                if (cur->value == 'Y' && (F100(cur->prev->value) & 1))
                    break;
            }
            if (kind == 0x60)
                result = result == 0;
        } else if (kind == 0x20) {
            if (self->lts_syllables <= 1)
                return 0;
            result = 1;
        } else if (kind == 0x80) {
            /* the consonant beside it is doubled */
            cur = dir == 1 ? Engine_StageNext(self, cur)
                           : Engine_StagePrev(self, cur);
            if (cur != NULL && (F100(cur->value) & 1)) {
                q = dir == 1 ? cur->next : cur->prev;
                if (q != NULL && q->value == cur->value)
                    result = 1;
            }
        } else {
            /* A list of letters and letter classes.  A wide condition walks on
             * through the list letter by letter: only the first round rewinds it
             * and resets the running answer. */
            start = p;
            wide = flags & 0x10;
            mode = flags & 0xcu;
            count = wide ? (int32_t)(flags & 3) + 2 : 1;
            for (iter = 1; iter <= count; iter++) {
                cur = dir == 0 ? Engine_StagePrev(self, cur)
                               : Engine_StageNext(self, cur);
                if (cur == NULL) {
                    result = 0;
                    break;
                }
                if (iter == 1 || !wide) {
                    p = start + 1;
                    result = (mode & 4) == 0;
                    on_match = (mode & 4) != 0;
                }
                /* modes 4 and 8 stop at the first item that it is, and 0 and 0xc
                 * at the first that it is not */
                for (;;) {
                    c = *p++;
                    if (c == 0)
                        break;
                    if (lts_is(c, cur->value) != (mode == 0 || mode == 0xc)) {
                        result = on_match;
                        break;
                    }
                    if (wide)
                        break;
                }
                if (result == 0 && !wide)
                    break;
                if ((*start & 0x1c) == 0x1c && result == 1)
                    return 1;
            }
        }
        if (result == 1)
            break;
        while (*p++ != 0)
            ;
    } while (*p != 0);
    return result;
}

/* Try each rule in a list against the letters at one end of the word, `dir` 1 for
 * its front and 0 for its end.  Where one fits a '[' goes in, and it is what comes
 * back. */
/* @0x100184e0 */
tv_ref TV_THISCALL Lts_MatchAffix(Engine *self, Node *a, Node *b,
                                  const tv_ref *set, int32_t dir)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *cur = dir != 0 ? a : b, *stop = dir != 0 ? b : a, *end;

    for (; TV_REF_OK(*set); set++) {
        const LtsRule *r = TV_REF(LtsRule, *set);
        const uint8_t *s = TV_REF(uint8_t, r->text);

        end = cur;
        if (end->value == *s) {
            while (end != stop) {
                s++;
                if (*s == 0)
                    break;
                end = dir != 0 ? end->next : end->prev;
                if (end->value != *s)
                    break;
            }
        }
        /* an accent after it would make it another letter */
        if (*s == 0 && !(end->next->value >= '1' && end->next->value <= '5') &&
            Lts_TestContext(self, TV_REF(uint8_t, r->cond), end, dir)) {
            if (dir == 0) {
                st->d18 = end->prev;
                Engine_NodeAlloc(self, end, 0, 2, '[');
            } else {
                st->d14 = end->next;
                Engine_NodeAlloc(self, end, 1, 2, '[');
                if (r->b0a != 0) {
                    self->s1_334->arg = (uint32_t)(int32_t)(int8_t)r->b0a;
                    self->s1_elided = 1;
                }
            }
            return *set;
        }
        self->s1_elided = 0;
    }
    return 0;
}

/*
 * Read the letters of a word that has been looked up, from the last to the first;
 * what is phonemes already stays.
 */
/* @0x100105e0 */
void TV_THISCALL Stage1_Letters(Engine *self)
{
    Node *mark = self->s1_334, *n;
    const LtsEntry *r;
    const uint8_t *p;
    uint8_t first = 1, prev = 0, c;
    uint32_t lo;

    self->lts_vowel = NULL;
    self->lts_back = NULL;
    self->lts_cur = NULL;
    self->lts_syllables = 1;
    self->lts_feat_lo = 1;
    self->lts_feat_hi = 0;
    if (mark->arg == 1 && mark->b15 == 3) {
        self->lts_feat_hi = 1;
    } else if (mark->b15 == 0xd) {
        self->lts_feat_hi = 1;
    } else if (self->s1_328 != NULL && (self->s1_328->flags & 0x20)) {
        self->lts_feat_hi = 1;
        self->s1_328->flags &= ~0x20u;
    }
    self->lts_cur = self->s1_33c;

    do {
        n = self->lts_cur;
        if (n == NULL)                  /* the original falls over */
            return;
        if ((n->flags & 7) != 2) {
            Node *q;

            self->lts_feat_lo = 0;
            q = Engine_StagePrev(self, n);
            if (q != NULL && q->value == '[') {
                if (F100(self->lts_cur->value) & 1)
                    self->lts_syllables++;
                else
                    self->lts_feat_lo = 2;
            }
            self->lts_cur = q;
            continue;
        }
        c = n->value;
        if (!(c >= '@' && c <= '[') && !(c >= '1' && c <= '6')) {
            self->lts_cur = Engine_NodeFree(self, n, 0);
            continue;
        }
        if (!TV_REF_OK(g_lts_rules[c - '1'])) {
            /* 6 has no rules, and the original falls over for want of them */
            self->lts_cur = Engine_NodeFree(self, n, 0);
            continue;
        }
        self->lts_back = n;
        r = TV_REF(LtsEntry, g_lts_rules[c - '1']);
        while (!(Lts_TestFeatures(self, r) && Lts_MatchLeft(self, r) &&
                 Lts_TestContext(self, TV_REF(uint8_t, r->cond), self->lts_back,
                                 0))) {
            self->lts_back = self->lts_cur;
            r++;
        }

        while (self->lts_back != self->lts_cur)
            self->lts_back = Engine_NodeFree(self, self->lts_back, 1);
        n = Engine_NodeFree(self, self->lts_cur, 0);
        self->lts_back = NULL;
        self->lts_cur = n;
        for (p = TV_REF(uint8_t, r->out); (c = *p) != 0; ) {
            if (!(prev == c && ((F100(c) & 1) || c == '_'))) {
                self->lts_back = Engine_NodeAlloc(self, self->lts_cur, 1, 3, c);
                if ((self->s1_33c->flags & 7) == 6)
                    self->s1_33c = self->lts_back;
            }
            p++;
            if (F0(c) & 1) {
                if (first != 0 && self->lts_syllables > 0)
                    self->lts_syllables--;
                self->lts_syllables = 0;
                first = 0;
                self->lts_vowel = self->lts_back;
            } else if (c != '[') {
                if (self->lts_syllables != 1)
                    self->lts_syllables++;
                else if (c == '_' ||
                         ((F100(c) & 1) &&
                          (prev == 'Y' || prev == 'W' || prev == 'h')))
                    ;
                else
                    self->lts_syllables++;
            }
            if (c != '[' || !(F0(prev) & 0x80))
                prev = c;
        }
        lo = TV_REF(uint32_t, r->set)[0];
        if (self->lts_feat_hi & 1)
            self->s1_334->b15 = 0xd;
        self->lts_feat_hi = TV_REF(uint32_t, r->set)[1] & ~0x8000u;
        lo &= ~0x8000u;
        if (lo == 1)
            self->lts_feat_lo |= 1;
        else if (lo != 0)
            self->lts_feat_lo = lo;
    } while (self->lts_cur != mark);
}

/*
 * The stress: on the last vowel that is not a schwa, or on the only vowel there
 * is.  What s1_321 says, when the dictionary gave it, comes to the same thing.
 */
/* @0x10010d60 */
void TV_THISCALL Stage1_Stress(Engine *self)
{
    uint32_t level = self->s1_322 == 1 ? 3 : self->s1_323 == 1 ? 1 : 2;
    Node *n = self->s1_33c, *schwa = NULL;
    int i, on = 0;

    for (;;) {
        if ((F0(n->value) & 1) && n->value != '@')
            break;
        if (self->s1_334 == n)
            break;
        if (n->value == '@')
            schwa = n;
        n = Engine_StagePrev(self, n);
        if (n == NULL)                  /* the original falls over */
            return;
    }
    if (F0(n->value) & 1) {
        if (self->s1_321 != 0) {
            for (i = 0; i < 4; i++)
                if (((self->s1_321 >> (2 * i)) & 3) == 3)
                    on = 1;
        } else {
            on = n->value != '@';
        }
        if (!on)
            return;
    } else {
        n = schwa;
        if (n == NULL)
            return;
    }
    n->flags = (n->flags & ~0x18u) | level << 3;
}
