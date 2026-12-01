/*
 * OpenTV: TVTTS_EXT_LIMIT, what is too loud for 16 bits.
 *
 * The last thing an engine of 1995 does to a sample is to shift it left by three and keep
 * sixteen bits, so that a sample of more than 4095 comes out with its sign turned over.
 * Speech as it was is within that, all but a sample here and there, but a voice that is
 * taken up in pitch is not, where a harmonic comes to a formant.  So from the sample that
 * is over it the level is down by as much as that one needs, and comes back over a fifth
 * of a second; a sample that is not over it is not touched, and nor is what comes after
 * until one is.
 */
#ifndef TV_LIMIT_H
#define TV_LIMIT_H

#include <stdint.h>

/* What an engine keeps for the two of them: phonemes so far in the sentence, which of
 * them the last stressed vowel is, and how far down the level is, in 32768ths, or nought
 * for not at all. */
enum { TV_EX_POS, TV_EX_PEAK, TV_EX_GAIN, TV_EX_STATE };

#define TV_LIMIT_TOP  4095      /* what there is room for */
#define TV_LIMIT_TO   4000      /* and what it is brought down to */

static int32_t tv_limit(int32_t *gain, int32_t d)
{
    int32_t q = *gain, a = d < 0 ? -d : d;

    if (q == 0) {
        if (a <= TV_LIMIT_TOP)
            return d;
        q = 32768;
    }
    if ((a * q) >> 15 > TV_LIMIT_TOP)
        q = (TV_LIMIT_TO << 15) / a;
    d = d * q / 32768;
    q += (32768 - q + 2047) >> 11;
    *gain = q >= 32768 ? 0 : q;
    return d;
}

#endif
