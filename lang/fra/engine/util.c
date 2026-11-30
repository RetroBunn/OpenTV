/*
 * Leaf utilities: the 96-bit flag sets the stages carry around, the two node
 * walks that find word and phrase boundaries, and one piece of fixed-point
 * arithmetic.
 *
 * All of them are the English engine's, and five match it exactly by shape.  The
 * bit sets are indexed from the far end -- bit 0 lives in bits[2] -- which is why
 * every one of them computes 2 - bit/32.
 */
#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_phone_attr[];

/* @0x10024a10 */
int32_t TV_CDECL Bits_Test(int32_t bit, const uint32_t *bits)
{
    uint32_t mask = 1u << (bit & 31);
    if (bits == NULL)
        return 0;
    return (bits[2 - bit / 32] & mask) != 0;
}

/* @0x10024a50 */
uint32_t TV_CDECL Bits_Set(int32_t bit, uint32_t *bits)
{
    uint32_t mask = 1u << (bit & 31);
    bits[2 - bit / 32] |= mask;
    return mask;
}

/* @0x10024a80 */
uint32_t TV_CDECL Bits_Clear(int32_t bit, uint32_t *bits)
{
    uint32_t mask = 1u << (bit & 31);
    bits[2 - bit / 32] &= ~mask;
    return ~mask;
}

/* The next set bit at or after bit + 1, or 0 when there is none -- so a
 * caller cannot tell "bit 0 is set" from "nothing is set", and the engine
 * relies on bit 0 never being used. */
/* @0x10024ab0 */
int32_t TV_CDECL Bits_Next(int32_t bit, const uint32_t *bits)
{
    int32_t k = bit + 1;
    int32_t w = 2 - k / 32;
    int32_t b = k & 31;
    uint32_t m = 1u << b;
    const uint32_t *p = &bits[w];

    while (w >= 0) {
        if (b < 32) {
            uint32_t v = *p;
            do {
                if (v & m)
                    return (2 - w) * 32 + b;
                m <<= 1;
                b++;
            } while (b < 32);
        }
        m = 1;
        b = 0;
        p--;
        w--;
    }
    return 0;
}

/* Back to the previous phrase boundary (type 3), stopping at a word
 * boundary (type 4) if one comes first. */
/* @0x10011500 */
Node *TV_THISCALL Node_PrevBoundary(Engine *self, Node *n)
{
    uint32_t type;

    if (n == NULL)
        return NULL;
    do {
        n = Engine_StagePrev(self, n);
        if (n == NULL)
            return NULL;
        type = NODE_TYPE(n);
        if (type == 3)
            return n;
    } while (type != 4);
    return n;
}

/* @0x10011530 */
Node *TV_THISCALL Node_NextWord(Engine *self, Node *n)
{
    if (n == NULL)
        return NULL;
    do {
        n = Engine_StageNext(self, n);
        if (n == NULL)
            return NULL;
    } while (NODE_TYPE(n) != 3);
    return n;
}

/* @0x1000b090 */
int32_t TV_STDCALL Synth_MulShr11(int32_t a, int32_t b)
{
    return (b * a) >> 11;
}

/* @0x1000b0a0 */
int32_t TV_STDCALL Synth_MulShr12(int32_t a, int32_t b, int32_t *hi)
{
    int32_t v = b * a;

    *hi = v >> 13;
    return v >> 12;
}

/* @0x1000b0c0 */
int32_t TV_STDCALL Synth_MulQ15(int32_t a, int32_t b)
{
    return (b * a) / 0x7fff;
}

/* The same pair again, for the other caller: here a diaeresis becomes an E
 * after the vowel rather than a mark before it, and 0xdf gives s rather
 * than S. */
/* @0x1004d920 */
extern const uint8_t g_accent_mark2[32];
/* @0x1004d940 */
extern const uint8_t g_accent_base2[32];

/* The four-operation gate over the two synthesiser flags, identical to the
 * English Synth_Gate at 0x10004750: 3 takes the gate if neither flag is set,
 * 4 opens it, 5 reports it, 6 closes it, and anything else fails. */
/* @0x100190f0 */
uint8_t TV_THISCALL Synth_Gate(Engine *self, int32_t op)
{
    if (op == 3) {
        if (self->synth_19ad != 0)
            return 0;
        if (self->synth_19ae != 0)
            return 0;
        self->synth_19ae = 1;
        return 1;
    }
    if (op == 4) {
        self->synth_19ad = 1;
        self->synth_19ae = 0;
        return 1;
    }
    if (op == 5)
        return self->synth_19ad;
    if (op == 6) {
        self->synth_19ad = 0;
        return 1;
    }
    return 0;
}

/*
 * Two more of the 96-bit sets, asking the questions Bits_Test cannot: is
 * every bit of one set present in the other, and do the two sets share any
 * bit at all.  Both walk the three words from the low address up, so unlike
 * the single-bit operations above they do not care which end bit 0 lives at.
 */
/* @0x10024b20 */
int32_t TV_CDECL Bits_AllIn(const uint32_t *need, const uint32_t *have)
{
    int i;

    for (i = 0; i < 3; i++)
        if ((have[i] & need[i]) != need[i])
            return 0;
    return 1;
}

/* @0x10024b50 */
int32_t TV_CDECL Bits_AnyIn(const uint32_t *want, const uint32_t *have)
{
    int i;

    for (i = 0; i < 3; i++)
        if ((have[i] & want[i]) != 0)
            return 1;
    return 0;
}

/* Raw parameter value to the scale the track carries.  Case for case the
 * English Synth_ScaleParam at 0x1002c920, including the two indices that
 * multiply by two by two different routes -- but stdcall here where
 * English is cdecl.  The English function ends in a bare ret; this one ends in
 * ret 8.
 *
 * The out-of-range test is unsigned, so a negative index falls through to
 * the default arm rather than indexing the jump table backwards. */
/* @0x100171d0 */
int32_t TV_STDCALL Synth_ScaleParam(int32_t index, uint8_t raw)
{
    int32_t v = raw;

    switch (index) {
    case 9:
        return v << 2;
    case 10:
        return v * 8 + 500;
    case 11:
    case 12:
        return v << 4;
    case 13:
    case 14:
    case 15:
        return v * 2;
    case 16:
        return v * 4 + 192;
    case 17:
        return v * 2;
    default:
        return v;
    }
}

/*
 * Accent_Split's sibling, for the other table pair.
 *
 * Two differences beyond the tables: the case of the original letter is kept,
 * by adding 0x20 to both results when the byte came from the lower half of
 * the range, and the accepted range stops at 0xfc.  A return of 0x0d is
 * dropped, and anything outside the range comes back as zero with the
 * caller's byte untouched.
 */
/* @0x10023360 */
uint8_t TV_CDECL Accent_Fold(uint8_t *p)
{
    uint8_t c = *p;
    uint8_t mark, base;
    int lower, i;

    if (c == 0x0d) {
        *p = 0;
        return 0;
    }
    if (c < 0x80) {
        *p = 0;
        return c;
    }
    if (c < 0xc0 || c > 0xfc)
        return 0;
    if (c == 0xdf) {
        *p = 's';
        return 's';
    }
    lower = c >= 0xe0;
    i = lower ? c - 0xe0 : c - 0xc0;
    mark = g_accent_mark2[i];
    base = g_accent_base2[i];
    *p = mark;
    if (!lower)
        return base;
    if (base != 0)
        base = (uint8_t)(base + 0x20);
    if (mark != 0)
        *p = (uint8_t)(mark + 0x20);
    return base;
}
