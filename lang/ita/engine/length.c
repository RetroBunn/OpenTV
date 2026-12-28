/*
 * Stage 2: how long a phoneme lasts.
 *
 * Each phoneme has a length of its own and a least it may be, both out of
 * tables by letter.  Then a list of percentages is made up, one for every
 * rule that applies -- is it the last syllable, is the next word's first
 * consonant a double one, was the text emphasised here -- and multiplied
 * together, and the speaking rate is the last of them.  What is scaled is not
 * the length but the part of it above the least:
 *
 *     least + (own - least) * product / 100
 *
 * so nothing goes below its least however many rules pile up.  The result is
 * in tens of what stage 3 counts frames in.
 *
 * The list is s2_410, of which [0] starts at 100 and becomes the product.
 * Vowels and consonants have a function each to start the list, and another
 * for the rules that depend on the neighbours once those have been looked up
 * again past any pauses: Stage2_Phoneme calls them in that order.  s2_898c
 * says the first has done all there is to do, and s2_8990 that it has settled
 * the length by itself.
 *
 * The questions are all asked through Stage2_Scan, Stage2_At, Stage2_Is and
 * Stage2_Count, and the masks in them are rows and bits of the flag table:
 * 0x410 is row 4 bit 0x10, the vowels; 0x140 row 1 bit 0x40, the pauses; 8 a
 * word mark; 0x110 and 0x120 row 1's consonants; 0x340 row 3 bit 0x40, and
 * the negative ones the same turned round.
 */
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];
/* Each letter's own length and its least, reached through pointer variables. */
/* @0x1005ef00 */
extern const tv_ref g_len_own;
/* @0x1005ef68 */
extern const tv_ref g_len_least;
/* By the class of the word that follows: 100, 70, 160 and 120 from index 1. */
/* @0x100488c4 */
extern const int32_t g_len_phrase[5];
/* Three percentages that go by the voice, ten voices each, of which only the
 * first two are anything but 0. */
/* @0x1005f668 */
extern const int32_t g_len_voice_a[10];
/* @0x1005f690 */
extern const int32_t g_len_voice_b[10];
/* @0x1005f6b8 */
extern const int32_t g_len_voice_c[10];
/* The speaking rate as a percentage. */
/* @0x10048820 */
extern const int32_t g_len_rate[26];
/* The class selector; see adjust.c. */
/* @0x1005efd0 */
extern const tv_ref g_1005efd0p;

static int32_t ln_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t ln_cls80(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x80);
}

static int32_t ln_cls180(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x180);
}

static int32_t ln_cls200(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x200);
}

/*
 * OpenTV: the speaking rate above the table.
 *
 * Engine_SetSpeed turns words per minute into a row with (wpm - 46) >> 3 and
 * the table of rate percentages has twenty-six, so from 254 wpm the original
 * reads what comes after it, which is the pause pattern, and slows down by a
 * factor of hundreds.  With the extension on the row is held to the last there
 * is, and past it the finished length is scaled down instead, the percentage
 * being of the part above the least and so no help: by 400 wpm, row 44, to
 * 40%, as English and Spanish do.  Nothing the table covers changes.
 */
int tv_it_ext_rate = 0;

#define IT_RATE_ROWS 26

static int32_t ln_rate_row(int32_t i)
{
    if (!tv_it_ext_rate)
        return i;
    if (i < 0)
        return 0;
    return i >= IT_RATE_ROWS ? IT_RATE_ROWS - 1 : i;
}

static int32_t ln_rate_scale(int32_t i, int32_t v)
{
    int32_t pct;

    if (!tv_it_ext_rate || i < IT_RATE_ROWS)
        return v;
    if (i > IT_RATE_ROW_MAX)
        i = IT_RATE_ROW_MAX;
    pct = 100 - (i - (IT_RATE_ROWS - 1)) * 60 /
                (IT_RATE_ROW_MAX - (IT_RATE_ROWS - 1));
    v = v * pct / 100;
    return v < 2 ? 2 : v;
}

#define SCAN(d, n, a, b)  Stage2_Scan(self, (d), (n), (a), (b), 0)
#define AT(d, n, a)       Stage2_At(self, (d), (n), (a), 0)
#define IS(d, n, c)       Stage2_Is(self, (d), (n), (c))

/* The product of the list, left in its first entry. */
static void ln_fold(Engine *self, int32_t k)
{
    uint32_t v = 100;

    for (; k >= 0; k--)
        v = (uint32_t)self->s2_410[k] * v / 100u;
    self->s2_410[0] = (int32_t)v;
}

/* The phrase percentage, from the class of the word ahead. */
static int32_t ln_phrase(Engine *self, int32_t v, uint8_t stressed_next)
{
    if (self->s2_899a == 'R')
        v -= 0x14;
    if (Phone_TestMask(self->s2_8964, 0x10, 0) && stressed_next == 0)
        return (int32_t)((uint32_t)(v * 70) / 100u);
    if (self->s2_3c9 == 0 && v > 100)
        return (int32_t)((uint32_t)(v * 3 - 300) / 10u) + 100;
    return v;
}

/* Where both start: the two lengths, and whether a word is being begun. */
static void ln_start(Engine *self, Node *n)
{
    int32_t c = (int32_t)(int8_t)self->s2_3e1;
    uint8_t p;

    self->s2_408 = (int32_t)TV_REF(uint8_t, g_len_own)[c] * 10;
    self->s2_410[0] = 100;
    self->s2_40c = (int32_t)TV_REF(uint8_t, g_len_least)[c] * 10;
    p = n->prev->value;
    if (p == '%' || p == '=')
        self->s2_89a0 = 1;
    if (self->s2_89a0 == 1 && self->s2_3db != 0)
        self->s2_89a0 = 0;
}

/*
 * A vowel.  s2_89a0 is up from the start of a word that can lose its stress
 * until a stressed vowel is met, and changes which rules apply.
 *
 * The unstressed half asks how far the end of the word and of the phrase are;
 * the stressed half asks what follows -- one consonant or two, and the same
 * one twice -- and goes through the cases in an order that matters.
 */
/* @0x10013320 */
uint8_t TV_THISCALL Stage2_VowelLength(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t *pct = self->s2_410;
    int32_t k = 0;
    uint8_t next = 0, c;
    int hit;

    self->s2_898c = 0;
    self->s2_8990 = 0;
    self->s2_8994 = 0;
    if (self->s2_8964 != NULL && (self->s2_8964->flags & 0x20u))
        next = 1;
    ln_start(self, n);

    if (self->s2_3e1 == 'e' && self->s2_3db != 0 &&
        (self->s2_3c8 != 0 || self->s2_3c9 != 0)) {
        c = n->prev->value;
        if ((g_100546c8[ln_cls0(c)] & 8) || (g_100546c8[ln_cls80(c)] & 0x40) ||
            c == '=') {
            n->arg = 8;
            self->s2_8990 = 1;
            return 1;
        }
    }

    if (self->s2_3db == 0) {
        self->s2_40c >>= 1;
        if (SCAN(0, 7, 8, -0x410) &&
            (self->s2_89a0 == 0 || self->s2_89a0 == 1)) {
            pct[++k] = 0x1c;
            if ((self->s2_89a0 == 0 && AT(1, 2, 0x410) &&
                 (n->next->next->flags & 0x20u) && AT(1, 3, 8)) ||
                (AT(1, 3, 0x410) &&
                 (n->next->next->next->flags & 0x20u) && AT(1, 4, 8)))
                pct[++k] = 0x36;
        } else if (self->s2_3c9 != 0) {
            pct[++k] = 0x2c;
        } else if (self->s2_3c8 != 0 && self->s2_89a0 == 0) {
            pct[++k] = 0x22;
        } else {
            hit = 0;
            if (SCAN(0, 8, 0x410, -8)) {
                if (SCAN(1, 8, 0x410, -8) || SCAN(1, 8, 0x410, -0x140)) {
                    hit = 1;
                } else {
                    c = self->s2_899c;
                    if (((g_100546c8[ln_cls80(c)] & 0x20) || c == 'r') &&
                        SCAN(1, 3, 0x110, -0x410) &&
                        (SCAN(1, 4, 8, -0x410) || SCAN(1, 4, 0x140, -0x410)))
                        hit = 1;
                }
            }
            if (!hit && SCAN(0, 8, 8, -0x410) && self->s2_89a0 == 1)
                hit = 1;
            if (hit)
                pct[++k] = 0x14;
        }
        if ((self->s2_3c8 != 0 && self->s2_89a0 == 0) || self->s2_3c9 != 0)
            pct[++k] = ln_phrase(self, g_len_phrase[self->s2_3d0], next);
        ln_fold(self, k);
        return 1;
    }

    if (self->s2_89a0 != 0) {
        if (SCAN(0, 7, 8, -0x410) &&
            (self->s2_3c8 != 0 || self->s2_3c9 != 0)) {
            pct[++k] = self->s2_3c9 != 0 ? 0x45 : 0xd;
            goto emphasis;
        }
        goto doubled;
    }

    if (self->s2_3c8 != 0) {
        pct[++k] = 0xa;
        goto emphasis;
    }
    if (self->s2_3c9 != 0) {
        pct[++k] = 0x50;
        goto emphasis;
    }
    c = self->s2_899c;
    if ((g_100546c8[ln_cls80(c)] & 0x20) || c == 'r') {
        if (SCAN(1, 6, 8, -0x410)) {
            pct[++k] = 0x1e;
            goto emphasis;
        }
        if (SCAN(1, 6, 0x140, -0x410)) {
            pct[++k] = 0x28;
            goto emphasis;
        }
    }
    if (AT(1, 2, 0x410) && SCAN(1, 4, 0x140, -8) && self->s2_899c != 'g' &&
        (g_100546c8[ln_cls80(self->s2_899c)] & 0x20)) {
        pct[++k] = 0x41;
        goto emphasis;
    }
    c = self->s2_899c;
    if ((c == 't' || (c == 'J' && n->next->next->value == 'J') ||
         (c == 'r' && SCAN(1, 5, 0x110, -0x140))) &&
        SCAN(1, 6, 0x140, -8)) {
        pct[++k] = 0x41;
        goto emphasis;
    }
    if (self->s2_899c == 'r' && AT(1, 7, 0x140) && IS(1, 3, 0x40)) {
        pct[++k] = 0x32;
        goto emphasis;
    }
    if (SCAN(1, 6, 0x410, -8) && SCAN(1, 7, 0x140, -8)) {
        c = self->s2_899c;
        if (c == 'r') {
            if (AT(1, 4, 0x140) || (IS(1, 3, 'r') && IS(1, 5, 'r'))) {
                pct[++k] = 0x41;
                goto emphasis;
            }
        } else if (n->next->next->value == c && AT(1, 4, 0x140) &&
                   !SCAN(1, 3, 8, -0x140)) {
            pct[++k] = c == 'P' || c == 'K' || c == 'T' || c == 'D'
                           ? 0x19 : 0x41;
            goto emphasis;
        }
    }

    hit = 0;
    if (SCAN(1, 3, 0x410, -8) &&
        (SCAN(1, 4, 8, -0x140) || SCAN(1, 4, 0x140, -8))) {
        hit = 1;
    } else if (SCAN(1, 6, 0x410, -8)) {
        c = self->s2_899c;
        if ((c == 'r' || c == 't' || c == 'q' || c == 'J' ||
             n->next->next->value == 't' || IS(1, 2, 'q') || IS(1, 2, 'J') ||
             (IS(1, 2, 'G') && IS(1, 3, 'L')) ||
             SCAN(1, 5, 0x110, -8) || SCAN(1, 5, 0x110, -0x140)) &&
            (SCAN(1, 8, 8, -0x140) || SCAN(1, 8, 0x140, -8)))
            hit = 1;
    }
    if (hit) {
        if (self->s2_899c == 'Y')
            pct[++k] = 0x3c;
        else if (SCAN(1, 7, 8, -0x140))
            pct[++k] = 0x1e;
        else if (SCAN(1, 7, 0x140, -8) && self->s2_899c != 'r')
            pct[++k] = 0x28;
    }

    if ((Stage2_Count(self, 1, 0x410, 8, 0x140, 2) ||
         Stage2_Count(self, 1, 0x410, 0x140, 8, 2)) &&
        !SCAN(1, 0xb, 0x420, -8) && !SCAN(1, 0xb, 0x420, -0x140)) {
        pct[++k] = 0x28;
        if (!SCAN(1, 0xd, 0x140, -8) &&
            Stage2_Count(self, 1, 0x410, 8, 0x140, 2))
            pct[++k] = 0x22;
    }

doubled:
    if (self->s2_899c != 't' && !SCAN(1, 0xd, 0x140, -8) &&
        !(self->s2_899c == 'T' && IS(1, 2, 'T'))) {
        c = self->s2_899c;
        hit = 0;
        if ((g_100546c8[ln_cls80(c)] & 0x20) && n->next->next->value == c &&
            !AT(1, 4, 0x140) && !AT(1, 5, 0x140))
            hit = 1;
        else if (c == 'r' && n->next->next->next->value == 0x40 &&
                 AT(1, 4, 0x120) && !AT(1, 6, 0x140))
            hit = 1;
        if (hit)
            pct[++k] = c == 'r' ? 0x14 : 0x46;
    }
    c = self->s2_899c;
    if ((g_100546c8[ln_cls80(c)] & 0x20) && AT(1, 2, 0x120) &&
        !SCAN(1, 0xd, 0x140, -8) && c != 't' && c != 'q' && c != 'J')
        pct[++k] = 0xa;

emphasis:
    if (self->s2_8884 == 1) {
        pct[++k] = it_v_len_c(self->stage_ctx[2].voice);
        self->s2_8884 = 0;
    } else if ((n->flags & 0x18u) == 0x18u) {
        pct[++k] = it_v_len_c(self->stage_ctx[2].voice);
    }
    if ((n->flags & 0x18u) == 0x18u)
        pct[++k] = 0x82;
    if (self->s2_3c8 != 0 || self->s2_3c9 != 0)
        pct[++k] = ln_phrase(self, g_len_phrase[self->s2_3d0], next);
    ln_fold(self, k);
    return 1;
}

/*
 * Anything else.  Returns whether it has a length to be worked out at all: a
 * node that is not a phoneme has none, and a space keeps the one it came
 * with, cut into pieces of 0xff when there are nodes to spare.
 *
 * Some phonemes are settled here by name.  After that it divides on whether
 * the consonant is the first of a cluster.
 */
/* @0x10013f30 */
uint8_t TV_THISCALL Stage2_ConsLength(Engine *self)
{
    /* g_len_phrase again, which the original builds on its stack */
    static const int32_t PHRASE[4] = { 100, 70, 160, 120 };
    Node *n = self->stage_ctx[2].ctl;
    int32_t *pct = self->s2_410;
    int32_t voice = self->stage_ctx[2].voice;
    int32_t k = 0, v;
    uint8_t next = 0, c, d, p, big;
    Node *m;

    self->s2_898c = 0;
    self->s2_8990 = 0;
    self->s2_8994 = 0;
    if (self->s2_3d8 == 0) {
        n->arg = 0;
        return 0;
    }
    c = self->s2_3e1;
    if (c == ' ') {
        v = (int32_t)n->arg;
        if (v < 1)
            v = 1;
        if (self->s2_380 != 0)
            v = self->s2_380;
        while (v > 0xff && self->free_nodes > 3) {
            v -= 0xff;
            m = Engine_NodeAlloc(self, n, 0, 4, 0x20);
            m->arg = 0xff;
            m->b15 = 0x32;
        }
        if (v >= 0xff)
            v = 0xff;
        n->arg = (uint32_t)v;
        n->b15 = 0x32;
        return 0;
    }

    if (self->s2_8964 != NULL && (self->s2_8964->flags & 0x20u))
        next = 1;
    ln_start(self, n);

    if (c == 'z' && self->s2_899a == 'J') {
        pct[0] = 1;
        self->s2_898c = 1;
        return 1;
    }
    v = 0;
    if (c == 'r' || c == 'R')
        v = 2;
    else if (c == 's' && self->s2_899a != 't')
        v = 0xc;
    else if (c == 't' && self->s2_899c == 's' && self->s2_899a == 't')
        v = 5;
    else if (c == 'g')
        v = (g_100546c8[ln_cls200(self->s2_899a)] & 0x10) &&
            (g_100546c8[ln_cls200(self->s2_899c)] & 0x10) ? 0xa : 0xb;
    else if (c == 0x40)
        v = 2;
    else if (c == 'q' && self->s2_899c == 'Z')
        v = 6;
    else if (c == 't' && self->s2_899c == 'S')
        v = 6;
    if (v != 0) {
        n->arg = (uint32_t)v;
        self->s2_8990 = 1;
        return 1;
    }

    p = n->prev->value;
    if (c == 'j' && (p == '%' || p == '='))
        pct[++k] = 0x32;
    if (self->s2_1d55 == 0 && SCAN(1, 6, 0x140, -0x410)) {
        if (g_100546c8[ln_cls0(c)] & 0x20)
            v = 0x96;
        else if (c == 'S' || self->s2_3d7 != 0)
            v = 0x100;
        else
            v = 0xa0;
        pct[++k] = v;
    }

    c = self->s2_3e1;
    d = self->s2_899c;
    if ((g_100546c8[ln_cls80(c)] & 0x20) && d != c &&
        ((g_100546c8[ln_cls80(d)] & 0x20) ||
         ((SCAN(1, 2, 8, -0x410) || SCAN(1, 2, 0x340, -0x410)) &&
          SCAN(1, 3, 0x120, -0x410)))) {
        /* the first of a cluster */
        if (self->s2_3db == 0)
            self->s2_40c >>= 1;
        if (self->s2_3da != 0 || self->s2_3d7 != 0 || self->s2_3d5 != 0)
            pct[++k] = it_v_len_a(voice);
        if (self->s2_3d6 != 0)
            pct[++k] = it_v_len_b(voice);
        big = g_100546c8[ln_cls0(c)] & 0x40;
        p = n->prev->value;
        if (big == 0 && !(g_100546c8[ln_cls0(p)] & 8) && c != 'K') {
            pct[++k] = c == 'N' ? 0x78 : c == 'L' ? 0x50 : 0x3f;
            if ((g_100546c8[ln_cls0(c)] & 0x10) &&
                (g_100546c8[ln_cls0(self->s2_899c)] & 0x20))
                pct[++k] = c == 'N' ? 0xbe : 0xdc;
        } else if (!(g_100546c8[ln_cls0(p)] & 8) &&
                   !(g_100546c8[ln_cls180(p)] & 0x40)) {
            if (c == 'S' && self->s2_899c == 'K')
                pct[++k] = SCAN(1, 4, 0x140, -8) ? 0x8f : 0x64;
            else
                pct[++k] = SCAN(1, 4, 0x140, -8) ? 0x55 : 0x3b;
        } else {
            pct[++k] = big == 0 ? 0x34 : c == 'F' ? 0x46 : 0x50;
        }
        self->s2_898c = 1;
        ln_fold(self, k);
        return 1;
    }

    if ((SCAN(0, 7, 0x410, -0x340) || SCAN(0, 7, 0x410, -8)) &&
        self->s2_3e1 != 'K')
        pct[++k] = 0x55;
    if (self->s2_3db == 0) {
        self->s2_40c >>= 1;
        if (self->s2_3d6 == 0 &&
            !(self->s2_3e1 == 'K' && SCAN(1, 2, 0x140, -8) &&
              !(n->next->flags & 0x20u) && !(n->prev->flags & 0x20u))) {
            v = 0x4b;
            if (self->s2_3d7 != 0 && self->s2_8999 != 0 &&
                self->s2_899b != 0 && next == 0)
                v = 0x32;
            pct[++k] = v;
        }
    }
    if (self->s2_3da != 0 || self->s2_3d7 != 0 || self->s2_3d5 != 0)
        pct[++k] = it_v_len_a(voice);
    if (self->s2_3d6 != 0)
        pct[++k] = it_v_len_b(voice);
    if ((self->s2_3c8 != 0 || self->s2_3c9 != 0) && self->s2_3d9 != 0 &&
        Phone_TestMask(self->s2_8960, 0x410, 0) && !(n->flags & 0x20u))
        pct[++k] = ln_phrase(self, PHRASE[self->s2_3d0 - 1], next);
    ln_fold(self, k);
    return 1;
}

/* A length no rule can shorten: what it is, rounded up, and not over 0x37. */
static int ln_fixed(Engine *self, Node *n)
{
    int32_t v;

    self->s2_8994 = 0;
    if (self->s2_40c < self->s2_408)
        return 0;
    v = (self->s2_408 + 9) / 10;
    if (v > 0x37)
        v = 0x37;
    n->arg = (uint32_t)ln_rate_scale(self->stage_ctx[2].rate_index, v);
    return 1;
}

/*
 * The vowel's neighbours, with any pause between taken out of the way.
 */
/* @0x100146c0 */
void TV_THISCALL Stage2_VowelContext(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t *pct = self->s2_410;
    int32_t k = 0;
    uint8_t c;

    if (ln_fixed(self, n))
        return;

    if (self->s2_3db == 0) {
        if (self->s2_8999 != 0 ||
            ((AT(0, 1, 8) || AT(0, 1, 0x340)) && AT(0, 2, 0x410) &&
             !(n->prev->prev->flags & 0x20u))) {
            pct[++k] = 0x46;
        } else if (self->s2_899b != 0) {
            pct[++k] = self->s2_3e1 == 'I' && (n->next->flags & 0x20u) &&
                       self->s2_899a == 'K' ? 0x3c : 0x78;
        } else if (self->s2_3c8 != 0 && SCAN(1, 3, 0x410, -0x120)) {
            pct[++k] = 0x28;
        }
        if ((g_100546c8[ln_cls80(self->s2_899c)] & 0x20) &&
            (g_100546c8[ln_cls80(n->next->next->value)] & 0x20) &&
            SCAN(1, 3, 0x110, -0x410) && SCAN(1, 4, 0x120, -0x410))
            pct[++k] = n->next->next->value == self->s2_899c ? 0x1e : 0x35;
        ln_fold(self, k);
        return;
    }

    c = self->s2_899c;
    if (n->next->next->value == c && c != 't' &&
        ((AT(1, 6, 0x140) && !SCAN(1, 5, 8, -0x140)) ||
         (AT(1, 5, 0x140) && !SCAN(1, 4, 8, -0x140)) ||
         (AT(1, 8, 0x140) && !SCAN(1, 7, 8, -0x140)) ||
         (AT(1, 9, 0x140) && !SCAN(1, 8, 8, -0x140))))
        pct[++k] = 0x41;
    if (self->s2_899a == 's' && SCAN(1, 2, 0x410, -8) && SCAN(1, 3, 0x140, -8))
        pct[++k] = 0x82;
    if (SCAN(1, 8, 0x140, -8) && self->s2_899c != 'S') {
        Node *m = n->next->next;

        if (m != NULL) {
            m = m->next;
            if (m != NULL && m->value == 0x40 && IS(1, 2, 'T'))
                pct[++k] = 0x3c;
        }
    }
    if (self->s2_899c == 'S' && n->next->next->value == 'T' &&
        SCAN(1, 5, 0x110, -0x410))
        pct[++k] = 0x96;
    ln_fold(self, k);
}

/*
 * The consonant's.  Everything here is one percentage, set and then perhaps
 * set again by a later rule, and a second one for three pairs of letters at
 * the end of a phrase.
 */
/* @0x10014aa0 */
void TV_THISCALL Stage2_ConsContext(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t *pct = self->s2_410;
    int32_t v = 100, k;
    uint8_t c, a, d;
    int done = 0;

    if (ln_fixed(self, n))
        return;

    c = self->s2_3e1;
    a = self->s2_899a;
    d = self->s2_899c;
    if (!(g_100546c8[ln_cls180(c)] & 2)) {
        if (d == c || a == c) {
            switch (c) {
            case 'K':
                if (n->next->value == 'Y' || n->next->value == 'I' ||
                    SCAN(1, 2, 0x140, -8))
                    v = 0x78;
                break;
            case 'G':
                v = 0xdc;
                break;
            case 'T':
                if (SCAN(1, 3, 0x140, -8))
                    v = 0xdc;
                else
                    v = d == c ? 0xaa : 0xc8;
                break;
            case 'S':
                v = SCAN(1, 3, 0x140, -8) ? 0x50 : 0x3c;
                break;
            case 'B':
                v = 0x32;
                break;
            case 'V':
                v = 0x48;
                break;
            case 'P':
                v = SCAN(1, 3, 0x140, -8) ? 0x82 : 0x78;
                break;
            case 'L':
                if (SCAN(1, 3, 0x140, -8))
                    v = 0x8c;
                break;
            case 'N':
                if (SCAN(1, 3, 0x140, -8))
                    v = 0xb4;
                break;
            default:
                break;
            }
        }
        if (!SCAN(1, 3, 0x140, -8) &&
            Phone_TestMask(self->s2_8960, 0x108, -1) &&
            Phone_TestMask(self->s2_8960, 0x302, -1) &&
            a != c && d != c && c != 'K') {
            v = 0x5a;
            if (a == 'S' && self->s2_3da != 0)
                v = 0x32;
            if ((g_100546c8[ln_cls180(c)] & 1) && c != 'L')
                v = 0x3c;
            if (self->s2_3db == 0 && v > 0 && c != 'T') {
                v -= 0x14;
                if (self->s2_3da != 0 &&
                    Phone_TestMask(self->s2_8960, 0x201, 0)) {
                    const uint8_t *sel = TV_REF(uint8_t, g_1005efd0p);

                    if (sel[(int32_t)(int8_t)self->s2_8960->value] ==
                        sel[(int32_t)(int8_t)n->value])
                        v = 0x28;
                }
                done = 1;
            }
        }
    }

    if (!done && self->s2_3d9 == 0 && self->s2_3d5 == 0 &&
        self->s2_8964 != NULL && self->s2_899b == 0 && a != 'S' &&
        Phone_TestMask(self->s2_8964, 0x302, -1) && !SCAN(1, 3, 0x140, -8)) {
        if (d != c && a != c)
            v = 0x46;
        if (self->s2_3d6 != 0 && !((c == 'V' || c == 'S') && d == c) &&
            (Phone_TestMask(self->s2_8964, 0x201, 0) ||
             (Phone_TestMask(self->s2_8964, 0x40, 0) &&
              Phone_TestMask(self->s2_8960, 0x108, -1))))
            v = 0x1e;
    }

    pct[1] = v;
    k = 1;
    if (c == 'V' && (g_100546c8[ln_cls80(a)] & 0x20) && a != 'V' &&
        SCAN(1, 3, 0x140, -8))
        pct[++k] = 0xa0;
    else if (c == 'G' && a == 'L' && SCAN(1, 3, 0x140, -8))
        pct[++k] = 0xd9;
    else if (c == 'T' && a == 'L' && SCAN(1, 3, 0x140, -8))
        pct[++k] = 0xf4;
    ln_fold(self, k);
}

/*
 * Put it together, the speaking rate with it, and write it to the node.
 */
/* @0x10014f60 */
void TV_THISCALL Stage2_SetLength(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t v;

    self->s2_410[0] = (int32_t)((uint32_t)(
        g_len_rate[ln_rate_row(self->stage_ctx[2].rate_index)] *
        self->s2_410[0]) / 100u);
    v = self->s2_40c +
        (int32_t)((uint32_t)((self->s2_408 - self->s2_40c) *
                             self->s2_410[0]) / 100u);

    if (self->s2_3d6 != 0 && Phone_TestMask(self->s2_8960, 0x108, 0)) {
        Node *m = Node_NextWord(self, n);

        if (g_100546c8[ln_cls80(m->value)] & 0x40)
            v += 0x28;
    }
    if (self->s2_3d9 != 0 && self->s2_8998 == 0 && self->s2_899a == 'Z')
        v += 0xf;
    if (self->s2_3db != 0 && self->s2_899a == 'S' &&
        (g_100546c8[ln_cls0(self->s2_3e1)] & 0x20) &&
        (self->s2_899c == 'L' || self->s2_899c == 'R'))
        v = (int32_t)((uint32_t)(v * 50) / 100u);

    v = (v + 9) / 10;
    if (v > 0x37)
        v = 0x37;
    n->arg = (uint32_t)ln_rate_scale(self->stage_ctx[2].rate_index, v);
}

#if !defined(TV_HOOK_BUILD)
/* OpenTV, TVTTS_EXT_RHYTHM: milliseconds to frames at the voice's rate.  Row 13 is 150 words a
 * minute, the rate of most of the voices, and the lengths are for that.  The rate is a
 * percentage of what is above a least length, and the engine's lengths change with it as if
 * that were a little more than half of each. */
uint32_t it_rhythm_frames(const Engine *self, int32_t ms)
{
    int32_t row = self->stage_ctx[2].rate_index;

    ms = (ms * 53 + ms * 47 * g_len_rate[ln_rate_row(row)] / g_len_rate[13]) / 100;
    ms = ms < 25 ? 2 : (ms + 5) / 10;
    ms = ln_rate_scale(row, ms);
    return ms < 2 ? 2u : (uint32_t)ms;
}
#endif

/* So much percent more. */
static void ln_more(Node *n, uint32_t pct)
{
    n->arg = n->arg * pct / 100u + n->arg;
}

/*
 * The consonant a word opens with, when the word before asks for it double:
 * raddoppiamento sintattico, "a casa" said "accasa".
 *
 * After a stressed final vowel it always is, by 20 to 85 percent as the
 * letter goes.  Otherwise it is after a word of one syllable, which is what
 * the second half works out from the letters behind: a vowel, and behind that
 * one consonant and then the mark of the word -- and there are lists of the
 * ones that do not do it.
 */
/* @0x10012ed0 */
void TV_THISCALL Stage2_Doubling(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    Node *pp = n->prev->prev;
    uint8_t c, d;

    if ((g_100546c8[ln_cls200(pp->value)] & 0x10) && (pp->flags & 0x20u)) {
        /* the original goes on from 'L' to ask whether it is an 'S' before a
         * 'T' or a 'K', which an 'L' never is */
        c = self->s2_3e1;
        if ((g_100546c8[ln_cls0(c)] & 0x60) || c == 'L' || c == 'r' ||
            c == 'J' || (g_100546c8[ln_cls200(c)] & 0x80)) {
            switch (c) {
            case 'B':
                ln_more(n, 20);
                pp->arg -= 3;
                break;
            case 'T':
                ln_more(n, 80);
                break;
            case 'V':
                ln_more(n, 85);
                break;
            case 'G': case 'K': case 'S':
                ln_more(n, 30);
                break;
            default:
                ln_more(n, 60);
                break;
            }
            Stage2_Cache(self);
            return;
        }
    }

    c = self->s2_3e1;
    d = self->s2_899c;
    if ((g_100546c8[ln_cls80(c)] & 0x20) && AT(0, 2, 0x410) &&
        !(c == 'S' && d == 'T') && !(c == 'T' && d == 0x40) &&
        !(c == 't' && d == 's')) {
        if (AT(0, 3, 8) && !IS(0, 2, 'I')) {
            if (c == 'T')
                ln_more(n, 80);
            else if (c == 'G' || c == 'K' || c == 'S')
                ln_more(n, 30);
            else
                ln_more(n, 70);
        }
        if (AT(0, 3, 0x120) && (AT(0, 4, 8) || IS(0, 4, '$'))) {
            if (!((IS(0, 2, 'E') || IS(0, 2, 'I')) &&
                  (IS(0, 3, 'M') || IS(0, 3, 'N') || IS(0, 3, 'L') ||
                   IS(0, 3, 'S') || IS(0, 3, 'D') || IS(0, 3, 'T') ||
                   IS(0, 3, 'V'))) &&
                !((IS(0, 2, 'A') || IS(0, 2, 'O')) && IS(0, 3, 'L')))
                ln_more(n, 70);
            if (IS(0, 2, 'E') && IS(0, 3, 'S') &&
                !((c == 'L' || c == 'N') && AT(1, 2, 8)))
                ln_more(n, 70);
        }
    }
    Stage2_Cache(self);
}
