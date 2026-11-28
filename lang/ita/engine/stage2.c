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
