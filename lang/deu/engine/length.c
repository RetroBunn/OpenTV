/*
 * How long a phoneme is.
 *
 * A phoneme has a length and a least length, in tenths, out of two tables by
 * its letter.  What lies between them is multiplied by a product of
 * percentages, one for each rule that applies, and by one for the speed, and
 * the least is added back.  Stage2_Length collects the rules that look at the
 * phonemes as they stand, and says whether there is a length to work out at
 * all; Stage2_SetLength, called after the pauses have been looked past, has the
 * rules about clusters and does the sum.  Stage2_Context comes before both and
 * finds out what kind of place the phoneme is in.
 */
#include "de_engine.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];
/* the two tables of lengths, and one of places of articulation, by letter */
/* @0x10051770 */
extern const tv_ref g_len_full;
/* @0x100517d8 */
extern const tv_ref g_len_least;
/* @0x10051840 */
extern const tv_ref g_1005efd0p;
/* @0x10051680 */
extern const int32_t g_rate_pct[26];

/*
 * OpenTV: the speaking rate above the table, as in the other three engines.
 * The row is (wpm - 46) >> 3 and reaches 44 at 400 wpm; the table has 26, and
 * past it the original reads the contour's table, which has a zero and tens in
 * it.  With the extension on the last row is used and the length scaled down
 * from there.
 */
#define DE_RATE_ROWS 26

static int32_t rate_row(int32_t i)
{
    if (!tv_de_ext_rate)
        return i;
    if (i < 0)
        return 0;
    return i >= DE_RATE_ROWS ? DE_RATE_ROWS - 1 : i;
}

static int32_t rate_scale(int32_t i, int32_t v)
{
    int32_t pct;

    if (!tv_de_ext_rate || i < DE_RATE_ROWS)
        return v;
    if (i > DE_RATE_ROW_MAX)
        i = DE_RATE_ROW_MAX;
    pct = 100 - (i - (DE_RATE_ROWS - 1)) * 60 /
                (DE_RATE_ROW_MAX - (DE_RATE_ROWS - 1));
    return v * pct / 100;
}

/* OpenTV, TVTTS_EXT_RHYTHM: milliseconds to frames at the voice's rate.  Row 13 is 150
 * words a minute, the rate of most of the voices, and the lengths are for that. */
uint32_t de_rhythm_frames(const Engine *self, int32_t ms)
{
    int32_t row = self->stage_ctx[2].rate_index;

    ms = ms * g_rate_pct[rate_row(row)] / g_rate_pct[13];
    ms = rate_scale(row, ms);
    return ms < 25 ? 2u : (uint32_t)(ms + 5) / 10u;
}

/* How many of the phonemes ahead are in a class: no more than `limit` of them
 * are looked at, and one in `stop` ends the search. */
/* @0x10015830 */
int32_t TV_THISCALL Stage2_Count(Engine *self, Node *n, int32_t mask,
                                 int32_t stop, int32_t limit)
{
    int32_t seen = 0, hits = 0;

    for (;;) {
        n = Node_NextWord(self, n);
        if (n == NULL || Phone_TestMask(n, stop, 0))
            break;
        seen++;
        if (limit < seen)
            break;
        if (Phone_TestMask(n, mask, 0))
            hits++;
    }
    return hits;
}

/* What class the neighbour is in, for a vowel or an l: 1 and 3 for a stop, 2
 * and 4 for a fricative, 3 and 4 being voiced, 5 for the rest. */
static int32_t neighbour(Node *n)
{
    int32_t v = 0;

    if (Phone_TestMask(n, 4, 0)) {
        if (Phone_TestMask(n, 0x40, 0) || Phone_TestMask(n, 0x108, 0))
            v = 3;
        if (Phone_TestMask(n, 0x20, 0))
            v = 4;
    } else if (Phone_TestMask(n, 0x40, 0)) {
        v = 1;
    } else if (Phone_TestMask(n, 0x20, 0)) {
        v = 2;
    } else if (Phone_TestMask(n, 0x10, 0)) {
        v = 5;
    }
    return v;
}

/*
 * The kind of place a phoneme is in.
 *
 * A word's mark looks ahead over the word: more than two stressed vowels in
 * it, or more than four vowels at all, make it a long one.  A vowel or an l
 * looks for the end of the word and of the phrase, and at its neighbours.
 */
/* @0x10015520 */
void TV_THISCALL Stage2_Context(Engine *self)
{
    Node *p = self->stage_ctx[2].ctl;

    if (Phone_TestMask(p, 8, 0)) {
        int32_t stressed = 0;

        self->d2_8936 = 0;
        self->d2_8938 = 0;
        for (;;) {
            p = Node_NextWord(self, p);
            if (p == NULL || Phone_TestMask(p, 8, 0) ||
                Phone_TestMask(p, 0x140, 0))
                break;
            if (!Phone_TestMask(p, 1, 0))
                continue;
            self->d2_8938++;
            if (!(p->flags & 0x20u))
                continue;
            stressed++;
            if (stressed > 2) {
                self->d2_8936 = 1;
                break;
            }
        }
        if (self->d2_8938 > 4)
            self->d2_8936 = 1;
    }

    if (self->s2_3dc == 0 && self->s2_3e1 != 'L')
        return;
    self->d2_8935 = 0;
    self->d2_8934 = 0;
    self->s2_3c8 = 0;
    self->s2_3c9 = 0;
    if (Stage2_Scan(self, 0, 4, 8, -1, 0))
        self->d2_8935 = 1;
    if (Stage2_Scan(self, 1, 9, 0x140, -1, 0)) {
        self->s2_3c8 = 1;
        self->s2_3c9 = 1;
    } else if (Stage2_Scan(self, 1, 0xa, 8, -1, 0)) {
        self->s2_3c8 = 1;
    } else if (Stage2_Scan(self, 1, 0xa, 0x580, -1, 0)) {
        self->d2_8934 = 1;
    }

    self->s2_3d0 = 0;
    self->d2_88e8 = 0;
    if (Phone_TestMask(self->d2_8948, 2, -1) || self->s2_3d7 != 0)
        self->d2_88e8 = neighbour(self->d2_8948);
    if (Phone_TestMask(self->d2_894c, 2, -1) || self->s2_3d7 != 0)
        self->s2_3d0 = neighbour(self->d2_894c);
}

/* Is the sound ahead the end of something -- a pause, a word, a phrase? */
static int at_end(Engine *self)
{
    Node *nx = self->d2_894c;

    return self->d2_8951 == ' ' || Phone_TestMask(nx, 8, 0) ||
           Phone_TestMask(nx, 0x140, 0) || Phone_TestMask(nx, 0x408, 0);
}

/* The product of the percentages, the first of them last. */
static uint32_t product(const int32_t *pct, int32_t k)
{
    uint32_t v = 100;

    for (; k >= 0; k--)
        v = (uint32_t)pct[k] * v / 100u;
    return v;
}

/* @0x10014c80 */
uint8_t TV_THISCALL Stage2_Length(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    Node *pv = self->d2_8948, *nx = self->d2_894c;
    int32_t *pct = &self->d2_1dbc[1];
    int32_t k = 0;
    uint8_t c = self->s2_3e1;

    if (self->s2_3d8 == 0) {
        n->arg = 0;
        return 0;
    }
    if (c == ' ') {
        int32_t len = (int32_t)n->arg;

        if (len < 1)
            len = 1;
        if (self->s2_380 != 0)
            len = self->s2_380;
        while (len > 0x64 && self->free_nodes > 3) {
            Node *p = Engine_NodeAlloc(self, n, 0, 4, ' ');

            len -= 0x64;
            p->arg = 0x64;
            p->b15 = 0x32;
        }
        if (len >= 0x64)
            len = 0x64;
        n->arg = (uint32_t)len;
        n->b15 = 0x32;
        if (n->flags & 0x40u)
            n->arg = 1;
        return 0;
    }

    self->d2_1db4 = TV_REF(uint8_t, g_len_full)[(int8_t)c] * 10;
    self->d2_1dbc[0] = 100;
    self->d2_1db8 = TV_REF(uint8_t, g_len_least)[(int8_t)c] * 10;
    if (self->d2_1db8 == self->d2_1db4)
        return 1;

    if (self->s2_3dc != 0) {
        if (self->s2_3c9 == 0)
            pct[k++] = 0x55;
        if (self->s2_3c8 == 0 && self->d2_8934 == 0)
            pct[k++] = 0x55;
        if (self->s2_3db == 0)
            pct[k++] = 0x50;
        if (self->d2_8936 != 0 && self->s2_3c8 == 0 && self->s2_3c9 == 0) {
            pct[k++] = 0x5f;
            if (self->d2_8935 != 0)
                pct[k++] = 0x69;
        }
    }
    if (at_end(self)) {
        if (self->s2_3dc != 0) {
            if ((int8_t)c < 0x61) {
                pct[k++] = self->s2_3db != 0 ? 0x8c : 0xaf;
                if (c == '@')
                    pct[k++] = 0x82;
            } else {
                pct[k++] = self->s2_3db != 0 ? 0x73 : 0x91;
                if (Phone_TestMask(n, 0x310, 0) ||
                    c == 'b' || c == 'k' || c == 'v' || c == 'w')
                    pct[k++] = 0x50;
            }
        } else if (self->s2_3d7 != 0) {
            pct[k++] = 0xc8;
        }
    }
    if (Phone_TestMask(nx, 0x140, 0)) {
        if (self->s2_3dc != 0 || self->s2_3d7 != 0)
            pct[k++] = 0x78;
        else if (self->s2_3d6 != 0)
            pct[k++] = 0x82;
    }

    /* the r, and the vowels before it */
    if (c == '@' && self->d2_8951 == 'r') {
        if (Phone_TestMask(pv, 0x580, 0) || Phone_TestMask(pv, 8, 0)) {
            Node *p = Node_NextWord(self, nx);

            if (p != NULL && p->value != ' ' && !Phone_TestMask(p, 8, 0) &&
                !Phone_TestMask(p, 0x140, 0))
                pct[k++] = 0x46;
            else
                pct[k++] = 0xa;
        }
    } else if (self->s2_3dc != 0 && self->d2_8951 == 'r' && (int8_t)c < 0x61) {
        pct[k++] = 0x8c;
    } else if (c == 'r') {
        if (self->d2_8950 == '@' &&
            (Phone_TestMask(Node_PrevBoundary(self, pv), 0x580, 0) ||
             Phone_TestMask(Node_PrevBoundary(self, pv), 8, 0))) {
            pct[k++] = at_end(self) ? 0x104 : 0xc8;
        } else if ((Phone_TestMask(nx, 8, 0) || Phone_TestMask(nx, 0x140, 0) ||
                    self->d2_8951 == ' ') && self->s2_3de != 0) {
            pct[k++] = 0x104;
        }
    }

    /* one of the two a stressed vowel was split into */
    if ((n->flags & 0x18u) == 0x18u &&
        ((nx != NULL && (nx->flags & 0x18u) == 0x18u) ||
         (pv != NULL && (pv->flags & 0x18u) == 0x18u)))
        pct[k++] = 0x46;

    self->d2_1dbc[0] = (int32_t)product(self->d2_1dbc, k);
    return 1;
}

/* @0x100151f0 */
void TV_THISCALL Stage2_SetLength(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    Node *pv = self->d2_8948, *nx = self->d2_894c;
    int32_t *pct = &self->d2_1dbc[1];
    int32_t k = 0, row = self->stage_ctx[2].rate_index;
    uint8_t c = self->s2_3e1, b = self->d2_8950;
    const uint8_t *place = TV_REF(uint8_t, g_1005efd0p);
    uint32_t v;
    int32_t len;

    if (c == 'a') {
        int32_t was = self->d2_88e8, next = self->s2_3d0;

        if (was == 2 && (next == 2 || next == 4 || next == 0)) {
            if (self->d2_8951 != ' ' && Phone_TestMask(nx, 8, -1) &&
                Phone_TestMask(nx, 0x140, -1))
                pct[k++] = 0x8c;
        } else if (self->d2_8951 == 'L') {
            pct[k++] = 0x8c;
        } else if ((was == 3 || was == 1) && (next == 4 || next == 2)) {
            pct[k++] = 0x6e;
        }
    }
    if (c == 'L') {
        if (self->d2_88e8 == 2 || self->d2_88e8 == 4)
            pct[k++] = b == 'P' ? 0x4b : 0x32;
        if (Phone_TestMask(nx, 0x140, 0))
            pct[k++] = 0xb4;
    }
    if (c == 'R' && b == 'P')
        pct[k++] = 0x82;
    if (c == 'N' && (b == 'K' || b == 'S'))
        pct[k++] = 0xe6;
    if (self->s2_3d6 != 0 && Phone_TestMask(pv, 0x108, 0) &&
        Phone_TestMask(nx, 0x140, -1))
        pct[k++] = 0x3c;
    if ((self->s2_3d6 != 0 && Phone_TestMask(nx, 0x40, 0)) ||
        (self->s2_3da != 0 && Phone_TestMask(nx, 0x201, 0))) {
        if (place[(int8_t)nx->value] == place[(int8_t)n->value])
            pct[k++] = 0x3c;
    }
    if ((self->s2_3d6 != 0 && Phone_TestMask(pv, 0x40, 0)) ||
        (self->s2_3da != 0 && Phone_TestMask(pv, 0x201, 0))) {
        if (place[(int8_t)pv->value] == place[(int8_t)n->value] &&
            Phone_TestMask(nx, 0x140, -1))
            pct[k++] = 0x3c;
    }

    v = product(self->d2_1dbc, k);
    v = (uint32_t)g_rate_pct[rate_row(row)] * v / 100u;
    self->d2_1dbc[0] = (int32_t)v;
    v = (uint32_t)(self->d2_1db4 - self->d2_1db8) * v / 100u;
    len = (self->d2_1db8 + (int32_t)v + 9) / 10;
    len = rate_scale(row, len);
    if (tv_de_ext_rate && len < 2)
        len = 2;
    if (len >= 0x37)
        len = 0x37;
    n->arg = (uint32_t)len;
}
