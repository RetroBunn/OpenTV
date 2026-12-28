/*
 * OpenTV: the wide-band filter, for the output rates that no engine has.
 *
 * The engines have the tables of their resonators for 8000 and 11025 samples a second, and
 * all else that is tuned to a rate is tuned to those two.  An engine made to go faster does
 * not sound like itself (docs/VOICES.md has what happened).  So at 16000 and up it goes on
 * at 11025, and this makes the other samples out of the ones there are.
 *
 * What there is up to 5.4 kHz is the engine's.  Samples that are only repeated, or joined up
 * by lines, have a mirror image of the speech over the speech, which is heard as something
 * harsh and metallic.  Here each sample is a sum of the 192 of the engine's around it,
 * weighted by the curve in wide_tab.h: the speech comes through as it was, and what is over
 * 5.6 kHz is some 80 dB under it.  This is how OpenEVV raises its rate, and the numbers of the
 * curve are the ones it settled on (tools/gen_wide.py).
 *
 * What is over that is the top that src/port/wide_top.c makes at 22050 beside the engine,
 * less the same curve of itself.  One curve is the low side of the one and the high side of
 * the other, so they join without a gap and nothing is there twice.  That is OpenEVV's too.
 *
 * The curve needs 96 samples after the one it makes, so it is behind the engine by that
 * much, and marks wait for the sample that they come before.  At the end it goes on over
 * silence until everything is out.  Nothing is late in the sound itself: a sample is where
 * it was in time, and an utterance is as long as it was.
 */
#include <stdlib.h>
#include <string.h>

#include "wide.h"
#include "wide_tab.h"

#define ENGINE_HZ 11025u
#define TAPS      (2 * WIDE_REACH)
#define HIGH_TAPS (2 * WIDE_HIGH_REACH)
#define PAST      512               /* samples remembered: a power of two, over TAPS + 1 */
#define HELD      1024              /* samples made before they are handed over */

struct tv_wide {
    uint32_t       hz;
    /* A sample can fall in so many places between two of the engine's, `apart` from each
     * other in parts of 1 / hz, and each has its weights. */
    uint32_t       places, apart;
    int32_t       *weights;
    /* The top goes twice as fast, so in half as many places. */
    int32_t       *high;
    TvTop         top;

    /* the utterance */
    tvtts_callback cb;
    void          *user;
    int            stopped;
    int16_t        heard[PAST];
    int32_t        above[2][PAST];  /* the top: beside each of them, and half way to the next */
    uint32_t       in, out;         /* samples taken and made */
    uint32_t       whole, part;     /* the next is after this one, by so many of 1 / hz */
    int16_t        made[HELD];
    uint32_t       nmade;
    uint32_t       told;            /* and samples handed over */
    struct { uint32_t at, mark; } *mark;        /* marks still to come */
    uint32_t       nmark, cmark, next;
};

int tv_wide_has(uint32_t hz)
{
    return hz == 16000u || hz == 22050u || hz == 32000u || hz == 44100u || hz == 48000u;
}

/* A curve at `n` parts of `of` to a sample from its middle, on a line between two of its
 * points.  It ends `reach` samples out. */
static int32_t curve_at(const int32_t *curve, uint32_t reach, uint32_t n, uint32_t of)
{
    uint32_t at = n * WIDE_ROWS;        /* 96 * 48000 * 128 at the most */
    uint32_t i = at / of, on = at % of;

    if (i >= reach * WIDE_ROWS)
        return i == reach * WIDE_ROWS && on == 0 ? curve[i] : 0;
    return curve[i] + (int32_t)((int64_t)(curve[i + 1] - curve[i]) * (int64_t)on / (int64_t)of);
}

/* The weights of the samples around a place that is `on` parts of `of` after one of them,
 * from the furthest back to the furthest on; the two in the middle are either side of it. */
static void weigh(int32_t *row, const int32_t *curve, int reach, uint32_t on, uint32_t of)
{
    int64_t sum = 0;
    int32_t left = (int32_t)1 << WIDE_BITS;
    int k;

    for (k = 0; k < 2 * reach; k++) {
        row[k] = curve_at(curve, (uint32_t)reach,
                          k < reach ? (uint32_t)(reach - 1 - k) * of + on
                                    : (uint32_t)(k - reach + 1) * of - on, of);
        sum += row[k];
    }
    /* a level that does not move is to stay where it is */
    for (k = 0; k < 2 * reach; k++) {
        row[k] = (int32_t)((int64_t)row[k] * ((int64_t)1 << WIDE_BITS) / sum);
        left -= row[k];
    }
    row[on * 2 < of ? reach - 1 : reach] += left;
}

tv_wide *tv_wide_new(uint32_t hz)
{
    tv_wide *w;
    uint32_t a = hz, b = ENGINE_HZ, p;

    if (!tv_wide_has(hz))
        return NULL;
    w = (tv_wide *)calloc(1, sizeof *w);
    if (w == NULL)
        return NULL;
    while (b != 0) {
        uint32_t t = a % b;

        a = b;
        b = t;
    }
    w->hz = hz;
    w->apart = a;
    w->places = hz / a;
    w->weights = (int32_t *)malloc((size_t)w->places * TAPS * sizeof *w->weights);
    w->high = (int32_t *)malloc((size_t)(w->places / 2) * HIGH_TAPS * sizeof *w->high);
    if (w->weights == NULL || w->high == NULL) {
        tv_wide_free(w);
        return NULL;
    }
    for (p = 0; p < w->places; p++)
        weigh(w->weights + (size_t)p * TAPS, wide_curve, WIDE_REACH, p * a, hz);
    for (p = 0; p < w->places / 2; p++)
        weigh(w->high + (size_t)p * HIGH_TAPS, wide_high[hz == 16000u ? 0 : 1],
              WIDE_HIGH_REACH, 2 * p * a, hz);
    return w;
}

TvTop *tv_wide_top(tv_wide *w)
{
    return w != NULL ? &w->top : NULL;
}

void tv_wide_free(tv_wide *w)
{
    if (w == NULL)
        return;
    free(w->weights);
    free(w->high);
    free(w->mark);
    free(w);
}

void tv_wide_begin(tv_wide *w, tvtts_callback cb, void *user)
{
    w->cb = cb;
    w->user = user;
    w->stopped = 0;
    memset(w->heard, 0, sizeof w->heard);
    memset(w->above, 0, sizeof w->above);
    tv_top_begin(&w->top);
    w->in = w->out = w->whole = w->part = w->nmade = w->told = 0;
    w->nmark = w->next = 0;
}

static int tell(tv_wide *w, int32_t type, const int16_t *samples, uint32_t n, uint32_t mark)
{
    tvtts_event e;

    if (w->stopped)
        return 1;
    e.type = type;
    e.count = n;
    e.samples = samples;
    e.mark = mark;
    e.sample_pos = w->told;
    if (w->cb != NULL && w->cb(&e, w->user) != 0)
        w->stopped = 1;
    w->told += n;
    return w->stopped;
}

/* Hand over what has been made, with the marks that are in it. */
static int hand_over(tv_wide *w)
{
    const int16_t *samples = w->made;
    uint32_t n = w->nmade;

    w->nmade = 0;
    while (w->next < w->nmark && w->mark[w->next].at <= w->told + n) {
        uint32_t part = w->mark[w->next].at - w->told;

        if (part != 0 && tell(w, TVTTS_AUDIO, samples, part, 0))
            return 1;
        samples += part;
        n -= part;
        if (tell(w, TVTTS_MARK, NULL, 0, w->mark[w->next++].mark))
            return 1;
    }
    return n != 0 ? tell(w, TVTTS_AUDIO, samples, n, 0) : w->stopped;
}

/*
 * The next sample.  The top is in units of 1 / (1 << TV_TOP_KEEP), and the sums are in half of
 * one: its low side is a mean of two, the samples beside the engine's and the ones between.
 */
static int16_t make(tv_wide *w)
{
    uint32_t place = w->part / w->apart, half = w->places / 2;
    /* where it is among the samples beside the engine's, among those between, and in all */
    const int32_t *beside = w->weights + (size_t)place * TAPS;
    const int32_t *between = w->weights +
                             (size_t)(place >= half ? place - half : place + half) * TAPS;
    const int32_t *high = w->high + (size_t)(place % half) * HIGH_TAPS;
    uint32_t at = w->whole - (WIDE_REACH - 1), at2 = at - (place >= half ? 0 : 1);
    uint32_t at3 = 2 * w->whole + (place >= half ? 1 : 0) - (WIDE_HIGH_REACH - 1);
    int64_t v = 0, h = 0;
    int k;

    for (k = 0; k < TAPS; k++) {
        uint32_t i = (at + (uint32_t)k) & (PAST - 1), j = (at2 + (uint32_t)k) & (PAST - 1);

        v += (int64_t)beside[k] * (w->heard[i] * (2 << TV_TOP_KEEP) - w->above[0][i]);
        v -= (int64_t)between[k] * w->above[1][j];
    }
    for (k = 0; k < HIGH_TAPS; k++) {
        uint32_t i = at3 + (uint32_t)k;

        h += (int64_t)high[k] * w->above[i & 1][(i >> 1) & (PAST - 1)];
    }
    v = (v + 2 * h + ((int64_t)1 << (WIDE_BITS + TV_TOP_KEEP))) >> (WIDE_BITS + TV_TOP_KEEP + 1);
    w->out++;
    w->part += ENGINE_HZ;
    if (w->part >= w->hz) {
        w->part -= w->hz;
        w->whole++;
    }
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

/* One of the engine's samples more, with the two of the top beside it, and all that can be
 * made now, up to `end` in all. */
static int hear(tv_wide *w, int16_t sample, const int32_t *above, uint32_t end)
{
    w->above[0][w->in & (PAST - 1)] = above != NULL ? above[0] : 0;
    w->above[1][w->in & (PAST - 1)] = above != NULL ? above[1] : 0;
    w->heard[w->in++ & (PAST - 1)] = sample;
    while (w->out < end && w->in > w->whole + WIDE_REACH) {
        w->made[w->nmade++] = make(w);
        if (w->nmade == HELD && hand_over(w))
            return 1;
    }
    return 0;
}

/* How many samples there are to be before the next that the engine makes. */
static uint32_t due(const tv_wide *w)
{
    return (uint32_t)((uint64_t)w->in * w->hz / ENGINE_HZ);
}

int TVTTS_CALL tv_wide_event(const tvtts_event *e, void *user)
{
    tv_wide *w = (tv_wide *)user;
    uint32_t i;

    if (w->stopped)
        return 1;
    if (e->type == TVTTS_AUDIO) {
        const TvTop *top = &w->top;
        const int32_t *above = NULL;

        /* the engine's samples are where it put them, and so what is beside them is known */
        if (top->base != NULL && e->samples >= top->base &&
            (size_t)(e->samples - top->base) + e->count <= TV_TOP_HELD)
            above = top->made + 2 * (e->samples - top->base);
        for (i = 0; i < e->count; i++)
            if (hear(w, e->samples[i], above != NULL ? above + 2 * i : NULL, ~(uint32_t)0))
                return 1;
        return hand_over(w);
    }
    if (e->type == TVTTS_MARK) {
        if (w->nmark == w->cmark) {
            uint32_t room = w->cmark != 0 ? w->cmark * 2 : 16;
            void *more = realloc(w->mark, room * sizeof *w->mark);

            if (more == NULL)
                return 0;           /* drop it rather than fail the utterance */
            w->mark = more;
            w->cmark = room;
        }
        w->mark[w->nmark].at = due(w);
        w->mark[w->nmark++].mark = e->mark;
        return hand_over(w);
    }
    if (e->type == TVTTS_END) {
        uint32_t end = due(w);

        for (i = 0; i <= WIDE_REACH; i++)
            if (hear(w, 0, NULL, end))
                return 1;
        if (hand_over(w))
            return 1;
        return tell(w, TVTTS_END, NULL, 0, 0);
    }
    return 0;
}
