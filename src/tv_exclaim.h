/*
 * OpenTV: TVTTS_EXT_EXCLAIM, the 1997 engine's exclamation in the engines of 1995.
 *
 * The American engine has a contour for a sentence that ends in an exclamation mark
 * (0x13, in Stage2_Contour of src/engine/stage2.c), and it is hard to miss: the pitch
 * begins at up to three times the voice's own, comes down to it half way to the last
 * stressed vowel, climbs to more than twice it there, and falls.  Spanish and French
 * make a full stop of the mark in their letter-to-sound rules, so that the two are the
 * same sentence, bit for bit.  Italian and German keep it, and do little with it:
 * another tone on the last stressed syllable, and a stronger stress on it.
 *
 * So this is English's line, as a ratio to the line English has under a statement, and
 * an engine's own pitch is multiplied by it.  English's accents are a fraction of the
 * pitch they are on, and so grow with the line as these do; and what is each language's
 * own in its melody stays, and only what it is hung on moves.  Both lines are of so many
 * thirds of the voice's pitch, and the pitch goes out of the ratio.
 *
 * An engine counts its phonemes since the last sentence, and at each one looks ahead to
 * the mark: how many there are to come, and how many of them after the last stressed
 * vowel.  It is done again at every phoneme because more are put in and taken out on the
 * way there.  It looks in its own window, then in what the stages before have not finished
 * with, and then in the text that is waiting for the first of them, which has had its
 * numbers and abbreviations said in words.  Spanish's window is twenty phonemes and ends
 * at a comma, and Italian's and French's end in the middle of a long sentence.  A letter
 * is as good as a phoneme for knowing how far it is, once it is known how many there are
 * of the one to the other, and where the last stress is has to be guessed until the
 * window has it.
 *
 * Before including this an engine says TV_EX_SPEECH(p), whether a node is a phoneme with
 * a pitch; TV_EX_SHOUT(p), whether a mark of its own is of an exclamation; TV_EX_STRESS,
 * the bits of a stressed vowel; TV_EX_LETTERS, how many phonemes a hundred letters are;
 * and TV_EX_AFTER, how many there are after the last stress, to guess.
 */
#ifndef TV_EXCLAIM_H
#define TV_EXCLAIM_H

#include "tv_limit.h"

enum { TV_EX_MORE, TV_EX_NO, TV_EX_YES };

typedef struct {
    int32_t rem, after, letters;        /* of letters, how many so far are only those */
    int     found;
    uint8_t mark;                       /* what the sentence ends in, once it is known */
} TvAhead;

/*
 * `v`, as it is in a sentence that is exclaimed, by a voice of pitch `base`.  `rem` is how
 * many phonemes there are from this one to the mark, this one among them; `after`, how
 * many after the last stressed vowel of those, if `found` one.
 *
 * English is at most some 3.2 times its pitch.  Spanish's own line begins higher than
 * English's does and would be 4.2, so that what is over two and a half times is halved,
 * which leaves it moving where a ceiling would not.  And where a sentence ends on the stressed vowel, English's line
 * is down by then, and its accents are what is heard; here the fall is taken to go on past
 * it, as it does when two more come after.
 */
static int32_t tv_exclaim(int32_t *st, int32_t rem, int32_t after, int found, int32_t v,
                          int32_t base)
{
    int32_t pos = st[TV_EX_POS], total = pos + rem - 1, peak, low, k, out;

    if (found)
        st[TV_EX_PEAK] = total - after;
    peak = (st[TV_EX_PEAK] > 0 ? st[TV_EX_PEAK] : total) - 1;
    if (peak < 0)
        peak = 0;
    if (peak + 1 >= total)
        total += 2;
    low = peak == 1 ? 0 : (peak + 1) / 2;
    /* in thousandths of a third of the voice's pitch */
    if (pos <= low)
        k = 6000 * (low - pos) / low;
    else if (pos <= peak)
        k = 4000 * (pos - low) / (peak - low);
    else
        k = 4000 * (total - pos) / (total - peak);
    out = v * (3000 + k) / (4000 - 1000 * pos / total);
    if (base > 0 && out > base * 5 / 2)
        out = base * 5 / 2 + (out - base * 5 / 2) / 2;
    return out;
}

/* A character of text that has not been turned into anything. */
static int tv_ahead_char(TvAhead *a, uint8_t c)
{
    if (c == '!' || c == '.' || c == '?') {
        a->mark = c;
        return c == '!' ? TV_EX_YES : TV_EX_NO;
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0xc0)
        a->letters++;
    return TV_EX_MORE;
}

static int tv_ahead_node(TvAhead *a, const Node *p)
{
    if (NODE_TYPE(p) == 1)
        return tv_ahead_char(a, p->value);
    if (NODE_TYPE(p) == 0 && p->value == 'C')
        return TV_EX_NO;
    if (NODE_TYPE(p) != 3)
        return TV_EX_MORE;
    if (p->value == '.' || p->value == '!' || p->value == '?') {
        a->mark = p->value;
        return TV_EX_SHOUT(p) ? TV_EX_YES : TV_EX_NO;
    }
    if (TV_EX_SPEECH(p)) {
        a->rem++;
        a->after++;
        if (p->flags & TV_EX_STRESS) {
            a->after = 0;
            a->found = 1;
        }
    }
    return TV_EX_MORE;
}

/* Does the sentence that this node is in end in an exclamation mark? */
static int tv_ahead(Engine *self, Node *n, TvAhead *a)
{
    StageCtx *st = &self->stage_ctx[2];
    const int32_t size = (int32_t)sizeof self->mid_ring;
    const Node *p;
    int how = TV_EX_MORE;

    memset(a, 0, sizeof *a);
    for (p = n; p != NULL && how == TV_EX_MORE; p = p == st->last ? NULL : p->next)
        how = tv_ahead_node(a, p);
    if (how == TV_EX_MORE && st->last != NULL)
        for (p = st->last->next; p != NULL && p != self->work_tail && how == TV_EX_MORE; p = p->next)
            how = tv_ahead_node(a, p);
    if (how == TV_EX_MORE) {
        /* e_9180 is the character that has been taken out of it and not looked at yet */
        int32_t i = self->mid_rd, c = self->e_9180;

        while (how == TV_EX_MORE) {
            uint8_t d;

            if (c == -1) {
                if (i == self->mid_wr)
                    break;
                c = self->mid_ring[i];
                i = (i + 1) % size;
            }
            if (c == 0x1b) {
                /* a command: its letter, and how many bytes of argument there are */
                int32_t k, left = (self->mid_wr - i + size) % size;

                if (left < 2)
                    break;
                if (self->mid_ring[i] == 'C')
                    break;
                k = self->mid_ring[(i + 1) % size];
                k = 2 + (k <= 4 ? k : 0);
                if (left < k)
                    break;
                i = (i + k) % size;
                c = -1;
                continue;
            }
            /* A stop in the middle of something is not an end. */
            d = i != self->mid_wr ? self->mid_ring[i] : 0;
            if (!((c == '.' || c == '!' || c == '?') &&
                  ((d >= '0' && d <= '9') || (d >= 'a' && d <= 'z'))))
                how = tv_ahead_char(a, (uint8_t)c);
            c = -1;
        }
    }
    return how;
}

/* This phoneme's pitch, if its sentence is exclaimed. */
static int32_t tv_exclaimed(Engine *self, Node *n, int32_t v, int32_t base)
{
    TvAhead a;
    int how;

    self->excl_st[TV_EX_POS]++;
    how = tv_ahead(self, n, &a);
    if (how != TV_EX_YES || a.rem == 0)
        return v;
    if (a.letters > 0) {
        a.rem += a.letters * TV_EX_LETTERS / 100;
        a.found = 1;
        a.after = a.rem > 3 ? TV_EX_AFTER : 0;
    }
    return tv_exclaim(self->excl_st, a.rem, a.after, a.found, v, base);
}

/* A mark that ends a sentence has been got to. */
static void tv_exclaim_end(Engine *self, uint8_t c)
{
    if (c == '.' || c == '?' || c == '!')
        self->excl_st[TV_EX_POS] = self->excl_st[TV_EX_PEAK] = 0;
}

#endif
