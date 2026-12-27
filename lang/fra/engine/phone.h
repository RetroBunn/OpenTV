/*
 * What the files that work out a phoneme's targets share.
 *
 * The phonemes are one character each.  Vowels: @ (schwa) A E I O Q U a e o q u,
 * and the nasal ones b c d i.  Consonants: B D G K P T, C (chou) F J (joue) S V Z
 * r (an R with no voice), L M N R n (parking) ~ (agneau), and W Y h (huit).  Then
 * x, what comes out of a stop when it is let go, and w, what is left of a vowel
 * after a consonant at the end of a word.
 *
 * The tracks: 0 to 8 are levels -- of the voice, 1 of noise, 2 of breath, and
 * 3 to 8 of the noise's bands -- 9 to 12 formants, 13 to 16 the bandwidths and
 * the nasal resonance, 17 the pitch, 18 to 21 what the voice sounds like.
 */
#ifndef TV_FR_PHONE_H
#define TV_FR_PHONE_H

#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F80(v)   g_100506f0[(int32_t)(int8_t)(v) | 0x80]
#define F100(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x100]
#define F180(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x180]
#define F200(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x200]

/* The phoneme, the two before it and the two after. */
#define CUR    (self->stage_ctx[3].ctl->value)
#define PREV   (self->stage_ctx[3].d18->value)
#define PREV2  (self->stage_ctx[3].cur->value)
#define NEXT   (self->stage_ctx[3].d14->value)
#define NEXT2  (self->stage_ctx[3].scan->value)

/* How many frames a place of articulation takes to leave, and to come to. */
/* @0x10055cd0 */
extern const uint8_t g_place_fwd[8];
/* @0x10055cd8 */
extern const uint8_t g_place_hold[8];

/* The most a track can be. */
/* @0x100556e8 */
extern const int32_t g_track_max[22];
#define F2_MAX  ((g_track_max[10] & 0xff) * 8 + 500)

/* Where each phoneme is in the tables of targets. */
/* @0x10055840 */
extern const uint8_t g_phone_index[0x80];
/* @0x10055b08 */
extern const uint8_t g_phone_f2[48];
/* @0x10055b38 */
extern const uint8_t g_phone_f3[48];

static __inline int32_t phone_index(uint8_t v)
{
    /* the original reads what is in front of the table for a byte over 127 */
    int32_t i = v < 0x80 ? g_phone_index[v] : 0;

#if !defined(TV_HOOK_BUILD)
    /* What is not a phoneme is 255, and the tables have 48: the original reads on
     * into what comes after them, stored addresses among it, which are not the
     * same here.  Only a number or a # written as a phoneme gets this far. */
    if (i >= 48)
        i = 0;
#endif
    return i;
}

/* OpenTV: TVTTS_EXT_VOWELS; see vowel.c.  What a phoneme wants of a formant's track, 9 to
 * 12, given what the engine's table says. */
int32_t fr_vowel_formant(int track, uint8_t v, int32_t hz);

static __inline int32_t formant2(uint8_t v)
{
    return fr_vowel_formant(10, v, g_phone_f2[phone_index(v)] * 8 + 500);
}

static __inline int32_t formant3(uint8_t v)
{
    return fr_vowel_formant(11, v, g_phone_f3[phone_index(v)] * 16);
}

static __inline int32_t smaller(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static __inline int32_t larger(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

/* The same for n tracks from one on. */
#define TV_FR_EACH(name, field, op, type) \
static __inline void name(Track *t, int from, int n, type v) \
{ \
    int i; \
    for (i = from; i < from + n; i++) \
        t[i].field op v; \
}
TV_FR_EACH(modes, mode, =, uint8_t)
TV_FR_EACH(shapes, shape, =, uint8_t)
TV_FR_EACH(fwds, fwd, =, uint8_t)
TV_FR_EACH(fwd_more, fwd, +=, uint8_t)
TV_FR_EACH(backs, back, =, uint8_t)
TV_FR_EACH(back_more, back, +=, uint8_t)
TV_FR_EACH(fracs, frac, =, int32_t)

/* Of the noise and its bands, which is to leave out the breath. */
static __inline void shape_but_2(Track *t, uint8_t v)
{
    int i;

    for (i = 1; i <= 8; i++)
        if (i != 2)
            t[i].shape = v;
}

#endif /* TV_FR_PHONE_H */
