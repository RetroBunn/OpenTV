/*
 * OpenTV: TVTTS_EXT_FINE, a rate that moves by one word a minute.
 *
 * Every engine turns words per minute into a row with (wpm - 46) >> 3, so a rate
 * moves in steps of eight and nothing in between is heard; some rows are the same
 * as the one before, and some are up to a quarter faster.  Past the last
 * row lengths were cut instead, and a length is a whole number of frames, two or
 * three by then, so most steps did nothing there either.
 *
 * The synthesiser reads a frame of its parameter tracks for every hundredth of a second.
 * Read them faster and everything goes by that much faster, with the pitch and the
 * formants, which are in samples and in hertz, left where they were.  So here is how much
 * time a frame of the tracks should take, and src/tv_retime.h does the reading.
 *
 * Up to a voice's own rate each row's first word a minute is the original's, bit for
 * bit, and so is the voice's own rate; those are the anchors, and between two the
 * time taken goes evenly from the one's to the other's.  Below row 9 it is
 * spoken at row 9, more slowly (TV_RATE_LOW_ROW).
 *
 * Faster than its own rate a voice is spoken at its own row, and all of the rest is
 * how fast the tracks are read.  The rows up there are not only shorter: the engines leave
 * out pauses, from row 19, and drop and run together sounds from 9 and from 13, and
 * every length comes down to its least, so that nothing is longer than anything else.
 * That is what slurs, and what takes the shape out of a sentence.  As it is the
 * sentence is the one that was said at the voice's own rate, sound for sound and pitch
 * for pitch, in less time.  TGSpeechBox does the same, by Tamas Geczy, who calls it
 * the speed split; see NOTICE.  How long a rate takes is as the rows had it, and past
 * the last the speed climbs by as much for each word a minute, up to 5.6 times that
 * of 150 at 600.
 */
#ifndef TV_RATE_H
#define TV_RATE_H

#include <stdint.h>

#define TV_RATE_LAST      44            /* the last row there is without TVTTS_EXT_FINE */
#define TV_RATE_TABLE     25            /* the last row of the engines' tables */
#define TV_RATE_BASE      46            /* where row 0 starts */
#define TV_RATE_LOWEST    10            /* twice as long as row 0 */
#define TV_RATE_HIGHEST   600
#define TV_RATE_TOP       1786          /* the time taken there: 10000 / 5.6 */
#define TV_RATE_ONE       4096          /* a frame as long as the original's */
#define TV_RATE_SHORT     3072          /* and one short enough to slur in */
/* Slower than row 9 the rows change the prosody: they stop dropping and running
 * sounds together, and the small words take full vowels and pitch peaks of their own
 * (the F0 contour drifts by about 19 Hz at row 5 against the voice's own rate). So a
 * rate below row 9 is spoken at row 9, slower, and the time it takes is spread so that
 * the words a minute asked for come out near as many (TvRateCurve.low_real). */
#define TV_RATE_LOW_ROW   9

/* An escape's node has the row and, in a byte, how far past the row's first word a
 * minute the rate is, which below row 0 is less than nought; and nought is for none. */
#define TV_RATE_EXTRA     40
#define TV_RATE_WPM_OF(row, b)  (TV_RATE_BASE + 8 * (row) + (int32_t)(b) - TV_RATE_EXTRA)

typedef struct TvRateCurve {
    /* How long a row takes to say something, in ten-thousandths of what row 13
     * does; measured over half a dozen sentences with every frame of full length. */
    uint16_t dur[TV_RATE_TABLE + 1];
    uint8_t  shift14;                   /* 160 wpm is a voice's own, and is row 14 */
    uint8_t  retime;                    /* the engine retimes its tracks (src/tv_retime.h):
                                           rows below TV_RATE_LOW_ROW are not used, a frame's
                                           time may be stretched 16 times, and the slow end is
                                           spread to come out at its words a minute */
    uint16_t low_real;                  /* what row 9's first rate measures, in tenths of a
                                           word a minute, on a test passage of the language */
    uint16_t pace;                      /* how fast the tracks are read at the voice's own rate,
                                           in hundredths, with every other rate as much faster
                                           along with it; nought is for 100 */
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

/* The row to speak at, of a rate's own and its voice's: see above. */
static __inline int32_t tv_rate_spoken(int32_t row, int32_t wpm, int32_t own_row,
                                       int32_t own_wpm)
{
    return wpm > own_wpm ? own_row : row;
}

/* The same, for an engine that retimes: nothing slower than row TV_RATE_LOW_ROW. */
static __inline int32_t tv_rate_spoken_retimed(int32_t row, int32_t wpm, int32_t own_row,
                                               int32_t own_wpm)
{
    row = tv_rate_spoken(row, wpm, own_row, own_wpm);
    return row < TV_RATE_LOW_ROW && own_row >= TV_RATE_LOW_ROW ? TV_RATE_LOW_ROW : row;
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
    if (c->retime && wpm < tv_rate_anchor(c, TV_RATE_LOW_ROW)) {
        /* real words a minute, in tenths, from 10 at 10 to row 9's at its anchor */
        int32_t a9 = tv_rate_anchor(c, TV_RATE_LOW_ROW);
        int32_t real = 10 * TV_RATE_LOWEST + (wpm - TV_RATE_LOWEST) *
                       (c->low_real - 10 * TV_RATE_LOWEST) / (a9 - TV_RATE_LOWEST);
        return (int32_t)((int64_t)c->dur[TV_RATE_LOW_ROW] * c->low_real / real);
    }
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

    if (wpm == tv_rate_anchor(c, row))
        return TV_RATE_ONE;
    q = tv_rate_time(c, wpm) * TV_RATE_ONE / c->dur[row];
    if (q < TV_RATE_ONE / 8)
        q = TV_RATE_ONE / 8;
    /* an engine that retimes goes up to 16 times as long: row 9 slowed to 10 words a minute */
    if (c->retime)
        return q > TV_RATE_ONE * 16 ? TV_RATE_ONE * 16 : q;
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
    int32_t q = TV_RATE_ONE;

    if (st[TV_RATE_ROW] == row + 1 && row >= 0 && row <= TV_RATE_TABLE)
        q = tv_rate_frame(c, row, st[TV_RATE_WPM]);
    return c->pace != 0 ? q * 100 / c->pace : q;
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

#endif
