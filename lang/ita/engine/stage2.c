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
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];
/* @0x10049828 */
extern const uint32_t g_bit_mask[8];
/* How much longer a punctuation pause is at each speaking rate. */
/* @0x10048be0 */
extern const int32_t g_rate_punct[20];
/* Which of sixteen chances for an extra pause are taken at each rate. */
/* @0x10048888 */
extern const uint32_t g_pause_pattern[16];
/* ... and one int32 that walks round those sixteen. */
/* @0x10045960 */
extern int32_t g_pause_step;
/* @0x10054db0 */
extern const char g_str_speechrate[];
/* The word categories in groups: what stage 2 does with a word's stress is
 * decided by its group and by the categories either side of it. */
/* @0x1005f048 */
extern const int32_t g_cat_group[53];
/* By category, the categories that may not come before it and after it: lists
 * of open ranges, ended by a range that ends in 0; a -1 in front turns the
 * answer round. */
/* @0x1005f530 */
extern const tv_ref g_cat_before[24];
/* @0x1005f590 */
extern const tv_ref g_cat_after[53];
/* How strongly each category of the group 0x19 to 0x26 holds its stress. */
/* @0x1005f4f8 */
extern const int32_t g_cat_weight[14];

static int32_t s2_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t s2_cls80(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x80);
}

static int32_t s2_cls100(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x100);
}

static int32_t s2_cls200(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x200);
}

/* @0x100168c0 */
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
 * What kind of word boundary this is, as three cached values.
 *
 * s2_3c8 and s2_3c9 come from looking ahead eight nodes: for row 1's attribute
 * 0x40, which sets s2_3c9, and failing that for row 0's attribute 8, which
 * sets s2_3c8.  Either search stops at the first node that row 4 does not
 * mark 0x10.  s2_3d0 is a four-way class of the next word, read off its first
 * phoneme's attributes -- 3, 1, 2 or, when none of them matches, the 4 it
 * starts at.
 *
 * Spanish looks nine nodes and then ten, lets nothing stop the search, sets
 * both values on the first hit, and before any of it raises flag 0x40 on the
 * control node for a 'q'.  None of that is here.
 *
 * The next word is looked one further ahead when its first phoneme has
 * attribute 2 but the word after it does not and has 0x80; then the original
 * word is used after all, which makes the whole test a way of spending two
 * lookups to arrive back where it started.
 */
/* @0x10015070 */
void TV_THISCALL Stage2_Classify(Engine *self)
{
    Node *n;

    if (self->s2_3dc == 0)
        return;

    self->s2_3c8 = 0;
    self->s2_3c9 = 0;
    if (Stage2_Scan(self, 1, 8, 0x140, -0x410, 0)) {
        self->s2_3c9 = 1;
    } else if (Stage2_Scan(self, 1, 8, 8, -0x410, 0)) {
        self->s2_3c8 = 1;
    }

    n = self->s2_8964;
    self->s2_3d0 = 4;
    if (Phone_TestMask(n, 2, 0)) {
        n = Node_NextWord(self, n);
        if (Phone_TestMask(n, 2, -1) && Phone_TestMask(n, 0x80, 0))
            n = self->s2_8964;
    }

    if (Phone_TestMask(n, 4, 0)) {
        if (Phone_TestMask(n, 0x40, 0) || Phone_TestMask(n, 0x108, 0))
            self->s2_3d0 = 3;
        return;
    }
    if (Phone_TestMask(n, 0x40, 0)) {
        self->s2_3d0 = 1;
        return;
    }
    if (Phone_TestMask(n, 0x20, 0))
        self->s2_3d0 = 2;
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
/* @0x100169f0 */
void TV_THISCALL Stage2_Adjust(Engine *self, int32_t apply)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t v, flags;

    if (apply == 0) {
        int32_t level = (int32_t)n->b15;
        int32_t len = (int32_t)n->arg;
        uint8_t c = n->value;

        self->s2_87fc = n;
        self->s2_87f8 = level;
        self->s2_380 = len;
        self->s2_87f4 = c;
        if (level & 0x80)
            self->s2_87f8 = level | (int32_t)0xffffff00;
        if (len & 0x80)
            self->s2_380 = len | (int32_t)0xffffff00;

        self->s2_378 = 0;
        if (n->flags & 0x80u)
            self->s2_378 = 4;
        if (self->s2_380 != 0)
            self->s2_378 |= 1;
        if (self->s2_87f8 != 0)
            self->s2_378 |= 2;
        if (c == ' ' && self->s2_380 > 0xff)
            self->s2_380 = 0xff;
        return;
    }

    if (self->s2_87fc != n || self->s2_87f4 != n->value)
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
        v = (int32_t)n->b15 + self->s2_87f8;
        self->s2_87f8 = v;
        if (v < 0x19)
            self->s2_87f8 = 0x19;
        else if (v > 0x64)
            self->s2_87f8 = 0x64;
    } else if (self->s2_87f8 == 1) {
        self->s2_87f8 = 0;
    }
    n->b15 = (uint8_t)self->s2_87f8;
}

/*
 * Does the node `count` words ahead, or boundaries behind, match a mask?
 *
 * Mode 1 asks about the node's stress bits instead, the way Stage2_Scan's
 * does.  Every call in the engine passes mode 0.
 */
/* @0x10016b70 */
uint8_t TV_THISCALL Stage2_At(Engine *self, int32_t dir, int32_t count,
                              int32_t mask, int32_t mode)
{
    Node *n = self->stage_ctx[2].ctl;
    uint32_t st;
    int32_t kind = 0, v;

    for (; count > 0; count--) {
        n = (uint8_t)dir == 1 ? Node_NextWord(self, n)
                              : Node_PrevBoundary(self, n);
        if (n == NULL)
            break;
    }
    if ((uint8_t)mode != 1)
        return (uint8_t)(Phone_TestMask(n, mask, 0) != 0);

    st = n->flags & 0x18u;
    if (st == 0x18) {
        kind = 1;
    } else {
        v = mask < 0 ? -mask : mask;
        if (v == 2 && st == 0x10)
            kind = 2;
    }
    return (uint8_t)((kind != 0 && mask > 0) || (kind == 0 && mask < 0));
}

/* Is it this phoneme? */
/* @0x10016c20 */
uint8_t TV_THISCALL Stage2_Is(Engine *self, int32_t dir, int32_t count,
                              int32_t value)
{
    Node *n = self->stage_ctx[2].ctl;

    for (; count > 0; count--) {
        n = (uint8_t)dir == 1 ? Node_NextWord(self, n)
                              : Node_PrevBoundary(self, n);
        if (n == NULL)
            break;
    }
    return (uint8_t)(n != NULL && n->value == (uint8_t)value);
}

/*
 * Do at least `n` nodes match `what` before the count is over?  It is over at
 * a node that matches `last`, which is counted if it matches too; at one that
 * matches `stop`, which is not; or at the end.  Nothing is counted when the
 * control node itself matches `last`.
 */
/* @0x10016c80 */
uint8_t TV_THISCALL Stage2_Count(Engine *self, int32_t dir, int32_t what,
                                 int32_t last, int32_t stop, int32_t n)
{
    Node *at = self->stage_ctx[2].ctl;
    int32_t k = 0;

    if (!Phone_TestMask(at, last, 0)) {
        for (;;) {
            at = (uint8_t)dir == 1 ? Node_NextWord(self, at)
                                   : Node_PrevBoundary(self, at);
            if (at == NULL || Phone_TestMask(at, stop, 0))
                break;
            if (Phone_TestMask(at, what, 0))
                k++;
            if (Phone_TestMask(at, last, 0))
                break;
        }
    }
    return (uint8_t)(k >= n);
}

/*
 * Everything stage 2 is about to want to know about where it is.
 *
 * The boundary behind the control node and the next word, their values, and
 * the class bits of all three unpacked into a byte each, so the rules that
 * follow can test a byte instead of indexing the table again.  The bits are
 * kept as the table's own values rather than as 0 and 1, except s2_3db, which
 * comes from the node's flags.
 *
 * Spanish keeps the word after the next as well, and does not keep row 4.
 */
/* @0x10012ad0 */
void TV_THISCALL Stage2_Cache(Engine *self)
{
    Node *ctl = self->stage_ctx[2].ctl;
    Node *back, *fwd;
    uint8_t c;

    back = Node_PrevBoundary(self, ctl);
    self->s2_8960 = back;
    fwd = Node_NextWord(self, ctl);
    self->s2_8964 = fwd;
    c = ctl->value;
    self->s2_3e1 = c;
    self->s2_899a = back != NULL ? back->value : 0;
    self->s2_899c = fwd != NULL ? fwd->value : 0;

    self->s2_3d5 = (uint8_t)(g_100546c8[s2_cls80(c)] & 8);
    self->s2_3d6 = (uint8_t)(g_100546c8[s2_cls0(c)] & 0x40);
    self->s2_3d7 = (uint8_t)(g_100546c8[s2_cls0(c)] & 0x10);
    self->s2_3d8 = (uint8_t)(g_100546c8[s2_cls0(c)] & 0x80);
    self->s2_3d9 = (uint8_t)(g_100546c8[s2_cls0(c)] & 2);
    self->s2_3da = (uint8_t)(g_100546c8[s2_cls100(c)] & 1);
    self->s2_3dc = (uint8_t)(g_100546c8[s2_cls0(c)] & 1);
    self->s2_3dd = (uint8_t)(g_100546c8[s2_cls100(c)] & 2);
    self->s2_8998 = (uint8_t)(g_100546c8[s2_cls200(c)] & 0x10);
    self->s2_3db = (uint8_t)((ctl->flags & 0x20) >> 5);
    self->s2_3de = (uint8_t)(g_100546c8[s2_cls0(self->s2_899a)] & 1);
    self->s2_3e0 = (uint8_t)(g_100546c8[s2_cls0(self->s2_899c)] & 1);
    self->s2_8999 = (uint8_t)(g_100546c8[s2_cls200(self->s2_899a)] & 0x10);
    self->s2_899b = (uint8_t)(g_100546c8[s2_cls200(self->s2_899c)] & 0x10);
}

/*
 * Find where the window ends.
 *
 * Stage 2 does not start until it has a sentence, or as much of one as it is
 * prepared to hold, because the pitch of the first word depends on how far
 * off the end is.  This walks the scan pointer forward until it meets
 *
 *   3   a '.', '?', '!' or ':'
 *   5   a ',' or a '^', when the 'P' control has turned those into ends
 *   1   a 'C' control node
 *   4   270 nodes, s2_38c phonemes or sixteen pauses, in which case the
 *       scan pointer is put back to before the last word mark
 *
 * which is the result and what s2_39c is left at; 0 means the list ran out
 * first, and 2 that the window is already being walked.  On the way it counts
 * the words between pauses, into s2_8840, and notes the first of each run in
 * s2_8804, for Stage2_Breaks.
 *
 * Before any of that, control nodes at the head of an empty window are run.
 *
 * The two arrays hold fifteen runs.  The original allows itself a sixteenth,
 * whose first word it writes over s2_8840[0], and then takes that pointer for
 * a count and walks off the end of the list: a sentence of sixteen short
 * items between commas is an access violation in CGRM_IT.DLL.  Here the
 * window ends before the word that would have done it.
 */
/* @0x10016320 */
int32_t TV_THISCALL Stage2_ScanWord(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n;
    uint32_t t;
    uint8_t c;
    int i;

    if (self->s2_39c != 2 && self->s2_39c != 0) {
        self->s2_87f0 = 0;
        self->s2_87e0 = 0;
        self->s2_87e8 = 0;
        self->s2_887c = 0;
        self->s2_87dc = 1;
        self->s2_8800 = 0;
        for (i = 0; i < 15; i++) {
            self->s2_8804[i] = NULL;
            self->s2_8840[i] = 0;
        }
        if (self->s2_39c == 3 || self->s2_39c == 5) {
            self->s2_8888 = -1;
            self->s2_3d0 = 4;
            self->s2_8884 = 1;
            self->s2_87ec = 0;
            self->s2_8880 = 0;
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
            self->s2_3a0 = n->arg == 0;
        self->s2_1d55 = 0;
        self->s2_38c = 0xc8;
        self->s3_1fe0 = 0xc;
        n = Engine_StageNext(self, st->cur);
        st->cur = n;
        st->ctl = n;
        st->scan = n;
    }

    if (st->rate_index < 9)
        self->s2_887c = 1;

    if (self->s2_39c == 2)
        return 2;
    self->s2_39c = 0;
    n = st->scan;
    while (n != NULL && self->s2_39c == 0) {
        int cut = 0;

        c = n->value;
        self->s2_87e8++;
        t = n->flags & 7;
        if (t == 3 && ((g_100546c8[s2_cls0(c)] & 0x80) || c == '[')) {
            self->s2_87f0++;
            if (self->w_212c != 0) {
                ByteList_Add(self->s2_trace, c);
                if (g_100546c8[s2_cls100(c)] & 2) {
                    uint32_t lv = n->flags & 0x18u;

                    if (lv > 8u)
                        ByteList_Add(self->s2_trace, '1');
                    else if (lv == 8u)
                        ByteList_Add(self->s2_trace, '2');
                }
            }
            if ((n->flags & 0x18u) == 0x18u)
                self->s2_87ec++;
        } else {
            self->s2_87e0 += self->s2_87f0;
            self->s2_8880 += self->s2_87ec;
            self->s2_87f0 = 0;
            self->s2_87ec = 0;
            self->s2_87e4 = n;
            if (t == 3) {
                if ((c == '%' || c == '&') && self->s2_8800 >= 15) {
                    cut = 1;            /* see above */
                } else if (c == '%' || c == '&') {
                    self->s2_8840[self->s2_8800]++;
                    if (self->s2_87dc != 0) {
                        self->s2_87dc = 0;
                        self->s2_8804[self->s2_8800] = n;
                    }
                    if (self->w_212c != 0)
                        ByteList_Add(self->s2_trace, c);
                } else if (c == '.' || c == '?' || c == '!' || c == ':') {
                    self->s2_39c = 3;
                    self->s2_394 = self->s2_390;
                    if (self->w_212c != 0)
                        ByteList_Add(self->s2_trace, c);
                    if (self->s2_87dc != 0) {
                        self->s2_87dc = 0;
                        if (self->s2_8800 < 15)
                            self->s2_8804[self->s2_8800] = n;
                    }
                } else if (c == ',' || c == '^') {
                    if (self->s2_3a0 != 0)
                        self->s2_39c = 5;
                }
                if (g_100546c8[s2_cls80(c)] & 0x40) {
                    self->s2_87dc = 1;
                    self->s2_8800++;
                }
            } else if (t == 0) {
                if (c == 'P') {
                    self->s2_3a0 = n->arg == 0;
                } else if (c == 'C') {
                    self->s2_39c = 1;
                } else if (c == 'v') {
                    if (n->arg < 9u)
                        self->s2_887c = 1;
                }
            }
        }

        if (self->s2_39c == 0) {
            if (!cut && self->s2_87e8 < 0x10e && self->s2_87e0 < self->s2_38c &&
                self->s2_8800 <= 0xf) {
                st->scan = Engine_StageNext(self, st->scan);
            } else {
                st->scan = Engine_StagePrev(self, self->s2_87e4);
                self->s2_8880 -= self->s2_87ec;
                self->s2_39c = 4;
                self->s2_87e8 -= self->s2_87f0;
            }
        }
        n = st->scan;
    }
    return self->s2_39c;
}

/*
 * Set a word apart from what is on the other side of a pause put in for it.
 *
 * With `after` clear this looks at the phoneme before the pause: one row 2
 * marks 1 gets a 'p' put after it, unless the speaking rate is 20 rows up or
 * row 1 marks it 8.  Otherwise -- and for that phoneme when row 2 does not
 * mark it -- a vowel, meaning row 2 bit 2 and not U, has flag 0x40 raised.
 */
/* @0x10012e60 */
void TV_THISCALL Stage2_Detach(Engine *self, Node *n, int32_t after)
{
    uint8_t c = n->value;

    if (after == 0 && (g_100546c8[s2_cls100(c)] & 1)) {
        if (self->stage_ctx[2].rate_index < 0x13 &&
            !(g_100546c8[s2_cls80(c)] & 8))
            Engine_NodeAlloc(self, n, 1, 3, 0x70);
        return;
    }
    if ((g_100546c8[s2_cls100(c)] & 2) && c != 'U')
        n->flags |= 0x40u;
}

/*
 * Put pauses into the window where it needs them.
 *
 * First the long runs.  A run of eight words or more without a pause is gone
 * through from its third word to its third from last, and a ',' goes in front
 * of a word of category 20, or after one of category 100, unless flag 0x40 is
 * up; then five words are passed over before the next.  The phonemes either
 * side of the new pause are dealt with by Stage2_Detach.
 *
 * Then, when the window is slow enough for it anywhere, the short ones: a
 * ')' goes in front of a '%' that follows a '&', if the rate there is below
 * nine rows and the pattern for that rate says to -- sixteen chances to a
 * pattern, taken in turn by a counter that is never reset.  The rate is
 * followed through the 'v' and 'r' controls in the window.
 *
 * The original collects a run's words into a global, forty-nine at most,
 * that nothing else reads.
 */
/* @0x10012c30 */
void TV_THISCALL Stage2_Breaks(Engine *self, int32_t unused)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *word[52];             /* from 1 */
    Node *n, *m;
    int32_t i, j, k, lim, rate;
    uint8_t prevc, c;

    (void)unused;
    self->s2_8800 = 0;
    while (self->s2_8800 < 15 && self->s2_8840[self->s2_8800] != 0)
        self->s2_8800++;

    for (i = 0; i < self->s2_8800; i++) {
        if (self->s2_8840[i] < 8)
            continue;
        if (self->s2_8840[i] >= 0x32)
            self->s2_8840[i] = 0x31;
        k = 0;
        n = self->s2_8804[i];
        while (k < self->s2_8840[i] && n != NULL) {
            c = n->value;
            if ((c == '%' || c == '&') && (n->flags & 7) == 3)
                word[++k] = n;
            n = Engine_StageNext(self, n);
        }
        lim = k - 2;
        for (j = 1; j <= lim; j++) {
            if (j < 3)
                continue;
            n = word[j];
            if (n->flags & 0x40u)
                continue;
            if (n->b15 == 0x14) {
                m = n;
            } else if (n->b15 == 0x64) {
                j++;
                m = word[j];
            } else {
                continue;
            }
            m = Engine_NodeAlloc(self, m, 0, 3, 0x2c);
            Stage2_Detach(self, Engine_StagePrev(self, m), 0);
            Stage2_Detach(self, Engine_StageNext(self, word[j]), 1);
            j += 5;
        }
    }

    if (self->s2_887c == 0)
        return;
    rate = st->rate_index;
    prevc = 0;
    n = self->s2_8804[0];
    while (st->scan != n) {
        uint32_t t;

        if (n == NULL)
            break;
        t = n->flags & 7;
        c = n->value;
        if (t == 0 && c == 'v') {
            rate = (int32_t)(n->arg & 0xff);
        } else if (t == 0 && c == 'r') {
            rate = (int32_t)(n->arg & 0xff);
            Engine_Trace(self, g_str_speechrate, rate);
            /* OpenTV: which it is already; the original makes it less than nought
             * and looks in front of the pattern */
            if (!tv_it_ext_fine)
                rate = (rate - 0x2e) >> 3;
        } else if ((c == '%' || c == '&') && t == 3) {
            if (c == '%' && prevc == '&' && rate < 9 &&
                Engine_StagePrev(self, n)->value != ',') {
                int32_t step = g_pause_step & 0xf;

                g_pause_step++;
                if (g_pause_pattern[rate] & g_bit_mask[step])
                    Engine_NodeAlloc(self, n, 0, 3, 0x29);
            }
            prevc = n->value;
        }
        n = Engine_StageNext(self, n);
    }
}

/*
 * Move on by a node.  The result says what Stage2_Run is to do with it:
 *
 *   1   the window is finished with: it has been moved past
 *   2   it is not a phoneme
 *   3   it is
 *   4   the output has no room for more yet
 *
 * s2_87d8 is where in the window this is -- 1 before its first node, 2 in it
 * and 3 at its last.  While the window is being walked s2_39c is 2, and what
 * it was before is kept in s2_87d4 and put back at the end.
 */
/* @0x100161f0 */
int32_t TV_THISCALL Stage2_Advance(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n, *end;

    if (self->s2_39c != 2) {
        self->s2_87d8 = 1;
        self->s2_87d4 = self->s2_39c;
    }
    self->s2_39c = 2;

    if (self->s2_87d8 == 3) {
        n = st->cur;
        end = Engine_StageNext(self, st->scan);
        while (n != end) {
            if ((n->flags & 7) == 4 && n->value == ' ')
                n->flags &= ~0x18u;
            n = Engine_StageNext(self, n);
        }
        st->scan = end;
        st->ctl = end;
        st->cur = end;
        self->s2_39c = self->s2_87d4;
        self->s2_87d8 = 1;
        return 1;
    }

    self->s2_388--;
    if (self->s2_388 < 0 &&
        self->trk_0c - self->s3_1fe0 - self->trk_04 <= 0x20)
        return 4;

    if (self->s2_87d8 == 2)
        st->ctl = Engine_StageNext(self, st->ctl);
    else
        self->s2_87d8 = 2;
    if (st->scan == st->ctl)
        self->s2_87d8 = 3;
    return (st->ctl->flags & 7) == 3 ? 3 : 2;
}

/* One phoneme: latch what the text asked for, work out everything, and write
 * the result back over the node, which becomes type 4 for stage 3. */
/* @0x10016860 */
void TV_THISCALL Stage2_Word(Engine *self)
{
    Node *n;

    Stage2_Adjust(self, 0);
    Stage2_Cache(self);
    Stage2_Phoneme(self);
    if (g_100546c8[s2_cls80(self->s2_3e1)] & 0x40)
        Stage2_Punctuation(self);
    if (self->s2_3d8 != 0) {
        n = self->stage_ctx[2].ctl;
        n->flags = (n->flags & ~3u) | 4u;
        Stage2_Adjust(self, 1);
    }
}

/*
 * Stage 2, as far as it can go.
 *
 * Engine_Step calls this with the other four stages.  Each call finds the
 * window if there is none, puts the pauses into it, and walks it; it stops
 * when there is no more of it or no more room in the output.
 */
/* @0x100160c0 */
uint8_t TV_THISCALL Stage2_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    uint8_t full = 0;
    int32_t going = 1;

    Engine_StageBegin(self, st);
    self->s2_388 = 2;
    if (self->s2_1d55 == 0 && self->s2_1d54 != 0 && st->rate_index < 0x13)
        self->s2_38c = 0x32;

    switch (Stage2_ScanWord(self)) {
    case 1: case 3: case 4: case 5:
        Stage2_Breaks(self, 0);
        /* fall through */
    case 2:
        if (self->s2_1d55 == 0) {
            self->s2_38c = 0xc8;
            self->s2_1d54 = 0;
        }
        do {
            switch (Stage2_Advance(self)) {
            case 1:
                going = 0;
                break;
            case 2:
                Engine_RunControl(self);
                self->s2_1d55 = 0;
                self->s3_1fe0 = 0xc;
                self->s2_38c = 0xc8;
                if (st->rate_index > 0x13)
                    self->s3_1fe0 = 2;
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

/*
 * The pause a punctuation mark is worth.
 *
 * Half a second and a bit for the marks that end a sentence, and if there is
 * nothing before the mark in the window only as much as a comma's, which is
 * half that; a tenth for the others.  That is for the middling rate, and the
 * rest are scaled by g_rate_punct.  It goes in front of the mark as spaces of
 * at most 0x32 each, the first one at the end of a sentence split in two, a
 * third and two thirds, when it is shorter than that.
 *
 * Past row 19, or while s2_1d55 is up, there are two spaces instead, of 5 or
 * of nothing.  A '[' gets no pause at all from row 6.
 */
/* @0x1001cc10 */
void TV_THISCALL Stage2_Punctuation(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n = st->ctl, *m;
    int32_t d, k;
    uint8_t c = self->s2_3e1, split = 0;

    if (c == '[' && st->rate_index >= 6)
        return;

    if (st->rate_index >= 0x14 || self->s2_1d55 != 0) {
        m = Engine_NodeAlloc(self, n, 0, 4, 0x20);
        d = self->s2_1d55 != 0 ? 0 : 5;
        m->arg = (uint32_t)d;
        m->b15 = 0x32;
        m = Engine_NodeAlloc(self, st->ctl, 0, 4, 0x20);
        m->arg = (uint32_t)d;
        m->b15 = 0x32;
        Stage2_Cache(self);
        return;
    }

    if (c == '.' || c == '?' || c == ':' || c == '!') {
        k = Engine_StagePrev(self, n) != NULL ? 0x32 : 0x18;
        split = 1;
    } else if (c == ',' || c == '^') {
        k = 0x18;
    } else {
        k = 0xa;
    }
    d = (int32_t)((uint32_t)(g_rate_punct[st->rate_index] * k) / 100u);
    if (d >= 0xff)
        d = 0xff;

    while (d > 0) {
        if (split != 0 && d < 0x32) {
            split = 0;
            m = Engine_NodeAlloc(self, st->ctl, 0, 4, 0x20);
            m->arg = (uint32_t)(d / 3);
            m->b15 = 0x32;
            m = Engine_NodeAlloc(self, st->ctl, 0, 4, 0x20);
            m->arg = (uint32_t)(d * 2 / 3);
            m->b15 = 0x32;
        } else {
            m = Engine_NodeAlloc(self, st->ctl, 0, 4, 0x20);
            m->arg = (uint32_t)(d < 0x32 ? d : 0x32);
            m->b15 = 0x32;
        }
        d -= 0x32;
        if (self->free_nodes < 3)
            break;
    }
    Stage2_Cache(self);
}

/* Is a category inside one of these ranges?  See g_cat_before. */
/* @0x10015a20 */
uint8_t TV_CDECL Stage2_InRanges(int32_t v, const int32_t *list)
{
    uint8_t yes = 1;

    if (*list == -1) {
        yes = 0;
        list++;
    }
    if (v != 0)
        for (; list[1] != 0; list += 2)
            if (list[0] < v && list[1] > v)
                return yes;
    return (uint8_t)(yes == 0);
}

/* The mark of the next word, or NULL when a ',', a '.' or a '^' comes first. */
/* @0x10015a60 */
Node *TV_THISCALL Stage2_NextMark(Engine *self, Node *n)
{
    n = Engine_StageNext(self, n);
    for (;;) {
        if (n == NULL || n->value == ',' || n->value == '.' ||
            n->value == '^')
            return NULL;
        if (n->value == '&' || n->value == '%')
            return n;
        n = Engine_StageNext(self, n);
    }
}

/*
 * A run of words that lean on one another, and which of them keep a stress.
 *
 * Each word's weight comes from its category; 3 in s2_8970 is keep it and 2
 * is take it away.  A weight above 2 keeps, and two equal weights in a row
 * give the first or the second up by which weight it is.  Then, if the
 * lightest of them was above 2, it gives its stress up unless the one after
 * has; and if the heaviest was not, it keeps it.
 *
 * No input in tests/corpus_it reaches this; tools/fuzz.py's do.  Where a
 * word's category is outside 0x1a to 0x26 the original leaves its lightest and
 * heaviest unset, but its only caller has already looked.
 */
/* @0x10015ad0 */
void TV_THISCALL Stage2_Group(Engine *self, int32_t n, const int32_t *cats)
{
    int32_t *out = self->s2_8970;
    int32_t hi = 0, lo = 0, hi_at = 0, lo_at = 0;
    int32_t x = 0, prev, w, i;

    x = cats[0] - 0x19;
    if (x > 0 && x < 14) {
        hi = g_cat_weight[x];
        lo = hi;
    }
    x = 0;
    for (i = 0; i < n; i++) {
        prev = x;
        x = cats[i] - 0x19;
        if (x <= 0 || x >= 14)
            continue;
        w = g_cat_weight[x];
        out[i] = w > 2 ? 3 : 2;
        if (g_cat_weight[prev] == w && i > 0) {
            if (w == 3) {
                out[i - 1] = 2;
                out[i] = 3;
            } else if (w == 1 || w == 4) {
                out[i] = 2;
                out[i - 1] = 3;
            }
        } else if (w < lo) {
            lo = w;
            lo_at = i;
        } else if (hi < w) {
            hi = w;
            hi_at = i;
        }
    }
    if (lo > 2) {
        if (n - 1 > lo_at && out[lo_at + 1] != 2)
            out[lo_at] = 2;
    } else if (hi <= 2) {
        out[hi_at] = 3;
    }
}

/* A category's group.  The dictionaries have words of categories past the
 * table's end -- "backspace" is one -- for which the original takes whatever
 * follows it, and mostly goes on to follow a pointer that is not one.  Here
 * they are in no group. */
static int32_t s2_group(int32_t cat)
{
    return cat < 53 ? g_cat_group[cat] : 0;
}

/* Does the sentence this category opens ask a question by itself? */
static uint8_t s2_asks(uint8_t cat)
{
    return cat == 0x12 || cat == 0x13 || cat == 0x14 || cat == 0x25 ||
           cat == 0x26;
}

/*
 * One phoneme's stress, pitch and length.
 *
 * At the head of a window the sentence is looked at first: whether one of its
 * first two words is a question word -- only at the start of a sentence --
 * and what it ends with.  At a word's mark the categories of the words to
 * come decide whether the word loses its stress, which group by group is the
 * big switch here; what is decided for the words after it waits in s2_8970.
 * A word that loses it has the stress bits taken off its vowels, and the '&'
 * that follows becomes a '$' so that it is taken with the next.
 *
 * Then the pitch, and then the length, by one pair of rules for vowels and
 * another for the rest.  A consonant that opens a word is doubled if it
 * should be, at the end.
 *
 * The test on row 3 bit 0x40 is made on the last node of the sentence, which
 * is only known at the head of a window.  Anywhere else the original tests
 * whatever its stack holds there, which is a return address, so it reads a
 * byte of its own code -- 0x86, always, and the answer to that is no.
 */
/* @0x100151b0 */
void TV_THISCALL Stage2_Phoneme(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n, *m, *m2, *at;
    Node *last = NULL;
    int32_t cat, group, k, i;
    uint8_t c;
#if !defined(TV_HOOK_BUILD)
    int32_t ms = 0;                     /* OpenTV: rhythm.c */
#endif

    m = self->s2_8960;
    m2 = self->s2_8964;
    self->s2_896c = NULL;
    self->s2_8968 = NULL;
    for (; m != NULL; m = Node_PrevBoundary(self, m)) {
        if ((m->flags & 7) == 4) {
            self->s2_8968 = m;
            break;
        }
    }
    for (; m2 != NULL; m2 = Node_NextWord(self, m2)) {
        if ((m2->flags & 7) == 3 && (g_100546c8[s2_cls0(m2->value)] & 0x80)) {
            self->s2_896c = m2;
            break;
        }
    }

    Stage2_Classify(self);

    at = st->ctl;
    if (st->cur == at && !(g_100546c8[s2_cls200(at->value)] & 8)) {
        if (self->s2_8888 == -1) {
            while (!(g_100546c8[s2_cls0(at->value)] & 8) && st->scan != at)
                at = Engine_StageNext(self, at);
            self->s2_895b = s2_asks(at->b15);
            if (self->s2_895b == 0 && st->scan != at) {
                at = Engine_StageNext(self, at);
                while (!(g_100546c8[s2_cls0(at->value)] & 8) && st->scan != at)
                    at = Engine_StageNext(self, at);
                self->s2_895b = s2_asks(at->b15);
            }
        }
        while (!(g_100546c8[s2_cls200(at->value)] & 8) && st->scan != at)
            at = Engine_StageNext(self, at);
        self->s2_895d = 0;
        self->s2_895c = 0;
        self->s2_895a = 0;
        if (at->value == '!') {
            self->s2_895d = 1;
        } else if (at->value == '?') {
            if (self->s2_895b != 0)
                self->s2_895a = 1;
            else
                self->s2_895c = 1;
        }
        last = at;
    }

    if (Phone_TestMask(last, 0x140, 0)) {
        self->s2_8988 = 0;
        for (i = 0; i < 6 && self->s2_8970[i] != 0; i++)
            self->s2_8970[i] = 0;
    }

    c = self->s2_3e1;
    if (c == '&' || c == '%' || c == '$' || c == '=') {
        if (self->s2_8970[0] != 0)
            for (i = 0; i < 5; i++) {
                self->s2_8970[i] = self->s2_8970[i + 1];
                if (self->s2_8970[i] == 0)
                    break;
            }

        if (self->s2_8970[0] == 0) {
            n = st->ctl;
            cat = n->b15;
            group = s2_group(cat);
            if ((self->s2_895c != 0 || self->s2_895a != 0) &&
                (cat == 0x25 || cat == 0x26 || cat == 0x12 || cat == 0x14))
                goto decided;

            switch (group) {
            case 6: case 0xa: case 0x19:
                m = Stage2_NextMark(self, n);
                if (m != NULL &&
                    !Stage2_InRanges(m->b15, TV_REF(int32_t, g_cat_after[cat])))
                    self->s2_8970[0] = 2;
                break;
            case 0xc: case 0x12: case 0x16: case 0x67:
                if (Stage2_InRanges(self->s2_8988,
                                    TV_REF(int32_t, g_cat_before[cat])))
                    break;
                m = Stage2_NextMark(self, n);
                if (m != NULL &&
                    !Stage2_InRanges(m->b15, TV_REF(int32_t, g_cat_after[cat])))
                    self->s2_8970[0] = 1;
                break;
            case 0x17: case 0x6a:
                if (group == 0x17 &&
                    Stage2_InRanges(self->s2_8988,
                                    TV_REF(int32_t, g_cat_before[cat])))
                    break;
                m = Stage2_NextMark(self, n);
                if (m == NULL ||
                    Stage2_InRanges(m->b15, TV_REF(int32_t, g_cat_after[cat])))
                    break;
                k = m->b15;
                if (s2_group(k) == 0x68) {
                    m2 = Stage2_NextMark(self, m);
                    if (m2 == NULL ||
                        Stage2_InRanges(m2->b15,
                                        TV_REF(int32_t, g_cat_after[k]))) {
                        self->s2_8970[0] = 2;
                        self->s2_8970[1] = 3;
                        self->s2_8988 = k;
                    }
                    goto decided;
                }
                self->s2_8970[0] = 2;
                break;
            case 0x68:
                m = Stage2_NextMark(self, n);
                if (m == NULL ||
                    Stage2_InRanges(m->b15, TV_REF(int32_t, g_cat_after[cat])))
                    break;
                if (s2_group(m->b15) != 0x68) {
                    self->s2_8970[0] = 2;
                    break;
                }
                self->s2_89a4[0] = cat;
                self->s2_89a4[1] = m->b15;
                for (k = 2; k < 6; k++) {
                    int32_t p = self->s2_89a4[k - 1];

                    m = Stage2_NextMark(self, m);
                    if (m == NULL) {
                        Stage2_Group(self, k, self->s2_89a4);
                        break;
                    }
                    self->s2_89a4[k] = m->b15;
                    if (Stage2_InRanges(m->b15,
                                        TV_REF(int32_t, g_cat_after[p]))) {
                        self->s2_8970[k - 1] = 3;
                        if (k == 2)
                            self->s2_8970[0] = 2;
                        else
                            Stage2_Group(self, k - 1, self->s2_89a4);
                        break;
                    }
                    if (s2_group(self->s2_89a4[k]) != 0x68) {
                        Stage2_Group(self, k, self->s2_89a4);
                        break;
                    }
                }
                break;
            case 0x69: case 0x6b:
                m = Stage2_NextMark(self, n);
                if (m != NULL &&
                    !Stage2_InRanges(m->b15, TV_REF(int32_t, g_cat_after[cat])))
                    self->s2_8970[0] = 1;
                break;
            default:
                break;
            }
            self->s2_8988 = cat;
        }
decided:
        if (self->s2_8970[0] == 1 || self->s2_8970[0] == 2) {
            m = Engine_StageNext(self, st->ctl);
            m2 = m;
            while (m != NULL) {
                if ((m->flags & 0x18u) == 0x10u) {
                    m->flags &= ~0x18u;
                    if (self->s2_8970[0] == 2)
                        m->flags &= ~0x20u;
                }
                if (m->value == '&' && m2->value != 'r') {
                    m->value = '$';
                    break;
                }
                m2 = m;
                m = Engine_StageNext(self, m);
            }
        }
    }

    Stage2_Contour(self);
#if !defined(TV_HOOK_BUILD)
    if (tv_it_ext_rhythm)
        ms = it_rhythm_length(self);
#endif

    if (g_100546c8[s2_cls200(self->s2_3e1)] & 0x10) {
        if (Stage2_VowelLength(self)) {
            self->s2_8960 = self->s2_8968;
            self->s2_8964 = self->s2_896c;
            self->s2_899a = self->s2_8960 != NULL ? self->s2_8960->value : 0;
            self->s2_899c = self->s2_8964 != NULL ? self->s2_8964->value : 0;
            self->s2_3de = (uint8_t)(g_100546c8[s2_cls0(self->s2_899a)] & 1);
            self->s2_3e0 = (uint8_t)(g_100546c8[s2_cls0(self->s2_899c)] & 1);
            if (self->s2_898c == 0 && self->s2_8990 == 0)
                Stage2_VowelContext(self);
            if (self->s2_8990 == 0)
                Stage2_SetLength(self);
        }
    } else if (Stage2_ConsLength(self)) {
        self->s2_8960 = self->s2_8968;
        self->s2_8964 = self->s2_896c;
        self->s2_899a = self->s2_8960 != NULL ? self->s2_8960->value : 0;
        self->s2_899c = self->s2_8964 != NULL ? self->s2_8964->value : 0;
        /* s2_3de is left as it was, where the vowels' half sets it */
        self->s2_3e0 = (uint8_t)(g_100546c8[s2_cls0(self->s2_899c)] & 1);
        if (self->s2_898c == 0 && self->s2_8990 == 0)
            Stage2_ConsContext(self);
        if (self->s2_8990 == 0)
            Stage2_SetLength(self);
    }
#if !defined(TV_HOOK_BUILD)
    if (ms != 0)
        st->ctl->arg = it_rhythm_frames(self, ms);
#endif

    if ((g_100546c8[s2_cls0(self->s2_3e1)] & 0x80) && self->s2_8994 == 0 &&
        self->s2_8990 == 0) {
        c = st->ctl->prev->value;
        if (c == '&' || c == '$') {
#if !defined(TV_HOOK_BUILD)
            uint32_t was = st->ctl->arg, vowel = st->ctl->prev->prev->arg;
#endif

            Stage2_Doubling(self);
#if !defined(TV_HOOK_BUILD)
            if (ms != 0) {              /* OpenTV: people make half as much of it */
                st->ctl->arg = (was + st->ctl->arg + 1) / 2;
                st->ctl->prev->prev->arg = vowel;
            }
#endif
        }
    }
}
