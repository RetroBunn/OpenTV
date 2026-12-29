/*
 * OpenTV: the top of the wide-band rates, a second synthesizer beside the engine's.
 *
 * The engine makes nothing over 5.5 kHz, and made to go faster it does not sound like itself
 * (docs/VOICES.md).  So this one goes along with it at 22050, twice its rate, with the same
 * pulses and the same friction, and src/port/wide.c keeps only what it has over the engine's
 * band.  Twice, and not some other rate, so that a sample of the engine's is
 * two of these and the two never come apart.  The way of it is OpenEVV's (NOTICE), and so are
 * the levels below, which were settled there by ear.
 *
 * The friction goes through the engine's own filters, moved to the new rate: the same
 * resonance in hertz, as wide as it was, and as much gain at nought.
 *
 * The voice does not.  Its formants are all under the join, and the seven filters of them
 * leave nothing of a pulse up here.  What they do leave is a click: the engine changes its
 * formants where a pulse begins, a filter that is ringing loudly then jumps by a little, and
 * a jump has as much at 6 kHz as at 1.  Under the voice nobody hears it, and by itself they
 * do.  So the voice's pulse goes straight to three formants above the voice's own, which stay
 * where they are.  A vowel then has a top some 5 dB weaker just over the join than it is just
 * under it, and 20 weaker by 9 kHz.
 *
 * The breath of a voice stays out of it.  The voice's formants would leave nothing of it here,
 * and past them it is a hiss that does not belong to the vowel it is behind.
 *
 * All that is under 4.5 kHz is taken out before a filter and not after, for the same reason,
 * and the noise stops at 8 kHz.  It is all in floating point, without the engine's rounding,
 * which would be a hiss of its own once the top is by itself.
 */
#if defined(__GNUC__) && !defined(__clang__) && defined(__i386__)
#pragma GCC target("sse2,fpmath=sse")   /* so that a 32-bit build says what a 64-bit does */
#endif

#include <math.h>
#include <string.h>

#include "tv_top.h"
#include "wide_top_tab.h"

/* A filter that is the engine's at twice the rate, with `by` over 32768 for its gain.  The
 * poles are at the root of where they were: half the angle, and the root of the radius. */
static void tune(TvTopPole *p, int32_t by, int32_t c1, int32_t c2)
{
    double a1, a2, r, turn, at_nought;

    if (p->by == by && p->c1 == c1 && p->c2 == c2)
        return;
    p->by = by;
    p->c1 = c1;
    p->c2 = c2;
    a1 = c1 / 16384.0;
    a2 = c2 / 32768.0;
    at_nought = 1.0 - a1 - a2;
    if (at_nought < 1e-4)
        at_nought = 1e-4;
    r = a2 < 0 ? sqrt(-a2) : 0.0;
    turn = r > 0 ? a1 / (2.0 * r) : 1.0;
    turn = turn > 1.0 ? 1.0 : turn < -1.0 ? -1.0 : turn;
    if (r > 0.9999)
        r = 0.9999;
    p->a1 = 2.0 * sqrt(r) * sqrt((1.0 + turn) / 2.0);
    p->a2 = -r;
    p->gain = by / 32768.0 / at_nought * (1.0 - p->a1 - p->a2);
}

static double filter(TvTopPole *p, double x)
{
    double y = p->a1 * p->y1 + p->a2 * p->y2 + p->gain * x;

    if (y < 1e-15 && y > -1e-15)        /* silence, and not ever smaller numbers */
        y = 0;
    p->y2 = p->y1;
    p->y1 = y;
    return y;
}

/* Some filters of a Butterworth's, one after another: what is under a frequency or over it
 * goes out.  `turn` is 1 for the first and -1 for the second. */
static double pass(double (*was)[2], const double (*q)[3], int n, double turn, double x)
{
    int k;

    for (k = 0; k < n; k++) {
        double y = q[k][0] * x + was[k][0];

        was[k][0] = 2.0 * turn * q[k][0] * x - q[k][1] * y + was[k][1];
        was[k][1] = q[k][0] * x - q[k][2] * y;
        x = y;
    }
    return x;
}

void tv_top_begin(TvTop *w)
{
    int i;

    w->since = 1e9;
    w->speed = w->loud = w->shut = w->period = w->before = 0;
    w->seed = 1;
    memset(w->hiss_end, 0, sizeof w->hiss_end);
    memset(w->hiss_low, 0, sizeof w->hiss_low);
    memset(w->voice_low, 0, sizeof w->voice_low);
    memset(w->fric, 0, sizeof w->fric);
    memset(w->over, 0, sizeof w->over);
    memset(w->tilt, 0, sizeof w->tilt);
    w->fric_was = 0;
    for (i = 0; i < 3; i++) {
        w->over[i].a1 = wide_over[i][0];
        w->over[i].a2 = wide_over[i][1];
        w->over[i].gain = wide_over[i][2];
    }
}

/* The pulse `t` samples of the engine's after it began: up on half a cosine, and then down
 * from there on another, faster, until it is shut. */
static double pulse(const TvTop *w, double t)
{
    double at = t * w->speed / 256.0, on, v;
    int i, falls;

    if (t <= 0 || t > w->period || at >= 512.0)
        return 0;
    falls = at >= 256.0;
    if (falls)
        at -= 256.0;
    i = (int)at;
    on = at - i;
    v = wide_cosine[i] + (wide_cosine[i + 1] - wide_cosine[i]) * on;
    if (!falls)
        return w->loud / 2.0 * (1.0 - v);
    v = 1.0 + w->shut * (v - 1.0);
    return v > 0 ? w->loud * v : 0;
}

static int32_t whole(double v)
{
    v *= 1 << TV_TOP_KEEP;
    if (v > 8e6)
        return 8000000;
    if (v < -8e6)
        return -8000000;
    return (int32_t)(v < 0 ? v - 0.5 : v + 0.5);
}

void tv_top_sample(TvTop *w, uint32_t place, const TvTopNow *now)
{
    const int16_t *c = now->coef, *h = now->held, *f = now->fric;
    double level = now->level / 32768.0;
    int i, k;

    if (place >= TV_TOP_HELD)
        return;
    if (now->begins) {
        w->since = -now->at / 256.0;
        w->speed = now->speed;
        w->loud = now->loud;
        w->shut = now->shut * (now->sharp ? 256.0 : 1.0) / 32768.0;
        w->period = now->period + 1;
    }

    /* the friction's filters, which are the voice's fifth to second unless it has some for this */
    tune(&w->fric[0], c[20], f != NULL ? f[0] : c[4], -(f != NULL ? f[1] : c[5]));
    tune(&w->fric[1], c[22], f != NULL ? f[2] : c[6], -(f != NULL ? f[3] : c[7]));
    tune(&w->fric[2], c[24], f != NULL ? f[4] : h[6], f != NULL ? -f[5] : h[7]);
    tune(&w->fric[3], c[26], f != NULL ? f[6] : h[3], f != NULL ? -f[7] : h[4]);
    if (now->sixth)
        tune(&w->fric[4], c[18], c[2], -c[3]);

    for (i = 0; i < 2; i++) {
        double source = 0, hiss, v, was, fric;

        /* the pulse, over a little time and not at one moment, or what it has over 11 kHz
         * would come back down */
        if (w->loud != 0)
            for (k = -3; k <= 3; k++)
                source += pulse(w, w->since + k / 8.0) * (4 - (k < 0 ? -k : k)) / 16.0;
        w->since += 0.5;
        v = (source - w->before) * 16.0 * c[17] / 32768.0;
        w->before = source;

        w->seed = w->seed * 1664525u + 1013904223u;
        hiss = pass(w->hiss_end, wide_noise, 2, 1.0, (int16_t)(w->seed >> 16));
        hiss = pass(w->hiss_low, wide_low, WIDE_LOW, -1.0, hiss);
        v = pass(w->voice_low, wide_low, WIDE_LOW, -1.0, v);
        for (k = 0; k < 3; k++)
            v = filter(&w->over[k], v);

        if (now->closed)
            hiss /= 2.0;
        fric = hiss * c[28] / 32768.0;
        for (k = 0; k < (now->sixth ? 5 : 4); k++)
            fric += filter(&w->fric[k], hiss);
        fric *= 6221 / 32768.0;
        was = fric;
        fric -= w->fric_was;
        w->fric_was = was;

        v = now->muted ? 0 : v * WIDE_VOICE + fric * WIDE_FRIC;
        /* the tilt, which takes a part of the sample before: here, the one before last */
        was = v;
        v -= now->tilt * w->tilt[1] / 100.0;
        w->tilt[1] = w->tilt[0];
        w->tilt[0] = was;
        w->made[2 * place + (uint32_t)i] = whole(v * level * 8.0);
    }
}
