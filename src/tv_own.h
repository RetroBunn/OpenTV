/*
 * What a voice of OpenTV's own can have that no engine does, for the four of 1995.
 *
 * The engine of 1997 has the same in src/engine/voices.c and src/engine/frame.c, and
 * docs/VOICES.md says what each is for and how it was found: friction through filters of
 * its own, a fifth formant that is the voice's, a part of the voice that is noise, limits
 * to its pitch, and a tilt to the output, which the 1997 engine had anyway.  The four
 * older engines build a frame the same way as each other, name for name, so it is here
 * once and each of them includes it.
 *
 * The voices are MindMaker's, from TextAssist, and one set of numbers does for the four,
 * as it does for Frank: lang/<language>/engine/voices.c gives them their names.
 */
#ifndef TV_OWN_H
#define TV_OWN_H

#include "tv_common.h"

/* All of it 0 for a voice that leaves it to the engine. */
typedef struct {
    int32_t fifth, fifth_bw;    /* where the fifth formant is, and how wide; past the top
                                 * of the band is left out */
    int32_t tilt;               /* of the output, as the 1997 engine's `breath` */
    int32_t fric;               /* friction in the filters of the voice it is based on,
                                 * at this many hundredths of that voice's; below 0,
                                 * none at all */
    int32_t noise;              /* hundredths of the voice that are noise */
    int32_t f0_min, f0_max;     /* hertz, when it is set to its own pitch */
} TvOwn;

/* ---- TextAssist's voices ---------------------------------------------------------- */

#define TV_OWN_INHERIT (-0x7fffffff)

/* The seven percentages, the fourth formant's width, and the pulse. */
#define TV_OWN_ROW(pct, width, pulse, open)                                           \
    { pct, pct, pct, pct, pct, pct, pct, width, TV_OWN_INHERIT, TV_OWN_INHERIT,        \
      TV_OWN_INHERIT, TV_OWN_INHERIT, TV_OWN_INHERIT, pulse, open }

/*                     formants  4th  pulse          pitch gain inton   fifth     tilt fric noise F0Min F0Max */
#define TV_TA_KIT      30, 680, 22,  9,              250,  64,  100,   5990,   0, -36,  13,  0,    0,   0
#define TV_TA_HARRY     0, 684, 11,  6,               88, 105,  100,   3000, 700, -27,  60,  8,    0,   0
#define TV_TA_JOHNNY   47, 708, 11, 16,              308,  76,   63,   5990,   0, -60,   6,  0,    0,   0
#define TV_TA_RITA     23, 233, 13, 12,              239, 107,   55,   5990,   0,   7,   9,  0,  202,   0
#define TV_TA_TIMMY    30, 716, 17, 14,              298,  58,   83,   5990,   0, -30,   6,  0,    0, 462
#define TV_TA_WENDY    23, 716, 17, 11,              188, 136,  100,   5990,   0,  43,  25, 24,  100, 300

/* ---- the American voices ----------------------------------------------------------- */

/*
 * TVTTS_EXT_SPEAKERS, for the four: the rows of CGRM_EN.DLL (0x100b5068), with its pitches,
 * speeds and tilts.  The tilt, the output's `breath`, and the columns that say where the
 * fifth formant is and how wide are in the DLLs of 1995 as well, but nothing in those engines
 * reads them, and here they go the way of a voice of our own.
 */
/*                  pitch  wpm row tilt  fifth formant   F1%  B1%  F2%  B2%  F3%  B3%  F4%  and the rest */
#define TV_US_PETER     85, 150, 13,   0, 3970, 200,    0,   0,   0,   0,   0,   0,   0, 300, 3970, 200,   0,   0,   0,  17,   8
#define TV_US_SIDNEY    50, 150, 13,   2, 5970, 200,   20,   9,   7,  10,  -4,  -4,   0, 400, 5970, 200,   1,   2,  15,  17,  10
#define TV_US_EDDIE    125, 150, 13, -80, 4100, 280,   24,  12,  25,  13,  15,  14,   7, 290, 4100, 280,   1,   1,   7,  10,   9
#define TV_US_DOUGLAS   73, 150, 13, -22, 3500, 230,  -18, -19, -25, -25, -22, -22, -18, 280, 3500, 230,   1,   1,   5,  11,  10
#define TV_US_BIFF     129, 150, 13,  11, 3770, 200,  -30, -30, -24, -25, -29, -29, -25, 300, 3770, 200,   1,   1,   5,  16,  10
#define TV_US_AMOS      89, 120,  9, -42, 3800, 200,   -8,  -8,  -8,  -7,  -7,  -8,  -5, 300, 3800, 200,   5,   3,   6,  10,   9
#define TV_US_MELVIN   117, 150, 13,  26, 5970, 200,   24, -14,  12,   0,  10,   0,   0, 437, 5970, 200,   2,   2,   0,   4,   8
#define TV_US_ALEX     203, 150, 13, -85, 3970, 200,   -8,   8,  -9,  10,  -8,  12,   0, 300, 3970, 200,   2,   2,  12,   5,  11
#define TV_US_WANDA    208, 150, 13, -85, 6000, 400,   32,  37,  36,  37,  25,  38,   8, 600, 6000, 400,   1,   1,  15,   4,  15
#define TV_US_JULIA    152, 150, 13, -36, 4900, 500,   19,  19,  27,  14,  21,  18,   8, 586, 4900, 500,   1,   2,  13,   1,  14

/* ---- what they ask of an engine ----------------------------------------------------- */

/* A pitch held between a voice's limits, which go with the pitch it is set to. */
static inline int32_t tv_own_held(const TvOwn *o, int32_t own, int32_t set, int32_t hz)
{
    if (o->f0_max != 0 && hz > set * o->f0_max / own)
        hz = set * o->f0_max / own;
    if (o->f0_min != 0 && hz < set * o->f0_min / own)
        hz = set * o->f0_min / own;
    return hz;
}

/* What is left of the source when its noise is out of it, and the noise, which is for a
 * period, in samples, of the hundred hertz or so that a level is meant for, whatever the
 * pitch. */
static inline int32_t tv_own_source(const TvOwn *o, int32_t level, int32_t rate,
                                    int32_t *breath)
{
    *breath = 0;
    if (o == NULL || o->noise == 0)
        return level;
    *breath = level * (rate / 344) * tv_v_noisy(o->noise) / 250;
    return level * (100 - o->noise) / 100;
}

static inline int16_t tv_own_breath(int16_t aspiration, int32_t breath)
{
    breath += aspiration;
    return (int16_t)(breath > 0x7fff ? 0x7fff : breath);
}

#endif /* TV_OWN_H */

/*
 * The frame builder's part, for lang/<language>/engine/prosody.c, which has the tables and
 * defines TV_OWN_FRAME before it includes this a second time.
 */
#if defined(TV_OWN_FRAME) && !defined(TV_HOOK_BUILD) && !defined(TV_OWN_FRAME_DONE)
#define TV_OWN_FRAME_DONE

#define TV_OWN_AT(i, off) \
    (*(const int32_t *)((const char *)self->syn_tab[i] + ((off) & ~3)))

/* One formant: its width and where it is, as bytes into the tables. */
static int32_t own_pole(const Engine *self, int16_t *coef, int32_t width, int32_t at)
{
    int32_t hi = 0, c = TV_OWN_AT(7, width);

    coef[0] = (int16_t)Synth_MulShr12(TV_OWN_AT(6, width), TV_OWN_AT(8, at), &hi);
    coef[1] = (int16_t)(c << 2);
    return c - hi + 0x2000;
}

/* How far apart two formants are, as an index into a table that ends at 117. */
static int32_t own_gap(int32_t n)
{
    return g_form_b[n <= 2 ? 0 : n > 117 ? 117 : n];
}

static int32_t own_level(int32_t i, int32_t most)
{
    return g_amp[i < 0 ? 0 : i > most ? most : i];
}

/*
 * Prosody_Build has done the frame, out of `par`.  This puts right what the voice has of
 * its own: the fifth formant; the fourth, left out when its tract is so short that the
 * band does not reach it; and the friction, which is done over from `base`, the tracks
 * as they were before the voice's percentages and with those of the voice it is based
 * on, as the engine does it, and left for Synth_Generate.
 */
static void own_frame(Engine *self, const TvOwn *o, const int32_t *par, int32_t shorter,
                      int32_t *base, const int32_t *adj, int32_t flag)
{
    int32_t top = (int16_t)((int16_t)self->sample_rate / 2);
    int32_t s1, s2, s3, f1, f2, f3, d1, d2, d3, n, i, fifth;
    int16_t coef[8];

    self->own_fric = 0;
    self->own_tilt = o != NULL ? o->tilt : 0;
    if (o == NULL)
        return;
    fifth = o->fifth;

    /* A fourth that is higher than it was takes the fifth up before it, as the engine of
     * 1997 has it for all of them. */
    if (shorter && par[12] * 16 + 400 > (fifth != 0 ? fifth : TV_CUSTOM_FIFTH))
        fifth = par[12] * 16 + 400;
    if (fifth > top) {
        self->filt_coef[4] = 0;
        self->filt_coef[5] = 0;
        self->filt_coef[21] = 0x2000;
    } else if (fifth != 0) {
        self->filt_coef[21] = (int16_t)own_pole(self, &self->filt_coef[4],
                                                o->fifth_bw != 0 ? o->fifth_bw : TV_CUSTOM_FIFTH_BW,
                                                fifth / 2);
    }
    if (shorter && par[12] * 16 >= top - top / (self->sample_rate == 8000 ? 8 : 16)) {
        self->filt_coef[6] = 0;
        self->filt_coef[7] = 0;
        self->filt_coef[23] = 0x2000;
    }
    if (o->fric == 0)
        return;

    for (i = 0; i < 3; i++) {
        base[9 + i] += adj[2 * i] * base[9 + i] / 100;
        base[13 + i] += adj[2 * i + 1] * base[13 + i] / 100;
    }
    base[12] += adj[6] * base[12] / 100;
    if (base[12] < base[11] + 0x14)
        base[12] = base[11] + 0x14;
    if (base[12] * 16 >= top)
        base[12] = (top - 0xa) >> 4;
    coef[0] = (int16_t)TV_OWN_AT(3, 0);
    coef[1] = (int16_t)TV_OWN_AT(4, 0);
    if (base[11] * 16 >= top)
        base[11] = (top - 0xa) >> 4;
    s1 = own_pole(self, &coef[2], adj[7], base[12] * 8);
    s2 = own_pole(self, &coef[4], base[15] * 2, flag ? ((base[11] * 10) & ~6) >> 1 : base[11] * 8);
    s3 = own_pole(self, &coef[6], base[14] * 2, flag ? ((base[10] * 10) & ~6) >> 1 : base[10] * 4 + 0xfc);
    for (i = 0; i < 8; i++)
        self->own_filt[i] = coef[i];
    self->own_fric = 1;
    if (base[1] <= 0)
        return;                         /* none, and the levels are 0 already */

    f1 = flag ? (base[9] * 10) >> 5 : base[9] >> 3;
    f2 = flag ? (base[10] * 10) >> 5 : (base[10] >> 2) + 0x10;
    f3 = flag ? (base[11] * 10) >> 5 : base[11] >> 1;
    d1 = g_form_a[f1] * 2;
    d2 = d1 - g_form_a[f2] - 0x2c;
    d3 = d1 + g_form_a[f2] * 2 - 0xeb;
    n = (base[12] >> 1) - f3 - 5;
    f3 = f3 - f2 - 2;
    f2 = f2 - f1;
    n = own_gap(n);
    f3 = own_gap(f3);
    f2 = own_gap(f2);
    i = own_level(f2 * 2 + 0x1e + base[1] + base[3] + d2 + f3, 0x7fffffff);
    self->filt_coef[26] = (int16_t)Synth_MulShr11(i > 0xa0 ? 0xa0 : i, s3);
    self->filt_coef[24] = (int16_t)(-Synth_MulShr11(own_level(f3 * 2 + 0x16 + base[1] + base[4] + d3 + n, 0xa0), s2));
    self->filt_coef[22] = (int16_t)Synth_MulShr11(own_level(n * 2 + base[5] + base[1] + d3 + 0x11, 0xa0), s1);
    self->filt_coef[20] = (int16_t)(-Synth_MulShr11(own_level(base[1] + base[6] + d3 + 0x10, 0x7fffffff), TV_OWN_AT(5, 0)));
    self->filt_coef[18] = (int16_t)Synth_MulShr11(own_level(base[1] + base[7] + d3 + 0xf, 0x7fffffff), 0x6520);
    n = o->fric < 0 ? 0 : o->fric;
    for (i = 18; i <= 28; i += 2)
        self->filt_coef[i] = tv_v_held((self->filt_coef[i] * n + (self->filt_coef[i] < 0 ? -50 : 50)) / 100);
}
#endif
