/*
 * Stage 2 helpers.
 *
 * Stage 2 is where prosody is decided -- stress, phrase shape, the pitch
 * contour -- and most of its rules are questions about what lies on either
 * side of the phoneme in hand.  Stage2_Scan is how it asks them: walk a
 * number of words forwards or boundaries backwards, and say whether the
 * first mask matched before the second one stopped the search.
 *
 * The two masks are signed, and the sign is not part of the value: a
 * negative mask means the same test inverted.  Modes 1 and 2 replace the
 * phoneme-attribute test with a look at the node's own stress bits, which
 * is why the same function answers both "is there a vowel before the next
 * boundary" and "is the next word stressed".
 */
#include "de_engine.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];

static int32_t s2_cls80(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x80);
}

/* @0x100143e0 */
uint8_t TV_THISCALL Stage2_Scan(Engine *self, int32_t dir, int32_t count,
                                int32_t mask1, int32_t mask2, int32_t mode)
{
    Node *n = self->stage_ctx[2].ctl;
    uint8_t result = 0;
    uint32_t st;
    int32_t kind, v;

    if (count <= 0)
        return 0;
    for (;;) {
        if ((uint8_t)dir == 1) {
            n = Node_NextWord(self, n);
            if (n == NULL)
                break;
        } else {
            n = Node_PrevBoundary(self, n);
            if (n == NULL)
                break;
        }

        if ((uint8_t)mode != 1) {
            if (Phone_TestMask(n, mask1, 0)) {
                result = 1;
                break;
            }
        } else {
            kind = 0;
            st = n->flags & 0x18u;
            if (st == 0x18) {
                kind = 1;
            } else {
                v = mask1 < 0 ? -mask1 : mask1;
                if (v == 2 && st == 0x10)
                    kind = 2;
            }
            if ((kind != 0 && mask1 > 0) || (kind == 0 && mask1 < 0)) {
                result = 1;
                break;
            }
        }

        if ((uint8_t)mode != 2) {
            if (Phone_TestMask(n, mask2, -1))
                break;
        } else {
            kind = 0;
            st = n->flags & 0x18u;
            if (st == 0x18) {
                kind = 1;
            } else {
                v = mask2 < 0 ? -mask2 : mask2;
                if (v == 2 && st == 0x10)
                    kind = 2;
            }
            if ((kind != 0 && mask2 < 0) || (kind == 0 && mask2 > 0)) {
                result = 0;
                break;
            }
        }

        count--;
        if (count <= 0)
            break;
    }
    return result;
}

/*
 * The node's length and level, latched on one call and applied on the next.
 *
 * With `apply` clear this reads the control node's arg and b15 into s2_380 and
 * s2_87f8, sign-extending the low byte of each, and works out s2_378 -- bit 0
 * for a non-zero length, bit 1 for a non-zero level, bit 2 from flag 0x80 on
 * the node.  A space longer than 0xff is cut to 0xff and that is all it does.
 *
 * Spanish's is this function with three things added: it keeps the previous
 * s2_378 in s2_37c, cuts a space at 0x32 rather than 0xff, and on the way
 * back gives a space with no level a level of 0x32.  None of the three is
 * here.
 *
 * With `apply` set it writes them back, but only to the same node with the
 * same value it latched.  Bit 2 decides between adding to what is there and
 * replacing it: added, the length is clamped to 2..0x3c and the level to
 * 0x19..0x64; replaced, a level of exactly 1 becomes 0.
 */
/* @0x10014510 */
void TV_THISCALL Stage2_Adjust(Engine *self, int32_t apply)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t v, flags;

    if (apply == 0) {
        int32_t level = (int32_t)n->b15;
        int32_t len = (int32_t)n->arg;
        uint8_t c = n->value;

        self->d2_8914 = n;
        self->d2_8910 = level;
        self->s2_380 = len;
        self->d2_890c = c;
        if (level & 0x80)
            self->d2_8910 = level | (int32_t)0xffffff00;
        if (len & 0x80)
            self->s2_380 = len | (int32_t)0xffffff00;

        self->s2_37c = self->s2_378;
        self->s2_378 = 0;
        if (n->flags & 0x80u)
            self->s2_378 = 4;
        if (self->s2_380 != 0)
            self->s2_378 |= 1;
        if (self->d2_8910 != 0)
            self->s2_378 |= 2;
        if (c == ' ' && self->s2_380 > 0x64)
            self->s2_380 = 0x64;
        return;
    }

    if (self->d2_8914 != n || self->d2_890c != n->value)
        return;

    flags = self->s2_378;
    if (flags & 1) {
        if (flags & 4) {
            v = (int32_t)n->arg + self->s2_380;
            self->s2_380 = v;
            if (v < 2)
                self->s2_380 = 2;
            else if (v > 0x3c)
                self->s2_380 = 0x3c;
        }
        n->arg = (uint32_t)self->s2_380;
    }

    flags = self->s2_378;
    if (!(flags & 2))
        return;
    if (flags & 4) {
        v = (int32_t)n->b15 + self->d2_8910;
        self->d2_8910 = v;
        if (v < 0x32)
            self->d2_8910 = 0x32;
        else if (v > 0xc8)
            self->d2_8910 = 0xc8;
    } else if (self->d2_8910 == 1) {
        self->d2_8910 = 0;
    }
    n->b15 = (uint8_t)self->d2_8910;
}

static int32_t s2_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t s2_cls100(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x100);
}

static int32_t s2_cls200(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x200);
}



/* One phoneme: latch what the text asked for, work out everything, and write
 * the result back over the node, which becomes type 4 for stage 3. */
/* @0x10014380 */
void TV_THISCALL Stage2_Word(Engine *self)
{
    Node *n;

    Stage2_Adjust(self, 0);
    Stage2_Cache(self);
    Stage2_Phoneme(self);
    if (g_10048f08[s2_cls80(self->s2_3e1)] & 0x40)
        Stage2_Punctuation(self);
    if (self->s2_3d8 != 0) {
        n = self->stage_ctx[2].ctl;
        n->flags = (n->flags & ~3u) | 4u;
        Stage2_Adjust(self, 1);
    }
}

/*
 * What the rules of stage 2 ask about most, looked up once for each phoneme:
 * its class flags, the boundary behind it and the word ahead.  A '3' after a
 * vowel is a third degree of stress; it is taken out of the list here and the
 * vowel is treated as stressed.
 */
/* @0x100146a0 */
void TV_THISCALL Stage2_Cache(Engine *self)
{
    Node *ctl = self->stage_ctx[2].ctl;
    Node *pv = Node_PrevBoundary(self, ctl);
    Node *nx;
    uint8_t c, f0, f100;

    self->d2_8948 = pv;
    nx = Node_NextWord(self, ctl);
    self->d2_894c = nx;
    c = ctl->value;
    self->s2_3e1 = c;
    self->d2_8950 = pv == NULL ? 0 : pv->value;
    self->d2_8951 = nx == NULL ? 0 : nx->value;

    f0 = g_10048f08[s2_cls0(c)];
    f100 = g_10048f08[s2_cls100(c)];
    self->s2_3d5 = g_10048f08[s2_cls80(c)] & 8;
    self->s2_3d6 = f0 & 0x40;
    self->s2_3d7 = f0 & 0x10;
    self->s2_3d8 = f0 & 0x80;
    self->s2_3d9 = f0 & 2;
    self->s2_3da = f100 & 1;
    self->s2_3dc = f0 & 1;
    self->s2_3dd = f100 & 2;
    self->d2_893c = 0;
    self->s2_3db = (uint8_t)((ctl->flags & 0x20u) >> 5);
    if (self->s2_3dc != 0 && nx != NULL && self->d2_8951 == '3') {
        self->d2_893c = 1;
        nx = Engine_NodeFree(self, nx, 1);
        self->d2_894c = nx;
        self->d2_8951 = nx == NULL ? 0 : nx->value;
        self->s2_3db = 1;
    }
    self->s2_3de = g_10048f08[s2_cls0(self->d2_8950)] & 1;
    self->s2_3e0 = g_10048f08[s2_cls0(self->d2_8951)] & 1;
}

/*
 * A vowel that carries the strongest stress is said as two, both stressed: the
 * three diphthongs as their halves, anything else doubled.  Used where the
 * window is first walked and again by the contour, for an exclamation.
 */
void de_split_vowel(Engine *self, Node *n)
{
    uint8_t c = n->value, with = c;

    if (c == 'd') {
        n->value = 'A';
        with = 'I';
    } else if (c == 'f') {
        n->value = 'A';
        with = 'U';
    } else if (c == 'g') {
        n->value = 'O';
        with = 'I';
    }
    Engine_NodeAlloc(self, n, 1, 3, with);
    n->next->flags |= 0x18u;
}

/*
 * Walk the window forward to the end of what can be worked on at once.
 *
 * The answer is why it stopped, kept in d2_1d48: 3 for the end of a sentence,
 * 5 for a comma where the 'P' command has asked for one to count, 1 for a
 * control node 'C', 4 for too much in hand -- 240 nodes, d2_1d38 phonemes or
 * fifteen runs of words -- and 0 or 2 for nothing new.  On the way the first
 * word of each run and the number of its words are noted in d2_8864 and
 * d2_88a0, for Stage2_Breaks.
 */
/* @0x10013dc0 */
int32_t TV_THISCALL Stage2_ScanWord(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n, *back;
    uint32_t t;
    uint8_t c;
    int i;

    if (self->d2_1d48 != 2 && self->d2_1d48 != 0) {
        /* the original leaves this as it was, and reads it only when there
         * has been a word to put in it since -- but see below */
        self->d2_88fc = NULL;
        self->d2_8908 = 0;
        self->d2_88f8 = 0;
        self->d2_1d44 = 0;
        self->d2_8900 = 0;
        self->d2_88dc = 0;
        self->d2_8860 = 0;
        self->d2_88f4 = 1;
        for (i = 0; i < 15; i++) {
            self->d2_8864[i] = NULL;
            self->d2_88a0[i] = 0;
        }
        if (self->d2_1d48 == 3 || self->d2_1d48 == 5) {
            self->d2_88e0 = 0x16;
            self->s2_3d0 = 4;
            self->d2_8904 = 0;
            self->d2_88e4 = 0;
            self->s2_3c0 = 0;
            self->d2_1d68 = 0;
            self->d2_1d3c = 0;
            self->s2_3c9 = 0;
            self->s2_3c8 = 0;
        }
    }

    while (st->cur != NULL) {
        n = st->cur;
        if (st->scan != n || (n->flags & 7) == 3)
            break;
        Engine_RunControl(self);
        n = st->ctl;
        if ((n->flags & 7) == 0 && n->value == 'P')
            self->d2_1d4c = n->arg == 0;
        n = st->cur;
        self->s2_1d55 = 0;
        self->d2_1d38 = 0xb4;
        self->s3_1fe0 = 0xc;
        n = Engine_StageNext(self, n);
        st->cur = n;
        st->ctl = n;
        st->scan = n;
    }

    if (st->rate_index < 9)
        self->d2_88dc = 1;

    if (self->d2_1d48 == 2)
        return 2;
    self->d2_1d48 = 0;
    n = st->scan;
    while (n != NULL && self->d2_1d48 == 0) {
        c = n->value;
        if ((n->flags & 0x18u) == 0x18u &&
            n->next != NULL && (n->next->flags & 0x18u) != 0x18u &&
            n->prev != NULL && (n->prev->flags & 0x18u) != 0x18u)
            de_split_vowel(self, n);

        self->d2_8900++;
        t = n->flags & 7;
        if (t == 3 && ((g_10048f08[s2_cls0(c)] & 0x80) || c == '[')) {
            self->d2_8908++;
            if ((n->flags & 0x18u) == 0x18u)
                self->d2_8904++;
            if (self->w_212c != 0) {
                if (c != '[')
                    ByteList_Add(self->s2_trace, c);
                if (g_10048f08[s2_cls100(c)] & 2) {
                    uint32_t lv = n->flags & 0x18u;

                    if (lv > 8u)
                        ByteList_Add(self->s2_trace, '1');
                    else if (lv == 8u)
                        ByteList_Add(self->s2_trace, '2');
                }
            }
        } else {
            self->d2_88f8 += self->d2_8908;
            self->d2_1d3c += self->d2_8908;
            self->d2_88e4 += self->d2_8904;
            self->d2_88fc = n;
            self->d2_8908 = 0;
            self->d2_8904 = 0;
            if (t == 3) {
                if (c == '%' || c == '&') {
                    self->d2_88a0[self->d2_8860]++;
                    if (self->d2_88f4 != 0) {
                        self->d2_88f4 = 0;
                        self->d2_8864[self->d2_8860] = n;
                    }
                    if (self->w_212c != 0)
                        ByteList_Add(self->s2_trace, c);
                } else if (c == '.' || c == '?' || c == '!') {
                    self->d2_1d48 = 3;
                    self->d2_1d40 = self->d2_1d3c;
                    if (self->w_212c != 0)
                        ByteList_Add(self->s2_trace, c);
                    if (self->d2_88f4 != 0) {
                        self->d2_88f4 = 0;
                        self->d2_8864[self->d2_8860] = n;
                    }
                } else if (c == ',') {
                    if (self->d2_1d4c != 0)
                        self->d2_1d48 = 5;
                }
                if (g_10048f08[s2_cls80(c)] & 0x40) {
                    self->d2_88f4 = 1;
                    self->d2_8860++;
                }
            } else if (t == 0) {
                if (c == 'P') {
                    self->d2_1d4c = n->arg == 0;
                } else if (c == 'C') {
                    self->d2_1d48 = 1;
                } else if (c == 'v') {
                    if (n->arg < 9u)
                        self->d2_88dc = 1;
                }
            }
        }

        if (self->d2_1d48 == 0) {
            if (self->d2_8900 < 0xf0 && self->d2_88f8 < self->d2_1d38 &&
                self->d2_8860 < 0xf) {
                st->scan = Engine_StageNext(self, st->scan);
            } else if (self->d2_88fc == NULL ||
                       (back = Engine_StagePrev(self, self->d2_88fc)) == NULL) {
                /* 240 phonemes and no word has ended.  There is nothing to go
                 * back to, and the original crashes; the window ends here. */
                self->d2_88f8 += self->d2_8908;
                self->d2_1d3c += self->d2_8908;
                self->d2_88e4 += self->d2_8904;
                self->d2_8908 = 0;
                self->d2_8904 = 0;
                self->d2_1d48 = 4;
            } else {
                st->scan = back;
                self->d2_88e4 -= self->d2_8904;
                self->d2_1d48 = 4;
                self->d2_8900 -= self->d2_8908;
            }
        }
        n = st->scan;
    }
    return self->d2_1d48;
}

/* A break before a word, unless there is one there already. */
/* @0x10015b30 */
void TV_THISCALL Stage2_Break(Engine *self, Node *n)
{
    Node *p = Node_PrevBoundary(self, n);

    if (Phone_TestMask(p, 0x140, -1) && Phone_TestMask(p, 0x408, -1))
        Engine_NodeAlloc(self, n, 0, 3, ']');
}

/* @0x10015b80 */
int32_t TV_STDCALL Stage2_WhichBreak(int32_t at, int32_t other)
{
    if (other == 0)
        return at;
    return other - at < 3 ? at : other;
}

/*
 * Break the sentence into phrases.
 *
 * Every word's mark, '%' or '&', carries the word's category in b15, and the
 * category of a word and of the one before it decide between them whether a
 * phrase may begin there.  In the last run of words, which is the one that
 * ends the sentence, one place is looked for from the end backwards, and if it
 * is found the runs before it are gone through from the front as every other
 * run is.
 *
 * Then, for a slow voice, a pause before some of the content words that follow
 * a function word.  Which of them is meant to be decided by a pattern of
 * sixteen bits, a row of them for each speed -- and is not.  The speed is put
 * through the formula that makes a row number out of words a minute although
 * it is a row number already, which comes out five or six rows in front of the
 * table, and that is the caller's caller's saved EBP and EDI: whatever the
 * host happened to have in two registers.  Nothing OpenTV can do will say what
 * a 1995 host had in them, so the library and the harness both put zeros
 * there, and no pause is added.  docs/GERMAN.md has more.
 */
/* @0x10014810 */
void TV_THISCALL Stage2_Breaks(Engine *self, int32_t why)
{
    Node *list[52];
    Node *n;
    int32_t r, k, j, alt, i;

    (void)why;
    self->d2_8860 = 0;
    while (self->d2_88a0[self->d2_8860] != 0) {
        self->d2_8860++;
        if (self->d2_8860 >= 15)
            break;
    }

    for (r = self->d2_8860 - 1; r >= 0; r--) {
        if (self->d2_88a0[r] >= 0x32)
            self->d2_88a0[r] = 0x31;
        k = 0;
        n = self->d2_8864[r];
        while (self->d2_88a0[r] > k && n != NULL) {
            if ((n->value == '%' || n->value == '&') && (n->flags & 7) == 3)
                list[++k] = n;
            n = Engine_StageNext(self, n);
        }

        if (self->d2_8860 - 1 > r) {
            k++;
        } else {
            int found = 0;

            alt = 0;
            for (j = k; j > 1; j--) {
                int32_t b = list[j - 1]->b15;

                switch (list[j]->b15) {
                case 1: case 3: case 5: case 7: case 8:
                    found = k > j && b == 10;
                    break;
                case 2:
                    found = k > j && (b == 3 || (b >= 6 && b <= 10));
                    break;
                case 9:
                    if (k > j)
                        found = b == 10;
                    else if (b == 5 || b == 8 || b == 9)
                        alt = j;
                    break;
                case 10:
                    found = b >= 7 && b <= 9;
                    break;
                default:
                    break;
                }
                if (found)
                    break;
            }
            if (!found)
                continue;
            k = Stage2_WhichBreak(j, alt);
            Stage2_Break(self, list[k]);
        }

        for (i = 3; i < k; i++) {
            int32_t a = list[i - 1]->b15;
            int32_t b = list[i]->b15;
            int yes;

            switch (a) {
            case 3:
                yes = b == 2 || b == 5;
                break;
            case 10:
                yes = b >= 1 && b <= 9 && b != 4;
                break;
            default:
                yes = b == 2;
                break;
            }
            if (yes)
                Stage2_Break(self, list[i]);
        }
    }

    if (self->d2_88dc != 0) {
        int32_t rate = self->stage_ctx[2].rate_index;
        uint8_t last = 0;

        n = self->d2_8864[0];
        while (n != self->stage_ctx[2].scan && n != NULL) {
            uint32_t t = n->flags & 7;
            uint8_t c = n->value;

            if (t == 0 && c == 'r') {
                /* OpenTV: it is a row already; the original makes it less than
                 * nought */
                rate = tv_de_ext_fine ? (int32_t)(n->arg & 0xffu)
                                      : ((int32_t)(n->arg & 0xfeu) - 0x2e) >> 3;
            } else if (t == 0 && c == 'v') {
                rate = (int32_t)(n->arg & 0xffu);
            } else if ((c == '%' || c == '&') && t == 3) {
                if (c == '%' && last == '&' && rate < 9 &&
                    Engine_StagePrev(self, n)->value != ',') {
                    /* the pattern would be asked here: see above */
                    self->d2_892c++;
                }
                last = c;
            }
            n = Engine_StageNext(self, n);
        }
    }
}

/*
 * Stage 2, one step: take in as much as ScanWord will, mark the breaks in it,
 * and go through it a phoneme at a time.  The answer is whether there is
 * anything for stage 3.
 */
/* @0x10013b00 */
uint8_t TV_THISCALL Stage2_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    uint8_t full = 0;
    int32_t going = 1;
    int32_t why;

    Engine_StageBegin(self, st);
    self->d2_1d34 = 2;
    if (self->s2_1d55 == 0 && self->s2_1d54 != 0 && st->rate_index < 0x13)
        self->d2_1d38 = 0x12c;

    why = Stage2_ScanWord(self);
    switch (why) {
    case 1: case 4:
        self->d2_1d44 = (self->d2_1d3c >> 2) + 4;
        self->d2_1d3c += self->d2_1d44;
        /* fall through */
    case 3: case 5:
        Stage2_Breaks(self, why);
        /* fall through */
    case 2:
        if (self->s2_1d55 == 0) {
            self->d2_1d38 = 0xb4;
            self->s2_1d54 = 0;
        }
        do {
            switch (Stage2_Next(self)) {
            case 1:
                going = 0;
                break;
            case 2:
                Engine_RunControl(self);
                break;
            case 3:
                Stage2_Word(self);
                break;
            case 4:
                full = 1;
                going = 0;
                break;
            default:
                break;
            }
        } while (going == 1);
        break;
    default:
        break;
    }
    return (uint8_t)(Engine_StageEnd(self) != 0 || full != 0);
}

/* Pauses from one node up to another are done with: what flags stage 3 reads
 * off them go. */
static void s2_settle(Engine *self, Node *n, Node *end)
{
    while (n != end && n != NULL) {
        if ((n->flags & 7) == 4 && n->value == ' ')
            n->flags &= ~0x18u;
        n = Engine_StageNext(self, n);
    }
}

/*
 * Move on by a node.  1 says the window is done with, 2 that the node is a
 * control, 3 that it is a phoneme, 4 that stage 3 has enough to be going on
 * with -- which is so at a comma, and whenever the tracks run short.
 */
/* @0x10013c10 */
int32_t TV_THISCALL Stage2_Next(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *end;

    if (self->d2_1d48 != 2) {
        self->d2_88f0 = 1;
        self->d2_88ec = self->d2_1d48;
    }
    self->d2_1d48 = 2;

    if (self->d2_88f0 == 3) {
        Node *n = st->cur;

        end = Engine_StageNext(self, st->scan);
        s2_settle(self, n, end);
        st->scan = end;
        st->ctl = end;
        st->cur = end;
        self->d2_1d48 = self->d2_88ec;
        self->d2_88f0 = 1;
        return 1;
    }

    if (st->ctl != NULL && (st->ctl->flags & 7) == 3 && st->ctl->value == ',' &&
        self->s2_1d55 == 0 && self->d2_1d4c == 0 && self->d2_88f0 != 1) {
        Node *n = st->cur;

        end = Engine_StageNext(self, st->ctl);
        s2_settle(self, n, end);
        st->cur = st->ctl;
        st->ctl = end;
        self->d2_88f0 = 1;
        return 4;
    }

    self->d2_1d34--;
    if (self->d2_1d34 < 0 &&
        self->trk_0c - self->trk_04 - self->s3_1fe0 <= 0x20)
        return 4;

    if (self->d2_88f0 == 2 && st->ctl != NULL)
        st->ctl = Engine_StageNext(self, st->ctl);
    else
        self->d2_88f0 = 2;
    if (st->scan == st->ctl)
        self->d2_88f0 = 3;
    if (st->ctl == NULL) {
        /* run out of window without meeting its end; the original crashes */
        s2_settle(self, st->cur, NULL);
        st->scan = NULL;
        st->cur = NULL;
        self->d2_1d48 = self->d2_88ec;
        self->d2_88f0 = 1;
        return 1;
    }
    return (st->ctl->flags & 7) == 3 ? 3 : 2;
}

/*
 * Two of a kind are said as one.  The phoneme behind goes, and its length is
 * added to this one's, up to 0x37.
 */
/* @0x10014bc0 */
void TV_THISCALL Stage2_MergeBack(Engine *self)
{
    Node *pv = self->d2_8948;
    Node *n = self->stage_ctx[2].ctl;
    uint8_t c = self->s2_3e1, b = self->d2_8950;

    if (g_10048f08[s2_cls80(c)] & 0x20) {
        if ((c == b && c != ' ' && !(n->flags & 0x40u)) ||
            (c == 's' && (b == 'S' || b == 'Z')) ||
            (c == 'S' && b == 'Z') ||
            (c == 'F' && b == 'V') ||
            (c == 'P' && (b == 'D' || b == 'B'))) {
            int32_t v = (int32_t)(pv->arg + n->arg);

            if (v >= 0x37)
                v = 0x37;
            n->arg = (uint32_t)v;
            if (self->s2_3db != 0)
                n->flags |= 0x20u;
            n->b15 = pv->b15;
            Engine_NodeFree(self, pv, 0);
        }
    }
    Stage2_Cache(self);
}

/*
 * One phoneme: find what it stands between, give it its pitch and its length,
 * and join it to the one behind if the two are one sound.
 */
/* @0x100158a0 */
void TV_THISCALL Stage2_Phoneme(Engine *self)
{
    Node *pv = self->d2_8948;
    Node *nx = self->d2_894c;
    int32_t ms = 0;

    self->d2_8944 = NULL;
    self->d2_8940 = NULL;
    while (pv != NULL) {
        if ((pv->flags & 7) == 4) {
            self->d2_8940 = pv;
            break;
        }
        pv = Node_PrevBoundary(self, pv);
    }
    while (nx != NULL) {
        if ((nx->flags & 7) == 3 && (g_10048f08[s2_cls0(nx->value)] & 0x80)) {
            self->d2_8944 = nx;
            break;
        }
        nx = Node_NextWord(self, nx);
    }
    Stage2_Contour(self);
    Stage2_Context(self);
#if !defined(TV_HOOK_BUILD)
    if (tv_de_ext_rhythm)
        ms = de_rhythm_length(self);
#endif
    if (Stage2_Length(self)) {
        pv = self->d2_8940;
        nx = self->d2_8944;
        self->d2_8948 = pv;
        self->d2_894c = nx;
        self->d2_8950 = pv == NULL ? 0 : pv->value;
        self->d2_8951 = nx == NULL ? 0 : nx->value;
        self->s2_3de = g_10048f08[s2_cls0(self->d2_8950)] & 1;
        self->s2_3e0 = g_10048f08[s2_cls0(self->d2_8951)] & 1;
        Stage2_SetLength(self);
        if (ms != 0)
            self->stage_ctx[2].ctl->arg = de_rhythm_frames(self, ms);
    }
    if (g_10048f08[s2_cls0(self->s2_3e1)] & 0x80)
        Stage2_MergeBack(self);
}

/*
 * A mark of punctuation becomes the pauses it is said as.  They do not depend
 * on the speed, but for the three ways of there being none to speak of: the
 * slow voice's own pause, which only the six slowest rows have, and anything
 * at row 0x13 or above, or after a flush.
 */
/* @0x100159c0 */
void TV_THISCALL Stage2_Punctuation(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    uint8_t c = self->s2_3e1;
    Node *p;

    if (c == ')' && st->rate_index >= 6)
        return;
    if (st->rate_index < 0x13 && self->s2_1d55 == 0) {
        int32_t len;
        int two = 0;

        if (c == '.' || c == '?') {
            len = 0x1e;
            two = 1;
        } else {
            len = c == ',' ? 0xf : 0xa;
        }
        do {
            if (len <= 0)
                break;
            if (two && len < 0x64) {
                two = 0;
                p = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
                p->arg = (uint32_t)(len / 3);
                p->b15 = 0x32;
                p = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
                p->arg = (uint32_t)(len * 2 / 3);
                p->b15 = 0x32;
            } else {
                p = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
                p->arg = (uint32_t)(len < 0x64 ? len : 0x64);
                p->b15 = 0x32;
            }
            len -= 0x64;
        } while (self->free_nodes >= 3);
    } else {
        uint32_t len = self->s2_1d55 != 0 ? 0 : 5;

        p = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
        p->arg = len;
        p->b15 = 0x32;
        p = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
        p->arg = len;
        p->b15 = 0x32;
    }
    Stage2_Cache(self);
}
