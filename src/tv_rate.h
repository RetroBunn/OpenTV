/*
 * OpenTV: TVTTS_EXT_FINE, a rate that moves by one word a minute.
 *
 * Every engine turns words per minute into a row with (wpm - 46) >> 3, so a rate
 * moves in steps of eight and nothing in between is heard; some rows are the same
 * as the one before, and some are up to a quarter faster.  Past the last
 * row lengths were cut instead, and a length is a whole number of frames, two or
 * three by then, so most steps did nothing there either.
 *
 * A frame is a hundredth of a second because o_rate_div100 says so, and the number
 * of samples in it is asked for in one place.  Ask for fewer and everything goes by
 * that much faster, with the pitch and the formants, which are in samples and in
 * hertz, left where they were.  So here is how long a frame should be.
 *
 * Each row's first word a minute is the original's, bit for bit, and so is every
 * voice's own rate, which is not always the first of its row; those are the anchors.
 * Between two, the time taken goes evenly from the one's to the other's.  Past the
 * last the speed climbs by as much for each word a minute, up to 5.6 times that of
 * 150 at 600, and below the first the time goes up, to twice as long at 10.
 */
#ifndef TV_RATE_H
#define TV_RATE_H

#include <stdint.h>

#define TV_RATE_LAST      44            /* the last row anything is cut at */
#define TV_RATE_TABLE     25            /* the last row of the engines' tables */
#define TV_RATE_BASE      46            /* where row 0 starts */
#define TV_RATE_LOWEST    10            /* twice as long as row 0 */
#define TV_RATE_HIGHEST   600
#define TV_RATE_TOP       1786          /* the time taken there: 10000 / 5.6 */
#define TV_RATE_ONE       4096          /* a frame as long as the original's */
#define TV_RATE_LEAST     60            /* what the cut lengths come down to, in 100 */

/* An escape's node has the row and, in a byte, how far past the row's first word a
 * minute the rate is, which below row 0 is less than nought; and nought is for none. */
#define TV_RATE_EXTRA     40
#define TV_RATE_WPM_OF(row, b)  (TV_RATE_BASE + 8 * (row) + (int32_t)(b) - TV_RATE_EXTRA)

typedef struct TvRateCurve {
    /* How long a row takes to say something, in ten-thousandths of what row 13
     * does; measured over half a dozen sentences with every frame of full length. */
    uint16_t dur[TV_RATE_LAST + 1];
    uint8_t  shift14;                   /* 160 wpm is a voice's own, and is row 14 */
} TvRateCurve;

/* What an engine keeps: the row the rate below belongs to, and one, or nought for a
 * row taken as it is; the rate; what is left over of a sample; and how many more
 * samples there have been than frames of full length would have had. */
enum { TV_RATE_ROW, TV_RATE_WPM, TV_RATE_ACC, TV_RATE_DRIFT, TV_RATE_STATE };

/* A rate that can be given to an engine: without the extension that holds it inside
 * the table, anything lower reads wildly out of it, and the original crashes too. */
static __inline int32_t tv_rate_floor(int32_t wpm, int ext)
{
    int32_t lowest = ext ? TV_RATE_LOWEST : TV_RATE_BASE;

    return wpm < lowest ? lowest : wpm;
}

static __inline int32_t tv_rate_row(int32_t wpm)
{
    int32_t row = wpm < TV_RATE_BASE ? 0 : (wpm - TV_RATE_BASE) >> 3;

    return row > TV_RATE_LAST ? TV_RATE_LAST : row;
}

/* The rate at which a row is the original's. */
static __inline int32_t tv_rate_anchor(const TvRateCurve *c, int32_t k)
{
    return TV_RATE_BASE + 8 * k + (k == 9 ? 2 : 0) + (k == 14 ? c->shift14 : 0);
}

/* How long this rate is to take, as `dur` counts it. */
static __inline int32_t tv_rate_time(const TvRateCurve *c, int32_t wpm)
{
    int32_t last = tv_rate_anchor(c, TV_RATE_TABLE), k, a, b;

    if (wpm < TV_RATE_LOWEST)
        wpm = TV_RATE_LOWEST;
    if (wpm > TV_RATE_HIGHEST)
        wpm = TV_RATE_HIGHEST;
    if (wpm <= TV_RATE_BASE)
        return (int32_t)c->dur[0] * (2 * TV_RATE_BASE - TV_RATE_LOWEST - wpm) /
               (TV_RATE_BASE - TV_RATE_LOWEST);
    if (wpm >= last) {
        uint32_t t = c->dur[TV_RATE_TABLE];
        uint32_t span = (uint32_t)(TV_RATE_HIGHEST - last) / 2u;

        return (int32_t)(t * (TV_RATE_TOP * span) /
                         (TV_RATE_TOP * span +
                          (uint32_t)(wpm - last) * (t - TV_RATE_TOP) / 2u));
    }
    k = (wpm - TV_RATE_BASE) >> 3;
    if (wpm < tv_rate_anchor(c, k))
        k--;
    a = tv_rate_anchor(c, k);
    b = tv_rate_anchor(c, k + 1);
    return c->dur[k] + ((int32_t)c->dur[k + 1] - c->dur[k]) * (wpm - a) / (b - a);
}

/* How long a frame is to be, then, at this row. */
static __inline int32_t tv_rate_frame(const TvRateCurve *c, int32_t row, int32_t wpm)
{
    int32_t q;

    if (wpm == tv_rate_anchor(c, row) && row <= TV_RATE_TABLE)
        return TV_RATE_ONE;
    q = tv_rate_time(c, wpm) * TV_RATE_ONE / c->dur[row];
    if (q < TV_RATE_ONE / 5)
        q = TV_RATE_ONE / 5;
    return q > TV_RATE_ONE * 3 ? TV_RATE_ONE * 3 : q;
}

static __inline void tv_rate_set(int32_t *st, int32_t row, int32_t wpm)
{
    st[TV_RATE_ROW] = row + 1;
    st[TV_RATE_WPM] = wpm;
}

/* How much of a frame the rate makes of one: the state's, if it is of this row. */
static __inline int32_t tv_rate_now(const TvRateCurve *c, const int32_t *st, int32_t row)
{
    if (st[TV_RATE_ROW] != row + 1 || row < 0 || row > TV_RATE_LAST)
        return TV_RATE_ONE;
    return tv_rate_frame(c, row, st[TV_RATE_WPM]);
}

/* How many samples the next frame has. */
static __inline int16_t tv_rate_samples(const TvRateCurve *c, int32_t *st, int32_t row,
                                        int32_t full)
{
    int32_t acc = st[TV_RATE_ACC] + full * tv_rate_now(c, st, row);
    int32_t n = acc >> 12;

    st[TV_RATE_ACC] = acc & (TV_RATE_ONE - 1);
    st[TV_RATE_DRIFT] += n - full;
    return (int16_t)n;
}

/* A length past the table, with `rows` in it: cut evenly to `least` in a hundred at
 * the last row, to the nearest frame, and no shorter than two. */
static __inline int32_t tv_rate_cut(int32_t row, int32_t rows, int32_t least, int32_t v)
{
    if (row < rows)
        return v;
    if (row > TV_RATE_LAST)
        row = TV_RATE_LAST;
    v = (v * (100 - (row - (rows - 1)) * (100 - least) / (TV_RATE_LAST - (rows - 1)))
         + 50) / 100;
    return v < 2 ? 2 : v;
}

#endif
