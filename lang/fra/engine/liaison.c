/*
 * Liaison, and the silent e.
 *
 * A '_' after a consonant at the end of a word is a consonant that is only spoken
 * if the next word begins with a vowel, and then at the front of that word.  A
 * schwa goes where three consonants would not be left together; an h is heard only
 * as a break.  And the consonants that end the numerals are settled by what is
 * counted.
 */
#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F80(v)   g_100506f0[(int32_t)(int8_t)(v) | 0x80]
#define F100(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x100]
#define F180(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x180]

/* a vowel, or a glide */
static int opens(uint8_t v)
{
    return (F100(v) & 2) || (F180(v) & 0x40);
}

/*
 * The last consonant of a numeral: six, dix, sept and the rest.  Before a vowel or
 * a glide it is lent; before anything else it goes, but for the s of dix-neuf,
 * which is a z; and the f of neuf is a v in neuf heures.
 */
static void numeral(Engine *self, Node *n)
{
    Node *w = self->s1_334, *f;

    switch (n->value) {
    case 'F':
        if (!(F80(w->value) & 1) && (F100(w->next->value) & 2) && w->b15 != 2)
            n->value = 'V';
        break;
    case 'S': case 'T':
        if ((F80(w->value) & 1) || w->b15 == 2)
            break;
        if (opens(w->next->value)) {
            if (n->value == 'S')
                n->value = 'Z';
            Engine_NodeAlloc(self, self->s1_32c, 1, 3, '_');
            self->s1_liaison = 1;
        } else if (tv_fr_ext_words && n->value == 'S' && w->next->value == 'H' &&
                   w->next->next->value == 'h' && self->s1_328->next->value == 'D') {
            n->value = 'Z';             /* OpenTV: dix-huit */
        } else if (n->value == 'S' && w->b15 == 0x11 && w->next->value == 'N' &&
                   self->s1_328->next->value == 'D') {
            n->value = 'Z';
        } else {
            f = Engine_NodeFree(self, self->s1_32c, 0);
            self->s1_32c = f;
        }
        break;
    default:
        break;
    }
    self->s1_328->b15 = 0xe;
}

/* OpenTV: the s of "tous", which the word list has.  It is heard in "ils sont tous là" and
 * not in "tous les jours", nor in "tous publics"; "tous azimuts" lends it. */
static void tous(Engine *self, Node *n)
{
    Node *w = self->s1_334;

    if (n->value != 'S' || !tv_fr_is_tous(self) || tv_fr_all_of_them(self, F80(w->value) & 1))
        return;
    if (opens(w->next->value)) {
        n->value = 'Z';
        Engine_NodeAlloc(self, n, 1, 3, '_');
        self->s1_32c = n->next;
        self->s1_liaison = 1;
    } else {
        self->s1_32c = Engine_NodeFree(self, n, 0);
    }
}

/*
 * One phoneme.  What comes back is where to go on from, which is not the phoneme
 * if it has gone.
 */
/* @0x10017280 */
Node *TV_THISCALL Stage1_Phoneme(Engine *self, Node *node)
{
    Node *n1, *n2, *p1, *p2, *q, *n = node, *res = NULL;
    uint8_t v = node->value;
    uint8_t n1v = 0, n2v = 0, p1v = 0, p2v = 0, before = 0, after = 0;
    uint8_t was;
    int done = 0;

    n1 = Node_NextWord(self, node);
    p1 = Node_PrevBoundary(self, node);
    if (n1 != NULL)
        n1v = n1->value;
    if (p1 != NULL)
        p1v = p1->value;
    n2 = Node_NextWord(self, n1);
    if (n2 != NULL)
        n2v = n2->value;
    p2 = Node_PrevBoundary(self, p1);
    if (p2 != NULL)
        p2v = p2->value;

    for (q = p1; q != NULL; q = Node_PrevBoundary(self, q)) {
        if (F80(q->value) & 0x40)
            break;
        if (F0(q->value) & 0x80) {
            before = q->value;
            break;
        }
    }
    if (before == 0)
        self->s1_330 = 0;
    for (q = n1; q != NULL; q = Node_NextWord(self, q)) {
        if (F80(q->value) & 0x40)
            break;
        if ((q->flags & 7) == 3 && (F0(q->value) & 0x80)) {
            after = q->value;
            break;
        }
    }

    if (self->s1_328->b15 == 0x11 && node == self->s1_32c)
        numeral(self, node);
    else if (tv_fr_ext_words && node == self->s1_32c)
        tous(self, node);

    if (v == '_') {
        if (F100(p1v) & 1) {
            n = Engine_NodeFree(self, n, 0);
            was = n->value;
            n = Engine_NodeFree(self, n, 0);
            if (F100(p2v) & 2)
                self->s1_after_vowel = 1;
            if (self->s1_liaison != 0 && (F0(n1v) & 8) && opens(after)) {
                Node *lent;

                Engine_NodeAlloc(self, self->s1_334, 1, 3, was);
                lent = self->s1_334->next;
                if (n2 != NULL)
                    lent->flags = (lent->flags & ~0x20u) | (n2->flags & 0x20u);
                n1->flags |= 0x40u;
                if (tv_fr_ext_rhythm)           /* OpenTV */
                    lent->flags |= RHY_LENT;
            }
            if (((F100(after) & 2) || (F80(self->s1_334->value) & 0x40)) &&
                n->value == '@')
                n = Engine_NodeFree(self, n, 0);
        } else {
            n = Engine_NodeFree(self, n, 0);
        }
        self->s1_liaison = 0;
    }

    if (v == '@' && !(n->flags & 0x20) && p1v != n1v) {
        if (F100(p1v) & 2) {
            res = Engine_NodeFree(self, n, 0);
            done = 1;
        } else if (self->stage_ctx[1].rate_index >= 0x13 &&
                   ((F0(n1v) & 8) || (F80(n1v) & 0x40)) &&
                   (((F0(p2v) & 0x20) && (F180(p1v) & 1)) ||
                    ((F0(p2v) & 0x40) && p1v == 'R'))) {
            /* spoken fast, -ble, -tre and their like lose the liquid too */
            n = Engine_NodeFree(self, n, 0);
            res = Engine_NodeFree(self, n, 0);
            self->s1_after_vowel = 0;
            done = 1;
        } else if ((F80(n1v) & 1) || (F0(n1v) & 8) || n->next->value == 'C') {
            if ((F100(p1v) & 1) && (F100(p2v) & 1) && (F100(n2v) & 1)) {
                /* it stays, to keep three apart */
                done = 1;
            } else if ((F100(n2v) & 2) || n->next->value == 'C') {
                res = Engine_NodeFree(self, n, 0);
                self->s1_after_vowel = 0;
                done = 1;
            } else if (F0(p2v) & 0x80) {
                res = Engine_NodeFree(self, n, 0);
                self->s1_after_vowel = 0;
                if (n1 != NULL)
                    n1->flags |= 0x40u;
                done = 1;
            } else if (self->s1_after_vowel != 0 && self->s1_334->b15 == 8 &&
                       self->s1_334->next->value == 'S') {
                res = Engine_NodeFree(self, n, 0);
                self->s1_after_vowel = 0;
                done = 1;
            }
        }
    } else if (n->value == '_' || (F100(v) & 1)) {
        if (F0(n1v) & 8)
            self->s1_after_vowel = 0;
    }

    if (!done) {
        if (self->s1_32c == n && (F0(n1v) & 8)) {
            self->s1_after_vowel = (F100(v) & 2) != 0;
        } else if (F80(n1v) & 1) {
            self->s1_after_vowel = 0;
        } else if ((F100(v) & 2) && (F0(n1v) & 8)) {
            self->s1_after_vowel = 1;
        } else if ((F100(v) & 1) && (F100(n1v) & 1)) {
            self->s1_after_vowel = 0;
        }
        if (v == 'H' && n1 != NULL && (F0(n1->value) & 0x80)) {
            res = Engine_NodeFree(self, n, 0);
            if (p1 != NULL)
                p1->flags |= 0x40u;
        }
    }
    if (res == NULL)
        res = n;

    /* a vowel that begins a word, after the same vowel: a break between them */
    if (F100(n->value) & 2) {
        q = Node_PrevBoundary(self, n);
        if (q != NULL && (q->value == '%' || q->value == '&') &&
            q->prev->value == n->value)
            Engine_NodeAlloc(self, n, 0, 3, '|');
    }
    return res;
}

/*
 * Finish a word, now that the one after it has been read: settle the categories of
 * the two -- pas after ne, que, the pronouns -- say whether it lends its last
 * consonant, and go over its phonemes.  What comes back is where the next begins.
 */
/* @0x10017a50 */
Node *TV_THISCALL Stage1_Finish(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *m = self->s1_328, *w = self->s1_334, *n, *nx, *end;

    /* A pause that has been handed on already may have been said and freed, if it
     * was the last word that skim mode left; the original takes what follows it in
     * the list of free nodes, and falls over.  What follows it is what is left. */
    if (NODE_TYPE(m) == NODE_FREE)
        return st->first;
    if ((m->flags & 7) != 3 || (F80(m->value) & 0x40))
        return Engine_StageNext(self, m);

    if (st->p_30 != 0) {
        /* only one in so many of the words that mean something is to be heard,
         * and none of the others */
        int skip = m->b15 != 0;

        if (!skip) {
            self->s1_318 = (self->s1_318 + 1) % st->p_30;
            skip = self->s1_318 != 0;
        }
        if (skip) {
            while (self->s1_32c != self->s1_328)
                self->s1_328 = Engine_NodeFree(self, self->s1_328, 1);
            return Engine_NodeFree(self, self->s1_328, 1);
        }
    }

    if (m->b15 != 11 && m->b15 != 10 && m->b15 != 7 && m->b15 != 2 &&
        m->b15 != 12 && w->b15 == 3 &&
        (w->next->value == 'e' || w->next->value == 'V' || w->next->value == 'N'))
        w->b15 = 16;
    if (m->b15 == 3 && w->b15 == 15)
        m->b15 = 16;
    if (w->b15 == 15 && w->next->value == 'P' &&
        (m->b15 == 5 || m->b15 == 10 || m->b15 == 9 || m->b15 == 8 ||
         m->b15 == 14)) {
        w->b15 = 0;
        w->value = '&';
    }
    if (w->b15 == 2 && w->next->value == 'K' && (m->b15 == 5 || m->b15 == 14)) {
        w->b15 = 0;
        w->value = '&';
    }
    if ((m->b15 == 16 || m->b15 == 3) && w->b15 == 0)
        w->b15 = 13;

    switch (m->b15) {
    case 1: case 3: case 4: case 5: case 7: case 8: case 9: case 12: case 14:
    case 15: case 16:
        self->s1_liaison = 1;
        break;
    default:
        if (m->flags & 0x80) {
            self->s1_liaison = 1;
        } else if (m->b15 == 2) {
            self->s1_liaison = 0;
        } else if (m->b15 == 13) {
            if (F100(w->next->value) & 2) {
                self->s1_liaison = 1;
            } else {
                m->b15 = 0;
                self->s1_liaison = 0;
            }
        } else {
            self->s1_liaison = m->arg != 0 && m->b15 == 10 && m->value == '%';
        }
        break;
    }

    end = Engine_StageNext(self, self->s1_32c);
    for (n = self->s1_328; n != end && n != NULL; n = Engine_StageNext(self, n))
        if ((n->flags & 7) == 3 && ((F0(n->value) & 0x80) || n->value == '_'))
            n = Stage1_Phoneme(self, n);
    for (n = self->s1_328; n != end && n != NULL; n = nx) {
        nx = Engine_StageNext(self, n);
        if (n->value == '[')
            Engine_NodeFree(self, n, 0);
    }
    /* the original takes it that there is something after the word */
    self->s1_330 = end != NULL ? (int32_t)(int8_t)end->prev->value : 0;
    return end;
}
