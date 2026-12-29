/*
 * Tests for the library surface the corpus cannot reach.
 *
 * tools/difftest.py already drives tv.exe -- and so the whole library --
 * over hundreds of configurations and demands byte-identical PCM, which
 * covers synthesis itself.  What it never exercises is a synth used more
 * than once, a synth interrupted part way, index marks, or the text
 * conversions, and those are exactly what a screen reader leans on.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tvtts.h"

/* The 32-bit test links the original msvcrt.dll, which has only this name for it. */
#ifndef _WIN32
#define _snprintf snprintf
#endif

static int failures;

static void check(int ok, const char *what)
{
    printf("%-52s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok)
        failures++;
}

/* ---- a collector the tests can point a synth at ------------------------- */

#define MAX_MARKS 32

typedef struct {
    int16_t *pcm;
    size_t   n, cap;
    uint32_t mark[MAX_MARKS];
    uint32_t mark_pos[MAX_MARKS];
    int      marks;
    int      out_of_order;
    int      ended;
    /* abort after this many samples, 0 for never */
    size_t   stop_after;
} sink;

static int on_event(const tvtts_event *ev, void *user)
{
    sink *s = (sink *)user;

    if (ev->type == TVTTS_AUDIO) {
        if (s->n + ev->count > s->cap) {
            s->cap = (s->cap ? s->cap * 2 : 0x8000);
            while (s->cap < s->n + ev->count)
                s->cap *= 2;
            s->pcm = (int16_t *)realloc(s->pcm, s->cap * sizeof(int16_t));
        }
        memcpy(s->pcm + s->n, ev->samples, ev->count * sizeof(int16_t));
        s->n += ev->count;
        if (s->stop_after && s->n >= s->stop_after)
            return 1;
    } else if (ev->type == TVTTS_MARK) {
        if (s->marks < MAX_MARKS) {
            s->mark[s->marks] = ev->mark;
            s->mark_pos[s->marks] = ev->sample_pos;
        }
        /* the audio up to the mark must already have been handed over */
        if (ev->sample_pos != (uint32_t)s->n)
            s->out_of_order++;
        s->marks++;
    } else if (ev->type == TVTTS_END) {
        s->ended = 1;
    }
    return 0;
}

static void sink_free(sink *s)
{
    free(s->pcm);
    memset(s, 0, sizeof *s);
}

/* The loudest sample, for telling sound from silence. */
static int peak(const sink *s)
{
    size_t i;
    int m = 0;

    for (i = 0; i < s->n; i++) {
        int v = s->pcm[i] < 0 ? -(int)s->pcm[i] : (int)s->pcm[i];
        if (v > m)
            m = v;
    }
    return m;
}

static int same(const sink *a, const sink *b)
{
    return a->n == b->n &&
           memcmp(a->pcm, b->pcm, a->n * sizeof(int16_t)) == 0;
}

/*
 * What the tests are made with: everything but TVTTS_EXT_PROMPT.  Many of them measure to the
 * sample, from the lead that it leaves out; test_prompt has it on, and shows that nothing but
 * the lead is different.
 */
#define WHOLE (TVTTS_EXT_ALL & ~TVTTS_EXT_PROMPT)

static void say(tvtts_synth *s, const char *text, sink *out)
{
    memset(out, 0, sizeof *out);
    tvtts_speak_bytes(s, text, (uint32_t)strlen(text), on_event, out);
}

/* ---- tests --------------------------------------------------------------- */

static const char TEXT[] = "The quick brown fox jumps over the lazy dog.";

/* A fresh synth speaking TEXT: what every other rendering must equal. */
static void render_fresh(sink *out)
{
    tvtts_synth *s = tvtts_create(11025);
    say(s, TEXT, out);
    tvtts_destroy(s);
}

static void test_reuse(void)
{
    tvtts_synth *s = tvtts_create(11025);
    sink a, b, ref;

    render_fresh(&ref);
    say(s, TEXT, &a);
    say(s, TEXT, &b);
    tvtts_destroy(s);

    check(a.n > 0 && a.ended, "first utterance produced audio and ended");
    check(same(&a, &ref), "first utterance matches a fresh synth");
    check(same(&b, &ref), "second utterance on the same synth matches");
    sink_free(&a); sink_free(&b); sink_free(&ref);
}

static void test_abort(void)
{
    tvtts_synth *s = tvtts_create(11025);
    sink cut, after, ref;
    int r;

    render_fresh(&ref);

    memset(&cut, 0, sizeof cut);
    cut.stop_after = 4000;
    r = tvtts_speak_bytes(s, TEXT, (uint32_t)strlen(TEXT), on_event, &cut);
    check(r == 1, "aborting mid-utterance reports it");
    check(cut.n < ref.n, "aborted utterance is shorter than a whole one");
    check(!cut.ended, "no end event after an abort");

    say(s, TEXT, &after);
    check(same(&after, &ref), "utterance after an abort is unaffected");
    tvtts_destroy(s);
    sink_free(&cut); sink_free(&after); sink_free(&ref);
}

static void test_marks(void)
{
    tvtts_synth *s = tvtts_create(11025);
    char buf[512], m[16];
    sink out;
    int i, ordered = 1;

    buf[0] = 0;
    tvtts_mark_sequence(m, sizeof m, 11); strcat(buf, m); strcat(buf, "Alpha ");
    tvtts_mark_sequence(m, sizeof m, 22); strcat(buf, m); strcat(buf, "beta ");
    tvtts_mark_sequence(m, sizeof m, 33); strcat(buf, m); strcat(buf, "gamma.");
    say(s, buf, &out);

    check(out.marks == 3, "three marks reported");
    check(out.marks == 3 && out.mark[0] == 11 && out.mark[1] == 22 &&
          out.mark[2] == 33, "marks arrive in order with their own values");
    for (i = 1; i < out.marks && i < MAX_MARKS; i++)
        if (out.mark_pos[i] < out.mark_pos[i - 1])
            ordered = 0;
    check(ordered, "mark positions do not go backwards");
    check(out.out_of_order == 0,
          "a mark arrives with its audio already delivered");
    check(out.marks > 0 && out.mark_pos[out.marks - 1] < out.n,
          "the last mark lands inside the audio");
    tvtts_destroy(s);
    sink_free(&out);
}

/*
 * A mark more than twenty seconds in.  Every 0x800 frames Tracks_Op takes 0x800
 * off every frame position to keep them small, and a mark is placed from where
 * stage 3 is writing; read without that, a mark past the first rebase landed
 * twenty seconds before its own audio.
 */
static void test_marks_late(void)
{
    tvtts_synth *s = tvtts_create(11025);
    static char buf[4096];
    char m[16];
    sink out, alone;
    long tail, tail_alone;
    int i;

    /* the last sentence on its own: how far from the end its mark is */
    tvtts_mark_sequence(m, sizeof m, 44);
    strcpy(buf, m);
    strcat(buf, "Done.");
    say(s, buf, &alone);

    buf[0] = 0;
    for (i = 0; i < 12; i++) {
        strcat(buf, TEXT);
        strcat(buf, " ");
    }
    strcat(buf, m);
    strcat(buf, "Done.");
    say(s, buf, &out);
    check(out.n > (size_t)25 * 11025, "an utterance of more than twenty seconds");
    check(out.marks == 1 && out.mark[0] == 44, "has its late mark");
    tail = (long)out.n - (long)out.mark_pos[0];
    tail_alone = (long)alone.n - (long)alone.mark_pos[0];
    check(out.marks == 1 && alone.marks == 1 && tail == tail_alone,
          "and the mark is where its sentence starts, as it is on its own");
    printf("     %ld samples after the mark at the end, %ld on its own\n", tail,
           tail_alone);
    tvtts_destroy(s);
    sink_free(&out);
    sink_free(&alone);
}

static void test_text(void)
{
    tvtts_synth *s = tvtts_create(11025);
    /* "caf" + e-acute + ".": cp1252 0xe9, U+00E9, UTF-8 c3 a9 */
    static const char raw[]  = { 'c', 'a', 'f', (char)0xe9, '.', 0 };
    static const char u8[]   = { 'c', 'a', 'f', (char)0xc3, (char)0xa9, '.', 0 };
    static const uint16_t u16[] = { 'c', 'a', 'f', 0x00e9, '.', 0 };
    /* a smart quote is cp1252 0x92 but U+2019, which plain Latin-1 loses */
    static const char rawq[] = { 'i', 't', (char)0x92, 's', 0 };
    static const char u8q[]  = { 'i', 't', (char)0xe2, (char)0x80,
                                 (char)0x99, 's', 0 };
    sink a, b, c;

    say(s, raw, &a);
    memset(&b, 0, sizeof b);
    tvtts_speak_utf8(s, u8, on_event, &b);
    memset(&c, 0, sizeof c);
    tvtts_speak_utf16(s, u16, on_event, &c);
    check(same(&a, &b), "utf-8 converts to the engine's encoding");
    check(same(&a, &c), "utf-16 converts to the engine's encoding");
    sink_free(&b); sink_free(&c);

    say(s, rawq, &b);
    memset(&c, 0, sizeof c);
    tvtts_speak_utf8(s, u8q, on_event, &c);
    check(same(&b, &c), "cp1252-only characters survive conversion");

    tvtts_destroy(s);
    sink_free(&a); sink_free(&b); sink_free(&c);
}

/*
 * The Spanish engine's pitch ceiling, and TVTTS_EXT_PITCH moving it.
 *
 * Stage 2 clamps every node before storing half of it in a byte.  The 1995
 * engine clamps to 50..200 and the 1997 one to 50..500, and both DLLs ship the
 * same voice table -- Carlos is 203 and Josefa 208, so those two sit above their
 * own engine's ceiling and every node of their contour is pinned to it.  That is
 * the monotone the extension exists to fix.
 *
 * Measured through the audio rather than by reading the flag back: the point is
 * that the pitch a caller asks for reaches the output.
 */
/* ---- the Spanish pitch contour ------------------------------------------- */

/*
 * How far the pitch moves across an utterance, as the ratio between the
 * longest and shortest glottal period, in thousandths.  1000 is a monotone.
 *
 * A proper pitch tracker is not wanted here -- only whether the contour
 * reaches further with the extension than without -- so this is plain
 * autocorrelation over the loud windows, in integers so that both
 * widths get the same answer.  The period is taken as the earliest lag
 * that is nearly as good as the best one, because a multiple of the true
 * period correlates just as well and would otherwise be picked instead.
 */
#define F0_FRAME 768
#define F0_WIDTH 256
#define F0_HOP   256
#define F0_LAG_LO 22            /* 11025/22  = 501 Hz, the engine's ceiling */
#define F0_LAG_HI 280           /* 11025/280 =  39 Hz, under any real floor */

static long long f0_corr(const int16_t *x, int lag)
{
    long long r = 0;
    int k;
    for (k = 0; k < F0_WIDTH; k++)
        r += (long long)x[k] * x[k + lag];
    return r;
}

/*
 * The lag search runs over a wide band around the pitch that was asked for --
 * from 0.6 to 2.2 times it -- rather than the engine's whole 50..500 Hz.  An
 * unconstrained autocorrelation picks a multiple or a sub-multiple of the true
 * period often enough to swamp the thing being measured; every contour this is
 * used on sits well inside the band, so nothing real is clipped by it.
 */
/* The voiced periods, sorted, shortest first.  Returns how many were found. */
static int period_lags(const sink *s, int pitch, int *lags, int cap)
{
    long long gsum = 0, gms;
    size_t i, f;
    int n = 0, lag_lo, lag_hi;

    if (s->n < (size_t)F0_FRAME * 4 || pitch <= 0)
        return 0;
    lag_lo = 11025 * 10 / (pitch * 22);
    lag_hi = 11025 * 10 / (pitch * 6);
    if (lag_lo < F0_LAG_LO)
        lag_lo = F0_LAG_LO;
    if (lag_hi > F0_LAG_HI)
        lag_hi = F0_LAG_HI;
    if (lag_hi <= lag_lo + 2)
        return 0;

    for (i = 0; i < s->n; i++)
        gsum += (long long)s->pcm[i] * s->pcm[i];
    gms = gsum / (long long)s->n;
    if (gms <= 0)
        return 0;

    for (f = 0; f + F0_FRAME < s->n && n < 4096; f += F0_HOP) {
        const int16_t *x = s->pcm + f;
        long long e = 0, r0, best = 0, r;
        int lag, bestlag = 0, k;

        for (k = 0; k < F0_FRAME; k++)
            e += (long long)x[k] * x[k];
        /* louder than a third of the overall level, squared, so the quiet
         * closures between syllables get no pitch invented for them */
        if ((e / F0_FRAME) * 100 < gms * 9)
            continue;

        r0 = f0_corr(x, 0);
        if (r0 <= 0)
            continue;
        for (lag = lag_lo; lag <= lag_hi; lag++) {
            r = f0_corr(x, lag);
            if (r > best) {
                best = r;
                bestlag = lag;
            }
        }
        if (bestlag == 0 || best * 10 < r0 * 3)
            continue;                   /* not periodic enough to be voiced */
        /* Autocorrelation peaks at the period and again at twice it, so if
         * half of what was picked is nearly as good, half is the period. */
        while (bestlag / 2 >= lag_lo &&
               f0_corr(x, bestlag / 2) * 100 >= best * 85)
            bestlag /= 2;
        if (n < cap)
            lags[n++] = bestlag;
    }
    for (i = 1; i < (size_t)n; i++) {    /* insertion sort */
        int v = lags[i], j = (int)i - 1;
        while (j >= 0 && lags[j] > v) {
            lags[j + 1] = lags[j];
            j--;
        }
        lags[j + 1] = v;
    }
    return n;
}

/* The ratio between the longest and shortest period, in thousandths. */
static int period_spread(const sink *s, int pitch)
{
    static int lags[4096];
    int n = period_lags(s, pitch, lags, 4096);

    if (n < 8 || lags[n / 10] <= 0)
        return 0;
    return 1000 * lags[n - 1 - n / 10] / lags[n / 10];
}

/* The longest period reached, in samples -- the lowest note of the contour.
 * A period rather than a frequency so that lower reads as larger. */
static int lowest_period(const sink *s, int pitch)
{
    static int lags[4096];
    int n = period_lags(s, pitch, lags, 4096);

    return n < 8 ? 0 : lags[n - 1 - n / 10];
}

/* The ratio above, with the monotone subtracted off, so the numbers compare
 * as "how much contour is there" rather than "how close to 1000". */
static int excursion(const sink *s, int pitch)
{
    int r = period_spread(s, pitch);
    return r > 1000 ? r - 1000 : 0;
}

/*
 * How wide the contour is, as the ratio of the longest period to the shortest
 * in parts per thousand -- the same units as period_spread, by a different
 * estimator.
 *
 * period_spread picks the best autocorrelation peak, which is sound enough to
 * compare a voice against itself (the contour and rate checks do exactly
 * that), but it halves a doubled lag and never corrects one picked an octave
 * high, so harmonic picks sit in its tails.  How much contamination there is
 * depends on the formants, so comparing two *different* voices needs tails
 * that can be trusted: on Frank against Peter below, no percentile band from
 * 5/95 to 40/60 told them apart, while this estimator separates them cleanly.
 *
 * This is YIN's cumulative mean normalized difference, which is what tells it
 * apart: a period is accepted only when its difference function is small
 * *relative to the running mean of every shorter lag*, so an octave-high pick
 * is rejected for being no better than its own subharmonics.  Kept in
 * integers, with the threshold as a fraction, so both widths get the
 * same answer.
 */
#define YIN_FRAME  1024
#define YIN_LO     (11025 / 700)        /* 15 samples, 700 Hz */
#define YIN_HI     (11025 / 60)         /* 183 samples, 60 Hz */
#define YIN_THRESH 15                   /* accept d' below 0.15 */
/*
 * And if nothing crosses that, take the best lag there was, provided the frame
 * was at least this periodic.  A voice with jitter never crosses 0.15 -- Frank
 * does not, once he has Grandpa Amos's perturbation -- so without a fallback
 * he measures as no frames at all; with an *ungated* one, fricatives and
 * transitions come in as octave errors and both voices measure at five times
 * their real spread.  Swept: 300 to 500 all agree, 600 and above blow up.
 */
#define YIN_GATE   500                  /* d' x 1000 */

/*
 * What the contours are measured with: everything but TVTTS_EXT_GLIDE.  YIN here counts a
 * period in whole samples, and a glide's are fractions of one, now nearer one whole number
 * and now the next, which this reads as spread -- by more in one voice than another.  Measured in
 * fractions of a sample the glides leave IntonLevel's ratios as they were (Frank's to
 * Peter's, 0.77 and 0.78) and every contour a little narrower.
 */
#define YIN_EXT (WHOLE & ~TVTTS_EXT_GLIDE)

static int yin_taus(const sink *s, int *out, int cap)
{
    static int tau_of[4096], smooth[4096];
    static long long d[YIN_HI + 1];
    long long gsum = 0, gms;
    size_t i, f;
    int n = 0;

    if (s->n < (size_t)YIN_FRAME * 4)
        return 0;
    for (i = 0; i < s->n; i++)
        gsum += (long long)s->pcm[i] * s->pcm[i];
    gms = gsum / (long long)s->n;
    if (gms <= 0)
        return 0;

    for (f = 0; f + YIN_FRAME + YIN_HI < s->n && n < 4096; f += F0_HOP) {
        const int16_t *x = s->pcm + f;
        long long e = 0, run = 0;
        int tau, best = 0, k;

        for (k = 0; k < YIN_FRAME; k++)
            e += (long long)x[k] * x[k];
        if ((e / YIN_FRAME) * 100 < gms * 9)
            continue;                   /* a closure between syllables */

        for (tau = 1; tau <= YIN_HI; tau++) {
            long long v = 0;
            for (k = 0; k < YIN_FRAME; k++) {
                long long t = (long long)x[k] - x[k + tau];
                v += t * t;
            }
            d[tau] = v;
        }
        /*
         * d'(tau) = d[tau] / (mean of d[1..tau]).  Scaled by a thousand it
         * stays inside 64 bits (4.4e12 * 183 * 1000), so no floating point and
         * no overflow, and two lags can be compared directly.
         */
        {
            long long lowest = 0;
            int at_lowest = 0;

            for (tau = 1; tau <= YIN_HI; tau++) {
                long long dp;

                run += d[tau];
                if (tau < YIN_LO || run <= 0)
                    continue;
                dp = d[tau] * (long long)tau * 1000 / run;
                if (at_lowest == 0 || dp < lowest) {
                    lowest = dp;
                    at_lowest = tau;
                }
                if (dp < YIN_THRESH * 10) {
                    best = tau;
                    break;
                }
            }
            /* YIN's own fallback: nothing crossed the threshold, so take the
             * best lag there was.  A rough voice -- one with jitter, which is
             * exactly what this file now has to measure -- never crosses. */
            if (best == 0 && lowest < YIN_GATE)
                best = at_lowest;
        }
        if (best == 0)
            continue;
        while (best < YIN_HI && d[best + 1] < d[best])
            best++;                     /* on to the bottom of the dip */
        tau_of[n++] = best;
    }

    /*
     * A median of five along the utterance first.  Intonation is a slow
     * trajectory and jitter is a fast one, and a voice with jitter has both;
     * without this the cycle-to-cycle spread would be counted as contour and
     * the two would be impossible to tell apart.
     */
    if (n < 8)
        return 0;
    for (i = 0; i + 5 <= (size_t)n; i++) {
        int w[5], a, b;

        for (a = 0; a < 5; a++)
            w[a] = tau_of[i + a];
        for (a = 1; a < 5; a++) {       /* insertion sort of five */
            int v = w[a];
            for (b = a - 1; b >= 0 && w[b] > v; b--)
                w[b + 1] = w[b];
            w[b + 1] = v;
        }
        smooth[i] = w[2];
    }
    n = n - 4;

    for (i = 1; i < (size_t)n; i++) {   /* insertion sort */
        int v = smooth[i], j = (int)i - 1;
        while (j >= 0 && smooth[j] > v) {
            smooth[j + 1] = smooth[j];
            j--;
        }
        smooth[j + 1] = v;
    }
    if (n > cap)
        n = cap;
    for (i = 0; i < (size_t)n; i++)
        out[i] = smooth[i];
    return n;
}

/*
 * The contour's width, as the ratio of the longest period to the shortest in
 * parts per thousand.
 *
 * The deciles are taken from the frames within a factor of 1.6 of the median
 * period, not from all of them.  A frame that lands on a harmonic, or on
 * YIN_HI because the voice dipped below sixty hertz, is off by a factor of two
 * or more, and one such frame in ten moves a decile further than any contour
 * does: measured across the lot, Francisco reads 5250 where the engine moves
 * him less far than Pedro, who reads 1296.  A deep, breathy voice is where YIN
 * is least sure, which is exactly the kind of voice this file now carries, so
 * the window is the difference between measuring the contour and measuring the
 * tracker.  1.6 separates the two comfortably: an octave error sits at 2.0 or
 * 0.5, and across all 22 voices the furthest a real decile strays from its own
 * median is 1.40.
 */
static int yin_spread(const sink *s)
{
    static int t[4096];
    int n = yin_taus(s, t, 4096);
    int m, a, b, lo, hi;

    if (n < 8)
        return 0;
    m = t[n / 2];                       /* yin_taus hands them back sorted */
    for (a = 0; a < n && t[a] * 16 < m * 10; a++)
        ;
    for (b = n - 1; b > a && t[b] * 10 > m * 16; b--)
        ;
    n = b - a + 1;
    if (n < 8 || t[a + n / 10] <= 0)
        return 0;
    lo = t[a + n / 10];
    hi = t[a + n - 1 - n / 10];
    return 1000 * hi / lo;
}

/* The same, with the monotone taken off, to read as "how much contour is
 * there" beside excursion() above. */
static int yin_excursion(const sink *s)
{
    int r = yin_spread(s);
    return r > 1000 ? r - 1000 : 0;
}

/* The median pitch, in whole hertz, from the periods yin_taus finds. */
static int median_hz(const sink *s)
{
    static int tau[4096];
    int n = yin_taus(s, tau, 4096);

    return n < 8 ? 0 : 11025 / tau[n / 2];
}

static void say_rate(const char *lang, int voice, int wpm, unsigned ext,
                     const char *text, sink *out)
{
    tvtts_synth *s;

    tvtts_set_extensions(ext);
    s = tvtts_create_lang(11025, lang);
    tvtts_set_voice(s, voice);
    tvtts_set_rate(s, wpm);
    say(s, text, out);
    tvtts_destroy(s);
}

static void say_at(const char *lang, int voice, int pitch, unsigned ext,
                   const char *text, sink *out)
{
    tvtts_synth *s;

    tvtts_set_extensions(ext);
    s = tvtts_create_lang(11025, lang);
    tvtts_set_voice(s, voice);
    tvtts_set_pitch(s, pitch);
    say(s, text, out);
    tvtts_destroy(s);
}

/*
 * Voices this project defines itself, past the ten in the DLL.
 *
 * Frank is the first: a deep male voice from MindMaker's TextAssist, put on this
 * engine from what that product's file for him says.  See src/engine/voices.c for
 * what each of it became and NOTICE for what was and was not taken.
 */
static void test_custom_voices(void)
{
    static const char *const TXT = "Hello there, my name is Frank.";
    int i, n = tvtts_voice_count(), kit = -1, peter = -1;

    for (i = 0; i < n; i++) {
        const char *nm = tvtts_voice_name(i);
        if (nm == NULL)
            continue;
        if (strcmp(nm, "Frank") == 0 && kit < 0)        /* German has one too */
            kit = i;
        else if (strcmp(nm, "Peter") == 0)
            peter = i;
    }
    check(kit >= 0, "Frank is one of the voices");
    check(peter == 0, "and Peter is still voice 0");
    if (kit < 0)
        return;

    check(kit >= 10, "Frank sits past the ten the DLL carries");
    check(strcmp(tvtts_voice_language(kit), "en") == 0, "Frank speaks English");
    check(tvtts_voice_pitch(kit) == 72, "Frank's pitch is F0Def from Frank.tav");
    check(tvtts_voice_rate(kit) == tvtts_voice_rate(peter),
          "and what Frank.tav does not give is Peter's");

    {
        sink k = {0}, p_same = {0}, p_own = {0};
        tvtts_synth *s;

        s = tvtts_create(11025);
        tvtts_set_voice(s, kit);
        say(s, TXT, &k);
        tvtts_destroy(s);

        /* Peter at Kit's pitch.  If only the pitch were being applied the two
         * would be identical -- which is exactly what happened while
         * Engine_SetVoice still refused anything past its ten, and the voice
         * silently stayed as it was.  This is the check for that. */
        s = tvtts_create(11025);
        tvtts_set_voice(s, peter);
        tvtts_set_pitch(s, 72);
        say(s, TXT, &p_same);
        tvtts_destroy(s);

        s = tvtts_create(11025);
        tvtts_set_voice(s, peter);
        say(s, TXT, &p_own);
        tvtts_destroy(s);

        check(k.n > 4000, "Frank speaks");
        check(!same(&k, &p_own), "and does not sound like Peter");
        check(!same(&k, &p_same),
              "nor like Peter moved to the same pitch -- the tract differs too");

        sink_free(&k);
        sink_free(&p_same);
        sink_free(&p_own);
    }

    /*
     * IntonLevel: how far the contour moves.  Frank.tav gives 0.7 where Bill
     * gives 1.0, so at the same pitch his contour has to reach less far than
     * Peter's -- measured out of the audio, not read back from the field.
     */
    {
        sink f = {0}, p = {0};
        int ef, ep;

        say_at("en", kit, 72, YIN_EXT, TXT, &f);
        say_at("en", peter, 72, YIN_EXT, TXT, &p);
        ef = yin_excursion(&f);
        ep = yin_excursion(&p);
        printf("    [inton, contour in parts per thousand of period: Frank %d, "
               "Peter %d, both at pitch 72]\n", ef, ep);
        check(ef > 0 && ep > 0, "both voices have a contour at pitch 72");
        check(ef * 10 < ep * 9,
              "Frank's contour reaches less far than Peter's, as IntonLevel asks");
        sink_free(&f);
        sink_free(&p);
    }

    /* Selecting a voice that does not exist still does nothing, as it always
     * did; the bound moved out to the voices defined, not away entirely. */
    {
        sink a = {0}, b = {0};
        tvtts_synth *s = tvtts_create(11025);

        tvtts_set_voice(s, peter);
        say(s, TXT, &a);
        tvtts_set_voice(s, n + 50);
        say(s, TXT, &b);
        tvtts_destroy(s);
        check(same(&a, &b), "a voice number nobody has leaves the voice alone");
        sink_free(&a);
        sink_free(&b);
    }
}

/*
 * The rest of TextAssist's: voices this engine could not speak in without tearing.  Their
 * formants are up to 47 per cent up, so what they are listened to for is whether the
 * filters hold, on words with everything in them, at both rates; and whether what is
 * theirs alone, their friction and their breath, goes when they do.
 */
static long harsh(const sink *a)
{
    long n = 0;
    uint32_t i;

    for (i = 0; i < a->n; i++)
        if (a->pcm[i] >= 32767 || a->pcm[i] <= -32767 ||
            (i > 0 && abs((int)a->pcm[i] - (int)a->pcm[i - 1]) > 26000))
            n++;
    return n;
}

static void test_textassist_voices(void)
{
    static const int PITCH[6] = { 250, 88, 308, 239, 298, 188 };
    static const struct {
        const char *lang, *name[6], *text[2];
    } IN[] = {
        { "en", { "Kit", "Harry", "Johnny", "Rita", "Timmy", "Wendy" },
          { "She sells sea shells by the sea shore, and zebras fizz with fuzzy visions!",
            "Press the escape key to go back, or choose another item. Are you sure?" } },
        { "de", { "Karsten", "Hans", "Jonas", "Rita", "Timo", "Wendy" },
          { "Fischers Fritz fischt frische Fische.", "Wo ist der Bahnhof? Ich brauche eine Fahrkarte." } },
        { "fr", { "S\xc3\xa9" "bastien", "Michel", "Jeannot", "Margot", "Timoth\xc3\xa9" "e", "Nadia" },
          { "Les chaussettes de l'archiduchesse.", "O\xc3\xb9 se trouve la gare? J'ai besoin d'un billet." } },
        { "es", { "Juanito", "Humberto", "Pepito", "Rita", "Timoteo", "Wendy" },
          { "El perro de San Roque no tiene rabo.", "Vamos a comer queso y ocho huevos fritos." } },
        { "it", { "Rico", "Umberto", "Gianni", "Rita", "Timoteo", "Wendy" },
          { "Gli gnocchi di zucca sono pronti, signora.", "Dove si trova la stazione?" } },
        { "en-GB", { "Robin", "Harold", "Jack", "Moira", "Toby", "Gwen" },
          { "She sells sea shells by the sea shore.", "Press the escape key to go back." } },
        { "zh", { "Xiao Kai", "Han", "Xiao Bao", "Li", "Xiao Tian", "Wen" },
          { "\xe4\xbb\x8a\xe5\xa4\xa9\xe5\xa4\xa9\xe6\xb0\x94\xe5\xbe\x88\xe5\xa5\xbd\xe3\x80\x82",
            "\xe5\x9b\x9b\xe5\x8d\x81\xe4\xb8\x83\xe5\x8f\xb7\xef\xbc\x8c\xe8\xaf\xb7\xe5\x9d\x90\xe3\x80\x82" } }
    };
    int q, k, i, hz;

    for (q = 0; q < (int)(sizeof IN / sizeof IN[0]); q++) {
        int first = -1, named = 1, set = 1, like = 0, clean = 1;
        char what[128];
        long bad = 0;

        for (i = tvtts_voice_count() - 1; i >= 0; i--)
            if (strcmp(tvtts_voice_language(i), IN[q].lang) == 0)
                first = i;
        if (first < 0)
            continue;
        for (k = 0; k < 6; k++) {
            int v = first + 11 + k;

            if (strcmp(tvtts_voice_language(v), IN[q].lang) != 0 ||
                strcmp(tvtts_voice_name(v), IN[q].name[k]) != 0)
                named = 0;
            if (tvtts_voice_pitch(v) != PITCH[k] || tvtts_voice_rate(v) != tvtts_voice_rate(first))
                set = 0;
        }
        sprintf(what, "%s: TextAssist's voices come after Frank's", IN[q].lang);
        check(named, what);
        check(set, "  at the pitch of their files, and at the rate of voice 0");
        if (!named)
            continue;

        for (hz = 8000; hz <= 11025; hz += 3025)
            for (i = 0; i < 2; i++) {
                sink plain = {0};
                tvtts_synth *s = tvtts_create_lang((uint32_t)hz, IN[q].lang);

                /* voice 0 on a synth that none of them was ever on */
                tvtts_set_voice(s, first);
                tvtts_set_pitch(s, 120);
                say(s, " ", &plain);
                sink_free(&plain);
                say(s, IN[q].text[i], &plain);
                tvtts_destroy(s);
                for (k = 0; k < 6; k++) {
                    sink a = {0}, b = {0};

                    s = tvtts_create_lang((uint32_t)hz, IN[q].lang);
                    tvtts_set_voice(s, first + 11 + k);
                    tvtts_set_pitch(s, 120);
                    say(s, IN[q].text[i], &a);
                    if (a.n < 2000 || same(&a, &plain))
                        like++;
                    sink_free(&a);
                    tvtts_set_pitch(s, PITCH[k]);
                    say(s, IN[q].text[i], &a);
                    bad += harsh(&a);
                    sink_free(&a);
                    tvtts_destroy(s);

                    /* and after each of them */
                    s = tvtts_create_lang((uint32_t)hz, IN[q].lang);
                    tvtts_set_voice(s, first + 11 + k);
                    say(s, " ", &b);
                    sink_free(&b);
                    tvtts_set_voice(s, first);
                    tvtts_set_pitch(s, 120);
                    say(s, IN[q].text[i], &b);
                    if (!same(&b, &plain))
                        clean = 0;
                    sink_free(&b);
                }
                sink_free(&plain);
            }
        if (bad != 0)
            printf("    [%ld samples at the limit or jumping]\n", bad);
        check(like == 0, "  each speaks, and not as voice 0 does at the same pitch");
        /* A loud vowel or a breath can swing so far in a sample now and then, as voice 0
         * of Mandarin does 17 times in one sentence; a voice that tears does it by the
         * thousand. */
        check(bad <= 20, "  none of them tears");
        check(clean, "  and none leaves anything behind for the next voice");
    }
}

/*
 * Francisco: the same mechanism on the 1995 Spanish engine.
 *
 * lang/spa/engine/voices.c mirrors src/engine/voices.c rather than sharing it,
 * two generations keep their per-voice data in differently named tables, so
 * each of the three things that can quietly fail -- the voice being named, the
 * tract reaching the synthesizer, IntonLevel reaching the contour -- is worth
 * checking twice.  Francisco is Frank's definition over Pedro.
 */
static void test_es_custom_voices(void)
{
    static const char *const TXT = "Hola, me llamo Francisco.";
    int i, n = tvtts_voice_count(), fran = -1, pedro = -1;

    for (i = 0; i < n; i++) {
        const char *nm = tvtts_voice_name(i);
        if (nm == NULL || strcmp(tvtts_voice_language(i), "es") != 0)
            continue;
        if (strcmp(nm, "Francisco") == 0)
            fran = i;
        else if (strcmp(nm, "Pedro") == 0)
            pedro = i;
    }
    check(fran >= 0, "Francisco is one of the Spanish voices");
    check(pedro >= 0, "and Pedro is still there beside him");
    if (fran < 0 || pedro < 0)
        return;

    /* He is named Francisco, not Frank: a Spanish name among Spanish names,
     * and clear of the Italian engine's Franco. */
    check(strcmp(tvtts_voice_name(fran), "Francisco") == 0,
          "under the name Francisco");
    check(tvtts_voice_pitch(fran) == 72, "his pitch is Frank's 72, not Pedro's");
    check(tvtts_voice_rate(fran) == tvtts_voice_rate(pedro),
          "and what the definition leaves out is Pedro's");

    {
        sink f = {0}, p_same = {0}, p_own = {0};

        say_at("es", fran, tvtts_voice_pitch(fran), WHOLE, TXT, &f);
        /* Pedro moved to Francisco's pitch.  Were Engine_SetVoice still
         * refusing anything past its ten -- silently, as it did -- these two
         * would come out identical. */
        say_at("es", pedro, 72, WHOLE, TXT, &p_same);
        say_at("es", pedro, tvtts_voice_pitch(pedro), WHOLE, TXT,
                &p_own);

        check(f.n > 4000, "Francisco speaks");
        check(!same(&f, &p_own), "and does not sound like Pedro");
        check(!same(&f, &p_same),
              "nor like Pedro moved to the same pitch -- the tract differs too");

        sink_free(&f);
        sink_free(&p_same);
        sink_free(&p_own);
    }

    /* IntonLevel, out of the audio: 0.7 against Pedro's 1.0, both at pitch 72
     * so that only the contour differs. */
    {
        sink f = {0}, p = {0};
        int ef, ep;

        /* (at the engine's own timing, where a vowel is long enough for YIN's window) */
        say_at("es", fran, 72, YIN_EXT & ~TVTTS_EXT_RHYTHM, TXT, &f);
        say_at("es", pedro, 72, YIN_EXT & ~TVTTS_EXT_RHYTHM, TXT, &p);
        ef = yin_excursion(&f);
        ep = yin_excursion(&p);
        printf("    [inton, contour in parts per thousand of period: Francisco "
               "%d, Pedro %d, both at pitch 72]\n", ef, ep);
        check(ef > 0 && ep > 0, "both voices have a contour at pitch 72");
        check(ef * 10 < ep * 9,
              "Francisco's contour reaches less far than Pedro's, as "
              "IntonLevel asks");
        sink_free(&f);
        sink_free(&p);
    }
}

/*
 * Federico: the same mechanism again, on the 1995 Italian engine, which has
 * per-voice tables of its own that Spanish lacks.
 */
static void test_it_custom_voices(void)
{
    static const char *const TXT = "Salve, mi chiamo Federico e parlo italiano.";
    int i, n = tvtts_voice_count(), fed = -1, piero = -1;

    for (i = 0; i < n; i++) {
        const char *nm = tvtts_voice_name(i);
        if (nm == NULL || strcmp(tvtts_voice_language(i), "it") != 0)
            continue;
        if (strcmp(nm, "Federico") == 0)
            fed = i;
        else if (strcmp(nm, "Piero") == 0)
            piero = i;
    }
    if (piero < 0)
        return;                         /* no Italian in this build */
    check(fed >= 0, "Federico is one of the Italian voices");
    if (fed < 0)
        return;
    check(tvtts_voice_pitch(fed) == 72, "his pitch is Frank's 72, not Piero's");
    check(tvtts_voice_rate(fed) == tvtts_voice_rate(piero),
          "and what the definition leaves out is Piero's");

    {
        sink f = {0}, p_same = {0}, p_own = {0};

        say_at("it", fed, tvtts_voice_pitch(fed), WHOLE, TXT, &f);
        say_at("it", piero, 72, WHOLE, TXT, &p_same);
        say_at("it", piero, tvtts_voice_pitch(piero), WHOLE, TXT,
               &p_own);
        check(f.n > 4000, "Federico speaks");
        check(!same(&f, &p_own), "and does not sound like Piero");
        check(!same(&f, &p_same),
              "nor like Piero moved to the same pitch -- the tract differs too");
        /* His lengths are Piero's: were the three tables stage 2 keeps by
         * voice read past their ten entries, they would not be. */
        check(f.n == p_same.n, "and he takes exactly as long over it as Piero");
        sink_free(&f);
        sink_free(&p_same);
        sink_free(&p_own);
    }
    /* IntonLevel, out of the audio.  All sonorants, because his breath over a
     * stop is enough to lose the period to, and at 130 rather than his own 72,
     * from which this engine's contour falls below the 60 Hz the measurement
     * goes down to. */
    {
        static const char *const SUNG =
            "Mamma mia, la luna illumina la mano e il mare lontano.";
        sink f = {0}, p = {0};
        int ef, ep;

        say_at("it", fed, 130, YIN_EXT, SUNG, &f);
        say_at("it", piero, 130, YIN_EXT, SUNG, &p);
        ef = yin_excursion(&f);
        ep = yin_excursion(&p);
        printf("    [inton, contour in parts per thousand of period: Federico "
               "%d, Piero %d, both at pitch 130]\n", ef, ep);
        check(ef > 0 && ep > 0, "both voices have a contour at pitch 130");
        check(ef * 10 < ep * 9,
              "Federico's contour reaches less far than Piero's, as "
              "IntonLevel asks");
        sink_free(&f);
        sink_free(&p);
    }
}

/*
 * TVTTS_EXT_RATE, PITCH and FLOOR on the Italian engine, and the things the
 * original cannot be made to say.
 */
static void test_it_extensions(void)
{
    static const char *const TXT =
        "Uno due tre quattro cinque sei sette otto nove dieci.";
    const unsigned NOR = WHOLE & ~TVTTS_EXT_RATE;
    int i, piero = -1, sergio = -1, lowest = 1000;

    for (i = 0; i < tvtts_voice_count(); i++) {
        if (strcmp(tvtts_voice_language(i), "it") != 0)
            continue;
        if (piero < 0)
            piero = i;
        if (tvtts_voice_pitch(i) < lowest) {
            lowest = tvtts_voice_pitch(i);
            sergio = i;
        }
    }
    if (piero < 0)
        return;

    {
        static const int SAME[] = { 46, 100, 150, 200, 237, 253 };
        int all_same = 1;

        for (i = 0; i < (int)(sizeof SAME / sizeof SAME[0]); i++) {
            sink a = {0}, b = {0};
            say_rate("it", piero, SAME[i], NOR, TXT, &a);
            say_rate("it", piero, SAME[i], WHOLE & ~TVTTS_EXT_FINE, TXT, &b);
            if (!same(&a, &b))
                all_same = 0;
            sink_free(&a);
            sink_free(&b);
        }
        check(all_same, "Italian: up to 253 wpm the rate extension changes nothing");
    }
    {
        static const int STEP[] = { 253, 270, 300, 340, 370, 400 };
        unsigned last = 0;
        int shorter = 1;

        printf("    [Italian rate, samples:");
        for (i = 0; i < (int)(sizeof STEP / sizeof STEP[0]); i++) {
            sink a = {0};
            say_rate("it", piero, STEP[i], WHOLE & ~TVTTS_EXT_FINE, TXT, &a);
            printf(" %d wpm %u%s", STEP[i], (unsigned)a.n,
                   i + 1 < (int)(sizeof STEP / sizeof STEP[0]) ? "," : "]\n");
            if (a.n == 0 || (i > 0 && a.n >= last))
                shorter = 0;
            last = (unsigned)a.n;
            sink_free(&a);
        }
        check(shorter, "Italian: past it each step up in rate is shorter");
    }
    {
        sink off = {0}, on = {0};
        int p_off, p_on;
        static const char *const LOW =
            "La mamma, la luna, la lana, la mela e la mano.";

        check(lowest == 50, "Italian: the lowest voice sits at pitch 50");
        say_at("it", sergio, 50, WHOLE & ~TVTTS_EXT_FLOOR, LOW, &off);
        say_at("it", sergio, 50, WHOLE, LOW, &on);
        p_off = lowest_period(&off, 50);
        p_on = lowest_period(&on, 50);
        printf("    [Italian floor, longest period in samples: off %d, on %d]\n",
               p_off, p_on);
        check(p_on > p_off, "Italian: with the floor lifted the voice reaches lower");
        sink_free(&off);
        sink_free(&on);
    }
    {
        /*
         * Each of these is an access violation in CGRM_IT.DLL: more than
         * fifteen items between commas, a word of a category the tables do not
         * reach, an accent followed by a grave of its own, and a number of more
         * digits than its buffer holds the words for.
         */
        static const char *const BAD[] = {
            "a, b, c, d, e, f, g, h, i, l, m, n, o, p, q, r, s, t, u, v, z.",
            "backspace r",
            "citt\xe0` piccola",
            "\xec" "iioeaiiueiae",
            "9442313383651117390653161846/3",
        };
        int ok = 1;

        for (i = 0; i < (int)(sizeof BAD / sizeof BAD[0]); i++) {
            sink a = {0};
            tvtts_synth *t = tvtts_create_lang(11025, "it");

            tvtts_speak_bytes(t, BAD[i], (uint32_t)strlen(BAD[i]), on_event, &a);
            tvtts_destroy(t);
            if (a.n < 2000)
                ok = 0;
            sink_free(&a);
        }
        check(ok, "Italian: what the original falls over on is spoken");
    }
    tvtts_set_extensions(WHOLE);
}

/* ---- German -------------------------------------------------------------- */

static int de_voice(const char *name)
{
    int i;

    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "de") == 0 &&
            (name == NULL || strcmp(tvtts_voice_name(i), name) == 0))
            return i;
    return -1;
}

/*
 * Frank, who has the same name here as in English; and Marga, which the DLL
 * has and does not offer.
 */
static void test_de_voices(void)
{
    static const char *const TXT = "Guten Tag, ich spreche Deutsch.";
    int frank = de_voice("Frank"), dieter = de_voice("Dieter");
    int marga = de_voice("Marga"), english = -1, i;

    if (dieter < 0)
        return;                         /* no German in this build */
    for (i = 0; i < tvtts_voice_count() && english < 0; i++)
        if (strcmp(tvtts_voice_name(i), "Frank") == 0)
            english = i;
    check(frank >= 0 && marga >= 0, "Frank and Marga are German voices");
    if (frank < 0 || marga < 0)
        return;
    check(english >= 0 && english < frank &&
          strcmp(tvtts_voice_language(english), "en") == 0,
          "and the English Frank is another voice, and first");
    check(tvtts_voice_pitch(frank) == 72 &&
          tvtts_voice_pitch(frank) == tvtts_voice_pitch(english),
          "his pitch is Frank's 72, not Dieter's");
    check(tvtts_voice_rate(frank) == tvtts_voice_rate(dieter),
          "and what the definition leaves out is Dieter's");
    {
        sink f = {0}, d_same = {0}, d_own = {0};

        say_at("de", frank, tvtts_voice_pitch(frank), WHOLE, TXT, &f);
        say_at("de", dieter, 72, WHOLE, TXT, &d_same);
        say_at("de", dieter, tvtts_voice_pitch(dieter), WHOLE, TXT,
               &d_own);
        check(f.n > 4000, "Frank speaks German");
        check(!same(&f, &d_own), "and does not sound like Dieter");
        check(!same(&f, &d_same),
              "nor like Dieter moved to the same pitch -- the tract differs too");
        /* His lengths are Dieter's: were the tables stage 2 keeps by voice read
         * past their ten entries, they would not be. */
        check(f.n == d_same.n, "and he takes exactly as long over it as Dieter");
        sink_free(&f);
        sink_free(&d_same);
        sink_free(&d_own);
    }
    {
        static const char *const SUNG =
            "Mein lieber Mann, wir waren im warmen Sommer am Meer.";
        sink f = {0}, d = {0};
        int ef, ed;

        /* (without Frank's tilt, which has YIN read his periods less evenly than Dieter's; no
         * pitch goes by it) */
        say_at("de", frank, 130, YIN_EXT & ~TVTTS_EXT_SPEAKERS, SUNG, &f);
        say_at("de", dieter, 130, YIN_EXT & ~TVTTS_EXT_SPEAKERS, SUNG, &d);
        ef = yin_excursion(&f);
        ed = yin_excursion(&d);
        printf("    [inton, contour in parts per thousand of period: Frank "
               "%d, Dieter %d, both at pitch 130]\n", ef, ed);
        check(ef > 0 && ed > 0, "both voices have a contour at pitch 130");
        check(ef * 10 < ed * 9,
              "Frank's contour reaches less far than Dieter's, as IntonLevel asks");
        sink_free(&f);
        sink_free(&d);
    }
    {
        sink off = {0}, on = {0}, d = {0};
        int at = tvtts_voice_pitch(marga);

        say_at("de", marga, at, WHOLE & ~TVTTS_EXT_VOICE, TXT, &off);
        say_at("de", marga, at, WHOLE, TXT, &on);
        say_at("de", dieter, at, WHOLE, TXT, &d);
        check(same(&off, &d),
              "without TVTTS_EXT_VOICE choosing Marga only moves the pitch");
        check(!same(&on, &d), "and with it the voice is Marga");
        sink_free(&off);
        sink_free(&on);
        sink_free(&d);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_RATE, PITCH, CONTOUR and FLOOR on the German engine, and the things
 * the original cannot be made to say.
 */
static void test_de_extensions(void)
{
    static const char *const TXT =
        "Eins zwei drei vier f\xfcnf sechs sieben acht neun zehn.";
    static const char *const LOW =
        "Mein lieber Mann, wir waren im warmen Sommer am Meer.";
    const unsigned NOR = WHOLE & ~TVTTS_EXT_RATE;
    int i, dieter = de_voice(NULL), low = -1, lowest = 1000;

    if (dieter < 0)
        return;
    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "de") == 0 &&
            tvtts_voice_pitch(i) < lowest) {
            lowest = tvtts_voice_pitch(i);
            low = i;
        }

    {
        static const int SAME[] = { 46, 100, 150, 200, 237, 253 };
        int all_same = 1;

        for (i = 0; i < (int)(sizeof SAME / sizeof SAME[0]); i++) {
            sink a = {0}, b = {0};
            say_rate("de", dieter, SAME[i], NOR, TXT, &a);
            say_rate("de", dieter, SAME[i], WHOLE & ~TVTTS_EXT_FINE, TXT, &b);
            if (!same(&a, &b))
                all_same = 0;
            sink_free(&a);
            sink_free(&b);
        }
        check(all_same, "German: up to 253 wpm the rate extension changes nothing");
    }
    {
        static const int STEP[] = { 253, 270, 300, 340, 370, 400 };
        unsigned last = 0;
        int shorter = 1;

        printf("    [German rate, samples:");
        for (i = 0; i < (int)(sizeof STEP / sizeof STEP[0]); i++) {
            sink a = {0};
            say_rate("de", dieter, STEP[i], WHOLE & ~TVTTS_EXT_FINE, TXT, &a);
            printf(" %d wpm %u%s", STEP[i], (unsigned)a.n,
                   i + 1 < (int)(sizeof STEP / sizeof STEP[0]) ? "," : "]\n");
            if (a.n == 0 || (i > 0 && a.n >= last))
                shorter = 0;
            last = (unsigned)a.n;
            sink_free(&a);
        }
        check(shorter, "German: past it each step up in rate is shorter");
    }
    {
        sink off = {0}, on = {0};
        int p_off, p_on;

        printf("    [German: the lowest voice is %s, at %d]\n",
               tvtts_voice_name(low), lowest);
        say_at("de", low, 50, WHOLE & ~TVTTS_EXT_FLOOR, LOW, &off);
        say_at("de", low, 50, WHOLE, LOW, &on);
        p_off = lowest_period(&off, 50);
        p_on = lowest_period(&on, 50);
        printf("    [German floor, longest period in samples: off %d, on %d]\n",
               p_off, p_on);
        check(p_on > p_off, "German: with the floor lifted the voice reaches lower");
        sink_free(&off);
        sink_free(&on);
    }
    {
        sink a = {0}, b = {0}, c = {0}, d = {0};
        const unsigned NOC = WHOLE & ~TVTTS_EXT_CONTOUR;

        say_at("de", dieter, 420, NOC & ~TVTTS_EXT_PITCH, LOW, &a);
        say_at("de", dieter, 480, NOC & ~TVTTS_EXT_PITCH, LOW, &b);
        say_at("de", dieter, 420, NOC, LOW, &c);
        say_at("de", dieter, 480, NOC, LOW, &d);
        printf("    [German ceiling, median Hz at pitch 420 and 480: off %d %d, "
               "on %d %d]\n", median_hz(&a), median_hz(&b), median_hz(&c),
               median_hz(&d));
        check(!same(&c, &a), "German: above 400 the pitch extension is heard");
        check(median_hz(&d) > median_hz(&b) + 20,
              "German: and with it the voice goes higher");
        sink_free(&a);
        sink_free(&b);
        sink_free(&c);
        sink_free(&d);
    }
    {
        sink off160 = {0}, off300 = {0}, on160 = {0}, on300 = {0};
        sink r1 = {0}, r2 = {0};
        const unsigned NOC = WHOLE & ~TVTTS_EXT_CONTOUR;
        int a, b, c, d;

        say_at("de", dieter, 85, NOC, LOW, &r1);
        say_at("de", dieter, 85, WHOLE, LOW, &r2);
        check(same(&r1, &r2), "German: at 85 the contour extension changes nothing");
        say_at("de", dieter, 160, NOC, LOW, &off160);
        say_at("de", dieter, 300, NOC, LOW, &off300);
        say_at("de", dieter, 160, WHOLE, LOW, &on160);
        say_at("de", dieter, 300, WHOLE, LOW, &on300);
        a = excursion(&off160, 160);
        b = excursion(&off300, 300);
        c = excursion(&on160, 160);
        d = excursion(&on300, 300);
        printf("    [German contour, parts per thousand of period: "
               "off %d->%d, on %d->%d, pitch 160->300]\n", a, b, c, d);
        check(b * 4 < a * 3,
              "German: without it the contour collapses as the pitch rises");
        check(d > b * 2, "German: with it the contour at 300 reaches twice as far");
        sink_free(&off160);
        sink_free(&off300);
        sink_free(&on160);
        sink_free(&on300);
        sink_free(&r1);
        sink_free(&r2);
    }
    {
        /* Each of these is an access violation in CGRM_DE.DLL. */
        static const char *const BAD[] = {
            "B22leoneilendslenvorerstOgn\xe4" "cstenelnspromitlselnverspricht "
            "shedskus ampagnemn\xfcsShedltun1m:erefseleGtr\xf6stet(#...gelfl\xf6n"
            "thihubentsringtskio hasxil",
            "urehtzwe\xe4khedsugHustr18isdireesda\xdf" "00165326ikkonstllationeten"
            "58144erlinersloakreditvukfodhetc\xfc lerkonstittionel\xfc\xdf" "cen",
            "Fr1602241278nagerspeatakinresorszuletzteonomGrapb\xdf" "erhean LDDV"
            "(ectji\xdfxecto ebruar",
        };
        int ok = 1;

        for (i = 0; i < (int)(sizeof BAD / sizeof BAD[0]); i++) {
            sink a = {0};
            tvtts_synth *t = tvtts_create_lang(11025, "de");

            tvtts_speak_bytes(t, BAD[i], (uint32_t)strlen(BAD[i]), on_event, &a);
            tvtts_destroy(t);
            if (a.n < 2000)
                ok = 0;
            sink_free(&a);
        }
        check(ok, "German: what the original falls over on is spoken");
    }
    tvtts_set_extensions(WHOLE);
}

/* ---- French -------------------------------------------------------------- */

static int fr_voice(const char *name)
{
    int i;

    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "fr") == 0 &&
            (name == NULL || strcmp(tvtts_voice_name(i), name) == 0))
            return i;
    return -1;
}

/* Fabrice, who is Frank; and the names that are not ASCII. */
static void test_fr_voices(void)
{
    static const char *const TXT = "Bonjour, je parle fran\xe7" "ais.";
    int fabrice = fr_voice("Fabrice"), didier = fr_voice("Didier");

    if (didier < 0)
        return;                         /* no French in this build */
    check(fabrice >= 0 && fr_voice("J\xc3\xa9r\xc3\xb4me") >= 0 &&
          fr_voice("Fran\xc3\xa7ois") >= 0,
          "Fabrice is a French voice, and names with accents are UTF-8");
    if (fabrice < 0)
        return;
    check(tvtts_voice_pitch(fabrice) == 72,
          "Fabrice's pitch is Frank's 72, not Didier's");
    check(tvtts_voice_rate(fabrice) == tvtts_voice_rate(didier),
          "and what the definition leaves out is Didier's");
    {
        sink f = {0}, d_same = {0}, d_own = {0};

        say_at("fr", fabrice, tvtts_voice_pitch(fabrice), WHOLE, TXT, &f);
        say_at("fr", didier, 72, WHOLE, TXT, &d_same);
        say_at("fr", didier, tvtts_voice_pitch(didier), WHOLE, TXT,
               &d_own);
        check(f.n > 4000, "Fabrice speaks French");
        check(!same(&f, &d_own), "and does not sound like Didier");
        check(!same(&f, &d_same),
              "nor like Didier moved to the same pitch -- the tract differs too");
        check(f.n == d_same.n, "and he takes exactly as long over it as Didier");
        sink_free(&f);
        sink_free(&d_same);
        sink_free(&d_own);
    }
    {
        static const char *const SUNG =
            "Mon ami Mario nous a menes au moulin, en lui en parlant.";
        sink f = {0}, d = {0};
        int ef, ed;

        say_at("fr", fabrice, 130, YIN_EXT, SUNG, &f);
        say_at("fr", didier, 130, YIN_EXT, SUNG, &d);
        ef = yin_excursion(&f);
        ed = yin_excursion(&d);
        printf("    [inton, contour in parts per thousand of period: Fabrice "
               "%d, Didier %d, both at pitch 130]\n", ef, ed);
        check(ef > 0 && ed > 0, "both voices have a contour at pitch 130");
        check(ef * 10 < ed * 9,
              "Fabrice's contour reaches less far than Didier's, as IntonLevel asks");
        sink_free(&f);
        sink_free(&d);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * Marks in the engines of 1995, where stage 4 is what reaches one.  They never came
 * back at all until this looked; and the last of these is past where the numbering
 * of the tracks starts again.
 */
static void test_1995_marks(void)
{
    static const char *const LANG[] = { "es", "it", "de", "fr" };
    static char text[2400];
    int l, i;

    for (l = 0; l < 4; l++) {
        sink a = {0};
        tvtts_synth *t = tvtts_create_lang(11025, LANG[l]);
        int in_order = 1, apart = 1;
        char what[80];

        if (t == NULL)
            continue;
        text[0] = 0;
        for (i = 1; i <= 24; i++) {
            char m[16];

            tvtts_mark_sequence(m, sizeof m, (uint32_t)i);
            strcat(text, m);
            strcat(text, "Da me la mano per favore, Mario Martinez. ");
        }
        tvtts_speak_bytes(t, text, (uint32_t)strlen(text), on_event, &a);
        tvtts_destroy(t);
        for (i = 0; i < a.marks && i < MAX_MARKS; i++)
            if (a.mark[i] != (uint32_t)i + 1)
                in_order = 0;
        /* each sentence is the same, and so is as far on from the one before */
        for (i = 2; i < a.marks && i < MAX_MARKS; i++) {
            int step = (int)(a.mark_pos[i] - a.mark_pos[i - 1]);
            int was = (int)(a.mark_pos[i - 1] - a.mark_pos[i - 2]);

            if (step < 11025 || step > was + was / 4 || was > step + step / 4)
                apart = 0;
        }
        sprintf(what, "%s: all the marks come back, in order", LANG[l]);
        check(a.marks == 24 && in_order, what);
        sprintf(what, "%s: each where its sentence is", LANG[l]);
        check(apart && a.marks == 24 && a.mark_pos[0] < 11025 &&
              a.mark_pos[23] > 11025u * 30 && a.mark_pos[23] < a.n, what);
        sink_free(&a);
    }
}

/*
 * TVTTS_EXT_RATE, PITCH, CONTOUR and FLOOR on the French engine, and the things
 * the original cannot be made to say.
 */
static void test_fr_extensions(void)
{
    static const char *const TXT =
        "Un deux trois quatre cinq six sept huit neuf dix.";
    static const char *const LOW =
        "Mon ami Mario nous a menes au moulin, en lui en parlant.";
    const unsigned NOR = WHOLE & ~TVTTS_EXT_RATE;
    int i, didier = fr_voice(NULL), low = -1, lowest = 1000;

    if (didier < 0)
        return;
    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "fr") == 0 &&
            tvtts_voice_pitch(i) < lowest) {
            lowest = tvtts_voice_pitch(i);
            low = i;
        }

    {
        static const int SAME[] = { 46, 100, 150, 200, 237, 253 };
        int all_same = 1;

        for (i = 0; i < (int)(sizeof SAME / sizeof SAME[0]); i++) {
            sink a = {0}, b = {0};
            say_rate("fr", didier, SAME[i], NOR, TXT, &a);
            say_rate("fr", didier, SAME[i], WHOLE & ~TVTTS_EXT_FINE, TXT, &b);
            if (!same(&a, &b))
                all_same = 0;
            sink_free(&a);
            sink_free(&b);
        }
        check(all_same, "French: up to 253 wpm the rate extension changes nothing");
    }
    {
        static const int STEP[] = { 253, 270, 300, 340, 370, 400 };
        unsigned last = 0;
        int shorter = 1;

        printf("    [French rate, samples:");
        for (i = 0; i < (int)(sizeof STEP / sizeof STEP[0]); i++) {
            sink a = {0};
            say_rate("fr", didier, STEP[i], WHOLE & ~TVTTS_EXT_FINE, TXT, &a);
            printf(" %d wpm %u%s", STEP[i], (unsigned)a.n,
                   i + 1 < (int)(sizeof STEP / sizeof STEP[0]) ? "," : "]\n");
            /* (at the last every sound is as short as the engine can have one) */
            if (a.n == 0 || (i > 0 && (STEP[i] < 400 ? a.n >= last : a.n > last)))
                shorter = 0;
            last = (unsigned)a.n;
            sink_free(&a);
        }
        check(shorter, "French: past it each step up in rate is shorter");
    }
    {
        sink off = {0}, on = {0};
        int p_off, p_on;

        printf("    [French: the lowest voice is %s, at %d]\n",
               tvtts_voice_name(low), lowest);
        say_at("fr", low, 50, WHOLE & ~TVTTS_EXT_FLOOR, LOW, &off);
        say_at("fr", low, 50, WHOLE, LOW, &on);
        p_off = lowest_period(&off, 50);
        p_on = lowest_period(&on, 50);
        printf("    [French floor, longest period in samples: off %d, on %d]\n",
               p_off, p_on);
        check(p_on > p_off, "French: with the floor lifted the voice reaches lower");
        sink_free(&off);
        sink_free(&on);
    }
    {
        sink a = {0}, b = {0}, c = {0}, d = {0};
        const unsigned NOC = WHOLE & ~TVTTS_EXT_CONTOUR;

        say_at("fr", didier, 260, NOC & ~TVTTS_EXT_PITCH, LOW, &a);
        say_at("fr", didier, 320, NOC & ~TVTTS_EXT_PITCH, LOW, &b);
        say_at("fr", didier, 260, NOC, LOW, &c);
        say_at("fr", didier, 320, NOC, LOW, &d);
        printf("    [French ceiling, median Hz at pitch 260 and 320: off %d %d, "
               "on %d %d]\n", median_hz(&a), median_hz(&b), median_hz(&c),
               median_hz(&d));
        check(!same(&c, &a), "French: above 240 the pitch extension is heard");
        check(median_hz(&d) > median_hz(&b) + 20,
              "French: and with it the voice goes higher");
        sink_free(&a);
        sink_free(&b);
        sink_free(&c);
        sink_free(&d);
    }
    {
        sink off160 = {0}, off300 = {0}, on160 = {0}, on300 = {0};
        sink r1 = {0}, r2 = {0};
        const unsigned NOC = WHOLE & ~TVTTS_EXT_CONTOUR;
        int a, b, c, d;

        say_at("fr", didier, 85, NOC, LOW, &r1);
        say_at("fr", didier, 85, WHOLE, LOW, &r2);
        check(same(&r1, &r2), "French: at 85 the contour extension changes nothing");
        say_at("fr", didier, 160, NOC, LOW, &off160);
        say_at("fr", didier, 300, NOC, LOW, &off300);
        say_at("fr", didier, 160, WHOLE, LOW, &on160);
        say_at("fr", didier, 300, WHOLE, LOW, &on300);
        a = excursion(&off160, 160);
        b = excursion(&off300, 300);
        c = excursion(&on160, 160);
        d = excursion(&on300, 300);
        printf("    [French contour, parts per thousand of period: "
               "off %d->%d, on %d->%d, pitch 160->300]\n", a, b, c, d);
        check(b * 4 < a * 3,
              "French: without it the contour collapses as the pitch rises");
        check(d > b * 2, "French: with it the contour at 300 reaches twice as far");
        sink_free(&off160);
        sink_free(&off300);
        sink_free(&on160);
        sink_free(&on300);
        sink_free(&r1);
        sink_free(&r2);
    }
    {
        /* Each of these is an access violation in CGRM_FR.DLL, or goes on for
         * ever: a pitch of nought, a phrase with no vowel in it, and phonemes that
         * are not. */
        static const char *const BAD[] = {
            "Bonjour. \x1b[;p Comment allez-vous ?",
            "Bonjour. (\x1b[.t Comment allez-vous ?",
            "Bonjour. \x1b[1IbaXba\xe9.\x1b[0I Comment allez-vous ?",
            "Bonjour. \x1b[1I 2,\x1b[0I Comment allez-vous ?",
            "Bonjour. Comment allez-vous ? \x1b[6fLe. \x1b[r",
        };
        int ok = 1;

        for (i = 0; i < (int)(sizeof BAD / sizeof BAD[0]); i++) {
            sink a = {0};
            tvtts_synth *t = tvtts_create_lang(11025, "fr");

            tvtts_speak_bytes(t, BAD[i], (uint32_t)strlen(BAD[i]), on_event, &a);
            tvtts_destroy(t);
            if (a.n < 8000)
                ok = 0;
            sink_free(&a);
        }
        check(ok, "French: what the original falls over on is spoken");
    }
    {
        /* Letters that are all Roman numerals and are not one, or are one with an
         * e after it, are spoken as whatever is on the stack of the original. */
        static const char *const PAIR[][2] = {
            { "Le XXe si\xe8" "cle.", "Le vingti\xe8me si\xe8" "cle." },
            { "Le XIXe si\xe8" "cle.", "Le XI Xe si\xe8" "cle." },
            { "Un DVD.", "Un D V D." },
            { "Louis De Gaulle.", "Louis de Gaulle." },
        };
        int ok = 1;

        for (i = 0; i < (int)(sizeof PAIR / sizeof PAIR[0]); i++) {
            sink a = {0}, b = {0};

            say_at("fr", didier, 75, WHOLE, PAIR[i][0], &a);
            say_at("fr", didier, 75, WHOLE, PAIR[i][1], &b);
            if (!same(&a, &b)) {
                printf("    [%s]\n", PAIR[i][1]);
                ok = 0;
            }
            sink_free(&a);
            sink_free(&b);
        }
        check(ok, "French: and what it takes for a Roman numeral and is not");
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_RATE on the Spanish engine, which never had it until now.
 *
 * Engine_SetSpeed hands (wpm - 46) >> 3 to three tables of 26, 24 and 16 rows,
 * and the index reaches 44 at 400 wpm, so the original reads off the end of all
 * three.  What that does is not a graceful slowdown: at 254 wpm it comes out
 * *longer* than at 253, and by 300 the phoneme percentage it lands on leaves a
 * whole sentence taking a tenth of a second -- the engine, in effect, refusing
 * to speak.
 */
static void test_es_rate(void)
{
    static const char *const TXT =
        "Uno dos tres cuatro cinco seis siete ocho nueve diez.";
    const unsigned NOR = WHOLE & ~TVTTS_EXT_RATE;
    const char *es = NULL;
    int i, pedro = -1;

    for (i = 0; i < tvtts_language_count(); i++)
        if (strcmp(tvtts_language(i), "es") == 0)
            es = tvtts_language(i);
    if (es == NULL)
        return;
    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "es") == 0 && pedro < 0)
            pedro = i;
    if (pedro < 0)
        return;

    /*
     * Every row the phoneme table actually has is untouched.  That table is 24
     * rows where English's is 26, so the range this holds over is 46..237 wpm
     * rather than 46..253; above it the original was already reading past the
     * end, which is the thing being fixed rather than behaviour to preserve.
     */
    {
        static const int SAME[] = { 46, 100, 150, 200, 230, 237 };
        int all_same = 1;

        for (i = 0; i < (int)(sizeof SAME / sizeof SAME[0]); i++) {
            sink a = {0}, b = {0};
            say_rate(es, pedro, SAME[i], NOR, TXT, &a);
            say_rate(es, pedro, SAME[i], WHOLE & ~TVTTS_EXT_FINE, TXT, &b);
            if (!same(&a, &b))
                all_same = 0;
            sink_free(&a);
            sink_free(&b);
        }
        check(all_same, "up to 237 wpm the rate extension changes nothing");
    }

    /* Past them it stops breaking and starts going faster. */
    {
        sink off253 = {0}, off400 = {0};
        sink on253 = {0}, on300 = {0}, on400 = {0};

        say_rate(es, pedro, 253, NOR, TXT, &off253);
        say_rate(es, pedro, 400, NOR, TXT, &off400);
        say_rate(es, pedro, 253, WHOLE, TXT, &on253);
        say_rate(es, pedro, 300, WHOLE, TXT, &on300);
        say_rate(es, pedro, 400, WHOLE, TXT, &on400);

        printf("    [rate, samples at 253/300/400 wpm: off %u/-/%u, "
               "on %u/%u/%u]\n",
               (unsigned)off253.n, (unsigned)off400.n,
               (unsigned)on253.n, (unsigned)on300.n, (unsigned)on400.n);

        /* the fault: the top of the range says almost nothing at all */
        check(off400.n * 8 < off253.n,
              "without it the top of the range barely speaks");
        /* and the fix: it speaks, and it speaks faster */
        check(on400.n * 8 > off253.n, "with it the top of the range speaks");
        check(on400.n < on300.n && on300.n < on253.n,
              "and each step up in rate is genuinely shorter");

        sink_free(&off253);
        sink_free(&off400);
        sink_free(&on253);
        sink_free(&on300);
        sink_free(&on400);
    }

    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_FLOOR: the bottom of the Spanish engine's range.
 *
 * That engine calls a pitch track under 60 an error and puts 65 in its place --
 * a low C, and audibly where its bottom stops.  English has no such check, and
 * Stage 2 has already clamped the track to 50, so nothing needs it.
 *
 * Jorge is the case: the lowest Spanish voice, pitch 50, the same as English's
 * Sidney, and only one of the two could reach it.
 */
static void test_pitch_floor(void)
{
    /* Long and sonorant, so the contour has room to fall at the end of a
     * phrase, which is the only place the bottom of it is reached. */
    static const char *const TXT =
        "Mama mia, mama mia, la luna llena la mano, mama mia.";
    const char *es = NULL;
    int i, jorge = -1, lowest = 1000;

    for (i = 0; i < tvtts_language_count(); i++)
        if (strcmp(tvtts_language(i), "es") == 0)
            es = tvtts_language(i);
    if (es == NULL)
        return;
    /* found by its pitch rather than by name, since what matters is that it
     * is the one sitting at the bottom of the range */
    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "es") == 0 &&
            tvtts_voice_pitch(i) < lowest) {
            lowest = tvtts_voice_pitch(i);
            jorge = i;
        }
    check(jorge >= 0 && lowest == 50,
          "the lowest Spanish voice sits at pitch 50");
    if (jorge < 0)
        return;

    {
        sink off = {0}, on = {0}, hi_off = {0}, hi_on = {0};
        int p_off, p_on;

        say_at(es, jorge, 50, WHOLE & ~TVTTS_EXT_FLOOR, TXT, &off);
        say_at(es, jorge, 50, WHOLE, TXT, &on);
        p_off = lowest_period(&off, 50);
        p_on = lowest_period(&on, 50);
        printf("    [floor, longest period in samples: off %d, on %d "
               "(= %d Hz and %d Hz)]\n",
               p_off, p_on, p_off ? 11025 / p_off : 0, p_on ? 11025 / p_on : 0);

        check(!same(&off, &on), "the extension changes the low end");
        check(p_off > 0 && p_on > 0, "both renderings have a lowest note");
        check(p_on > p_off * 11 / 10, "with it the voice reaches lower");

        /*
         * And where the engine never goes near the substitution, it changes
         * nothing -- which is what says this lifts a limit rather than
         * retuning the voice.  At pitch 150 the contour stays far above 60.
         */
        say_at(es, jorge, 150, WHOLE & ~TVTTS_EXT_FLOOR, TXT, &hi_off);
        say_at(es, jorge, 150, WHOLE, TXT, &hi_on);
        check(same(&hi_off, &hi_on),
              "well above it the extension changes nothing at all");

        sink_free(&off);
        sink_free(&on);
        sink_free(&hi_off);
        sink_free(&hi_on);
    }

    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_CONTOUR: the Spanish engine's intonation as the pitch moves.
 *
 * That engine adds fixed numbers of hertz to the base pitch to make its
 * contour, so raising the pitch shrinks the interval the contour spans and the
 * voice goes flat.  The extension scales the excursion by the pitch against
 * the voice's own, which is the shape the 1997 English engine has.
 *
 * Three things are checked, and the middle one is the point: that the audio
 * really does move further, rather than the flag merely reading back as set.
 */
static void test_contour(void)
{
    static const char *const TXT = "Mala mala mala, mala mala mala.";
    const char *es = NULL;
    int i, pedro = -1;

    for (i = 0; i < tvtts_language_count(); i++)
        if (strcmp(tvtts_language(i), "es") == 0)
            es = tvtts_language(i);
    if (es == NULL)
        return;                         /* no Spanish in this build */
    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "es") == 0 && pedro < 0)
            pedro = i;
    if (pedro < 0)
        return;

    /*
     * The contour must not depend on which voice is speaking.  Neither engine's
     * does -- nothing in either Stage2_Contour reads the voice, and English's
     * g_voice_pitch_scale is 32766 for all ten -- so at one pitch every voice
     * has to be affected the same way.  An earlier version of this extension
     * scaled against each voice's own pitch and broke exactly that: Josefa and
     * Carlos, the two highest, came out flattest at a shared pitch and their
     * centre moved with it.
     *
     * Two things say it is voice-independent now.  At the reference pitch, 85,
     * the scale is one and every voice is byte-identical either way; away from
     * it, every voice changes, so none is being quietly left alone.
     */
    {
        int same_at_ref = 1, changed_away = 1, own_same = 1, tested = 0, n_es = 0;

        /* However many Spanish voices there are -- the DLL's ten and any of
         * OpenTV's own -- the loop below has to cover all of them, so the count
         * is taken rather than written down. */
        for (i = 0; i < tvtts_voice_count(); i++)
            if (strcmp(tvtts_voice_language(i), "es") == 0)
                n_es++;

        for (i = 0; i < tvtts_voice_count(); i++) {
            sink a = {0}, b = {0}, c = {0}, d = {0};

            if (strcmp(tvtts_voice_language(i), "es") != 0)
                continue;
            say_at(es, i, 85, WHOLE & ~TVTTS_EXT_CONTOUR, TXT, &a);
            say_at(es, i, 85, WHOLE, TXT, &b);
            if (!same(&a, &b))
                same_at_ref = 0;

            say_at(es, i, 300, WHOLE & ~TVTTS_EXT_CONTOUR, TXT, &c);
            say_at(es, i, 300, WHOLE, TXT, &d);
            /* but OpenTV's own, whose contour is a ratio of its pitch either way */
            if (tested >= 10)
                own_same = own_same && same(&c, &d);
            else if (same(&c, &d))
                changed_away = 0;

            tested++;
            sink_free(&a);
            sink_free(&b);
            sink_free(&c);
            sink_free(&d);
        }
        check(tested == n_es && n_es >= 10,
              "every Spanish voice was tried, the DLL's ten at least");
        check(same_at_ref,
              "at the reference pitch every voice is byte-identical either way");
        check(changed_away,
              "away from it every one of the DLL's is affected, none left behind");
        check(own_same, "and OpenTV's own are not, who need no help");
    }

    /*
     * Moved off that pitch it does change, and changes in the direction
     * claimed: the contour reaches further.  Measured out of the audio.
     */
    {
        sink off160 = {0}, off300 = {0}, on160 = {0}, on300 = {0};
        int eoff160, eoff300, eon160, eon300;
        const unsigned NOC = WHOLE & ~TVTTS_EXT_CONTOUR;

        say_at(es, pedro, 160, NOC, TXT, &off160);
        say_at(es, pedro, 300, NOC, TXT, &off300);
        say_at(es, pedro, 160, WHOLE, TXT, &on160);
        say_at(es, pedro, 300, WHOLE, TXT, &on300);

        eoff160 = excursion(&off160, 160);
        eoff300 = excursion(&off300, 300);
        eon160 = excursion(&on160, 160);
        eon300 = excursion(&on300, 300);
        printf("    [contour, parts per thousand of period: "
               "off %d->%d, on %d->%d, pitch 160->300]\n",
               eoff160, eoff300, eon160, eon300);

        check(!same(&off300, &on300),
              "above its own pitch the extension changes the audio");
        check(eoff160 > 0 && eon300 > 0, "both renderings have a contour");
        /* the bug: the original's excursion shrinks as the pitch climbs */
        check(eoff300 * 4 < eoff160 * 3,
              "without it the contour collapses as the pitch rises");
        /*
         * The fix: it keeps a much larger share of its range.  Not all of it,
         * and the reason is worth knowing -- at 300 the widened contour now
         * reaches the 0x1f4 ceiling and has its peaks taken off, which is the
         * same limit the English engine runs into and not a failure of the
         * scaling.  Below the ceiling the ratio is held exactly, since the
         * excursion and the pitch are multiplied by the same number.
         */
        check(eon300 * eoff160 > eoff300 * eon160,
              "with it far more of the range survives the climb");
        check(eon300 > eoff300 * 2,
              "and at a raised pitch it reaches more than twice as far");

        sink_free(&off160);
        sink_free(&off300);
        sink_free(&on160);
        sink_free(&on300);
    }

    tvtts_set_extensions(WHOLE);
}

static void test_pitch_ceiling(void)
{
    static const char *const TXT = "Hola, buenos dias. Que tal?";
    tvtts_synth *s;
    sink lo = {0}, mid = {0}, hi = {0}, flat1 = {0}, flat2 = {0};
    const char *es = NULL;
    int i, josefa = -1;

    for (i = 0; i < tvtts_language_count(); i++)
        if (strcmp(tvtts_language(i), "es") == 0)
            es = tvtts_language(i);
    if (es == NULL)
        return;                 /* no Spanish in this build */
    /* Voices are numbered across the languages, so Josefa is not voice 8 but
     * the ninth Spanish one; found rather than counted, so that adding a
     * language ahead of Spanish would not quietly test Wanda instead. */
    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), "es") == 0 &&
            strcmp(tvtts_voice_name(i), "Josefa") == 0)
            josefa = i;
    check(josefa >= 0, "Josefa is one of the voices");
    if (josefa < 0)
        return;

    /* With the original's ceiling, two pitches above it give the same audio:
     * the contour is flat at the ceiling either way. */
    tvtts_set_extensions(0);
    s = tvtts_create_lang(11025, es);
    tvtts_set_pitch(s, 260);
    say(s, TXT, &flat1);
    tvtts_set_pitch(s, 400);
    say(s, TXT, &flat2);
    check(same(&flat1, &flat2),
          "the 1995 ceiling makes two pitches above it sound the same");
    tvtts_destroy(s);

    /* With the extension they differ, and a pitch under the old ceiling is
     * untouched -- the flag lifts a limit rather than changing the voice. */
    tvtts_set_extensions(WHOLE);
    s = tvtts_create_lang(11025, es);
    tvtts_set_pitch(s, 100);
    say(s, TXT, &lo);
    tvtts_set_pitch(s, 260);
    say(s, TXT, &mid);
    tvtts_set_pitch(s, 400);
    say(s, TXT, &hi);
    check(!same(&mid, &hi), "with TVTTS_EXT_PITCH they do not");
    check(!same(&lo, &mid), "and the range below is still a range");
    tvtts_destroy(s);

    /*
     * A pitch the old ceiling never reached is the same either way, which is
     * what says the flag lifts a limit and changes nothing else.
     *
     * TVTTS_EXT_PITCH on its own, not the whole mask: TVTTS_EXT_CONTOUR is
     * also about this engine's pitch and does change the audio at 100, since
     * 100 is not the voice's own pitch.  test_contour checks that one.
     */
    {
        sink a = {0}, b = {0};

        tvtts_set_extensions(0);
        s = tvtts_create_lang(11025, es);
        tvtts_set_pitch(s, 100);
        say(s, TXT, &a);
        tvtts_destroy(s);
        tvtts_set_extensions(TVTTS_EXT_PITCH);
        s = tvtts_create_lang(11025, es);
        tvtts_set_pitch(s, 100);
        say(s, TXT, &b);
        tvtts_destroy(s);
        check(same(&a, &b),
              "and below the old ceiling the extension changes nothing");
        sink_free(&a);
        sink_free(&b);
    }

    /*
     * Josefa, the voice the ceiling silenced.  Her own pitch is 208, above the
     * 1995 ceiling, so with the original she sounds the same as any higher pitch
     * would -- her contour has nowhere to move.
     *
     * A voice number does not carry its pitch: the engine keeps a default per
     * voice and the caller applies it, which is what tvtts_voice_pitch is for and
     * what the NVDA driver does.  So the pitch is set here too, or this would be
     * testing Pedro's 85 under Josefa's name.
     */
    {
        sink j1 = {0}, j2 = {0}, j3 = {0};

        check(tvtts_voice_pitch(josefa) > 200,
              "Josefa's pitch is above the 1995 ceiling");

        tvtts_set_extensions(0);
        s = tvtts_create_lang(11025, es);
        tvtts_set_voice(s, josefa);
        tvtts_set_pitch(s, tvtts_voice_pitch(josefa));
        say(s, TXT, &j1);
        tvtts_set_pitch(s, 300);
        say(s, TXT, &j2);
        check(same(&j1, &j2),
              "so the 1995 engine gives her the same audio as a higher pitch");
        tvtts_destroy(s);

        tvtts_set_extensions(WHOLE);
        s = tvtts_create_lang(11025, es);
        tvtts_set_voice(s, josefa);
        tvtts_set_pitch(s, tvtts_voice_pitch(josefa));
        say(s, TXT, &j3);
        check(!same(&j1, &j3), "and the extension gives her a contour again");
        tvtts_destroy(s);
        sink_free(&j1);
        sink_free(&j2);
        sink_free(&j3);
    }

    sink_free(&lo);
    sink_free(&mid);
    sink_free(&hi);
    sink_free(&flat1);
    sink_free(&flat2);
    tvtts_set_extensions(WHOLE);
}

static void test_voices(void)
{
    int n = tvtts_voice_count(), i, distinct = 1, named = 1;
    sink a, b;
    tvtts_synth *s;

    /* Every language keeps its ten stock voices.  Test each language rather
     * than a pooled count, which could hide an empty roster behind another
     * language's extras. */
    {
        int lang, ok = 1;
        for (lang = 0; lang < tvtts_language_count(); lang++) {
            const char *code = tvtts_language(lang);
            int count = 0;
            for (i = 0; i < n; i++) {
                const char *vl = tvtts_voice_language(i);
                if (vl != NULL && strcmp(vl, code) == 0)
                    count++;
            }
            if (count < 10)
                ok = 0;
        }
        check(ok, "each language has voices; decompiled stock rosters retained");
    }
    for (i = 0; i < n; i++) {
        const char *nm = tvtts_voice_name(i);
        int j;

        if (nm == NULL || nm[0] == 0)
            named = 0;
        /* within a language: there is a Frank in English and one in German */
        for (j = 0; j < i; j++)
            if (nm && tvtts_voice_name(j) && !strcmp(nm, tvtts_voice_name(j)) &&
                !strcmp(tvtts_voice_language(i), tvtts_voice_language(j)))
                distinct = 0;
    }
    check(named, "every voice has a name");
    check(distinct, "the names are distinct within each language");
    {
        /* The order the engine registers them in, which is not the order the
         * strings sit in memory.  Peter and Grandpa Amos land in the same
         * place under either order, so checking only those would have missed
         * the whole thing -- and did. */
        static const char *const want_en[10] = {
            "Peter", "Sidney", "Eager Eddie", "Deep Douglas", "Biff",
            "Grandpa Amos", "Melvin", "Alex", "Wanda", "Julia"
        };
        /* Spanish's, in the order 0x1000830e registers them, which is likewise
         * not the order they sit in memory.  Ezequiel is the 120 wpm voice,
         * which is the slot English gives Grandpa Amos. */
        static const char *const want_es[10] = {
            "Pedro", "Jorge", "Ricardo", "Paco", "Luis",
            "Ezequiel", "Rogelio", "Carlos", "Josefa", "Isabel"
        };
        int ok = 1;

        for (i = 0; i < 10; i++)
            if (tvtts_voice_name(i) == NULL ||
                strcmp(tvtts_voice_name(i), want_en[i]) != 0)
                ok = 0;
        check(ok, "the English voices are named in the engine's own order");
        {
            /* The order SAPI 4 lists Centigram's languages in, and what is not
             * Centigram's after them. */
            static const char *const want[] = {
                "en", "de", "fr", "es", "it", "en-GB", "zh"
            };
            int k = 0, l;

            for (l = 0; l < tvtts_language_count(); l++) {
                while (k < 7 && strcmp(want[k], tvtts_language(l)) != 0)
                    k++;
                if (k++ >= 7)
                    break;
            }
            check(l == tvtts_language_count(),
                  "the languages are in SAPI 4's order, with OpenTV's own last");
            if (l == 7) {
                ok = 1;
                for (i = 0; i < n; i++)
                    if (strcmp(tvtts_voice_language(i), want[i / 17]) != 0)
                        ok = 0;
                check(ok && n == 119, "and the voices are, seventeen to each");
            }
            ok = 1;
        }
        if (tvtts_language_count() > 1) {
            /* Where Spanish starts is found rather than assumed: it was 10
             * until Kit was added to English ahead of it. */
            int es_base = -1;

            for (i = 0; i < n && es_base < 0; i++)
                if (strcmp(tvtts_voice_language(i), "es") == 0)
                    es_base = i;
            ok = es_base >= 0;
            for (i = 0; ok && i < 10; i++)
                if (tvtts_voice_name(es_base + i) == NULL ||
                    strcmp(tvtts_voice_name(es_base + i), want_es[i]) != 0)
                    ok = 0;
            check(ok || es_base < 0, "and so are the Spanish ones");
        }
        {
            static const char *const want_it[11] = {
                "Piero", "Sergio", "Giorgio", "Mauro", "Massimo", "Armando",
                "Enzo", "Franco", "Grazia", "Licia", "Federico"
            };
            int it_base = -1;

            for (i = 0; i < n && it_base < 0; i++)
                if (strcmp(tvtts_voice_language(i), "it") == 0)
                    it_base = i;
            if (it_base >= 0) {
                ok = 1;
                for (i = 0; i < 11; i++)
                    if (tvtts_voice_name(it_base + i) == NULL ||
                        strcmp(tvtts_voice_name(it_base + i), want_it[i]) != 0)
                        ok = 0;
                check(ok, "the Italian voices are in their engine's order, with Federico after");
                check(tvtts_voice_rate(it_base + 5) == 120,
                      "Armando is the one who takes his time");
            }
        }
        {
            static const char *const want_de[11] = {
                "Dieter", "Horst", "Willi", "Helmut", "Klaus", "Opa",
                "Heinz", "Fritz", "Petra", "Marga", "Frank"
            };
            int de_base = -1;

            for (i = 0; i < n && de_base < 0; i++)
                if (strcmp(tvtts_voice_language(i), "de") == 0)
                    de_base = i;
            if (de_base >= 0) {
                ok = 1;
                for (i = 0; i < 11; i++)
                    if (tvtts_voice_name(de_base + i) == NULL ||
                        strcmp(tvtts_voice_name(de_base + i), want_de[i]) != 0)
                        ok = 0;
                check(ok, "the German ones in theirs, with Frank after");
                check(tvtts_voice_rate(de_base + 5) == 120,
                      "Opa is the one who takes his time");
            }
        {
            static const char *const want_fr[11] = {
                "Didier", "Gustave", "Guillaume", "J\xc3\xa9r\xc3\xb4me",
                "Nicolas", "Gaston", "Henri", "Fran\xc3\xa7ois", "Madeleine",
                "Jacqueline", "Fabrice"
            };
            int fr_base = -1;

            for (i = 0; i < n && fr_base < 0; i++)
                if (strcmp(tvtts_voice_language(i), "fr") == 0)
                    fr_base = i;
            if (fr_base >= 0) {
                ok = 1;
                for (i = 0; i < 11; i++)
                    if (tvtts_voice_name(fr_base + i) == NULL ||
                        strcmp(tvtts_voice_name(fr_base + i), want_fr[i]) != 0)
                        ok = 0;
                check(ok, "the French ones in theirs, with Fabrice after");
                check(tvtts_voice_rate(fr_base + 5) == 120 &&
                      tvtts_voice_rate(fr_base) == 150,
                      "Gaston is the one who takes his time");
            }
        }
        }
    }
    check(tvtts_voice_name(-1) == NULL && tvtts_voice_name(n) == NULL,
          "out-of-range voices give no name");

    /* Every voice says which language it speaks, and the languages are in
     * voice order, so a voice number keeps its meaning when one is added. */
    {
        int ok = 1, j;

        for (i = 0; i < n; i++) {
            const char *lg = tvtts_voice_language(i);
            int found = 0;

            for (j = 0; j < tvtts_language_count(); j++)
                if (lg != NULL && strcmp(lg, tvtts_language(j)) == 0)
                    found = 1;
            if (!found)
                ok = 0;
        }
        check(ok, "every voice names a language the library has");
        check(tvtts_voice_language(-1) == NULL &&
              tvtts_voice_language(n) == NULL,
              "out-of-range voices name no language");
    }

    s = tvtts_create(11025);
    say(s, "Testing.", &a);
    tvtts_set_voice(s, 4);
    say(s, "Testing.", &b);
    check(!same(&a, &b), "changing the voice changes the audio");
    sink_free(&b);

    tvtts_set_voice(s, 0);
    tvtts_set_rate(s, 250);
    say(s, "Testing.", &b);
    check(b.n < a.n, "a higher rate makes it shorter");
    tvtts_destroy(s);
    sink_free(&a); sink_free(&b);
}

static void test_edges(void)
{
    tvtts_synth *s = tvtts_create(11025);
    sink out;
    char buf[8];

    check(tvtts_create(12345) == NULL, "an unsupported rate is refused");
    check(tvtts_speak_utf8(NULL, "x", on_event, NULL) < 0,
          "speaking through a null synth is refused");
    memset(&out, 0, sizeof out);
    tvtts_speak_bytes(s, "", 0, on_event, &out);
    check(out.ended, "empty text still ends cleanly");
    sink_free(&out);

    say(s, "Still here.", &out);
    check(out.n > 0, "the synth still works after empty text");
    sink_free(&out);

    check(tvtts_mark_sequence(buf, 2, 5) == 0, "a short mark buffer is refused");
    check(tvtts_mark_sequence(buf, sizeof buf, 5) == 4, "a mark is four bytes");
    tvtts_destroy(s);
    tvtts_destroy(NULL);
}

static void test_phonemes(void)
{
    tvtts_synth *s = tvtts_create(11025);
    char buf[256], small[4];
    sink spoken, viaphon;
    int n;

    n = tvtts_text_to_phonemes(s, "hello", buf, sizeof buf);
    check(n > 0, "text converts to phonemes");
    check(n == (int)strlen(buf) + 1, "the return counts the terminator");
    check(strcmp(buf, "&HeLO1.") == 0, "and is the engine's own alphabet");
    if (strcmp(buf, "&HeLO1.") != 0)
        printf("     got: [%s]\n", buf);

    /* snprintf-style: NULL asks the size, a short buffer truncates but
     * still reports what was wanted. */
    check(tvtts_text_to_phonemes(s, "hello", NULL, 0) == n,
          "a null buffer just measures");
    check(tvtts_text_to_phonemes(s, "hello", small, sizeof small) == n,
          "a short buffer still reports the full size");
    check(strlen(small) == sizeof small - 1, "and is truncated, not overrun");

    /* The round trip: speaking the phonemes matches speaking the word. */
    say(s, "hello", &spoken);
    memset(&viaphon, 0, sizeof viaphon);
    tvtts_speak_phonemes(s, "HeLO1", on_event, &viaphon);
    check(viaphon.n > 0, "phonemes produce audio");
    check(same(&spoken, &viaphon), "and say the same thing, byte for byte");

    check(tvtts_speak_phonemes(NULL, "HeLO1", on_event, NULL) < 0,
          "a null synth is refused");
    check(tvtts_text_to_phonemes(s, NULL, buf, sizeof buf) < 0,
          "so is null text");

    /* Collecting the trace must not disturb the synth. */
    sink_free(&spoken);
    say(s, "hello", &spoken);
    tvtts_text_to_phonemes(s, "something else entirely", buf, sizeof buf);
    sink_free(&viaphon);
    say(s, "hello", &viaphon);
    check(same(&spoken, &viaphon), "a conversion leaves the synth as it was");

    tvtts_destroy(s);
    sink_free(&spoken); sink_free(&viaphon);
}

/*
 * TVTTS_EXT_EXCLAIM and TVTTS_EXT_LIMIT: a sentence that is exclaimed, in the engines of
 * 1995, and what is too loud for 16 bits.
 */
static int first_voice(const char *lang)
{
    int i;

    for (i = 0; i < tvtts_voice_count(); i++)
        if (strcmp(tvtts_voice_language(i), lang) == 0)
            return i;
    return -1;
}

static int turns_over(const sink *s)
{
    size_t i;
    int n = 0;

    for (i = 1; i < s->n; i++)
        if (s->pcm[i] - s->pcm[i - 1] > 55000 || s->pcm[i - 1] - s->pcm[i] > 55000)
            n++;
    return n;
}

static void test_exclaim(void)
{
    static const struct { const char *lang, *text, *loud, *two, *mark; int plain; } L[] = {
        { "es", "El hombre viejo se fue a la casa", "\xa1" "Cuidado, ni\xf1os!",
          "No, gracias", "Se fue a casa\x1b[33i", 1 },
        { "fr", "Le vieil homme est parti chez lui", "Non, mon grand ami!",
          "Non, merci", "Il est parti\x1b[33i", 1 },
        { "de", "Der alte Mann ging nach Hause", "Vorsicht, Kinder!",
          "Nein, danke", "Er ging nach Hause\x1b[33i", 0 },
        { "it", "Il vecchio uomo torna a casa", "Attenti, bambini!",
          "No, grazie", "Torna a casa\x1b[33i", 0 },
    };
    /* French has a melody for what is not exclaimed, and test_fr_melody has that */
    const unsigned ON = WHOLE & ~TVTTS_EXT_MELODY, OFF = ON & ~TVTTS_EXT_EXCLAIM;
    const unsigned NOL = ON & ~TVTTS_EXT_LIMIT;
    int l;

    for (l = 0; l < (int)(sizeof L / sizeof L[0]); l++) {
        sink dot = {0}, bang = {0}, dot_on = {0}, bang_on = {0}, ask = {0}, ask_on = {0};
        sink two = {0}, two_on = {0}, m = {0}, m_on = {0}, hi = {0}, hi_l = {0};
        char t[128];
        int v = first_voice(L[l].lang), k, over = 0, over_l = 0;
        char what[96];

#define SAY(end, ext, out) (sprintf(t, "%s%s", L[l].text, end), \
                            say_at(L[l].lang, v, tvtts_voice_pitch(v), ext, t, out))
        SAY(".", OFF, &dot);
        SAY("!", OFF, &bang);
        SAY("?", OFF, &ask);
        SAY(".", ON, &dot_on);
        SAY("!", ON, &bang_on);
        SAY("?", ON, &ask_on);
#undef SAY
        sprintf(what, "%s: an exclamation as the original says it%s", L[l].lang,
                 L[l].plain ? " is a full stop" : " is not a full stop");
        check(same(&dot, &bang) == L[l].plain, what);
        sprintf(what, "%s: with the extension it is neither", L[l].lang);
        check(!same(&bang, &bang_on) && !same(&dot_on, &bang_on), what);
        sprintf(what, "%s: and a statement and a question are as they were", L[l].lang);
        check(same(&dot, &dot_on) && same(&ask, &ask_on), what);
        sprintf(what, "%s: it is as long", L[l].lang);
        check(bang.n == bang_on.n && bang.ended && bang_on.ended, what);
        printf("    [%s median Hz: stated %d, exclaimed %d]\n", L[l].lang, median_hz(&dot_on), median_hz(&bang_on));
        sprintf(what, "%s: and higher", L[l].lang);
        check(median_hz(&bang_on) * 10 > median_hz(&dot_on) * 11, what);

        /* a comma is in the sentence, and a command is not */
        sprintf(t, "%s!", L[l].two);
        say_at(L[l].lang, v, tvtts_voice_pitch(v), OFF, t, &two);
        say_at(L[l].lang, v, tvtts_voice_pitch(v), ON, t, &two_on);
        sprintf(what, "%s: what is before a comma is exclaimed too", L[l].lang);
        check(two.n == two_on.n && two.n > 4000 && memcmp(two.pcm, two_on.pcm, 4000 * sizeof(int16_t)) != 0, what);
        sprintf(t, "%s.", L[l].mark);
        say_at(L[l].lang, v, tvtts_voice_pitch(v), OFF, t, &m);
        say_at(L[l].lang, v, tvtts_voice_pitch(v), ON, t, &m_on);
        sprintf(what, "%s: mark 33 is not an exclamation mark", L[l].lang);
        check(same(&m, &m_on), what);

        /* and nothing pops */
        for (k = v; k < v + 10; k++) {
            hi.n = hi_l.n = 0;
            say_at(L[l].lang, k, 300, NOL, L[l].loud, &hi);
            say_at(L[l].lang, k, 300, WHOLE, L[l].loud, &hi_l);
            over += turns_over(&hi);
            over_l += turns_over(&hi_l);
        }
        printf("    [%s at a pitch of 300, samples that turn over: without the limit %d, with %d]\n",
               L[l].lang, over, over_l);
        sprintf(what, "%s: what is too loud does not turn over", L[l].lang);
        check(over_l == 0 || over_l * 50 < over, what);
        sink_free(&dot);
        sink_free(&bang);
        sink_free(&dot_on);
        sink_free(&bang_on);
        sink_free(&ask);
        sink_free(&ask_on);
        sink_free(&two);
        sink_free(&two_on);
        sink_free(&m);
        sink_free(&m_on);
        sink_free(&hi);
        sink_free(&hi_l);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_MELODY: a French statement ends low, a comma high, and a question by what
 * asks it.
 */

/* The median pitch of the last tenth of a second of the sound, which is less than
 * yin_taus will look at. */
#define END_LOOKS 9

static int end_hz_under(const sink *s, int least);

static int end_hz(const sink *s)
{
    return end_hz_under(s, 20);
}

/* The same, taking no period of under `least` samples for the pitch: a vowel's first formant
 * repeats too, and in a sound this short it can be what is found. */
static int end_hz_under(const sink *s, int least)
{
    int found[END_LOOKS], i, j, k, tau, n = 0;
    size_t end = s->n;

    while (end > 0 && s->pcm[end - 1] < 1500 && s->pcm[end - 1] > -1500)
        end--;
    if (end < 110 * END_LOOKS + 600)
        return 0;
    for (i = 0; i < END_LOOKS; i++) {
        const int16_t *x = s->pcm + end - 600 - 110 * i;
        double run = 0, low = 1e30;
        int at = 0;

        for (tau = 1; tau < 220; tau++) {
            double d = 0;

            for (k = 0; k < 360; k++) {
                double t = (double)x[k] - x[k + tau];

                d += t * t;
            }
            run += d;
            if (tau >= least && run > 0 && d * tau / run < low * 0.8) {
                low = d * tau / run;
                at = tau;
            }
        }
        if (at == 0)
            continue;
        for (j = n++; j > 0 && found[j - 1] > at; j--)
            found[j] = found[j - 1];
        found[j] = at;
    }
    return n == 0 ? 0 : 11025 / found[n / 2];
}

static int fr_end_hz(int voice, unsigned ext, const char *text)
{
    sink a = {0};
    int hz;

    say_at("fr", voice, tvtts_voice_pitch(voice), ext, text, &a);
    hz = end_hz(&a);
    sink_free(&a);
    return hz;
}

static void test_fr_melody(void)
{
    static const char *const TELLS = "Vous venez demain matin.";
    static const char *const RISES = "Vous venez demain matin?";
    static const char *const ASKS = "Quand venez-vous le matin?";
    static const char *const LOUD = "Vous venez demain matin!";
    const unsigned OFF = WHOLE & ~TVTTS_EXT_MELODY;
    int v = first_voice("fr"), k, down = 1, up = 1, was_up = 0;
    sink a = {0}, b = {0}, c = {0};

    if (v < 0)
        return;
    for (k = v; k < v + 10; k++) {
        int at = tvtts_voice_pitch(k);
        int tells = fr_end_hz(k, WHOLE, TELLS), rises = fr_end_hz(k, WHOLE, RISES);
        int asks = fr_end_hz(k, WHOLE, ASKS), old = fr_end_hz(k, OFF, ASKS);

        printf("    [%s, pitch %d, Hz at the end: stated %d, asked %d, asked with \"quand\" %d (%d without)]\n",
               tvtts_voice_name(k), at, tells, rises, asks, old);
        down &= tells > 0 && tells < at + at / 20 && asks > 0 && asks < at + at / 10;
        up &= rises * 10 > tells * 13;
        was_up += old * 10 > asks * 13;
    }
    check(down, "fr: a statement ends low in every voice, and so does a question that \"quand\" asks");
    check(up, "fr: one that nothing else asks ends high");
    check(was_up >= 8, "fr: without the extension both of them do");

    /* what is up to a comma: the sentence stops there, and it is not the end of it */
    {
        static const char *const IS = "Si vous venez demain matin", *const REST = " il sera content.";
        char t[96], m[16];
        sink on = {0}, off = {0};
        int high, low;

        tvtts_mark_sequence(m, sizeof m, 1);
        sprintf(t, "%s,%s%s", IS, m, REST);
        /* (a glide holds a pitch between two whole periods, and end_hz, which counts in
         * whole ones, then has the two together for one) */
        say_at("fr", v, tvtts_voice_pitch(v), YIN_EXT, t, &on);
        say_at("fr", v, tvtts_voice_pitch(v), OFF & ~TVTTS_EXT_GLIDE, t, &off);
        /* (a tenth of a second less: the voice begins the next word as the mark goes by) */
        on.n = on.marks > 0 && on.mark_pos[0] > 1100 ? on.mark_pos[0] - 1100 : 0;
        off.n = off.marks > 0 && off.mark_pos[0] > 1100 ? off.mark_pos[0] - 1100 : 0;
        high = end_hz(&on);
        low = end_hz(&off);
        printf("    [fr: at a comma %d Hz, %d without]\n", high, low);
        check(high * 10 > low * 11 && high * 10 > tvtts_voice_pitch(v) * 13, "fr: a comma is high");
        sink_free(&on);
        sink_free(&off);
    }

    say_at("fr", v, tvtts_voice_pitch(v), OFF, LOUD, &a);
    say_at("fr", v, tvtts_voice_pitch(v), WHOLE, LOUD, &b);
    check(a.n > 4000 && same(&a, &b), "fr: what is exclaimed is as it was");
    sink_free(&a);
    sink_free(&b);

    /* a vowel is not on one note: the last of a statement comes down as it is said */
    {
        int in_all = 1, few = 1;

        for (k = v; k < v + 10; k++) {
            int hz[2][2], i;

            for (i = 0; i < 2; i++) {
                sink s = {0};

                say_at("fr", k, tvtts_voice_pitch(k),
                       (i ? OFF : WHOLE) & ~TVTTS_EXT_GLIDE, "Il voit la mer et les bateaux.", &s);
                hz[i][1] = end_hz(&s);
                while (s.n > 0 && s.pcm[s.n - 1] < 1500 && s.pcm[s.n - 1] > -1500)
                    s.n--;
                s.n = s.n > 1650 ? s.n - 1650 : 0;      /* 150 ms: the vowel is longer than that */
                hz[i][0] = end_hz(&s);
                sink_free(&s);
            }
            printf("    [%s, Hz in the last vowel: %d and then %d, without the extension %d and %d]\n",
                   tvtts_voice_name(k), hz[0][0], hz[0][1], hz[1][0], hz[1][1]);
            in_all &= hz[0][1] == 0 || hz[0][0] > hz[0][1] || tvtts_voice_pitch(k) < 60;
            few += hz[0][0] * 100 > hz[0][1] * 106;
        }
        check(in_all && few >= 7, "fr: the pitch falls within the last vowel of a statement");
    }

    /* stopped in the middle of a question, and then something else */
    {
        tvtts_synth *s = tvtts_create_lang(11025, "fr");

        tvtts_set_voice(s, v);
        say(s, TELLS, &a);
        c.stop_after = 9000;
        tvtts_speak_utf8(s, "Est-ce que vous venez, ou non, avec vos parents, demain matin?", on_event, &c);
        say(s, TELLS, &b);
        /* not to the sample: the noise goes on from where it was, as it always has */
        check(c.n > 0 && a.n == b.n && end_hz(&a) == end_hz(&b),
              "fr: a question that is stopped is not gone on with in the next");
        tvtts_destroy(s);
    }
    sink_free(&a);
    sink_free(&b);
    sink_free(&c);
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_VOWELS: where the energy of a French vowel is, by how much there is of it in one
 * band against another.
 */
static double band(const sink *s, int from, int to)
{
    double sum = 0;
    size_t i, k;
    int hz;

    for (hz = from; hz < to; hz += 20) {
        /* two of a turn's coordinates, a sample on at a time: no sine to link with */
        double w = 2 * 3.14159265358979 * hz / 11025, w2 = w * w;
        double c = 2 * (1 - w2 / 2 + w2 * w2 / 24 - w2 * w2 * w2 / 720 + w2 * w2 * w2 * w2 / 40320);

        for (i = 0; i + 1024 <= s->n; i += 1024) {
            double a = 0, b = 0;

            for (k = 0; k < 1024; k++) {
                double v = s->pcm[i + k] + c * a - b;

                b = a;
                a = v;
            }
            sum += a * a + b * b - c * a * b;
        }
    }
    return sum;
}

static void test_fr_vowels(void)
{
    /* a word, the band its vowel is to be in, and the one that it was in */
    static const struct { const char *word; int to, from; } W[] = {
        { "Ceux.", 340, 460 }, { "Suce.", 1760, 1600 }, { "Sans.", 940, 1160 }, { "Notes.", 980, 840 },
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_VOWELS;
    int v = first_voice("fr"), i;
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
        sink off = {0}, on = {0};
        int was, is;

        say_at("fr", v, tvtts_voice_pitch(v), OFF, W[i].word, &off);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, W[i].word, &on);
        was = (int)(100 * band(&off, W[i].to, W[i].to + 100) / (band(&off, W[i].from, W[i].from + 100) + 1));
        is = (int)(100 * band(&on, W[i].to, W[i].to + 100) / (band(&on, W[i].from, W[i].from + 100) + 1));
        printf("    [fr, %s %d Hz against %d: %d%% as it was, %d%%]\n", W[i].word, W[i].to, W[i].from, was, is);
        sprintf(what, "fr: the vowel of %s has moved, and nothing is longer", W[i].word);
        check(is * 2 > was * 3 && on.n == off.n, what);
        sink_free(&off);
        sink_free(&on);
    }
    /* it is only in French */
    {
        sink off = {0}, on = {0};

        say_at("es", first_voice("es"), 85, OFF, "Una luna muy azul.", &off);
        say_at("es", first_voice("es"), 85, WHOLE, "Una luna muy azul.", &on);
        check(same(&on, &off), "and Spanish has its own");
        sink_free(&off);
        sink_free(&on);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_SPEAKERS: the ten French voices of the DLL, and Fabrice, have every setting that
 * the American voice of the same number has, and without it they have their own.
 */
static void test_fr_speakers(void)
{
    /* the DLL's, and Fabrice's */
    static const int HZ[11] = { 75, 65, 85, 88, 100, 85, 75, 96, 194, 175, 72 };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_SPEAKERS;
    int fr = first_voice("fr"), en = first_voice("en"), n = tvtts_voice_param_count(), i, k;

    if (fr < 0 || en < 0 || n > 64)
        return;
    for (i = 0; i < 11; i++) {
        int32_t a[64], b[64];
        sink off = {0}, on = {0};
        char what[96];
        int alike = 1, own;

        tvtts_set_extensions(OFF);
        own = tvtts_voice_pitch(fr + i) == HZ[i] && tvtts_voice_rate(fr + i) == (i == 5 ? 150 : 160);
        tvtts_set_extensions(WHOLE);
        tvtts_get_voice_params(en + i, a, n);
        tvtts_get_voice_params(fr + i, b, n);
        for (k = 0; k < n; k++)
            alike &= a[k] == b[k];
        sprintf(what, "fr: %s has the settings of %s", tvtts_voice_name(fr + i), tvtts_voice_name(en + i));
        check(own && alike && tvtts_voice_pitch(fr + i) == tvtts_voice_pitch(en + i) &&
              tvtts_voice_rate(fr + i) == tvtts_voice_rate(en + i), what);
        say_at("fr", fr + i, 100, OFF, "Bonjour.", &off);
        say_at("fr", fr + i, 100, WHOLE, "Bonjour.", &on);
        sprintf(what, "and at one pitch %s is not the voice it was", tvtts_voice_name(fr + i));
        check(on.n > 0 && !same(&on, &off), what);
        sink_free(&off);
        sink_free(&on);
    }
    /* the tilt goes by the sample before, and is not to go by the last of another voice's */
    {
        tvtts_synth *s = tvtts_create_lang(11025, "fr");
        sink said[4] = {{0}};

        for (i = 0; s != NULL && i < 4; i++) {
            tvtts_set_voice(s, fr + (i == 2 ? 8 : 3));
            tvtts_speak_utf8(s, "Hello there.", on_event, &said[i]);
        }
        check(said[1].n > 0 && same(&said[1], &said[3]), "fr: a voice after another is as it was");
        for (i = 0; i < 4; i++)
            sink_free(&said[i]);
        tvtts_destroy(s);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_SPEAKERS in German, Spanish and Italian: the ten of the DLL and Frank have every
 * setting of the American voice that they are, and without it the DLL's.
 */
static void test_speakers(void)
{
    static const struct { const char *lang, *text; int swapped; } L[] = {
        { "de", "Guten Tag.", 1 }, { "es", "Muy bien.", 0 }, { "it", "Buongiorno.", 0 }
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_SPEAKERS;
    int en = first_voice("en"), n = tvtts_voice_param_count(), l, i, k;

    if (en < 0 || n > 64)
        return;
    for (l = 0; l < 3; l++) {
        int v = first_voice(L[l].lang);

        for (i = 0; v >= 0 && i < 11; i++) {
            int us = en + (L[l].swapped && (i == 8 || i == 9) ? 17 - i : i), alike = 1, was = 1, hz;
            int32_t a[64], b[64], c[64];
            sink off = {0}, on = {0};
            char what[96];

            tvtts_set_extensions(OFF);
            hz = tvtts_voice_pitch(v + i);
            tvtts_get_voice_params(v + i, c, n);
            tvtts_set_extensions(WHOLE);
            tvtts_get_voice_params(us, a, n);
            tvtts_get_voice_params(v + i, b, n);
            for (k = 0; k < n; k++) {
                alike &= a[k] == b[k];
                was &= b[k] == c[k];
            }
            sprintf(what, "%s: %s has the settings of %s", L[l].lang, tvtts_voice_name(v + i),
                    tvtts_voice_name(us));
            check(alike && !was && hz == tvtts_voice_pitch(us) &&
                  tvtts_voice_pitch(v + i) == tvtts_voice_pitch(us) &&
                  tvtts_voice_rate(v + i) == tvtts_voice_rate(us), what);
            say_at(L[l].lang, v + i, 100, OFF, L[l].text, &off);
            say_at(L[l].lang, v + i, 100, WHOLE, L[l].text, &on);
            sprintf(what, "and %s sounds of it, and takes as long", tvtts_voice_name(v + i));
            check(on.n > 0 && on.n == off.n && !same(&on, &off), what);
            sink_free(&off);
            sink_free(&on);
        }
    }
    tvtts_set_extensions(WHOLE);
}

/* How many samples a voice takes to say a text, up to the last that is heard. */
static uint32_t spoken_for(int v, int wpm, unsigned ext, const char *text)
{
    sink s = {0};
    uint32_t n;

    say_rate("fr", v, wpm, ext, text, &s);
    for (n = (uint32_t)s.n; n > 0 && s.pcm[n - 1] > -200 && s.pcm[n - 1] < 200; n--)
        ;
    sink_free(&s);
    return n;
}

/* The longest that is quiet between the first sound and the last, in milliseconds. */
static int quiet_ms(const sink *s)
{
    size_t i, k, last = 0, most = 0;

    for (i = 0; i + 55 <= s->n; i += 55) {
        int loud = 0;

        for (k = 0; k < 55; k++)
            loud |= s->pcm[i + k] > 250 || s->pcm[i + k] < -250;
        if (!loud)
            continue;
        if (last > 0 && i - last > most)
            most = i - last;
        last = i;
    }
    return (int)(most * 1000 / 11025);
}

/*
 * TVTTS_EXT_RHYTHM: the silent e inside a word, next to a spelling that has none, the time
 * that a text takes, the stops in it, and that an e written in phonemes is meant.
 */
static void test_fr_rhythm(void)
{
    static const struct { const char *is, *as; int silent; } T[] = {
        { "Le m\xe9""decin.", "Le m\xe9""dcin.", 1 },
        { "Il est seulement l\xe0.", "Il est seulment l\xe0.", 1 },
        { "Rapidement.", "Rapidment.", 1 },
        { "Un souvenir.", "Un souvnir.", 1 },
        { "Au boulevard.", "Au boulvard.", 1 },
        { "Le d\xe9veloppement.", "Le d\xe9vlopment.", 1 },
        /* after two consonants, in the first syllable, and before a consonant and a glide */
        { "Il est vendredi.", "Il est vendrdi.", 0 },
        { "Un petit.", "Un ptit.", 0 },
        { "Un atelier.", "Un atlier.", 0 },
        /* in phonemes */
        { "\x1b[1ISAM@DI.\x1b[0I", "\x1b[1ISAMDI.\x1b[0I", 0 },
    };
    static const char TEXT[] =
        "Les enfants jouent dans le jardin de la maison. Le train de Paris arrive \xe0 la gare "
        "avec dix minutes de retard. Nous avons visit\xe9 le mus\xe9""e, et le gouvernement a "
        "annonc\xe9 une r\xe9""forme des retraites.";
    static const int WPM[] = { 80, 120, 150, 200, 300, 400 };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_RHYTHM;
    int v = first_voice("fr"), i;
    char what[120];

    if (v < 0)
        return;
    check((tvtts_get_extensions() & TVTTS_EXT_RHYTHM) != 0, "the French timing is on by default");
    for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
        sink a = {0}, b = {0}, c = {0}, d = {0};

        say_at("fr", v, tvtts_voice_pitch(v), OFF, T[i].is, &a);
        say_at("fr", v, tvtts_voice_pitch(v), OFF, T[i].as, &b);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, T[i].is, &c);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, T[i].as, &d);
        sprintf(what, "fr: the e of text %d is %s", i,
                T[i].silent ? "silent, and was not" : "spoken, as it was");
        check(c.n > 0 && !same(&a, &b) && same(&c, &d) == T[i].silent, what);
        sink_free(&a);
        sink_free(&b);
        sink_free(&c);
        sink_free(&d);
    }
    for (i = 0; i < (int)(sizeof WPM / sizeof WPM[0]); i++) {
        uint32_t off = spoken_for(v, WPM[i], OFF, TEXT);
        uint32_t on = spoken_for(v, WPM[i], WHOLE, TEXT);

        sprintf(what, "fr: %d words a minute is half as fast again as it was", WPM[i]);
        check(on > 0 && on * 100 > off * 62 && on * 100 < off * 67, what);
        if (!(on * 100 > off * 62 && on * 100 < off * 67))
            printf("     %u samples, and %u without\n", (unsigned)on, (unsigned)off);
    }
    {
        /* which is as fast as people speak: the text has 54 syllables, and people say five
         * and a half to six in a second */
        uint32_t fine = spoken_for(v, 150, WHOLE, TEXT);
        uint32_t cut = spoken_for(v, 150, WHOLE & ~TVTTS_EXT_FINE, TEXT);
        double each = 54 * 11025.0 / fine;

        sprintf(what, "fr: a voice's own rate is as fast as people are  [%.1f syllables a second "
                      "with the pauses]", each);
        check(each > 5.2 && each < 6.2, what);
        check(cut * 100 > fine * 92 && cut * 100 < fine * 108,
              "fr: and so it is without the fine rate");
        if (!(cut * 100 > fine * 92 && cut * 100 < fine * 108))
            printf("     %u samples, and %u with it\n", (unsigned)cut, (unsigned)fine);
        check(tvtts_rate_of_speed(v, 1000) == 150 && tvtts_speed_of_rate(v, 150) == 1000,
              "fr: and its rate is still 150");
    }
    {
        /* a stop before the verb of a long sentence, and none in a short one */
        static const struct { const char *text; int stops; } G[] = {
            { "Le gouvernement de la province a annonc\xe9 une nouvelle r\xe9""forme.", 1 },
            { "Le gouvernement a annonc\xe9 une r\xe9""forme.", 0 },
            { "La biblioth\xe8que municipale est ferm\xe9""e le lundi matin.", 1 },
            { "Il a mang\xe9 une pomme et une poire.", 0 },
        };

        for (i = 0; i < (int)(sizeof G / sizeof G[0]); i++) {
            sink off = {0}, on = {0};
            int was, is;

            say_at("fr", v, tvtts_voice_pitch(v), OFF, G[i].text, &off);
            say_at("fr", v, tvtts_voice_pitch(v), WHOLE, G[i].text, &on);
            was = quiet_ms(&off);
            is = quiet_ms(&on);
            sprintf(what, "fr: text %d has %s", i, G[i].stops ? "a stop in it, and had not"
                                                              : "no stop in it");
            check(was < 120 && (G[i].stops ? is >= 100 && is < 200 : is < 90), what);
            if (!(was < 120 && (G[i].stops ? is >= 100 && is < 200 : is < 90)))
                printf("     %d ms, and %d without\n", is, was);
            sink_free(&off);
            sink_free(&on);
        }
    }
    {
        /* what a menu says is not drawn out */
        static const char *const WORDS[] = { "a.", "Oui.", "Fichier.", "Annuler.", "Page suivante." };
        uint32_t off = 0, on = 0;

        for (i = 0; i < (int)(sizeof WORDS / sizeof WORDS[0]); i++) {
            off += spoken_for(v, 150, OFF, WORDS[i]);
            on += spoken_for(v, 150, WHOLE, WORDS[i]);
        }
        check(on > 0 && on * 100 < off * 85, "fr: words by themselves are quicker too");
        if (on * 100 >= off * 85)
            printf("     %u samples, and %u without\n", (unsigned)on, (unsigned)off);
    }
    for (i = 0; i < 2; i++) {           /* and it does not need the melody */
        const unsigned less = i ? TVTTS_EXT_MELODY : 0;
        sink off = {0}, on = {0};

        say_at("fr", v, tvtts_voice_pitch(v), OFF & ~less, TEXT, &off);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE & ~less, TEXT, &on);
        check(on.n > 0 && !same(&on, &off),
              i ? "fr: and so it is without the melody" : "fr: the lengths are other ones");
        sink_free(&off);
        sink_free(&on);
    }
    tvtts_set_extensions(WHOLE);
}

/* How much noise a text's consonants have, in ten thousandths of the energy of its loudest
 * vowel: what is left after four differences, which is what is over 3,000 Hz or so. */
static int hiss(const sink *s)
{
    double most = 0, high = 0;
    size_t i, k;

    for (i = 4; i + 220 <= s->n; i += 55) {
        double all = 0, top = 0;

        for (k = i; k < i + 220; k++) {
            const int16_t *x = &s->pcm[k];
            double d = (x[0] - 4.0 * x[-1] + 6.0 * x[-2] - 4.0 * x[-3] + x[-4]) / 16;

            all += (double)x[0] * x[0];
            top += d * d;
        }
        most = all > most ? all : most;
        high = top > high ? top : high;
    }
    return most > 0 ? (int)(10000 * high / most) : 0;
}

/*
 * TVTTS_EXT_CONSONANTS: French consonants have noise at the top, as the English ones have,
 * and a P is let go with some.
 */
/* How much louder a consonant between two vowels gets and then quieter again before it is over, in
 * tenths of a decibel: what a rolled R does.  The consonant is the longest stretch between the
 * first loud part and the last that is 6 dB or more under the loudest. */
static int beats(const sink *s, int pitch)
{
    enum { MOST = 400 };
    static double e[MOST];
    size_t wide = (size_t)(11025 / pitch), i, k;
    int n = 0, first = -1, last = -1, a = 0, b = 0, j, m, from;
    double top = 0, most = 0;

    for (i = 0; i + wide <= s->n && n < MOST; i += 55) {
        double sum = 1;

        for (k = 0; k < wide; k++)
            sum += (double)s->pcm[i + k] * s->pcm[i + k];
        e[n] = 10 * log10(sum / (double)wide);
        if (e[n] > top)
            top = e[n];
        n++;
    }
    for (j = 0; j < n; j++)
        if (e[j] > top - 6) {
            if (first < 0)
                first = j;
            last = j;
        }
    for (j = from = first; j >= 0 && j <= last; j++)
        if (e[j] > top - 6) {
            if (j - from > b - a) {
                a = from;
                b = j;
            }
            from = j + 1;
        }
    for (j = a; j < b; j++) {
        double before = e[j], after = e[j], up;

        for (m = a; m < j; m++)
            before = e[m] < before ? e[m] : before;
        for (m = j + 1; m < b; m++)
            after = e[m] < after ? e[m] : after;
        up = e[j] - (before > after ? before : after);
        most = up > most ? up : most;
    }
    return b - a < 4 ? -1 : (int)(most * 10);
}

static void test_fr_consonants(void)
{
    /* the same consonant between vowels in both, and how many times the noise it had */
    static const struct { const char *fr, *en; int times; } T[] = {
        { "Assis.", "Assess.", 10 },
        { "Attaque.", "Attack.", 10 },
        { "\xc9""cart.", "A car.", 4 },
        { "App\xe2t.", "A pan.", 2 },
        { "Oser.", "Easy.", 6 },
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_CONSONANTS;
    int v = first_voice("fr"), e = first_voice("en"), i;
    char what[96];

    if (v < 0)
        return;
    check((tvtts_get_extensions() & TVTTS_EXT_CONSONANTS) != 0,
          "the noise of the French consonants is on by default");
    for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
        sink off = {0}, on = {0}, en = {0};
        int was, is, other;

        say_at("fr", v, tvtts_voice_pitch(v), OFF, T[i].fr, &off);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, T[i].fr, &on);
        was = hiss(&off);
        is = hiss(&on);
        sprintf(what, "fr: consonant %d has the noise that it lacked", i);
        check(is > 0 && is >= T[i].times * was, what);
        if (!(is > 0 && is >= T[i].times * was))
            printf("     %d, and it was %d\n", is, was);
        if (e >= 0) {
            say_at("en", e, tvtts_voice_pitch(e), WHOLE, T[i].en, &en);
            other = hiss(&en);
            sprintf(what, "fr: consonant %d has about what the English one has", i);
            check(is * 6 > other && is < other * 6, what);
            if (!(is * 6 > other && is < other * 6))
                printf("     %d, and the English one %d\n", is, other);
        }
        sink_free(&off);
        sink_free(&on);
        sink_free(&en);
    }
    for (i = 0; i < 3; i++) {           /* an R is not rolled, at the engine's pace or at people's */
        static const char *const R[] = { "Marie.", "Paris.", "Sirop." };
        const unsigned SLOW = WHOLE & ~TVTTS_EXT_RHYTHM;
        sink off = {0}, on = {0}, quick = {0};
        int was, is, now;

        say_at("fr", v, tvtts_voice_pitch(v), SLOW & ~TVTTS_EXT_CONSONANTS, R[i], &off);
        say_at("fr", v, tvtts_voice_pitch(v), SLOW, R[i], &on);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, R[i], &quick);
        was = beats(&off, tvtts_voice_pitch(v));
        is = beats(&on, tvtts_voice_pitch(v));
        now = beats(&quick, tvtts_voice_pitch(v));
        sprintf(what, "fr: the R of text %d is not rolled, and was  [%d.%d dB, %d.%d and %d.%d]", i,
                was / 10, was % 10, is / 10, is % 10, now / 10, now % 10);
        check(was > 40 && is >= 0 && is < 20 && now >= 0 && now < 20, what);
        sink_free(&off);
        sink_free(&on);
        sink_free(&quick);
    }
    for (i = 0; i < 2; i++) {           /* nothing else is changed */
        const char *text = i ? "Lyon a une \xe2me, il y a un moulin." : "O\xf9 ai-je mis sa laine ?";
        sink off = {0}, on = {0};

        say_at("fr", v, tvtts_voice_pitch(v), OFF, text, &off);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, text, &on);
        check(on.n > 0 && on.n == off.n && same(&on, &off) == i,
              i ? "fr: a text with none of them is as it was" : "fr: a J and an S take no longer");
        sink_free(&off);
        sink_free(&on);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_WORDS: a space that does not break is a space in every language.  In English it is a
 * comma between the thousands of a number, which the other engines do not need.
 */
static void test_hard_spaces(void)
{
    static const struct { const char *lang, *is, *as; int differed; } T[] = {
        { "en", "Hello\xa0world.", "Hello world.", 1 },
        { "en", "It is 10\xa0""am.", "It is 10 am.", 1 },
        { "en", "\xa0Yes.\xa0\xa0No.\xa0", " Yes.  No. ", 1 },
        { "en", "It costs 12\xa0""500 dollars.", "It costs 12,500 dollars.", 1 },
        { "en", "It costs $1\xa0""250\xa0""000.", "It costs $1,250,000.", 1 },
        { "en", "Call +1\xa0""555\xa0""123\xa0""456.", "Call +1 555 123 456.", 1 },
        { "en", "Call 555\xa0""123\xa0""4567.", "Call 555 123 4567.", 1 },
        { "en", "Call 0\xa0""800\xa0""123.", "Call 0 800 123.", 1 },
        { "en", "In 2027\xa0""500 came.", "In 2027 500 came.", 1 },
        { "en-GB", "Hello\xa0world.", "Hello world.", 1 },
        { "en-GB", "It costs \xa3""12\xa0""500.", "It costs \xa3""12,500.", 1 },
        { "de", "Dr\xfc""cken Sie die\xa0""Eingabetaste.", "Dr\xfc""cken Sie die Eingabetaste.", 1 },
        { "de", "Das kostet 12\xa0""500 Euro.", "Das kostet 12 500 Euro.", 1 },
        { "es", "Pulse\xa0Intro para abrir.", "Pulse Intro para abrir.", 1 },
        { "es", "Cuesta 12\xa0""500 pesos.", "Cuesta 12 500 pesos.", 1 },
        { "it", "Premi\xa0Invio per aprire.", "Premi Invio per aprire.", 1 },
        { "it", "Costa 12\xa0""500 euro.", "Costa 12 500 euro.", 1 },
        { "fr", "Vous\xa0venez\xa0?", "Vous venez ?", 1 },
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_WORDS;
    int i;

    for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
        int v = first_voice(T[i].lang), was;
        sink a = {0}, b = {0}, c = {0}, d = {0};
        char what[80];

        if (v < 0)
            continue;
        say_at(T[i].lang, v, tvtts_voice_pitch(v), WHOLE, T[i].is, &a);
        say_at(T[i].lang, v, tvtts_voice_pitch(v), WHOLE, T[i].as, &b);
        say_at(T[i].lang, v, tvtts_voice_pitch(v), OFF, T[i].is, &c);
        say_at(T[i].lang, v, tvtts_voice_pitch(v), OFF, T[i].as, &d);
        was = !same(&c, &d);
        sprintf(what, "%s: a space that does not break is one, text %d", T[i].lang, i);
        check(a.n > 0 && same(&a, &b) && was == T[i].differed, what);
        sink_free(&a);
        sink_free(&b);
        sink_free(&c);
        sink_free(&d);
    }
    tvtts_set_extensions(WHOLE);
}

/* Characters that cp1252 does not have become what Windows makes them. */
static void test_best_fit(void)
{
    static const struct { const char *is, *as; } T[] = {
        { "Vous venez demain\xe2\x80\xaf?", "Vous venez demain\xc2\xa0?" },       /* U+202F */
        { "Vous venez,\xe2\x80\x89oui.", "Vous venez, oui." },                       /* U+2009 */
        { "Porte\xe2\x80\x91monnaie.", "Porte-monnaie." },                           /* U+2011 */
        { "Dvo\xc5\x99\xc3\xa1k.", "Dvor\xc3\xa1k." },                              /* U+0159 */
        { "Un \xe2\x98\x83 ici.", "Un ? ici." },                                     /* U+2603 */
    };
    int i;

    for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
        /* one each, since the first thing an engine says has noise of its own */
        tvtts_synth *s = tvtts_create_lang(11025, "fr"), *u = tvtts_create_lang(11025, "fr");
        sink a = {0}, b = {0};
        char what[64];

        if (s == NULL || u == NULL)
            return;
        tvtts_speak_utf8(s, T[i].is, on_event, &a);
        tvtts_speak_utf8(u, T[i].as, on_event, &b);
        tvtts_destroy(s);
        tvtts_destroy(u);
        sprintf(what, "a character with no byte, %d, is what Windows makes it", i);
        check(a.n > 0 && same(&a, &b), what);
        sink_free(&a);
        sink_free(&b);
    }
}

/*
 * TVTTS_EXT_WORDS in French: the verbs in -ent, the words in -ente, the ones in the list,
 * the ligature, and "tous".  Each is spoken next to a spelling that says how it should sound.
 */
/*
 * TVTTS_EXT_RHYTHM in Spanish: sounds as long as people make them, and a voice as fast.
 */
static void test_es_rhythm(void)
{
    static const char TEXT[] =
        "Los ni\xf1os juegan en el jard\xedn de la casa. El tren de la ma\xf1" "ana llega a la "
        "estaci\xf3n con diez minutos de retraso. Mi hermano compr\xf3 una computadora nueva y "
        "todav\xed" "a no funciona.";
    static const int WPM[] = { 80, 120, 150, 200, 300 };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_RHYTHM;
    int v = first_voice("es"), i, josefa;
    char what[120];

    if (v < 0)
        return;
    for (i = 0; i < (int)(sizeof WPM / sizeof WPM[0]); i++) {
        uint32_t off = spoken_for(v, WPM[i], OFF, TEXT), on = spoken_for(v, WPM[i], WHOLE, TEXT);

        sprintf(what, "es: %d words a minute is a quarter faster than it was", WPM[i]);
        check(on > 0 && on * 100 > off * 72 && on * 100 < off * 86, what);
        if (!(on * 100 > off * 72 && on * 100 < off * 86))
            printf("     %u samples, and %u without\n", (unsigned)on, (unsigned)off);
    }
    {
        uint32_t fine = spoken_for(v, 150, WHOLE, TEXT);
        uint32_t cut = spoken_for(v, 150, WHOLE & ~TVTTS_EXT_FINE, TEXT);

        check(cut * 100 > fine * 90 && cut * 100 < fine * 112, "es: and about that without the fine rate");
        if (!(cut * 100 > fine * 90 && cut * 100 < fine * 112))
            printf("     %u samples, and %u with it\n", (unsigned)cut, (unsigned)fine);
    }
    /* TVTTS_EXT_LIMIT: Josefa's filters came to more than 32 bits hold in this one, and went on
     * at the top of their voice from there to the end */
    josefa = v + 8;
    for (i = 0; i < 2; i++) {
        sink a = {0};
        size_t k;
        int most = 0;

        tvtts_set_extensions(i ? OFF : WHOLE);
        {
            tvtts_synth *s = tvtts_create_lang(11025, "es");

            tvtts_set_voice(s, josefa);
            tvtts_set_pitch(s, 180);
            tvtts_set_rate(s, 200);
            say(s, "\xbfQuiere abrir el archivo otra vez, o debo cerrar la ventana?", &a);
            tvtts_destroy(s);
        }
        for (k = a.n > 400 ? a.n - 400 : 0; k < a.n; k++)
            if (a.pcm[k] > most || -a.pcm[k] > most)
                most = a.pcm[k] < 0 ? -a.pcm[k] : a.pcm[k];
        check(a.n > 0 && most < 1000, i ? "es: Josefa ends in silence" : "es: and with the timing too");
        sink_free(&a);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_WORDS in Spanish: numbers, signs and words that the engine reads wrong are written
 * out for it.
 */
static void test_es_words(void)
{
    static const struct { const char *is, *as; } SAME[] = {
        { "1,000 personas", "mil personas" },
        { "Son 12,500.", "Son doce mil quinientos." },
        { "Vale $1,250.50 hoy.", "Vale mil doscientos cincuenta pesos con cincuenta centavos hoy." },
        { "$5.25", "cinco pesos con veinticinco centavos" },
        { "5,50 \x80 y \x80" "20", "cinco euros con cincuenta c\xe9ntimos y veinte euros" },
        { "3.14", "tres punto catorce" },
        { "3/12/2026", "tres de diciembre de dos mil veintis\xe9is" },
        { "2026-12-28", "veintiocho de diciembre de dos mil veintis\xe9is" },
        { "1 archivo", "un archivo" },
        { "Tengo 21 a\xf1os.", "Tengo veinti\xfan a\xf1os." },
        { "250 p\xe1ginas", "doscientas cincuenta p\xe1ginas" },
        { "1/2 taza", "media taza" },
        { "-5 \xb0" "C", "menos cinco grados cent\xedgrados" },
        { "50 cm x 20 cm", "cincuenta cent\xedmetros por veinte cent\xedmetros" },
        { "p\xe1g. 5", "p\xe1gina 5" },
        { "1er piso", "primer piso" },
        { "EE. UU.", "estados unidos." },
        { "Eje Y", "Eje i griega" },
        { "LA CASA DE MI T\xcdO", "la CASA de mi t\xedo" },
        { "Google", "g\xfaguel" },
        { "Wi-Fi", "gu\xe1ifai" },
        { "Texas", "tejas" },
        { "subrayado", "subrrayado" },
        { "NVDA", "ene ve de a" },
        { "Ctrl+V", "Ctrl+ve" },
        { "v", "ve" },
        { "Carlos V", "Carlos quinto" },
        { "siglo V", "siglo cinco" },
        { "Siglo X", "Siglo diez" },
        { "w", "doble \xfa" },
        { "www", "doble \xfa doble \xfa doble \xfa" },
        { "Es la O.N.U.", "Es la ONU." },
    };
    /* what the engine reads right, and is to stay as it was */
    static const char *const KEPT[] = {
        "La reuni\xf3n es a las 10:30.", "a las 3.15", "p\xe1gina 1 de 20", "nivel 1 encabezado",
        "En 1995 naci\xf3 Ana.", "T\xfa y yo.", "El ID es 5.", "Cap\xedtulo VI", "50 km/h",
        "MP3 y F12", "Sr. L\xf3pez", "El 50% de 2026.", "Sep. 5",
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_WORDS;
    int v = first_voice("es"), i, n = (int)(sizeof SAME / sizeof SAME[0]);
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < n + (int)(sizeof KEPT / sizeof KEPT[0]); i++) {
        const char *is = i < n ? SAME[i].is : KEPT[i - n], *as = i < n ? SAME[i].as : is;
        sink was = {0}, a = {0}, b = {0};

        say_at("es", v, tvtts_voice_pitch(v), OFF, is, &was);
        say_at("es", v, tvtts_voice_pitch(v), WHOLE, is, &a);
        say_at("es", v, tvtts_voice_pitch(v), i < n ? WHOLE : OFF, as, &b);
        sprintf(what, "es: text %d is %s", i, i < n ? "said the way it should be, and was not"
                                                    : "as it was");
        check(a.n > 0 && same(&a, &b) && same(&a, &was) == (i >= n), what);
        sink_free(&was);
        sink_free(&a);
        sink_free(&b);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_WORDS in German: the same, and a list of words with their sounds, and better rules
 * for where a word is cut and which part of it has the stress.
 */
static void test_de_words(void)
{
    static const struct { const char *is, *as; } SAME[] = {
        { "Seite 1 von 5", "Seite eins von 5" },
        { "1 Datei", "eine Datei" },
        { "Kapitel 201", "Kapitel 200 eins" },
        { "1 Million", "eine Million" },
        { "1.234.567", "eine Million 234567" },
        { "3,14", "drei Komma eins vier" },
        { "0,5", "null Komma f\xfcnf" },
        { "am 24.12.2026", "am vierundzwanzigsten Dezember 2026" },
        { "3. Oktober", "dritter Oktober" },
        { "das 3. Kapitel", "das dritte Kapitel" },
        { "5,50 \x80", "f\xfcnf Euro f\xfcnfzig" },
        { "0,99 \x80", "neunundneunzig Cent" },
        { "$5.25", "f\xfcnf Dollar f\xfcnfundzwanzig" },
        { "20 \xb0" "C", "20 Grad Celsius" },
        { "10 m\xb2", "10 Quadratmeter" },
        { "20-30", "20 bis 30" },
        { "5 x 3", "f\xfcnf mal drei" },
        { "Version 1.2.3", "Version eins Punkt zwei Punkt drei" },
        { "Ludwig XIV. war K\xf6nig.", "Ludwig der vierzehnte war K\xf6nig." },
        { "Kapitel IV", "Kapitel vier" },
        { "www.beispiel.de", "www Punkt beispiel Punkt D E" },
        { "o. \xc4.", "oder \xc4hnliches." },
        { "DER MANN IST DA", "der MANN ist da" },
        { "Handy", "H\xe4ndi" },
        { "Chef", "Scheff" },
        { "Team", "Tiem" },
    };
    static const char *const KEPT[] = {
        "Es ist 15:30 Uhr.", "Um 10.30 Uhr.", "1995 war es kalt.", "50 % der Leute.",
        "Das Haus steht am See.", "z. B. hier", "Nr. 5", "1/2 Liter", "100 km/h", "Dr. Meier",
        "PC, USA, EU", "am 3. Oktober", "21 Dateien",
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_WORDS;
    int v = first_voice("de"), i, n = (int)(sizeof SAME / sizeof SAME[0]);
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < n + (int)(sizeof KEPT / sizeof KEPT[0]); i++) {
        const char *is = i < n ? SAME[i].is : KEPT[i - n], *as = i < n ? SAME[i].as : is;
        sink was = {0}, a = {0}, b = {0};

        say_at("de", v, tvtts_voice_pitch(v), OFF, is, &was);
        say_at("de", v, tvtts_voice_pitch(v), WHOLE, is, &a);
        say_at("de", v, tvtts_voice_pitch(v), i < n ? WHOLE : OFF, as, &b);
        sprintf(what, "de: text %d is %s", i, i < n ? "said the way it should be, and was not"
                                                    : "as it was");
        check(a.n > 0 && same(&a, &b) && same(&a, &was) == (i >= n), what);
        sink_free(&was);
        sink_free(&a);
        sink_free(&b);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_VOWELS in German: the vowel of "schoen" is further forward, and no other is.
 */
static void test_de_vowels(void)
{
    static const char *const W[] = { "H\xf6he.", "B\xf6se.", "\xd6l." };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_VOWELS;
    int v = first_voice("de"), i;
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < 4; i++) {
        const char *text = i < 3 ? W[i] : "Kommt der Zug am Abend sp\xe4ter? K\xfc" "che, Buch, sieben Tage.";
        sink off = {0}, on = {0};
        int was, is;

        say_at("de", v, tvtts_voice_pitch(v), OFF, text, &off);
        say_at("de", v, tvtts_voice_pitch(v), WHOLE, text, &on);
        was = (int)(100 * band(&off, 1470, 1590) / (band(&off, 1240, 1360) + 1));
        is = (int)(100 * band(&on, 1470, 1590) / (band(&on, 1240, 1360) + 1));
        if (i < 3)
            printf("    [de, text %d, 1530 Hz against 1300: %d%% as it was, %d%%]\n", i, was, is);
        sprintf(what, i < 3 ? "de: the vowel of text %d has moved, and nothing is longer"
                            : "de: a text with no such vowel is as it was", i);
        check(on.n == off.n && (i < 3 ? is * 2 > was * 3 : same(&on, &off)), what);
        sink_free(&off);
        sink_free(&on);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_RHYTHM in German: sounds as long as people make them, and a voice as fast as it was.
 */
static void test_de_rhythm(void)
{
    static const char TEXT[] =
        "Die Kinder spielen heute im Garten, aber der Vater arbeitet noch zwei Stunden. "
        "Der Zug aus K\xf6ln kommt zehn Minuten sp\xe4ter an. Mein Bruder hat einen neuen "
        "Rechner gekauft, und er funktioniert noch nicht.";
    static const int WPM[] = { 80, 120, 150, 200, 300 };
    static const char *const ONE[] = { "a", "Ja.", "Tsch\xfc\xdf!", "Pst.", "K\xf6pfe", ", ,", "Hm" };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_RHYTHM;
    int v = first_voice("de"), i, voice;
    char what[120];

    if (v < 0)
        return;
    for (i = 0; i < (int)(sizeof WPM / sizeof WPM[0]); i++) {
        uint32_t off = spoken_for(v, WPM[i], OFF, TEXT), on = spoken_for(v, WPM[i], WHOLE, TEXT);
        int ok = on > 0 && on != off && on * 100 > off * 92 && on * 100 < off * 108;

        sprintf(what, "de: %d words a minute is as fast as it was, with other lengths", WPM[i]);
        check(ok, what);
        if (!ok)
            printf("     %u samples, and %u without\n", (unsigned)on, (unsigned)off);
    }
    {
        uint32_t fine = spoken_for(v, 150, WHOLE, TEXT);
        uint32_t cut = spoken_for(v, 150, WHOLE & ~TVTTS_EXT_FINE, TEXT);

        check(cut * 100 > fine * 90 && cut * 100 < fine * 112, "de: and about that without the fine rate");
    }
    for (i = 0; i < (int)(sizeof ONE / sizeof ONE[0]); i++) {   /* no sound, or only one, around it */
        uint32_t on = spoken_for(v, 150, WHOLE, ONE[i]), off = spoken_for(v, 150, OFF, ONE[i]);

        sprintf(what, "de: a very short text, %d, is spoken with the timing", i);
        check(on * 2 >= off && on <= off * 2, what);
    }
    for (voice = v; voice < tvtts_voice_count() && strcmp(tvtts_voice_language(voice), "de") == 0; voice++) {
        sink a = {0};
        size_t k;
        int most = 0;

        say_at("de", voice, tvtts_voice_pitch(voice), WHOLE, TEXT, &a);
        for (k = a.n > 400 ? a.n - 400 : 0; k < a.n; k++)
            if (a.pcm[k] > most || -a.pcm[k] > most)
                most = a.pcm[k] < 0 ? -a.pcm[k] : a.pcm[k];
        sprintf(what, "de: %s ends in silence with the timing", tvtts_voice_name(voice));
        check(a.n > 0 && most < 1000, what);
        sink_free(&a);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_WORDS in Italian: what the signs become, the words of the list, and where the stress
 * is.  A text that is said like another one is the same samples.
 */
static void test_it_words(void)
{
    static const struct { const char *is, *as; } SAME[] = {
        { "1 amica", "un'amica" },
        { "1 pagina", "una pagina" },
        { "2.5.1", "2 punto 5 punto 1" },
        { "192.168.1.1", "192 punto 168 punto 1 punto 1" },
        { "3 m\xb2", "3 metri quadrati" },
        { "20 \xb0" "C", "20 gradi" },
        { "5,50 \x80", "cinque euro e cinquanta" },
        { "0,99 \x80", "novantanove centesimi" },
        { "$5.25", "cinque dollari e venticinque" },
        { "ore 9:30", "ore nove e trenta" },
        { "Luigi XIV", "Luigi quattordicesimo" },
        { "II guerra mondiale", "seconda guerra mondiale" },
        { "COME SI FA", "come si fa" },
        { "guardo la TV", "guardo la tiv\xf9" },
        { "premi CTRL", "premi control" },
        { "e-mail", "email" },
        { "mario@esempio.it", "mario chiocciola esempio punto itt" },
        { "chip", "cip" },
        { "team", "tim" },
    };
    static const char *const KEPT[] = {
        "La casa \xe8 grande.", "Oggi piove molto.", "Varese (VA)", "Dott. Rossi", "10 libri",
        "1995", "il 25% della gente", "ecc.", "21 libri", "12.500 persone",
    };
    /* the vowel with the stress is longer than it was */
    static const char *const MOVED[] = {
        "mettersi", "andarsene", "chiudi", "riavvio", "chiedersi", "uccide", "tartufo", "lui sa",
    };
    const unsigned OFF = WHOLE & ~(TVTTS_EXT_WORDS | TVTTS_EXT_VOWELS);
    const unsigned ON = WHOLE & ~TVTTS_EXT_VOWELS;
    int v = first_voice("it"), i, n = (int)(sizeof SAME / sizeof SAME[0]);
    int m = n + (int)(sizeof KEPT / sizeof KEPT[0]), all = m + (int)(sizeof MOVED / sizeof MOVED[0]);
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < all; i++) {
        const char *is = i < n ? SAME[i].is : i < m ? KEPT[i - n] : MOVED[i - m];
        sink was = {0}, a = {0}, b = {0};

        say_at("it", v, tvtts_voice_pitch(v), OFF, is, &was);
        say_at("it", v, tvtts_voice_pitch(v), ON, is, &a);
        if (i < n)
            say_at("it", v, tvtts_voice_pitch(v), ON, SAME[i].as, &b);
        sprintf(what, "it: text %d is %s", i, i < n || i >= m
                ? "said the way it should be, and was not" : "as it was");
        check(a.n > 0 && (i >= n || same(&a, &b)) && same(&a, &was) == (i >= n && i < m), what);
        sink_free(&was);
        sink_free(&a);
        sink_free(&b);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_VOWELS in Italian: an E and an O with the stress are open or closed as they are said,
 * and nothing happens to a word that was right.
 */
static void test_it_vowels(void)
{
    static const char *const PUT[] = { "dopo", "lettera", "era", "oggi", "vostro", "esercito" };
    static const char *const RIGHT[] = { "sera", "mese", "casa", "finestra", "verde" };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_VOWELS;
    int v = first_voice("it"), i, n = (int)(sizeof PUT / sizeof PUT[0]);
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < n + (int)(sizeof RIGHT / sizeof RIGHT[0]); i++) {
        const char *text = i < n ? PUT[i] : RIGHT[i - n];
        sink off = {0}, on = {0};

        say_at("it", v, tvtts_voice_pitch(v), OFF, text, &off);
        say_at("it", v, tvtts_voice_pitch(v), WHOLE, text, &on);
        sprintf(what, "it: the vowel of word %d %s", i, i < n ? "is open, and was closed" : "is as it was");
        check(on.n > 0 && same(&on, &off) == (i >= n), what);
        sink_free(&off);
        sink_free(&on);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_RHYTHM in Italian: sounds as long as people make them, and a voice as fast as it was.
 */
static void test_it_rhythm(void)
{
    static const char TEXT[] =
        "I bambini giocano nel giardino, ma il padre lavora ancora due ore. "
        "Il treno da Torino arriva dieci minuti pi\xf9 tardi. Mia sorella ha comprato un "
        "nuovo computer, e non funziona ancora.";
    static const int WPM[] = { 80, 120, 150, 200, 300 };
    static const char *const ONE[] = { "a", "S\xec.", "Ciao!", "Pst.", "Pizza", ", ,", "Rr" };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_RHYTHM;
    int v = first_voice("it"), i, voice;
    char what[120];

    if (v < 0)
        return;
    for (i = 0; i < (int)(sizeof WPM / sizeof WPM[0]); i++) {
        uint32_t off = spoken_for(v, WPM[i], OFF, TEXT), on = spoken_for(v, WPM[i], WHOLE, TEXT);
        int ok = on > 0 && on != off && on * 100 > off * 92 && on * 100 < off * 108;

        sprintf(what, "it: %d words a minute is as fast as it was, with other lengths", WPM[i]);
        check(ok, what);
        if (!ok)
            printf("     %u samples, and %u without\n", (unsigned)on, (unsigned)off);
    }
    {
        uint32_t fine = spoken_for(v, 150, WHOLE, TEXT);
        uint32_t cut = spoken_for(v, 150, WHOLE & ~TVTTS_EXT_FINE, TEXT);

        check(cut * 100 > fine * 90 && cut * 100 < fine * 112, "it: and about that without the fine rate");
    }
    for (i = 0; i < (int)(sizeof ONE / sizeof ONE[0]); i++) {   /* no sound, or only one, around it */
        uint32_t on = spoken_for(v, 150, WHOLE, ONE[i]), off = spoken_for(v, 150, OFF, ONE[i]);

        sprintf(what, "it: a very short text, %d, is spoken with the timing", i);
        check(on * 2 >= off && on <= off * 2, what);
    }
    for (voice = v; voice < tvtts_voice_count() && strcmp(tvtts_voice_language(voice), "it") == 0; voice++) {
        sink a = {0};
        size_t k;
        int most = 0;

        say_at("it", voice, tvtts_voice_pitch(voice), WHOLE, TEXT, &a);
        for (k = a.n > 400 ? a.n - 400 : 0; k < a.n; k++)
            if (a.pcm[k] > most || -a.pcm[k] > most)
                most = a.pcm[k] < 0 ? -a.pcm[k] : a.pcm[k];
        sprintf(what, "it: %s ends in silence with the timing", tvtts_voice_name(voice));
        check(a.n > 0 && most < 1000, what);
        sink_free(&a);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_RHYTHM in Italian: the eight voices after Piero and Sergio, which had the shortest
 * consonants that there are, take as long as Piero does.
 */
static void test_it_voices(void)
{
    static const char TEXT[] = "Tutti i gatti della contessa bevono il latte dal piatto.";
    const unsigned OFF = WHOLE & ~TVTTS_EXT_RHYTHM;
    int v = first_voice("it"), i;
    sink piero = {0};
    char what[96];

    if (v < 0)
        return;
    say_rate("it", v, 150, WHOLE, TEXT, &piero);
    for (i = 2; i < 10; i++) {
        sink off = {0}, on = {0};
        int ok;

        say_rate("it", v + i, 150, OFF, TEXT, &off);
        say_rate("it", v + i, 150, WHOLE, TEXT, &on);
        ok = on.n * 100 > piero.n * 98 && on.n * 100 < piero.n * 102 && off.n * 100 < on.n * 92;
        sprintf(what, "it: %s takes as long as Piero, and was quicker", tvtts_voice_name(v + i));
        check(ok, what);
        if (!ok)
            printf("     %u samples, %u before and %u for Piero\n", (unsigned)on.n, (unsigned)off.n,
                   (unsigned)piero.n);
        sink_free(&off);
        sink_free(&on);
    }
    sink_free(&piero);
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_CONSONANTS in Spanish: a consonant goes by the sound beside it, across words too.
 */
static void test_es_consonants(void)
{
    /* changed with the flag, or not */
    static const struct { const char *text; int changed; } T[] = {
        { "caldo", 1 }, { "La boca.", 1 }, { "Mi gato.", 1 }, { "Los dedos.", 1 },
        { "En casa.", 1 }, { "Un gato.", 1 }, { "Desviar.", 1 },
        { "Boca.", 0 }, { "Un dedo.", 0 }, { "Lago.", 0 }, { "Hola. Dame.", 0 }, { "Banco.", 0 },
        { "Un vaso.", 0 }, { "Desde.", 0 }, { "El d\xed" "a.", 0 },
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_CONSONANTS;
    int v = first_voice("es"), i;
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
        sink on = {0}, off = {0};

        say_at("es", v, tvtts_voice_pitch(v), OFF, T[i].text, &off);
        say_at("es", v, tvtts_voice_pitch(v), WHOLE, T[i].text, &on);
        sprintf(what, "es: the consonants of text %d %s", i, T[i].changed ? "have changed"
                                                                          : "are as they were");
        check(on.n > 0 && same(&on, &off) == !T[i].changed, what);
        sink_free(&on);
        sink_free(&off);
    }
    tvtts_set_extensions(WHOLE);
}

static void test_fr_words(void)
{
    static const struct { const char *is, *as; } SAME[] = {
        { "La vente est l\xe0.", "La vante est l\xe0." },
        { "Les prix augmentent.", "Les prix augmente." },
        { "Le c\x9cur bat.", "Le coeur bat." },
        { "Il a 25 \x80 sur lui.", "Il a 25 euros sur lui." },
        { "\x80" "25 ou 1 \x80.", "25 euros ou 1 euro." },
        { "12,50 \x80 et 0,50 \x80.", "12 euros 50 et 50 centimes." },
        { "1\xa0" "500,00\xa0\x80/mois", "1 500 euros par mois" },
        { "5 M\x80, 2,5 k\x80.", "5 millions d'euros, 2500 euros." },
        { "Chambre n\xb0 5, N\xb0" "6.", "Chambre num\xe9ro 5, num\xe9ro 6." },
        { "M. Dupont et M. Le Goff.", "Monsieur Dupont et Monsieur Le Goff." },
        { "M. et Mme Dupont, Mr Paul.", "Monsieur et Mme Dupont, Monsieur Paul." },
        { "Vous\xa0venez\xa0?", "Vous venez ?" },
    };
    /* what is to stay as it was */
    static const char *const KEPT[] = {
        "Le moment.", "Un client content.", "Tous les jours.", "Tel : 01 23.", "Jean chante.",
        "C'est M. Il part.", "Le pull M. noir.", "Taille M Noir.", "S. M. Dupont.", "25 $ et 20 \xb0" "C.",
    };
    static const char *const FIXED[] = {
        "Les gens peuvent rire.", "Un tel homme.", "Il est fatigu\xe9.", "Ils sont tous partis.",
        "Il a dix-huit ans.", "Vingt-cinq.", "\xc0 l'est.",
        "Qu'est-ce que c'est ?",
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_WORDS;
    int v = first_voice("fr"), i;
    char what[96];

    if (v < 0)
        return;
    for (i = 0; i < (int)(sizeof SAME / sizeof SAME[0]); i++) {
        sink a = {0}, b = {0}, c = {0}, d = {0};

        say_at("fr", v, tvtts_voice_pitch(v), OFF, SAME[i].is, &a);
        say_at("fr", v, tvtts_voice_pitch(v), OFF, SAME[i].as, &b);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, SAME[i].is, &c);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, SAME[i].as, &d);
        sprintf(what, "fr: %d is said the way it should be, and was not", i);
        check(c.n > 0 && same(&c, &d) && !same(&a, &b), what);
        sink_free(&a);
        sink_free(&b);
        sink_free(&c);
        sink_free(&d);
    }
    for (i = 0; i < (int)(sizeof KEPT / sizeof KEPT[0] + sizeof FIXED / sizeof FIXED[0]); i++) {
        int kept = i < (int)(sizeof KEPT / sizeof KEPT[0]);
        const char *text = kept ? KEPT[i] : FIXED[i - (int)(sizeof KEPT / sizeof KEPT[0])];
        sink off = {0}, on = {0};

        say_at("fr", v, tvtts_voice_pitch(v), OFF, text, &off);
        say_at("fr", v, tvtts_voice_pitch(v), WHOLE, text, &on);
        sprintf(what, "fr: text %d %s", i, kept ? "is as it was" : "has changed");
        check(on.n > 0 && same(&on, &off) == kept, what);
        sink_free(&off);
        sink_free(&on);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_NOISE: the noise of a Spanish sentence is where its voice is, however many
 * there have been.
 */
#define HISS_MAX 600

/* Which hundredths of a second of a stretch are hiss, by how much the samples turn. */
static int hiss_of(const sink *s, uint32_t from, uint32_t to, uint8_t *out)
{
    static int v[HISS_MAX];
    int n = 0, top = 1, i;
    uint32_t k;

    for (; from + 112 < to && n < HISS_MAX; from += 110, n++) {
        int sum = 0;

        for (k = from + 2; k < from + 112; k++) {
            int d = s->pcm[k] - 2 * s->pcm[k - 1] + s->pcm[k - 2];

            sum += (d < 0 ? -d : d) / 16;
        }
        v[n] = sum;
        if (sum > top)
            top = sum;
    }
    for (i = 0; i < n; i++)
        out[i] = (uint8_t)(v[i] * 4 > top);
    return n;
}

/* How much of the hiss of either of two sentences is hiss in both, in a hundred. */
static int hiss_alike(const sink *s, int a, int b)
{
    static uint8_t x[HISS_MAX], y[HISS_MAX];
    int n = hiss_of(s, s->mark_pos[a], s->mark_pos[a + 1], x);
    int m = hiss_of(s, s->mark_pos[b], s->mark_pos[b + 1], y);
    int i, both = 0, either = 0;

    for (i = 0; i < n && i < m; i++) {
        both += x[i] && y[i];
        either += x[i] || y[i];
    }
    return either > 0 ? both * 100 / either : 0;
}

/* Samples after the last that is heard. */
static int quiet_end(const sink *s)
{
    size_t i = s->n;

    while (i > 0 && s->pcm[i - 1] < 150 && s->pcm[i - 1] > -150)
        i--;
    return (int)(s->n - i);
}

static void test_es_noise(void)
{
    static const char ONE[] = "Se\xf1ores, que pasen todos, que hace fr\xedo.";
    const unsigned OFF = WHOLE & ~TVTTS_EXT_NOISE;
    int es = first_voice("es"), k, lo = 100, hi = 0, i;
    char t[2400], *q = t;

    for (i = 0; i < 24; i++)
        q += sprintf(q, "\x1b[%di%s ", i + 1, ONE);
    for (k = 0; k < 11; k++) {
        sink off = {0}, on = {0};
        int a, b;

        say_at("es", es + k, tvtts_voice_pitch(es + k), OFF, t, &off);
        say_at("es", es + k, tvtts_voice_pitch(es + k), WHOLE, t, &on);
        a = hiss_alike(&off, 2, 22);
        b = hiss_alike(&on, 2, 22);
        if (a > hi)
            hi = a;
        if (b < lo)
            lo = b;
        sink_free(&off);
        sink_free(&on);
    }
    printf("    [hiss of the 23rd sentence where the third's is, of a hundred: "
           "at most %d without, at least %d with]\n", hi, lo);
    check(lo >= 50 && hi <= 40, "Spanish: the noise stays in step with the voice");

    {
        sink off = {0}, on = {0};

        *q = 0;
        for (i = 0, q = t; i < 40; i++)
            q += sprintf(q, "%s ", ONE);
        say_at("es", es, tvtts_voice_pitch(es), OFF, t, &off);
        say_at("es", es, tvtts_voice_pitch(es), WHOLE, t, &on);
        printf("    [silence after 40 sentences, samples: %d without, %d with]\n", quiet_end(&off), quiet_end(&on));
        check(quiet_end(&on) > 3300 && quiet_end(&off) < 1100, "Spanish: and the end of a paragraph is not cut");
        sink_free(&off);
        sink_free(&on);
    }
    {
        sink off = {0}, on = {0};
        static const char NONE[] = "Buenos d\xed" "as, se\xf1or. Mi hijo vive en esa mesa, y toma leche. \xbfViene usted? Vamos.";

        say_at("es", es, tvtts_voice_pitch(es), OFF, NONE, &off);
        say_at("es", es, tvtts_voice_pitch(es), WHOLE, NONE, &on);
        check(same(&off, &on), "Spanish: and where there is no such K nothing is changed");
        sink_free(&off);
        sink_free(&on);
    }
    {
        /* with the tail that goes into what is after it, so that nothing differs before
         * the next sound that is noise: the S of the first, a third of a second in */
        static const char *const W[] = { "Casa.", "Que hace.", "Claro, se\xf1or.", "Cinco. Crisis.", "Quiz\xe1s." };
        int as = 1;

        for (k = 0; k < (int)(sizeof W / sizeof W[0]); k++) {
            sink off = {0}, on = {0};
            size_t n;

            /* (at the engine's own timing, which is when the S is) */
            say_at("es", es, tvtts_voice_pitch(es), OFF & ~TVTTS_EXT_RHYTHM, W[k], &off);
            say_at("es", es, tvtts_voice_pitch(es), WHOLE & ~TVTTS_EXT_RHYTHM, W[k], &on);
            for (n = 0; n < off.n && n < on.n && off.pcm[n] == on.pcm[n]; n++)
                ;
            printf("    [%d samples of %d are the same]\n", (int)n, (int)off.n);
            if (n < 3300)
                as = 0;
            sink_free(&off);
            sink_free(&on);
        }
        check(as, "Spanish: and the K is as it was");
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * TVTTS_EXT_LONG: all of a text, however long; see src/tv_feed.h and src/tv_room.h.
 */
#define LONG_MARKS 300          /* MAX_MARKS is fewer, so these are counted here */

typedef struct {
    uint32_t n, next, wrong, ends, after;
    uint32_t stop;
} long_sink;

static int long_event(const tvtts_event *ev, void *user)
{
    long_sink *l = (long_sink *)user;

    if (ev->type == TVTTS_AUDIO) {
        l->n += ev->count;
        l->after += ev->count;
        if (l->stop != 0 && l->n > l->stop)
            return 1;
    } else if (ev->type == TVTTS_MARK) {
        /* 1 to 250 and again, in order, and each with sound since the last */
        if (ev->mark != l->next % 250 + 1 || (l->next > 0 && l->after < 400))
            l->wrong++;
        l->next++;
        l->after = 0;
    } else if (ev->type == TVTTS_END) {
        l->ends++;
    }
    return 0;
}

/* `count` of the same thing, each with a mark before it, and `per` of them to a line. */
static char *long_text(const char *what, int count, int per)
{
    char *t = (char *)malloc((strlen(what) + 12) * (size_t)count + 1), *q = t;
    int i;

    for (i = 0; i < count; i++)
        q += sprintf(q, "\x1b[%di%s%s", i % 250 + 1, what, (i + 1) % per == 0 ? "\n" : " ");
    *q = 0;
    return t;
}

static void long_say(const char *lang, unsigned ext, const char *text, size_t n, long_sink *out)
{
    tvtts_synth *t;

    memset(out, 0, sizeof *out);
    tvtts_set_extensions(ext);
    t = tvtts_create_lang(11025, lang);
    tvtts_speak_bytes(t, text, (uint32_t)n, long_event, out);
    tvtts_destroy(t);
}

static void test_long(void)
{
    static const struct { const char *lang, *one; } L[] = {
        { "en", "The old man walked down to the river, and looked at the boats." },
        { "en-GB", "The old man walked down to the river, and looked at the boats." },
        { "es", "El hombre viejo, que vive en la casa, dijo que no." },
        { "fr", "Le vieil homme est descendu, et a vu les bateaux." },
        { "de", "Der alte Mann ging zum Fluss, und sah sich die Boote an." },
        { "it", "Il vecchio uomo scese al fiume, e vide le barche." },
        /* today's weather is very good, and we go to the park with Windows */
        { "zh", "\xe4\xbb\x8a\xe5\xa4\xa9\xe5\xa4\xa9\xe6\xb0\x94\xe5\xbe\x88\xe5\xa5\xbd\xef\xbc\x8c"
                "\xe6\x88\x91\xe4\xbb\xac\xe5\x8e\xbbWindows\xe5\x85\xac\xe5\x9b\xad\xe3\x80\x82" },
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_LONG;
    char what[128];
    int l, k;

    for (l = 0; l < (int)(sizeof L / sizeof L[0]); l++) {
        long_sink a, b;
        sink on = {0}, off = {0}, one = {0}, two = {0};
        char *t;
        int zh = strcmp(L[l].lang, "zh") == 0, back = 1;

        for (k = 1; k <= 40; k = k == 1 ? 8 : k * 5) {
            t = long_text(L[l].one, LONG_MARKS, k);
            long_say(L[l].lang, WHOLE, t, strlen(t), &a);
            sprintf(what, "%s: %d sentences, %d to a line, are all said", L[l].lang, LONG_MARKS, k);
            check(a.next == LONG_MARKS && a.wrong == 0 && a.ends == 1, what);
            free(t);
        }

        /* numbers, which are many words each */
        t = long_text("123456", 150, 150);
        long_say(L[l].lang, WHOLE, t, strlen(t), &a);
        sprintf(what, "%s: 150 numbers are all said", L[l].lang);
        check(a.next == 150 && a.wrong == 0 && a.ends == 1, what);
        free(t);

        /* a line of any length comes back: some of these the engines of 1995 looked for the
         * end of for ever */
        for (k = 4070; k < 4092 && !zh; k++) {
            char *q = (char *)malloc((size_t)k + 1);
            int i;

            for (i = 0; i < k; i++)
                q[i] = "casa perro "[i % 11];
            long_say(L[l].lang, WHOLE, q, (size_t)k, &b);
            if (b.ends != 1 || b.n < 1000000)
                back = 0;
            free(q);
        }
        sprintf(what, "%s: a line of every length from 4070 to 4091 is said", L[l].lang);
        check(back, what);
        t = (char *)malloc(70001);
        for (k = 0; k < 70000; k++)
            t[k] = "casa perro "[k % 11];
        long_say(L[l].lang, WHOLE, t, 7000, &a);
        long_say(L[l].lang, WHOLE, t, 70000, &b);
        sprintf(what, "%s: ten times as long a line is ten times as long", L[l].lang);
        check(b.ends == 1 && b.n / 10 > a.n - a.n / 20 && b.n / 10 < a.n + a.n / 20, what);
        free(t);

        /* one that goes in at once is the same, sample for sample */
        t = long_text(L[l].one, zh ? 30 : 48, 7);
        say_at(L[l].lang, first_voice(L[l].lang), 100, OFF, t, &off);
        say_at(L[l].lang, first_voice(L[l].lang), 100, WHOLE, t, &on);
        sprintf(what, "%s: %d characters, which fit, are as they were", L[l].lang, (int)strlen(t));
        check(strlen(t) < 4000 && same(&on, &off) && on.marks == off.marks, what);
        free(t);

        /* and what is said after one that was stopped is that and no more */
        {
            tvtts_synth *f;

            tvtts_set_extensions(WHOLE);
            f = tvtts_create_lang(11025, L[l].lang);
            tvtts_speak_bytes(f, L[l].one, (uint32_t)strlen(L[l].one), on_event, &one);
            tvtts_destroy(f);
            f = tvtts_create_lang(11025, L[l].lang);
            t = long_text(L[l].one, LONG_MARKS, 5);
            memset(&a, 0, sizeof a);
            a.stop = 30000;
            tvtts_speak_bytes(f, t, (uint32_t)strlen(t), long_event, &a);
            tvtts_speak_bytes(f, L[l].one, (uint32_t)strlen(L[l].one), on_event, &two);
            tvtts_destroy(f);
            sprintf(what, "%s: nothing of a text that was stopped is in the next", L[l].lang);
            /* French keeps whether it was asking, and begins a little otherwise for it */
            check(strcmp(L[l].lang, "fr") == 0 ? one.n == two.n : same(&one, &two), what);
            free(t);
        }

        /* a run of marks is nodes, and the window ends at a dozen of them */
        {
            static const char *const W[] = { "car", "fire", "Chapter", "Happier", "tour", "casa", "Haus", "guerre" };
            int got = 0;

            for (k = 0; k < (int)(sizeof W / sizeof W[0]); k++) {
                char q[256], *e = q;
                int i;

                e += sprintf(e, "%s ", W[k]);
                for (i = 0; i < 14; i++)
                    e += sprintf(e, "\x1b[%di", i + 1);
                sprintf(e, "%s.", W[k]);
                memset(&a, 0, sizeof a);
                long_say(L[l].lang, WHOLE, q, strlen(q), &a);
                got += a.next == 14 && a.ends == 1;
            }
            sprintf(what, "%s: fourteen marks in a row after a word", L[l].lang);
            check(got == (int)(sizeof W / sizeof W[0]), what);
        }
        sink_free(&on);
        sink_free(&off);
        sink_free(&one);
        sink_free(&two);
    }
    tvtts_set_extensions(WHOLE);
}

static int end_hz(const sink *s);
static int end_hz_under(const sink *s, int least);

/*
 * TVTTS_EXT_GLIDE: the pitch slides, and nothing else changes.
 */
static void test_glide(void)
{
    static const struct {
        const char *lang, *text;
    } L[] = {
        { "en", "Did you really think so? I thought it was lovely." },
        { "de", "Hast du das wirklich gedacht? Ich fand es schoen." },
        { "fr", "Tu le crois vraiment? Je l'ai trouve tres beau." },
        { "es", "De verdad lo crees? A mi me parecio precioso." },
        { "it", "Lo pensi davvero? A me e sembrato bellissimo." },
        { "en-GB", "Did you really think so? I thought it was lovely." },
    };
    static const int rates[] = { 20, 150, 600 };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_GLIDE;
    int l, r, i;

    check((tvtts_get_extensions() & TVTTS_EXT_GLIDE) != 0, "the glides are on by default");
    for (l = 0; l < (int)(sizeof L / sizeof L[0]); l++) {
        int voice = -1, ok_len = 1, ok_diff = 1, ok_old = 1;
        char what[100];

        for (i = 0; i < tvtts_voice_count() && voice < 0; i++)
            if (strcmp(tvtts_voice_language(i), L[l].lang) == 0)
                voice = i;
        if (voice < 0)
            continue;
        for (r = 0; r < (int)(sizeof rates / sizeof rates[0]); r++) {
            sink a = {0}, b = {0};

            say_rate(L[l].lang, voice, rates[r], OFF, L[l].text, &a);
            say_rate(L[l].lang, voice, rates[r], WHOLE, L[l].text, &b);
            /* the same frames, so the same length, give or take a period at the end */
            if (a.n == 0 || (a.n > b.n ? a.n - b.n : b.n - a.n) > 300)
                ok_len = 0;
            if (same(&a, &b))
                ok_diff = 0;
            sink_free(&a);
            sink_free(&b);
        }
        {
            /* and without TVTTS_EXT_FINE, which it needs, it is not there at all */
            sink a = {0}, b = {0};

            say_rate(L[l].lang, voice, 150, WHOLE & ~TVTTS_EXT_FINE, L[l].text, &a);
            say_rate(L[l].lang, voice, 150, OFF & ~TVTTS_EXT_FINE, L[l].text, &b);
            ok_old = same(&a, &b);
            sink_free(&a);
            sink_free(&b);
        }
        {
            /* played faster it slides faster, so that a sentence still ends where it did:
             * within a tenth, which is what the reading of a pitch is good for in a sound
             * of a third of a second.  These are low voices, and no pitch of theirs is
             * over 250 Hz, where a first formant is. */
            static const char *const TELLS[] = { "I am home.", "Ich bin da.", "Il est venu.",
                                                 "Estoy en casa.", "Sono a casa.", "I am home." };
            sink a = {0}, b = {0};
            int was, is;

            say_rate(L[l].lang, voice, 450, OFF, TELLS[l], &a);
            say_rate(L[l].lang, voice, 450, WHOLE, TELLS[l], &b);
            was = end_hz_under(&a, 44);
            is = end_hz_under(&b, 44);
            printf("    [%s at 450 wpm ends at %d Hz, and with the glides at %d]\n", L[l].lang, was, is);
            sprintf(what, "%s: fast speech ends as low as it did", L[l].lang);
            check(was > 0 && is <= was + was / 10, what);
            sink_free(&a);
            sink_free(&b);
        }
        sprintf(what, "%s: a glide takes no longer", L[l].lang);
        check(ok_len, what);
        sprintf(what, "%s: and does slide", L[l].lang);
        check(ok_diff, what);
        sprintf(what, "%s: and is not there without the fine rate", L[l].lang);
        check(ok_old, what);
    }
    tvtts_set_extensions(WHOLE);
}

/*
 * How far what repeats from one period to the next stands over what does not, in decibels,
 * between two frequencies: in `n` samples from `from`, which are a whole number of periods,
 * `periods` of them.  A voice that is hoarse has much that does not repeat.
 */
static double repeats_db(const sink *s, size_t from, int n, int periods, double lo, double hi)
{
    double in = 0, out = 0;
    int b, k;

    if (from + (size_t)n > s->n)
        return -99;
    for (b = (int)(lo * n / 11025.0) + 1; b <= (int)(hi * n / 11025.0); b++) {
        /* how much there is at b turns in the n samples, as Goertzel has it */
        double turn = 2 * cos(6.283185307179586 * b / n), one = 0, two = 0, power;

        for (k = 0; k < n; k++) {
            double next = s->pcm[from + (size_t)k] + turn * one - two;

            two = one;
            one = next;
        }
        power = one * one + two * two - turn * one * two;
        if (b % periods == 0)
            in += power;
        else
            out += power;
    }
    return 10 * log10((in + 1) / (out + 1));
}

static void steady(uint8_t *fr, int n, int voiced);

/*
 * TVTTS_EXT_GLIDE: a pitch that lies between two whole periods is as smooth as one that is on
 * one.  The generator begins a period on a sample, so such a pitch was held by periods that
 * took turns at two lengths, and the voice was hoarse for it, a high one most.
 */
static void test_glide_smooth(void)
{
    enum { N = 120 };
    static uint8_t fr[N * TVTTS_FRAME_TRACKS];
    static uint16_t half[N], whole[N];
    static const char HELD[] = "\x1b[17;42l\x1b[150g";
    const unsigned OFF = WHOLE & ~TVTTS_EXT_GLIDE;
    sink a = {0}, b = {0};
    tvtts_synth *s;
    double on, off;
    int i, k;

    /* A pitch of 84 held.  The engine makes that 130 samples to the period; with the glides
     * it is 131.25 and the engine's half a sample more, so that four periods are 527
     * samples.  Thirty-two periods of each. */
    say_at("en", 0, 0, OFF, HELD, &a);
    say_at("en", 0, 0, WHOLE, HELD, &b);
    off = repeats_db(&a, 6000, 130 * 32, 32, 1000, 3000);
    on = repeats_db(&b, 6000, 527 * 8, 32, 1000, 3000);
    printf("    [a held pitch from 1 to 3 kHz: %.1f dB on a whole period, %.1f dB between two]\n",
           off, on);
    check(on > 30 && on > off - 6,
          "a pitch between two whole periods is as smooth as one on a whole period");
    sink_free(&a);
    sink_free(&b);

    /* Periods given, of 50.5 samples, so that two are 101.  With the glides every other one
     * begins half a sample on; without, they take turns at 50 and 51 as they always have. */
    steady(fr, N, 1);
    for (i = 0; i < N; i++) {
        half[i] = 101 * TVTTS_PERIOD_UNIT / 2;
        whole[i] = 50 * TVTTS_PERIOD_UNIT;
    }
    for (k = 0; k < 2; k++) {
        tvtts_set_extensions(k ? OFF : WHOLE);
        s = tvtts_create(11025);
        tvtts_speak_frames_periods(s, fr, half, N, on_event, k ? &b : &a);
        tvtts_destroy(s);
    }
    on = repeats_db(&a, 5720, 101 * 40, 80, 1000, 3000);
    off = repeats_db(&b, 5720, 101 * 40, 80, 1000, 3000);
    printf("    [periods of 50.5 from 1 to 3 kHz: %.1f dB with the glides, %.1f dB without]\n", on,
           off);
    check(a.n == b.n && on > 30, "periods given between two samples are as smooth");
    check(off < on - 10, "and without the glides they take turns, as they did");
    sink_free(&a);
    sink_free(&b);

    /* A period that begins on a sample has the engine's own pulse, to the last bit. */
    for (k = 0; k < 2; k++) {
        tvtts_set_extensions(k ? OFF : WHOLE);
        s = tvtts_create(11025);
        tvtts_speak_frames_periods(s, fr, whole, N, on_event, k ? &b : &a);
        tvtts_destroy(s);
    }
    check(a.n > 0 && same(&a, &b), "and a period on a sample is the engine's own, to the bit");
    sink_free(&a);
    sink_free(&b);
    tvtts_set_extensions(WHOLE);
}

/*
 * A given period that moves past a whole number of samples does not make the voice jump.
 * Synth_Frame works out how loud a pulse is, and how long, from the whole samples of its
 * period, so a 256th of a sample could make a voice a quarter louder and end its pulses a
 * sample or two later.  A note held with vibrato on such a period clicked twice in every
 * swing: a C5, at 21.  (With the glides on, so that the pulses of the two begin together.)
 */
static void test_given_pulse(void)
{
    enum { N = 40, FROM = 12, TO = 120 };
    static uint8_t fr[N * TVTTS_FRAME_TRACKS];
    static uint16_t under[N], whole[N];
    sink a = {0}, b = {0};
    double worst = 0;
    int i, p, at = 0;

    steady(fr, N, 1);
    tvtts_set_extensions(WHOLE);
    for (p = FROM; p <= TO; p++) {
        /* the first periods are left out, and the next ten are heard: by the last of
         * them the two are a tenth of a sample apart, and no more */
        size_t from = (size_t)TVTTS_LEAD_FRAMES * 110 + (size_t)p * 6, j;
        double apart = 0, all = 0;

        for (i = 0; i < N; i++) {
            whole[i] = (uint16_t)(p * TVTTS_PERIOD_UNIT);
            under[i] = (uint16_t)(whole[i] - 1);
        }
        for (i = 0; i < 2; i++) {
            tvtts_synth *s = tvtts_create(11025);

            tvtts_speak_frames_periods(s, fr, i ? whole : under, N, on_event, i ? &b : &a);
            tvtts_destroy(s);
        }
        for (j = from; j < from + (size_t)p * 10 && j < a.n && j < b.n; j++) {
            double d = (double)a.pcm[j] - b.pcm[j];

            apart += d * d;
            all += (double)b.pcm[j] * b.pcm[j];
        }
        if (all <= 0 || apart / all > worst) {
            worst = all <= 0 ? 1 : apart / all;
            at = p;
        }
        sink_free(&a);
        sink_free(&b);
    }
    printf("    [a 256th of a sample less than a whole period, %d to %d: %.1f dB at the most, at "
           "%d]\n",
           FROM, TO, 10 * log10(worst + 1e-12), at);
    check(worst < 0.02, "a period a 256th short of a whole one sounds as the whole one does");
}

/*
 * TVTTS_EXT_FINE: every word a minute a rate of its own, in every language.
 */
static void test_fine_rate(void)
{
    static const struct {
        const char *lang, *text;
    } L[] = {
        { "en", "The old man walked down to the river and looked at the boats." },
        { "de", "Der alte Mann ging hinunter zum Fluss und sah sich die Boote an." },
        { "fr", "Le vieil homme est descendu vers le fleuve pour voir les bateaux." },
        { "es", "El viejo bajo hasta el rio para mirar los barcos de la orilla." },
        { "it", "Il vecchio scese fino al fiume per guardare le barche sulla riva." },
        { "en-GB", "The old man walked down to the river and looked at the boats." },
    };
    int l, i, r;

    check((tvtts_get_extensions() & TVTTS_EXT_FINE) != 0,
          "the fine rate is on by default");
    for (l = 0; l < (int)(sizeof L / sizeof L[0]); l++) {
        /* the French and the Spanish timing have a pace of their own, which the fine rate
         * makes by playing the same sounds faster: test_fr_rhythm, test_es_rhythm */
        const unsigned NEW = WHOLE &
                             ~(strcmp(L[l].lang, "fr") == 0 || strcmp(L[l].lang, "es") == 0
                                   ? TVTTS_EXT_RHYTHM : 0);
        const unsigned OLD = NEW & ~TVTTS_EXT_FINE;
        int voice = -1, slow = -1, ok = 1, own;
        char what[100];
        unsigned last = 0;

        for (i = 0; i < tvtts_voice_count(); i++)
            if (strcmp(tvtts_voice_language(i), L[l].lang) == 0) {
                if (voice < 0)
                    voice = i;
                if (tvtts_voice_rate(i) != tvtts_voice_rate(voice))
                    slow = i;
            }
        if (voice < 0)
            continue;
        own = tvtts_voice_rate(voice);

        /* a row's first word a minute, and a voice's own, are as they were up to
         * there; from row 9, because below it the extra pauses go by a pattern that
         * counts on */
        for (r = 9; 46 + 8 * r <= own; r++) {
            sink a = {0}, b = {0};
            int w = 46 + 8 * r + (r == 9 ? 2 : 0);

            if (r == 14 && own == 160)
                w = 160;
            say_rate(L[l].lang, voice, w, OLD, L[l].text, &a);
            say_rate(L[l].lang, voice, w, NEW & ~TVTTS_EXT_GLIDE, L[l].text, &b);
            if (!same(&a, &b)) {
                printf("     %s differs at %d\n", L[l].lang, w);
                ok = 0;
            }
            sink_free(&a);
            sink_free(&b);
        }
        /* (with the glides as they were: TVTTS_EXT_GLIDE changes how the pitch moves
         * and nothing else, and test_glide checks that) */
        sprintf(what, "%s: the rows to its own are still the original's", L[l].lang);
        check(ok, what);
        ok = slow >= 0;
        for (i = voice; ok && i <= slow; i += slow - voice) {
            sink a = {0}, b = {0};

            say_rate(L[l].lang, i, tvtts_voice_rate(i), OLD, L[l].text, &a);
            say_rate(L[l].lang, i, tvtts_voice_rate(i), NEW & ~TVTTS_EXT_GLIDE,
                     L[l].text, &b);
            if (!same(&a, &b))
                ok = 0;
            sink_free(&a);
            sink_free(&b);
        }
        sprintf(what, "%s: and so is every voice at its own rate", L[l].lang);
        check(ok, what);

        /*
         * Faster than that it is the same thing said, in less time, and not the rows,
         * which leave things out: so every part of it keeps its share.  Between two
         * marks is a phrase and the pause after it, and the pauses are what the rows
         * lose first.
         */
        {
            char text[300];
            int f, parts[3][3];

            sprintf(text, "\x1b[1i%s \x1b[2i%s \x1b[3i", L[l].text, L[l].text);
            ok = 1;
            for (f = 0; f < 3; f++) {
                static const int SPEED[] = { 1000, 2500, 4500 };
                sink a = {0};
                tvtts_synth *t = tvtts_create_lang(11025, L[l].lang);

                tvtts_set_voice(t, voice);
                tvtts_set_rate(t, tvtts_rate_of_speed(voice, SPEED[f]));
                tvtts_speak_bytes(t, text, (uint32_t)strlen(text), on_event, &a);
                tvtts_destroy(t);
                if (a.marks != 3 || a.n == 0) {
                    ok = 0;
                } else {
                    parts[f][0] = (int)(a.mark_pos[1] * 1000.0 / a.n);
                    parts[f][1] = (int)((a.mark_pos[2] - a.mark_pos[1]) * 1000.0 / a.n);
                    if (f > 0 && (abs(parts[f][0] - parts[0][0]) > 30 ||
                                  abs(parts[f][1] - parts[0][1]) > 30)) {
                        printf("     %s at %d: %d %d of a thousand, and %d %d\n",
                               L[l].lang, SPEED[f], parts[f][0], parts[f][1],
                               parts[0][0], parts[0][1]);
                        ok = 0;
                    }
                }
                sink_free(&a);
            }
            sprintf(what, "%s: and faster it keeps its timing", L[l].lang);
            check(ok, what);
        }

        /* faster by about as much every time, with no flat and no jump */
        ok = 1;
        for (r = 254; r <= TVTTS_RATE_MAX_FINE; r += 4) {
            sink a = {0};
            char text[200];

            /* (French takes so little time at the top that it needs more of it to tell by) */
            sprintf(text, "%s %s", L[l].text, strcmp(L[l].lang, "fr") == 0 ? L[l].text : "");
            say_rate(L[l].lang, voice, r, WHOLE, text, &a);
            if (last != 0 && (a.n >= last || a.n < last * 95u / 100u)) {
                printf("     %s at %d: %u after %u\n", L[l].lang, r, (unsigned)a.n,
                       last);
                ok = 0;
            }
            last = (unsigned)a.n;
            sink_free(&a);
        }
        sprintf(what, "%s: past 253 every four words a minute are heard", L[l].lang);
        check(ok, what);

        /* speeds, and what they come out as */
        ok = tvtts_rate_of_speed(voice, 1000) == own &&
             tvtts_speed_of_rate(voice, own) == 1000;
        for (i = 340; i <= 5000; i += 60) {
            int w = tvtts_rate_of_speed(voice, i), sp = tvtts_speed_of_rate(voice, w);

            if (sp < i - i / 25 || sp > i + i / 25)
                ok = 0;
        }
        sprintf(what, "%s: a speed is given the rate that comes to it", L[l].lang);
        check(ok, what);
        {
            sink a = {0}, b = {0}, c = {0}, d = {0};
            char esc[300];
            int fast = tvtts_rate_of_speed(voice, 5000), n;

            say_rate(L[l].lang, voice, own, WHOLE, L[l].text, &a);
            say_rate(L[l].lang, voice, fast, WHOLE, L[l].text, &b);
            say_rate(L[l].lang, voice, tvtts_rate_of_speed(voice, 340), WHOLE,
                     L[l].text, &c);
            sprintf(what, "%s: a third to five times as fast  [%d..%d wpm, %.2f %.2f]",
                    L[l].lang, tvtts_rate_of_speed(voice, 340), fast,
                    (double)a.n / c.n, (double)a.n / b.n);
            check(b.n * 42 < a.n * 10 && a.n * 22 < c.n * 10, what);

            /* and in an escape, which the original holds to its 26 rows */
            n = tvtts_rate_sequence(esc, sizeof esc, fast);
            strcpy(esc + n, L[l].text);
            say_rate(L[l].lang, voice, own, WHOLE, esc, &d);
            sprintf(what, "%s: an escape has the same range", L[l].lang);
            check(d.n < b.n + b.n / 4 + 1500 && d.n + 1500 > b.n, what);
            sink_free(&a);
            sink_free(&b);
            sink_free(&c);
            sink_free(&d);
        }
    }

    /* Marks still come where they are, with frames of another length. */
    for (l = 0; l < 5; l++) {
        static char text[1200];
        static const int RATES[] = { 20, 157, 330, 560 };
        int k;

        for (k = 0; k < 4; k++) {
            sink a = {0};
            tvtts_synth *t = tvtts_create_lang(11025, L[l].lang);
            char what[100];
            int ok;
            unsigned step = 0;

            if (t == NULL)
                break;
            text[0] = 0;
            for (i = 1; i <= 6; i++) {
                char m[16];

                tvtts_mark_sequence(m, sizeof m, (uint32_t)i);
                strcat(text, m);
                strcat(text, "Ma na la mo, di na la ma. ");
            }
            tvtts_set_rate(t, RATES[k]);
            tvtts_speak_bytes(t, text, (uint32_t)strlen(text), on_event, &a);
            tvtts_destroy(t);
            ok = a.marks == 6 && a.mark_pos[5] < a.n && a.mark_pos[5] > a.n * 7 / 10;
            for (i = 2; ok && i < 6; i++) {
                step = a.mark_pos[i] - a.mark_pos[i - 1];
                if (step < a.n / 9 || step > a.n / 4)
                    ok = 0;
            }
            if (!ok) {
                sprintf(what, "%s: marks at %d wpm are where they should be",
                        L[l].lang, RATES[k]);
                printf("     %d marks of %u:", a.marks, (unsigned)a.n);
                for (i = 0; i < a.marks && i < 6; i++)
                    printf(" %u", (unsigned)a.mark_pos[i]);
                printf("\n");
                check(0, what);
            }
            sink_free(&a);
        }
    }
    check(1, "marks are where they should be from 20 to 560 wpm");

    /* A frame that is given is a hundredth of a second at any rate. */
    {
        static uint8_t frames[60 * 22];
        uint32_t nf = 60;
        tvtts_synth *t = tvtts_create(11025);
        sink a = {0}, b = {0}, c = {0}, d = {0};

        tvtts_set_extensions(WHOLE);
        for (i = 0; i < (int)sizeof frames; i++)
            frames[i] = (uint8_t)(i % 22 == 17 ? 60 : 20);
        tvtts_speak_frames(t, frames, nf, on_event, &a);
        tvtts_set_rate(t, 500);
        tvtts_speak_frames(t, frames, nf, on_event, &b);
        check(a.n == b.n, "frames take as long at any rate");
        say(t, "The rate comes back after them.", &c);
        tvtts_destroy(t);
        t = tvtts_create(11025);
        tvtts_set_rate(t, 500);
        say(t, "The rate comes back after them.", &d);
        tvtts_destroy(t);
        check(c.n == d.n, "and the rate is put back after them");
        sink_free(&a);
        sink_free(&b);
        sink_free(&c);
        sink_free(&d);
    }

    /* Without the extensions the range is the original's, and a rate below it that
     * was set while they were on is not handed to an engine that would fall over. */
    {
        tvtts_synth *t = tvtts_create(11025);
        sink a = {0};

        tvtts_set_rate(t, 12);
        tvtts_set_extensions(0);
        check(tvtts_rate_of_speed(0, 9000) == TVTTS_RATE_MAX &&
              tvtts_rate_of_speed(0, 1) == TVTTS_RATE_MIN,
              "without the extensions a speed is held to the original's range");
        say(t, "Hello.", &a);
        check(a.n > 1000, "and a rate below it is not a crash");
        tvtts_destroy(t);
        sink_free(&a);
        tvtts_set_extensions(WHOLE);
    }
    check(tvtts_rate_of_speed(-1, 1000) == -1 && tvtts_speed_of_rate(9999, 150) == -1,
          "a voice there is not has no speed");
}

/* The first OpenTV extension: rate above the original's 26-row table.
 * What matters is that it speeds speech up where the original produced
 * nonsense, and that it changes nothing at or below 253 wpm. */
static void test_rate_extension(void)
{
    tvtts_synth *s;
    sink slow, fast, classic, a, b;
    int r;

    /* Below the original's ceiling nothing may change. */
    for (r = 46; r <= 253; r += 23) {
        tvtts_set_extensions(WHOLE & ~TVTTS_EXT_FINE);
        s = tvtts_create(11025);
        tvtts_set_rate(s, r);
        say(s, TEXT, &a);
        tvtts_destroy(s);

        tvtts_set_extensions(0);
        s = tvtts_create(11025);
        tvtts_set_rate(s, r);
        say(s, TEXT, &b);
        tvtts_destroy(s);

        if (!same(&a, &b))
            break;
        sink_free(&a); sink_free(&b);
    }
    check(r > 253, "46..253 wpm is untouched by the extension");
    if (r <= 253)
        printf("     first difference at %d wpm\n", r);
    sink_free(&a); sink_free(&b);

    tvtts_set_extensions(WHOLE & ~TVTTS_EXT_FINE);
    s = tvtts_create(11025);
    tvtts_set_rate(s, 253);
    say(s, TEXT, &slow);
    tvtts_set_rate(s, 400);
    say(s, TEXT, &fast);
    tvtts_destroy(s);
    check(fast.n < slow.n, "400 wpm is shorter than 253, not longer");
    /* 1.4x rather than the 1.8x uniform compression used to give.  The
     * difference is deliberate: squeezing every phoneme alike went straight
     * through the per-phoneme minimum durations and made fast speech
     * mumble, so the minimums now keep most of their length and the time
     * comes out of the steady parts instead. */
    check(slow.n * 100 / fast.n >= 140,
          "and appreciably so -- at least 1.4x");

    /* Which is precisely what the original got wrong. */
    tvtts_set_extensions(0);
    s = tvtts_create(11025);
    tvtts_set_rate(s, 400);
    say(s, TEXT, &classic);
    tvtts_destroy(s);
    check(classic.n > fast.n,
          "the original reads off the table and is slower at 400");

    /* Past the last added row it holds rather than running away again. */
    tvtts_set_extensions(WHOLE & ~TVTTS_EXT_FINE);
    s = tvtts_create(11025);
    tvtts_set_rate(s, 5000);
    say(s, TEXT, &a);
    tvtts_destroy(s);
    check(a.n == fast.n, "an absurd rate clamps to the fastest row");

    sink_free(&slow); sink_free(&fast); sink_free(&classic); sink_free(&a);
    tvtts_set_extensions(WHOLE);
}

/* How strong a sound is from `from` hertz to `to`, as a part of all of it, at any rate: every
 * 25 Hz of it, over stretches of 40 ms that fade in and out, so that what is loud at one
 * frequency is not taken for something at another. */
static double part_of_band(const sink *s, uint32_t hz, int from, int to)
{
    size_t w = hz / 25, at, i;
    double *x = (double *)malloc(w * sizeof *x), in = 0, all = 0;
    int f;

    for (at = 0; at + w <= s->n; at += w / 2) {
        for (i = 0; i < w; i++) {
            double turn = 2 * 3.14159265358979 * (double)i / (double)w;

            x[i] = s->pcm[at + i] * (0.42 - 0.5 * cos(turn) + 0.08 * cos(2 * turn));
            all += x[i] * x[i] * (double)w / 2;
        }
        for (f = from; f < to; f += 25) {
            double c = 2 * cos(2 * 3.14159265358979 * f / hz), a = 0, b = 0, t;

            for (i = 0; i < w; i++) {
                t = x[i] + c * a - b;
                b = a;
                a = t;
            }
            in += a * a + b * b - c * a * b;
        }
    }
    free(x);
    return all > 0 ? in / all : 0;
}

/*
 * The rates over 11 kHz, which the wide-band filter makes (src/port/wide.c).  The engine's
 * own sound is to come through them as it was, with nothing put in over it; and the events
 * come as they do without the filter.
 */
#define WIDE_VOICE 17           /* Dieter, whose s goes up to where the engine ends */
static void test_wide(void)
{
    static const char MARKED[] = "One\x1b[1i two, three\x1b[2i. She sells six fresh fish.\x1b[3i";
    static const int which[] = { TVTTS_SR_16K, TVTTS_SR_22K, TVTTS_SR_32K, TVTTS_SR_44K, TVTTS_SR_48K };
    static const uint32_t hertz[] = { 16000, 22050, 32000, 44100, 48000 };
    char what[128];
    int i, k, lang;

    for (i = 0; i < 5; i++) {
        tvtts_synth *s = tvtts_create(11025), *t = tvtts_create(hertz[i]);
        sink a, b, c;
        int ok;

        check(t != NULL && tvtts_get_sample_rate(t) == which[i] &&
              tvtts_sample_rate_hz(which[i]) == hertz[i], "a synth can be made at a wide rate");
        say(s, MARKED, &a);
        say(t, MARKED, &b);
        _snprintf(what, sizeof what, "%u Hz takes exactly as long", hertz[i]);
        check(b.ended && b.n == (size_t)((unsigned long long)a.n * hertz[i] / 11025), what);
        ok = a.marks == 3 && b.marks == 3 && b.out_of_order == 0;
        for (k = 0; k < 3; k++)
            ok = ok && a.mark[k] == b.mark[k] &&
                 b.mark_pos[k] == (uint32_t)((unsigned long long)a.mark_pos[k] * hertz[i] / 11025);
        check(ok, "and its marks are where they were");
        check(tvtts_set_sample_rate(s, which[i]) == 0 &&
              tvtts_get_sample_rate(s) == which[i], "a synth can be put at it");
        say(s, MARKED, &c);
        check(same(&b, &c), "which is the same as being made at it");
        sink_free(&c);
        say(s, MARKED, &c);
        check(same(&b, &c), "and every time is the same");
        sink_free(&c);

        /* stopped in the middle, and then said again */
        memset(&c, 0, sizeof c);
        c.stop_after = 5000;
        check(tvtts_speak_bytes(s, MARKED, (uint32_t)strlen(MARKED), on_event, &c) == 1 &&
              !c.ended && c.n >= 5000 && c.n < b.n, "it can be stopped");
        sink_free(&c);
        say(s, MARKED, &c);
        check(same(&b, &c), "and nothing of that is left over");
        sink_free(&c);

        check(tvtts_set_sample_rate(s, TVTTS_SR_11K) == 0, "and back");
        say(s, MARKED, &c);
        check(same(&a, &c), "to what it was, sample for sample");
        sink_free(&c);

        /* an s goes on over the engine's band, more quietly, and stops at 8 kHz; and what is
         * under is the engine's */
        sink_free(&a);
        sink_free(&b);
        tvtts_set_voice(t, WIDE_VOICE);
        tvtts_set_voice(s, WIDE_VOICE);
        say(t, "ein sassi s", &a);
        say(s, "ein sassi s", &b);
        {
            double x = part_of_band(&a, hertz[i], 4000, 5200) / part_of_band(&a, hertz[i], 200, 4000);
            double y = part_of_band(&b, 11025, 4000, 5200) / part_of_band(&b, 11025, 200, 4000);
            double top = part_of_band(&a, hertz[i], 5700, 7700) / part_of_band(&a, hertz[i], 4000, 5200);

            _snprintf(what, sizeof what, "what is under is as it was: %.3f and %.3f", x, y);
            check(y > 0.05 && x > y * 0.98 && x < y * 1.02, what);
            _snprintf(what, sizeof what, "and an s has a top: %.4f of what is under it", top);
            check(top > 0.02 && top < 0.5, what);
        }
        if (hertz[i] > 16000) {
            double past = part_of_band(&a, hertz[i], 9500, 11000);

            _snprintf(what, sizeof what, "which stops: %.6f of it is over 9.5 kHz", past);
            check(past < 0.002, what);
        }
        if (hertz[i] > 22050) {
            double past = part_of_band(&a, hertz[i], 12000, 15900);

            _snprintf(what, sizeof what, "and there is nothing over 12 kHz: %.10f", past);
            check(past < 0.0000001, what);
        }
        sink_free(&a);
        sink_free(&b);
        tvtts_destroy(s);
        tvtts_destroy(t);
    }

    /* Every language, one after another on one synth, as a screen reader has it. */
    {
        tvtts_synth *s = tvtts_create(44100);

        for (lang = 0; lang < tvtts_language_count(); lang++) {
            const char *code = tvtts_language(lang);
            tvtts_synth *t = tvtts_create_lang(44100, code), *u = tvtts_create_lang(11025, code);
            sink a, b, c;

            tvtts_set_language(s, code);
            say(s, TEXT, &a);
            say(t, TEXT, &b);
            say(u, TEXT, &c);
            _snprintf(what, sizeof what, "%s at 44100 Hz, after the one before it",
                      tvtts_language_name(code));
            check(tvtts_get_sample_rate(s) == TVTTS_SR_44K && a.n == c.n * 4 && same(&a, &b), what);
            sink_free(&a);
            sink_free(&b);
            sink_free(&c);
            tvtts_destroy(t);
            tvtts_destroy(u);
        }
        tvtts_destroy(s);
    }

    /* The other ways of speaking go through it too, and an empty text is as it was. */
    {
        tvtts_synth *s = tvtts_create(22050), *t = tvtts_create(11025);
        sink a, b;

        memset(&a, 0, sizeof a);
        memset(&b, 0, sizeof b);
        tvtts_speak_phonemes(s, "hE'lo", on_event, &a);
        tvtts_speak_phonemes(t, "hE'lo", on_event, &b);
        check(b.n > 0 && a.n == b.n * 2 && a.ended == b.ended, "phonemes at 22050 Hz");
        sink_free(&a);
        sink_free(&b);
        say(s, "", &a);
        say(t, "", &b);
        check(a.n == b.n * 2 && a.ended == b.ended, "nothing at 22050 Hz");
        sink_free(&a);
        sink_free(&b);
        tvtts_destroy(s);
        tvtts_destroy(t);
    }
}

/* The original's two output rates, 8 kHz and 11.025. */
static void test_sample_rate(void)
{
    tvtts_synth *s = tvtts_create(11025);
    sink a, b;

    check(tvtts_sample_rate_hz(TVTTS_SR_8K) == 8000 &&
          tvtts_sample_rate_hz(TVTTS_SR_11K) == 11025, "the original's two rates");
    check(tvtts_sample_rate_hz(-1) == 0 && tvtts_sample_rate_hz(TVTTS_SR_48K + 1) == 0,
          "and none past the last");
    check(tvtts_get_sample_rate(s) == TVTTS_SR_11K, "11 kHz by default");

    say(s, TEXT, &a);
    check(tvtts_set_sample_rate(s, TVTTS_SR_8K) == 0, "8 kHz is accepted");
    check(tvtts_get_sample_rate(s) == TVTTS_SR_8K, "and reported back");
    say(s, TEXT, &b);
    /* 8000/11025 = 0.73, so the same words at the same speed. */
    check(b.n > a.n * 71 / 100 && b.n < a.n * 74 / 100,
          "8 kHz gives 0.73x the samples for the same words");

    check(tvtts_set_sample_rate(s, TVTTS_SR_11K) == 0, "switching back works");
    sink_free(&b);
    say(s, TEXT, &b);
    check(same(&a, &b), "and returns byte for byte to where it was");

    check(tvtts_set_sample_rate(s, TVTTS_SR_48K + 1) < 0 && tvtts_set_sample_rate(s, -1) < 0,
          "an unknown rate is refused");
    check(tvtts_set_sample_rate(NULL, TVTTS_SR_8K) < 0, "so is a null synth");

    /*
     * Every language has every rate.  A rate that were quietly refused would
     * leave the setting doing nothing, which is worse than failing.
     */
    {
        int lang, which;

        for (lang = 0; lang < tvtts_language_count(); lang++) {
            const char *code = tvtts_language(lang);
            char what[96];

            for (which = TVTTS_SR_8K; which <= TVTTS_SR_48K; which++) {
                tvtts_synth *t = tvtts_create_lang(11025, code);
                sink c = {0}, d = {0};
                int ok;

                _snprintf(what, sizeof what, "%s speaks at %u Hz",
                          tvtts_language_name(code),
                          tvtts_sample_rate_hz(which));
                what[sizeof what - 1] = 0;
                say(t, TEXT, &c);
                ok = tvtts_set_sample_rate(t, which) == 0;
                if (ok) {
                    say(t, TEXT, &d);
                    ok = d.n > 0;
                }
                check(ok, what);
                /* The same words take the same time, so the samples go with
                 * the rate and nothing else. */
                if (ok && which != TVTTS_SR_11K) {
                    double want = (double)c.n *
                        (double)tvtts_sample_rate_hz(which) / 11025.0;
                    _snprintf(what, sizeof what,
                              "and at %u Hz takes the same time to say it",
                              tvtts_sample_rate_hz(which));
                    what[sizeof what - 1] = 0;
                    check((double)d.n > want * 0.99 &&
                          (double)d.n < want * 1.01, what);
                }
                sink_free(&c);
                sink_free(&d);
                tvtts_destroy(t);
            }
        }
    }
    tvtts_destroy(s);

    /* Changing rate re-initialises the engine, which puts its own defaults
     * back: voice 0, pitch 85, 150 wpm, full volume.  Everything the caller
     * asked for has to survive that.  Wanda came back as Peter once. */
    {
        sink here, there, back;
        tvtts_synth *t = tvtts_create(11025);

        tvtts_set_voice(t, 8);            /* Wanda */
        tvtts_set_pitch(t, 133);
        tvtts_set_rate(t, 190);
        say(t, TEXT, &here);

        tvtts_set_sample_rate(t, TVTTS_SR_8K);
        check(tvtts_get_voice(t) == 8, "the voice survives a rate change");
        check(tvtts_get_pitch(t) == 133, "so does the pitch");
        check(tvtts_get_rate(t) == 190, "and the rate");
        say(t, TEXT, &there);

        tvtts_set_sample_rate(t, TVTTS_SR_11K);
        say(t, TEXT, &back);
        check(same(&here, &back),
              "and the audio is identical going out and back again");

        /* The giveaway if the settings had silently reset: the engine's own
         * defaults would make a different utterance, not this one at 8 kHz. */
        check(there.n > here.n * 71 / 100 && there.n < here.n * 74 / 100,
              "8 kHz of the same voice is 0.73x the samples, not a reset one");
        tvtts_destroy(t);
        sink_free(&here); sink_free(&there); sink_free(&back);
    }

    /* A rate there is no way to make is refused outright, in every
     * language, rather than spoken through 11 kHz filters at the wrong rate:
     * anything but 8000 selects the 11 kHz set inside the engine. */
    {
        int lang, refused = 1;

        for (lang = 0; lang < tvtts_language_count(); lang++) {
            tvtts_synth *t = tvtts_create_lang(12000, tvtts_language(lang));

            if (t != NULL) {
                refused = 0;
                tvtts_destroy(t);
            }
        }
        check(refused, "12000 is refused at creation, in every language");
    }
    sink_free(&a); sink_free(&b);
}

/* Bandwidth widening at high rates, after TGSpeechBox.  It must be audible
 * where it applies, silent everywhere the original could reach, and never
 * change how long anything takes -- it is a timbre change, not a timing one. */
static void test_clarity(void)
{
    tvtts_synth *s;
    sink off, on;
    int r;

    check((tvtts_get_extensions() & TVTTS_EXT_CLARITY) != 0,
          "clarity is on by default");

    /* Nothing the original could reach may move.  The two halves of this
     * extension start at different places -- the pitch range narrows from
     * the first added row, the bandwidths widen from about 310 wpm -- but
     * both leave everything up to 253 exactly as it was. */
    for (r = 46; r <= TVTTS_RATE_MAX; r += 23) {
        tvtts_set_extensions(TVTTS_EXT_RATE);
        s = tvtts_create(11025); tvtts_set_rate(s, r); say(s, TEXT, &off);
        tvtts_destroy(s);
        tvtts_set_extensions(WHOLE & ~TVTTS_EXT_FINE);
        s = tvtts_create(11025); tvtts_set_rate(s, r); say(s, TEXT, &on);
        tvtts_destroy(s);
        if (!same(&off, &on))
            break;
        sink_free(&off); sink_free(&on);
    }
    check(r > TVTTS_RATE_MAX,
          "clarity leaves the whole of the original's range alone");
    if (r <= TVTTS_RATE_MAX)
        printf("     first difference at %d wpm\n", r);
    sink_free(&off); sink_free(&on);

    /* At the top of the range it must do something, without retiming. */
    tvtts_set_extensions(TVTTS_EXT_RATE);
    s = tvtts_create(11025); tvtts_set_rate(s, 400); say(s, TEXT, &off);
    tvtts_destroy(s);
    tvtts_set_extensions(WHOLE & ~TVTTS_EXT_FINE);
    s = tvtts_create(11025); tvtts_set_rate(s, 400); say(s, TEXT, &on);
    tvtts_destroy(s);
    check(!same(&off, &on), "and does change the sound at 400 wpm");
    check(off.n == on.n, "without altering the duration by a single sample");
    sink_free(&off); sink_free(&on);

    /* The flags are independent. */
    tvtts_set_extensions(TVTTS_EXT_CLARITY);
    check(tvtts_get_extensions() == TVTTS_EXT_CLARITY,
          "clarity can be had without the rate rows");
    tvtts_set_extensions(WHOLE);
}

/*
 * An ESC[<n>p in the text moves the engine's pitch and reports itself back
 * into the layer above, and Engine_Reset touches neither, so the utterance
 * after one has to be checked, not assumed, to start from the caller's pitch.
 */
static void test_pitch_after_escape(void)
{
    tvtts_synth *s1 = tvtts_create(11025);
    tvtts_synth *s2 = tvtts_create(11025);
    sink high, after, fresh;
    int fa, ff;

    say(s1, "\x1b[200p hello there", &high);    /* 400 Hz, well above speech */
    say(s1, "hello there, this is a test", &after);
    say(s2, "hello there, this is a test", &fresh);

    fa = median_hz(&after);
    ff = median_hz(&fresh);
    printf("     [after a pitch escape %d Hz, on a fresh synth %d Hz]\n", fa, ff);
    check(fa > 0 && ff > 0, "both utterances have a pitch to measure");
    check(fa < ff * 5 / 4, "speech after a pitch escape is not pitched up by it");

    tvtts_destroy(s1); tvtts_destroy(s2);
    sink_free(&high); sink_free(&after); sink_free(&fresh);
}

/*
 * The user lexicon.  Nothing here looked at it until tvtts_add_lexicon was
 * found reporting a stray register byte as its result, which refused every
 * entry in one build and accepted them all in another.  A made-up word is read
 * by the letter-to-sound rules until an entry says otherwise, so an entry has
 * to change how it sounds.  The lexicon is process-wide, which is why the word
 * is one nothing else here says.
 */
static void test_lexicon(void)
{
    tvtts_synth *s = tvtts_create(11025);
    sink rules, entry, again;

    check(tvtts_add_lexicon(NULL, "z%OrblAt") < 0 &&
          tvtts_add_lexicon("zorblat", NULL) < 0,
          "a missing word or pronunciation is refused");
    say(s, "zorblat", &rules);
    check(tvtts_add_lexicon("zorblat", "z%OrblAt") == 0,
          "a lexicon entry is accepted");
    say(s, "zorblat", &entry);
    check(!same(&rules, &entry), "and the word is said as the entry says");
    check(tvtts_add_lexicon("ZORBLAT", "z%OrblAt") == 0,
          "replacing it, spelled in another case, is accepted too");
    say(s, "zorblat", &again);
    check(same(&entry, &again), "and the same entry says the same thing");

    tvtts_destroy(s);
    sink_free(&rules); sink_free(&entry); sink_free(&again);
}

/*
 * TVTTS_EXT_WORDS: the engine's own list of words, which comes after the caller's and does
 * nothing at all when it is off.  tools/difftest.py is what holds the engine without it to
 * the original; here it is that the flag does what it says.
 */
static void test_words(void)
{
    static const struct { const char *text, *off, *on; } W[] = {
        { "closet",       "&KLO1SeTp.",          "&KLo1Z|Tp." },
        { "closets",      "&KLO1SeTS.",          "&KLo1Z|TS." },
        { "headaches",    "&He1taK|S.",          "&He1DA2KS." },
        { "dev",          "&De1F.",              "&De1V." },
        /* the abbreviations that are words as well */
        { "Log in.",      "&Lo1G&i1NCs|Z",       "&Lo1G%iN." },
        { "I ate a fig.", "%I&A1t%@&Fi1GY3",     "%I&A1t%@&Fi1Gp." },
        /* ...and are still abbreviations where they should be */
        { "3 in.",        "&XRE1&i1NCs|Z",       "&XRE1&i1NCs|Z" },
        { "see fig. 5",   "&SE1&Fi1GY3&FI1V.",   "&SE1&Fi1GY3&FI1V." },
    };
    const unsigned OFF = WHOLE & ~TVTTS_EXT_WORDS;
    tvtts_synth *s = tvtts_create(11025), *gb = tvtts_create_lang(11025, "en-GB");
    char got[256], what[128], a[256], b[256];
    sink on = {0}, off = {0};
    int i;

    for (i = 0; i < (int)(sizeof W / sizeof W[0]); i++) {
        tvtts_set_extensions(OFF);
        tvtts_text_to_phonemes(s, W[i].text, got, sizeof got);
        sprintf(what, "\"%s\" is said as the original says it", W[i].text);
        check(strcmp(got, W[i].off) == 0, what);
        tvtts_set_extensions(WHOLE);
        tvtts_text_to_phonemes(s, W[i].text, got, sizeof got);
        sprintf(what, "\"%s\" with the extension", W[i].text);
        check(strcmp(got, W[i].on) == 0, what);
    }

    /* the caller's own word is before the engine's */
    check(tvtts_add_lexicon("inbox", "Bi1~Go") == 0, "a word of the list can be given again");
    tvtts_text_to_phonemes(s, "inbox", got, sizeof got);
    check(strcmp(got, "&Bi1~Go.") == 0, "and is said as the caller has it");

    /* the British list is the accent, and not an extension */
    tvtts_text_to_phonemes(gb, "schedule tomato 30", a, sizeof a);
    tvtts_set_extensions(OFF);
    tvtts_text_to_phonemes(gb, "schedule tomato 30", b, sizeof b);
    check(strcmp(a, b) == 0 && strstr(a, "se1DYbj") != NULL && strstr(a, "X31TE") != NULL,
          "British words do not depend on it");

    /* and no other language has it */
    say_at("es", first_voice("es"), 100, OFF, "closet inbox dev", &off);
    say_at("es", first_voice("es"), 100, WHOLE, "closet inbox dev", &on);
    check(same(&off, &on), "Spanish is not touched");
    tvtts_set_extensions(WHOLE);
    tvtts_destroy(s);
    tvtts_destroy(gb);
    sink_free(&on); sink_free(&off);
}

/*
 * Camel case read as the words it is made of.  The engine has no notion of it --
 * a capital inside a word changes nothing in the letter-to-sound rules -- so
 * this is the library splitting the text, and the test is that a split word says
 * what the same words with a space say.
 */
static void test_camel_case(void)
{
    tvtts_synth *s = tvtts_create(11025);
    sink a, b;
    int i;
    static const struct { const char *joined, *spaced; } cases[] = {
        { "CamelCase",  "Camel Case" },
        { "helloWorld", "hello World" },
        { "HTMLParser", "HTML Parser" },   /* not H T M L Parser */
        { "Camel2Case", "Camel2 Case" },
        { "HTML",       "HTML" },          /* all capitals stays whole */
        { "CAMELCASE",  "CAMELCASE" },
        { "camelcase",  "camelcase" },
    };

    for (i = 0; i < (int)(sizeof cases / sizeof cases[0]); i++) {
        say(s, cases[i].joined, &a);
        say(s, cases[i].spaced, &b);
        if (!same(&a, &b))
            printf("     [%s did not match %s]\n",
                   cases[i].joined, cases[i].spaced);
        check(same(&a, &b), cases[i].joined);
        sink_free(&a); sink_free(&b);
    }

    /* Gated, and with it off a capital inside a word means nothing again. */
    tvtts_set_extensions(WHOLE & ~TVTTS_EXT_CAMEL);
    say(s, "CamelCase", &a);
    say(s, "camelcase", &b);
    tvtts_set_extensions(WHOLE);
    check(same(&a, &b), "with the extension off it is one word again");
    sink_free(&a); sink_free(&b);

    /*
     * Phonemes are text to nobody: a capital names a different phoneme there,
     * so that entry may not be split.
     */
    memset(&a, 0, sizeof a);
    tvtts_speak_phonemes(s, "HeLO", on_event, &a);
    tvtts_set_extensions(WHOLE & ~TVTTS_EXT_CAMEL);
    memset(&b, 0, sizeof b);
    tvtts_speak_phonemes(s, "HeLO", on_event, &b);
    tvtts_set_extensions(WHOLE);
    check(same(&a, &b), "phonemes are never split");
    sink_free(&a); sink_free(&b);

    tvtts_destroy(s);
}

/*
 * The bare formant-frame synthesizer: set the tracks by hand, then hold them.
 *
 * docs/VOICES.md documents this and it is how a parameter frame is driven
 * without going through a phoneme at all.  An extension once changed what `g`
 * froze, and with nothing sounding in front of it that rendered **silence** --
 * which the corpus cannot catch, because difftest runs with the extensions off.
 * So the hold is checked with them on as well as off.
 */
static void test_bare_hold(void)
{
    /* The three lines docs/VOICES.md prints, which it says render three
     * different waveforms. */
    static const char *const LINES[3] = {
        "\x1b[0;60l\x1b[9;100l\x1b[100g",
        "\x1b[0;60l\x1b[9;200l\x1b[100g",
        "\x1b[0;60l\x1b[9;100l\x1b[10;200l\x1b[100g"
    };
    sink off = {0}, on = {0};
    sink w[3];
    int i;

    /* A hold on its own sounds, and sounds the same either way. */
    say_at("en", 0, 0, 0, "\x1b[120g", &off);
    say_at("en", 0, 0, WHOLE & ~TVTTS_EXT_GLIDE, "\x1b[120g", &on);
    check(off.n > 4000, "a hold with nothing before it renders frames");
    check(peak(&off) > 100, "and they are not silence");
    check(same(&off, &on), "and the extensions leave it alone");
    sink_free(&on);
    /* but for TVTTS_EXT_GLIDE, which gives a held pitch its period to a 256th of a
     * sample and not to the sample: as long, and as loud */
    say_at("en", 0, 0, WHOLE, "\x1b[120g", &on);
    check(on.n == off.n && peak(&on) > 100, "and with the glides it is as long and sounds");
    sink_free(&off);
    sink_free(&on);

    /* The same once the tracks have been placed by hand. */
    say_at("en", 0, 0, 0, "\x1b[9;160l\x1b[120g", &off);
    say_at("en", 0, 0, WHOLE & ~TVTTS_EXT_GLIDE, "\x1b[9;160l\x1b[120g", &on);
    check(peak(&on) > 100,
          "a hold after a parameter escape is not silence");
    check(same(&off, &on), "and that is the same either way too");
    sink_free(&off);
    sink_free(&on);

    for (i = 0; i < 3; i++) {
        memset(&w[i], 0, sizeof w[i]);
        say_at("en", 0, 0, WHOLE, LINES[i], &w[i]);
    }
    check(!same(&w[0], &w[1]) && !same(&w[1], &w[2]) && !same(&w[0], &w[2]),
          "the three lines in VOICES.md render three different waveforms");
    for (i = 0; i < 3; i++)
        sink_free(&w[i]);
}

/*
 * tvtts_speak_frames: the synthesizer driven a parameter frame at a time.
 *
 * The escape path (test_bare_hold) places the resonators by hand too, but only
 * for a few frames -- past about ten the queue stops delivering what was asked,
 * and a run of bare holds replays the change sequence instead of holding.  This
 * entry point writes the frames where stage 3 would have, so a long move
 * arrives intact and in one continuous signal.
 */
/*
 * What a caller has set goes with it into another language: the rate and the pitch,
 * and the volume, which did not until a quiet voice was loud in another.
 */
static void test_settings_across_languages(void)
{
    tvtts_synth *s = tvtts_create(11025);
    sink loud = {0}, quiet = {0}, back = {0}, first = {0};
    int de = -1, i;

    for (i = 0; i < tvtts_voice_count() && de < 0; i++)
        if (strcmp(tvtts_voice_language(i), "de") == 0)
            de = i;
    if (de < 0) {
        tvtts_destroy(s);
        return;
    }
    tvtts_set_volume(s, 0x2000);
    tvtts_set_rate(s, 170);
    tvtts_set_pitch(s, 120);
    say(s, "Guten Tag.", &first);
    tvtts_set_voice(s, de);
    check(tvtts_get_rate(s) == 170 && tvtts_get_pitch(s) == 120,
          "the rate and the pitch go with a change of language");
    say(s, "Guten Tag.", &quiet);
    tvtts_set_volume(s, 0xffff);
    say(s, "Guten Tag.", &loud);
    check(peak(&quiet) > 0 && peak(&quiet) * 2 < peak(&loud), "and so does the volume");
    tvtts_set_volume(s, 0x2000);
    tvtts_set_voice(s, 0);
    say(s, "Guten Tag.", &back);
    check(same(&first, &back), "there and back again");
    tvtts_destroy(s);
    sink_free(&loud); sink_free(&quiet); sink_free(&back); sink_free(&first);
}

static void test_speak_frames(void)
{
    enum { N = 60 };
    static uint8_t fr[N * TVTTS_FRAME_TRACKS];
    sink out = {0};
    tvtts_synth *s;
    int i, k;

    /* F1 and F2 sweeping from one vowel posture to another across all N. */
    for (i = 0; i < N; i++) {
        uint8_t *f = fr + (size_t)i * TVTTS_FRAME_TRACKS;
        int f1 = 737 + (298 - 737) * i / (N - 1);
        int f2 = 1225 + (2067 - 1225) * i / (N - 1);

        for (k = 0; k < TVTTS_FRAME_TRACKS; k++)
            f[k] = 0;
        f[0] = 60; f[16] = 14; f[17] = 50; f[18] = 16; f[19] = 8;
        f[9]  = (uint8_t)(f1 / 4);
        f[10] = (uint8_t)((f2 - 500) / 8);
        f[11] = 142; f[12] = 207; f[13] = 60; f[14] = 50; f[15] = 70;
    }

    s = tvtts_create(11025);
    memset(&out, 0, sizeof out);
    tvtts_speak_frames(s, fr, N, on_event, &out);
    tvtts_destroy(s);

    check(out.n > (size_t)N * 80, "the frames render about their own length");
    check(peak(&out) > 100, "and are not silence");

    /* The move has to survive to the end: the second half must differ from the
     * first.  The old escape path froze or looped well before here. */
    {
        size_t half = out.n / 2;
        long a = 0, b = 0;
        size_t j;

        for (j = 0; j + 1 < half; j++)
            a += out.pcm[j] > out.pcm[j + 1] ? 1 : 0;
        for (j = half; j + 1 < out.n; j++)
            b += out.pcm[j] > out.pcm[j + 1] ? 1 : 0;
        check(a > 0 && b > 0, "both halves carry signal");
        check(b * 100 > a * 115,
              "the second half is pitched higher in its zero crossings -- "
              "the sweep reached the end rather than freezing");
    }
    sink_free(&out);

    /* A null frame array with a zero count is not a crash, and a foreign
     * language refuses, as the other English-only entry points do. */
    s = tvtts_create_lang(11025, "es");
    check(tvtts_speak_frames(s, fr, N, on_event, NULL) == -1,
          "speak_frames is English only");
    tvtts_destroy(s);
}

/* ---- phonemes in, frames out --------------------------------------------- */

#define MAX_PHONES 2048

/* What tvtts_phonemes_to_frames hands over, kept, and anything out of order. */
typedef struct {
    uint8_t *tracks;            /* TVTTS_FRAME_TRACKS to a frame */
    uint32_t n, cap;
    char     sym[MAX_PHONES];
    uint32_t sym_frame[MAX_PHONES], sym_stress[MAX_PHONES];
    int      nsym;
    int      ended;
    uint32_t end_frames;
    int      gaps;              /* a frame that was not the one after the last */
    int      late;              /* a phoneme after its own first frame */
    int      after_end;         /* anything after TVTTS_END */
    uint32_t stop_after;        /* stop after this many frames, 0 for never */
} frames;

static int on_frame(const tvtts_frame_event *ev, void *user)
{
    frames *f = (frames *)user;

    if (f->ended)
        f->after_end++;
    if (ev->type == TVTTS_FRAME) {
        if (ev->frame != f->n)
            f->gaps++;
        if (f->n == f->cap) {
            f->cap = f->cap ? f->cap * 2 : 1024;
            f->tracks = (uint8_t *)realloc(f->tracks,
                                           (size_t)f->cap * TVTTS_FRAME_TRACKS);
        }
        memcpy(f->tracks + (size_t)f->n * TVTTS_FRAME_TRACKS, ev->tracks,
               TVTTS_FRAME_TRACKS);
        f->n++;
        if (f->stop_after && f->n >= f->stop_after)
            return 1;
    } else if (ev->type == TVTTS_PHONEME) {
        if (ev->frame < f->n)
            f->late++;
        if (f->nsym < MAX_PHONES) {
            f->sym[f->nsym] = (char)ev->phoneme;
            f->sym_frame[f->nsym] = ev->frame;
            f->sym_stress[f->nsym] = ev->stress;
        }
        f->nsym++;
    } else if (ev->type == TVTTS_END) {
        f->ended = 1;
        f->end_frames = ev->frame;
    }
    return 0;
}

static void frames_free(frames *f)
{
    free(f->tracks);
    memset(f, 0, sizeof *f);
}

/* Spoken as phonemes, and the same phonemes traced and their frames spoken
 * back, on one synth that has already spoken once. */
static int round_trip(int voice, const char *phonemes, uint32_t *n_frames)
{
    tvtts_synth *s = tvtts_create(11025);
    sink a = {0}, a2 = {0}, b = {0};
    frames f;
    int ok;

    memset(&f, 0, sizeof f);
    tvtts_set_voice(s, voice);
    say(s, " ", &a);                    /* past a synth's first utterance */
    sink_free(&a);
    tvtts_speak_phonemes(s, phonemes, on_event, &a);
    tvtts_speak_phonemes(s, phonemes, on_event, &a2);
    tvtts_phonemes_to_frames(s, phonemes, on_frame, &f);
    tvtts_speak_frames(s, f.tracks, f.n, on_event, &b);
    tvtts_destroy(s);
    /* the comparison means something only if speaking it twice agrees */
    ok = a.n > 0 && same(&a, &a2) && same(&a, &b) && f.gaps == 0;
    if (!ok)
        printf("     voice %d: spoken %u, again %u, from %u frames %u samples\n",
               voice, (unsigned)a.n, (unsigned)a2.n, (unsigned)f.n,
               (unsigned)b.n);
    if (n_frames)
        *n_frames = f.n;
    sink_free(&a); sink_free(&a2); sink_free(&b);
    frames_free(&f);
    return ok;
}

/* Everything track 17 says of a phoneme string, in a voice set to a pitch. */
static void pitch_frames(int voice, int pitch, const char *phonemes, frames *f)
{
    tvtts_synth *s = tvtts_create(11025);

    memset(f, 0, sizeof *f);
    tvtts_set_voice(s, voice);
    tvtts_set_pitch(s, pitch);
    tvtts_phonemes_to_frames(s, phonemes, on_frame, f);
    tvtts_destroy(s);
}

/*
 * The pitch of a voice from TextAssist, which is its rule: Peter's contour at Peter's own
 * pitch, a hundred hertz of which is the voice's, Frank's 72 and Kit's 250, and the rest
 * of it `inton` hundredths as far from there; held between what its file has for it, `lo`
 * and `hi` at its own pitch and as far from any other; and, like every voice's, between 50
 * and 500.
 */
static void test_textassist_pitch(int voice, int inton, int lo, int hi, const char *phonemes,
                                  const char *what)
{
    static const int SET[] = { 50, 72, 100, 200, 250, 500 };
    frames p, f;
    int i, wrong = 0, out = 0, moved = 0, own = tvtts_voice_pitch(voice);
    uint32_t k;

    pitch_frames(0, 85, phonemes, &p);
    for (i = 0; i < (int)(sizeof SET / sizeof SET[0]); i++) {
        pitch_frames(voice, SET[i], phonemes, &f);
        if (f.n != p.n || f.n == 0)
            wrong++;
        for (k = 0; k < f.n && k < p.n; k++) {
            int fe = 2 * p.tracks[k * TVTTS_FRAME_TRACKS + 17];
            int is = 2 * f.tracks[k * TVTTS_FRAME_TRACKS + 17];
            int want = SET[i] * (100 * (100 - inton) + inton * fe) / 10000;

            if (fe == 0)
                continue;
            want = want > SET[i] * hi / own ? SET[i] * hi / own : want < SET[i] * lo / own ? SET[i] * lo / own : want;
            want = want < 50 ? 50 : want > 500 ? 500 : want;
            if (is < want - 2 || is > want + 2)
                wrong++;
            if (is < 50 || is > 500)
                out++;
            if (is != fe)
                moved++;
        }
        frames_free(&f);
    }
    frames_free(&p);
    check(wrong == 0 && moved > 100, what);
    check(out == 0, "and held between the 50 and 500 of every voice");
}

static void test_frames_out(void)
{
    tvtts_synth *s = tvtts_create(11025);
    frames f;
    char buf[1024];
    static char longer[16384];
    uint32_t n = 0;
    int i, r, ok;

    memset(&f, 0, sizeof f);
    r = tvtts_phonemes_to_frames(s, "HeLO1", on_frame, &f);
    check(r == 0 && f.n > 0, "phonemes come out as frames");
    check(f.ended && f.end_frames == f.n && f.after_end == 0,
          "and END comes last, counting them");
    check(f.gaps == 0, "numbered from 0 with none missing");
    check(f.late == 0, "every phoneme before its own first frame");
    /* stage 3's commit points, the running sum of stage 2's durations */
    ok = f.nsym >= 4 && f.sym[0] == 'H' && f.sym[1] == 'e' && f.sym[2] == 'L' &&
         f.sym[3] == 'O' && f.sym_frame[0] == 0 && f.sym_frame[1] == 7 &&
         f.sym_frame[2] == 15 && f.sym_frame[3] == 22;
    check(ok, "hello is H e L O, from frames 0, 7, 15 and 22");
    if (!ok)
        for (i = 0; i < f.nsym && i < 12; i++)
            printf("     [%c] at %u stress %u\n", f.sym[i],
                   (unsigned)f.sym_frame[i], (unsigned)f.sym_stress[i]);
    check(f.nsym >= 4 && f.sym_stress[3] == 1 && f.sym_stress[0] == 0 &&
              f.sym_stress[1] == 0 && f.sym_stress[2] == 0,
          "with the stress on the O alone");
    check(f.nsym > 4 && f.sym[f.nsym - 1] == ' ',
          "and the pause it ends on, as a space");
    frames_free(&f);

    /* at a rate that is made by reading the frames faster or slower as well */
    n = 0;
    for (i = 0; i < 6; i++) {
        /* the first three are read from the frames of 120, the others from its own */
        static const int RATE[] = { 120, 10, 60, 150, 250, 600 };
        tvtts_synth *t = tvtts_create(11025);

        memset(&f, 0, sizeof f);
        tvtts_set_rate(t, RATE[i]);
        r = tvtts_phonemes_to_frames(t, "HeLO1", on_frame, &f);
        sprintf(buf, "every frame once at %d words a minute too  [%u, END says %u]", RATE[i],
                (unsigned)f.n, (unsigned)f.end_frames);
        if (i % 3 == 0)
            n = f.n;
        check(r == 0 && f.n > 0 && f.n == n && f.ended && f.end_frames == f.n &&
                  f.gaps == 0, buf);
        frames_free(&f);
        tvtts_destroy(t);
    }

    /* what the frames are for: spoken back, the same thing again */
    check(round_trip(0, "HeLO1", NULL), "the frames say hello again, byte for byte");
    tvtts_text_to_phonemes(s, TEXT, buf, sizeof buf);
    check(round_trip(0, buf, NULL), "and a sentence with its pauses");
    check(round_trip(5, buf, NULL), "in a voice with jitter of its own");
    check(round_trip(10, buf, NULL), "and in Frank, a voice of OpenTV's");
    test_textassist_pitch(10, 70, 1, 5000, buf,
                          "Frank's pitch is Peter's contour by TextAssist's rule");
    check(round_trip(11, buf, NULL), "and in Kit, whose friction has its own filters");
    test_textassist_pitch(11, 100, 1, 5000, buf, "and so is Kit's");
    test_textassist_pitch(14, 55, 202, 5000, buf, "and Rita's, with the floor she has");
    test_textassist_pitch(16, 100, 100, 300, buf, "and Wendy's, with a floor and a ceiling");
    /* the voice goes in four bits of a track, and these two are past them */
    check(round_trip(15, buf, NULL) && round_trip(16, buf, NULL),
          "and frames know the sixteenth voice and the seventeenth");

    /* Past twenty seconds Tracks_Op takes 0x800 off every position; the
     * numbering has to carry on through it. */
    longer[0] = 0;
    for (i = 0; i < 90; i++)
        strcat(longer, "&HeLO1");
    check(round_trip(0, longer, &n) && n > 0x900,
          "a trace past twenty seconds still says it again exactly");

    /* stopping */
    memset(&f, 0, sizeof f);
    f.stop_after = 10;
    r = tvtts_phonemes_to_frames(s, "HeLO1", on_frame, &f);
    check(r == 1 && f.n == 10 && !f.ended, "the callback can stop a trace");
    frames_free(&f);
    memset(&f, 0, sizeof f);
    check(tvtts_phonemes_to_frames(s, "HeLO1", on_frame, &f) == 0 &&
              f.ended && f.gaps == 0,
          "and the synth traces again after it");
    frames_free(&f);

    check(tvtts_phonemes_to_frames(NULL, "HeLO1", on_frame, &f) < 0 &&
              tvtts_phonemes_to_frames(s, NULL, on_frame, &f) < 0 &&
              tvtts_phonemes_to_frames(s, "HeLO1", NULL, NULL) < 0,
          "a null synth, string or callback is refused");
    tvtts_destroy(s);
    s = tvtts_create_lang(11025, "es");
    check(tvtts_phonemes_to_frames(s, "HeLO1", on_frame, &f) == -1,
          "phonemes_to_frames is English only");
    tvtts_destroy(s);
}

/* A steady vowel, voiced at pitch 100 (track 17 is half of it). */
static void steady(uint8_t *fr, int n, int voiced)
{
    int i, k;

    for (i = 0; i < n; i++) {
        uint8_t *f = fr + (size_t)i * TVTTS_FRAME_TRACKS;

        for (k = 0; k < TVTTS_FRAME_TRACKS; k++)
            f[k] = 0;
        f[0] = voiced ? 60 : 0; f[16] = 14; f[17] = 50; f[18] = 16; f[19] = 8;
        f[9] = 175; f[10] = 70; f[11] = 142; f[12] = 207;
        f[13] = 60; f[14] = 50; f[15] = 70;
    }
}

/* The middle eight tenths of a rendering's periods, shortest and longest. */
static void periods_of(const sink *s, int pitch, int *lo, int *hi)
{
    static int lags[4096];
    int n = period_lags(s, pitch, lags, 4096);

    *lo = n >= 8 ? lags[n / 10] : 0;
    *hi = n >= 8 ? lags[n - 1 - n / 10] : 0;
}

/*
 * Period by period, which period_lags is not: its windows hold several periods
 * and average a voice's jitter away.  Here each step takes `lo`..`hi` samples
 * of lag against a window of about one period -- the shortest lag whose match
 * is within a hair of the best, so not a multiple of the period -- and steps a
 * quarter of the shortest period through the frames, past the lead and the
 * voicing's first frames.  The shortest and longest found.
 */
static int each_period_median;      /* the middle one of the last call's */

static void each_period(const sink *s, int lo, int hi, int *shortest, int *longest)
{
    size_t w, start = (size_t)(TVTTS_LEAD_FRAMES + 6) * 110;
    int lag, best, len = hi, found = 0, j;
    double r[512];
    static int seen[4096];

    *shortest = 1 << 30;
    *longest = 0;
    for (w = start; w + (size_t)(2 * hi + len) < s->n; w += (size_t)(lo / 4)) {
        double top = 0;

        for (lag = lo; lag <= hi; lag++) {
            double xy = 0, xx = 0, yy = 0;
            int k;

            for (k = 0; k < len; k++) {
                double x = s->pcm[w + (size_t)k];
                double y = s->pcm[w + (size_t)(k + lag)];

                xy += x * y;
                xx += x * x;
                yy += y * y;
            }
            /* the correlation squared, kept positive: no sqrt needed */
            r[lag] = (xy > 0 && xx > 0 && yy > 0) ? xy * xy / (xx * yy) : 0;
            if (r[lag] > top)
                top = r[lag];
        }
        if (top < 0.25)
            continue;                   /* not voiced enough to say */
        best = hi;
        for (lag = lo; lag <= hi; lag++)
            if (r[lag] >= top * 0.94 && (lag == lo || r[lag] >= r[lag - 1]) &&
                (lag == hi || r[lag] >= r[lag + 1])) {
                best = lag;
                break;
            }
        if (best < *shortest)
            *shortest = best;
        if (best > *longest)
            *longest = best;
        if (found < 4096)
            seen[found++] = best;
    }
    for (j = 1; j < found; j++) {           /* insertion sort */
        int v = seen[j], k = j - 1;

        while (k >= 0 && seen[k] > v) {
            seen[k + 1] = seen[k];
            k--;
        }
        seen[k + 1] = v;
    }
    each_period_median = found ? seen[found / 2] : 0;
}

static void test_speak_frames_periods(void)
{
    enum { N = 120 };
    static uint8_t fr[N * TVTTS_FRAME_TRACKS], unv[N * TVTTS_FRAME_TRACKS];
    static uint16_t per[N], zero[N], big[N], tiny[N], half[N], twelve[N], thirteen[N];
    sink a = {0}, b = {0}, c = {0};
    tvtts_synth *s, *t;
    int i, lo, hi, quiet;
    size_t j;

    steady(fr, N, 1);
    steady(unv, N, 0);
    for (i = 0; i < N; i++) {
        per[i] = 50 * TVTTS_PERIOD_UNIT;
        zero[i] = 0;
        big[i] = 250 * TVTTS_PERIOD_UNIT;
        tiny[i] = 5 * TVTTS_PERIOD_UNIT;
        half[i] = 101 * TVTTS_PERIOD_UNIT / 2;    /* 50.5 */
        twelve[i] = 12 * TVTTS_PERIOD_UNIT;
        thirteen[i] = 13 * TVTTS_PERIOD_UNIT;
    }

    /* Every frame heard: the lead, then each frame given, none lost. */
    s = tvtts_create(11025);
    tvtts_speak_frames(s, fr, N, on_event, &a);
    check(a.n == (size_t)(TVTTS_LEAD_FRAMES + N) * 110,
          "speak_frames renders the lead and every frame, to the sample");
    quiet = 1;
    for (j = 0; j < (size_t)TVTTS_LEAD_FRAMES * 110 && j < a.n; j++)
        if (a.pcm[j] != 0)
            quiet = 0;
    check(quiet, "and the lead is silence");
    if (a.n != (size_t)(TVTTS_LEAD_FRAMES + N) * 110)
        printf("     %u samples for %d frames\n", (unsigned)a.n, N);
    sink_free(&a);
    memset(&a, 0, sizeof a);
    tvtts_speak_frames(s, fr, 0, on_event, &a);
    check(a.n == (size_t)TVTTS_LEAD_FRAMES * 110 && a.ended,
          "no frames at all is just the lead");
    sink_free(&a);

    /* a fresh synth speaks frames in the voice it was given, as speaking
     * does -- the breath, aspiration and gain come from the engine */
    for (i = 0; i < 2; i++) {
        int v = i ? 10 : 5;

        t = tvtts_create(11025);
        tvtts_set_voice(t, v);
        memset(&a, 0, sizeof a);
        tvtts_speak_frames(t, fr, N, on_event, &a);
        tvtts_destroy(t);
        t = tvtts_create(11025);
        tvtts_set_voice(t, v);
        say(t, " ", &b);
        sink_free(&b);
        tvtts_speak_frames(t, fr, N, on_event, &b);
        tvtts_destroy(t);
        check(same(&a, &b), v == 5 ? "a fresh synth speaks frames in its own voice"
                                   : "and so does one in Frank");
        sink_free(&a); sink_free(&b);
    }

    /* A period given is the period played, every one of them. */
    tvtts_speak_frames_periods(s, fr, per, N, on_event, &a);
    periods_of(&a, 220, &lo, &hi);
    check(lo == 50 && hi == 50, "a period of 50 samples is played as 50");
    if (lo != 50 || hi != 50)
        printf("     periods %d to %d\n", lo, hi);
    each_period(&a, 30, 90, &lo, &hi);
    check(lo == 50 && hi == 50, "period after period");
    if (lo != 50 || hi != 50)
        printf("     each period %d to %d\n", lo, hi);
    sink_free(&a);

    /* A fraction: 50.5 is played as 50 and 51, and ten of them last 505
     * samples, which is where a stretch of ten matches itself best. */
    tvtts_speak_frames_periods(s, fr, half, N, on_event, &a);
    each_period(&a, 30, 70, &lo, &hi);
    check(lo == 50 && hi == 51, "a period of 50.5 is played as 50 and 51");
    if (lo != 50 || hi != 51)
        printf("     each period %d to %d\n", lo, hi);
    {
        size_t at = (size_t)(TVTTS_LEAD_FRAMES + 20) * 110;
        int lag, best = 0;
        double top = -1;

        for (lag = 495; lag <= 515; lag++) {
            double xy = 0, xx = 0, yy = 0;
            int k;

            for (k = 0; k < 1500 && at + (size_t)(k + lag) < a.n; k++) {
                double x = a.pcm[at + (size_t)k], y = a.pcm[at + (size_t)(k + lag)];

                xy += x * y;
                xx += x * x;
                yy += y * y;
            }
            if (xx > 0 && yy > 0 && xy > 0 && xy * xy / (xx * yy) > top) {
                top = xy * xy / (xx * yy);
                best = lag;
            }
        }
        check(best == 505, "and ten of them last 505 samples, as asked");
        if (best != 505)
            printf("     ten periods last %d\n", best);
    }
    sink_free(&a);

    tvtts_speak_frames(s, fr, N, on_event, &a);
    tvtts_speak_frames_periods(s, fr, NULL, N, on_event, &b);
    tvtts_speak_frames_periods(s, fr, zero, N, on_event, &c);
    check(same(&a, &b) && same(&a, &c),
          "no periods, or periods of 0, are speak_frames itself");
    sink_free(&a); sink_free(&b); sink_free(&c);

    /* Past the engine's own periods, 22 to 221 samples at 11025 Hz, both
     * ways.  One of 250 is played as it is.  One of 12 asks these frames for
     * a glottal pulse shorter than any in the engine's table, and gets the
     * shortest there is: as loud, near enough, as one of 13, the shortest
     * they have a pulse in the table for, where without it the voicing would
     * all but stop.  And one of 5 is held to 7. */
    tvtts_speak_frames_periods(s, fr, big, N, on_event, &a);
    periods_of(&a, 44, &lo, &hi);
    check(lo == 250 && hi == 250, "a period longer than the engine's own, 250, is played as 250");
    if (lo != 250 || hi != 250)
        printf("     periods %d to %d\n", lo, hi);
    sink_free(&a);
    tvtts_speak_frames_periods(s, fr, twelve, N, on_event, &a);
    each_period(&a, 9, 16, &lo, &hi);
    check(lo == 12 && hi == 12, "one shorter, 12, is played as 12");
    if (lo != 12 || hi != 12)
        printf("     each period %d to %d\n", lo, hi);
    tvtts_speak_frames_periods(s, fr, thirteen, N, on_event, &b);
    check(peak(&a) * 4 > peak(&b), "and is voiced: its peak within 12 dB of one of 13");
    printf("     peak %d at 12 samples, %d at 13\n", peak(&a), peak(&b));
    sink_free(&a); sink_free(&b);
    tvtts_speak_frames_periods(s, fr, tiny, N, on_event, &a);
    each_period(&a, 5, 10, &lo, &hi);
    check(lo == 7 && hi == 7, "and one too short, 5, is held to 7");
    if (lo != 7 || hi != 7)
        printf("     each period %d to %d\n", lo, hi);
    sink_free(&a);

    /* With the voice's jitter, which is what a creaky voice's creak is.  The
     * voice whose adjustments a frame gets is in its own track 21, the high
     * nibble, as stage 3 writes it -- the synth's voice gives only the breath,
     * aspiration and gain -- so these frames are made Grandpa Amos's. */
    for (i = 0; i < N; i++)
        fr[(size_t)i * TVTTS_FRAME_TRACKS + 21] = 5 << 4;
    tvtts_set_voice(s, 5);
    tvtts_speak_frames(s, fr, N, on_event, &a);
    tvtts_speak_frames_periods(s, fr, per, N, on_event, &b);
    each_period(&a, 60, 180, &lo, &hi);
    check(lo > 0 && hi > lo, "Grandpa Amos's own periods vary");
    if (!(lo > 0 && hi > lo))
        printf("     his periods %d to %d\n", lo, hi);
    /* The engine's jitter at this pitch makes 43, 46, 54 or 60 of 50.  A
     * window of one period cannot measure periods as unlike as his to the
     * sample, so what is asked is that they wander, and around 50. */
    each_period(&b, 30, 70, &lo, &hi);
    check(lo < 50 && hi > 50 && each_period_median >= 48 && each_period_median <= 52,
          "and a period given to him keeps his jitter, around it");
    printf("     given 50, his periods %d to %d, the middle one %d\n", lo, hi,
           each_period_median);
    sink_free(&a); sink_free(&b);
    tvtts_set_voice(s, 0);

    /* an unvoiced frame has no period to give */
    tvtts_speak_frames(s, unv, N, on_event, &a);
    tvtts_speak_frames_periods(s, unv, per, N, on_event, &b);
    check(same(&a, &b), "a period on an unvoiced frame changes nothing");
    sink_free(&a); sink_free(&b);
    tvtts_destroy(s);

    s = tvtts_create_lang(11025, "es");
    check(tvtts_speak_frames_periods(s, fr, per, N, on_event, NULL) == -1,
          "speak_frames_periods is English only");
    tvtts_destroy(s);
}

/* What a voice says at its own pitch and rate, on a synth of its own. */
static void say_as(int voice, const char *text, sink *out)
{
    tvtts_synth *s = tvtts_create(11025);

    tvtts_set_voice(s, voice);
    tvtts_set_pitch(s, tvtts_voice_pitch(voice));
    tvtts_set_rate(s, tvtts_voice_rate(voice));
    say(s, text, out);
    tvtts_destroy(s);
}

#define PARAMS 64

/* Voices made out of the library's own (tvtts_define_voice). */
static void test_define_voice(void)
{
    static const char *const TXT = "Hello there. 1, 2, 3.";
    int32_t v[PARAMS], w[PARAMS];
    int n = tvtts_voice_param_count(), i, j, l, ok, langs = tvtts_language_count();
    int pitch = -1, head = -1, made[16];
    sink a, b, c;

    check(n >= 20 && n <= PARAMS, "there are things to set of a voice");
    for (i = 0, ok = 1; i < n; i++) {
        const tvtts_voice_param_info *p = tvtts_voice_param(i);

        ok &= p != NULL && p->key[0] && p->name[0] && p->group[0] &&
              p->unit != NULL && p->min < p->max;
        for (j = 0; ok && j < i; j++)
            ok &= strcmp(p->key, tvtts_voice_param(j)->key) != 0;
        if (ok && strcmp(p->key, "pitch") == 0)
            pitch = i;
        if (ok && strcmp(p->key, "head") == 0)
            head = i;
    }
    check(ok, "each with a key of its own, a name, a group and a range");
    check(pitch == 0 && head > 0, "the pitch and the size of the head among them");
    check(tvtts_voice_param(-1) == NULL && tvtts_voice_param(n) == NULL,
          "and there is no other");

    for (i = 0, ok = 1; i < tvtts_voice_count(); i++) {
        ok &= tvtts_get_voice_params(i, v, PARAMS) == n && v[pitch] == tvtts_voice_pitch(i);
        for (j = 0; j < n; j++)
            ok &= v[j] >= tvtts_voice_param(j)->min && v[j] <= tvtts_voice_param(j)->max;
    }
    check(ok, "every voice has a value for each that is within it");
    check(tvtts_get_voice_params(-1, v, PARAMS) == -1 &&
          tvtts_get_voice_params(tvtts_voice_count(), v, PARAMS) == -1 &&
          tvtts_get_voice_params(1000, v, PARAMS) == -1, "and what is no voice has none");
    v[1] = -12345;
    check(tvtts_get_voice_params(0, v, 1) == n && v[1] == -12345,
          "no more of them are written than there is room for");
    check(tvtts_get_voice_params(0, NULL, 0) == n, "and they can be counted alone");

    check(tvtts_define_voice(-1, 0, NULL, 0) == -1 &&
          tvtts_define_voice(TVTTS_CUSTOM_VOICES, 0, NULL, 0) == -1 &&
          tvtts_define_voice(0, -1, NULL, 0) == -1 &&
          tvtts_define_voice(0, tvtts_voice_count(), NULL, 0) == -1,
          "a voice is made in a slot there is, from a voice there is");

    /* the same slot in every language, none of which is another's */
    for (l = 0, ok = 1; l < langs; l++) {
        const char *code = tvtts_language(l);

        for (i = 0; strcmp(tvtts_voice_language(i), code) != 0; i++)
            ;
        tvtts_get_voice_params(i, v, PARAMS);
        v[head] = 85;
        made[l] = tvtts_define_voice(1, i, v, n);
        ok &= made[l] >= tvtts_voice_count() && strcmp(tvtts_voice_language(made[l]), code) == 0;
        for (j = 0; j < l; j++)
            ok &= made[j] != made[l];
        ok &= tvtts_define_voice(0, made[l], NULL, 0) == -1;
    }
    check(ok, "each language has slots, for voices of its own");
    for (l = 0; l < langs; l++) {
        char what[64];
        int from;

        for (from = 0; strcmp(tvtts_voice_language(from), tvtts_language(l)) != 0; from++)
            ;
        i = tvtts_define_voice(0, from, NULL, 0);
        say_as(from, TXT, &a);
        say_as(i, TXT, &b);
        say_as(made[l], TXT, &c);
        _snprintf(what, sizeof what, "%s: nothing changed is no change, and a head is",
                  tvtts_language(l));
        check(a.n > 0 && same(&a, &b) && c.n > 0 && !same(&a, &c) && peak(&c) > 1000, what);
        sink_free(&a); sink_free(&b); sink_free(&c);
    }

    /* what is out of range, and what is left out */
    for (i = 0; i < n; i++)
        v[i] = 0x7fffffff;
    i = tvtts_define_voice(2, 0, v, n);
    ok = tvtts_get_voice_params(i, w, PARAMS) == n;
    for (j = 0; j < n; j++)
        ok &= w[j] == tvtts_voice_param(j)->max;
    check(ok, "what is out of range is held in it");
    v[0] = 140;
    i = tvtts_define_voice(2, 9, v, 1);
    tvtts_get_voice_params(9, v, PARAMS);
    ok = tvtts_get_voice_params(i, w, PARAMS) == n && w[0] == 140 && tvtts_voice_pitch(i) == 140;
    for (j = 1; j < n; j++)
        ok &= w[j] == v[j];
    check(ok, "and what is not given is the voice's it is made from");

    /* one that is made again is spoken as it is now, by a synth that had it */
    {
        tvtts_synth *s = tvtts_create(11025);

        tvtts_get_voice_params(0, v, PARAMS);
        v[head] = 80;
        i = tvtts_define_voice(3, 0, v, n);
        tvtts_set_voice(s, i);
        check(tvtts_get_voice(s) == i, "a synth says it has one");
        say(s, TXT, &a);
        v[head] = 125;
        ok = tvtts_define_voice(3, 0, v, n) == i;
        tvtts_set_voice(s, i);
        say(s, TXT, &b);
        tvtts_destroy(s);
        s = tvtts_create(11025);
        tvtts_set_voice(s, i);
        say(s, TXT, &c);
        tvtts_destroy(s);
        check(ok && !same(&a, &b) && same(&b, &c), "and one made again is heard as it is now");
        sink_free(&a); sink_free(&b); sink_free(&c);
    }
}

/*
 * TVTTS_EXT_PROMPT: an utterance begins with its first sound.  What is left out is silence
 * and all from the beginning, and nothing else is different, at any rate, voice or speed.
 */
static size_t quiet_before(const sink *s)
{
    size_t i = 0;

    while (i < s->n && s->pcm[i] == 0)
        i++;
    return i;
}

/* The one without the flag has the other at its end, and only zeros before that. */
static int only_shorter(const sink *off, const sink *on)
{
    size_t less = off->n - on->n;
    int i;

    if (on->n > off->n || on->out_of_order || !on->ended || on->marks != off->marks
        || quiet_before(off) != less
        || memcmp(off->pcm + less, on->pcm, on->n * sizeof(int16_t)) != 0)
        return 0;
    for (i = 0; i < on->marks && i < MAX_MARKS; i++)
        if (on->mark[i] != off->mark[i]
            || on->mark_pos[i] != (off->mark_pos[i] > less ? off->mark_pos[i] - less : 0))
            return 0;
    return 1;
}

static void test_prompt(void)
{
    static const uint32_t HZ[] = { 8000, 11025, 16000, 22050, 32000, 44100, 48000 };
    static const char *const SAY[] = {
        "Attack.", "She sells.", "\x1b[7iTwo\x1b[8i potions, please.", "\n... 5", "a",
    };
    const unsigned OFF = TVTTS_EXT_ALL & ~TVTTS_EXT_PROMPT;
    int v, i, bad = 0, ran = 0, slow = 0;
    size_t longest = 0;
    char esc[32], text[64];
    tvtts_synth *s;
    sink off, on;

    check((tvtts_get_extensions() & TVTTS_EXT_PROMPT) != 0, "TVTTS_EXT_PROMPT is on to begin with");
    /* every voice, in turn at each rate and at three speeds */
    for (v = 0; v < tvtts_voice_count(); v++) {
        uint32_t hz = HZ[v % 7];

        for (i = 0; i < 5; i++) {
            int k;

            /* a fresh synth for each, for French does not say a thing twice alike */
            for (k = 0; k < 2; k++) {
                tvtts_set_extensions(k ? TVTTS_EXT_ALL : OFF);
                s = tvtts_create(hz);
                tvtts_set_voice(s, v);
                if (i % 3)
                    tvtts_set_rate(s, tvtts_rate_of_speed(v, i % 3 == 1 ? 700 : 2500));
                say(s, SAY[i], k ? &on : &off);
                tvtts_destroy(s);
            }
            ran++;
            if (!only_shorter(&off, &on)) {
                bad++;
                printf("     voice %d at %u, text %d: %u samples and %u\n", v, (unsigned)hz, i,
                       (unsigned)off.n, (unsigned)on.n);
            }
            if (i % 3 == 0 && off.n - on.n < hz / 20)
                slow++;
            if ((off.n - on.n) * 1000 / hz > longest)
                longest = (off.n - on.n) * 1000 / hz;
            sink_free(&off);
            sink_free(&on);
        }
    }
    printf("     %d utterances, sooner by up to %u ms\n", ran,
           (unsigned)longest);
    check(bad == 0, "all the silence at the beginning is gone, and only that, in every voice");
    check(slow == 0, "and it is at least 50 ms sooner at a voice's own rate");

    /* a pause that was asked for */
    s = tvtts_create(11025);
    tvtts_break_sequence(esc, sizeof esc, 300);
    sprintf(text, " %sAttack.", esc);
    tvtts_set_extensions(OFF);
    say(s, text, &off);
    tvtts_set_extensions(TVTTS_EXT_ALL);
    say(s, text, &on);
    check(same(&off, &on) && quiet_before(&on) > 11025 * 3 / 10,
          "a pause that the text begins with is kept");
    sink_free(&off);
    sink_free(&on);
    /* and one that comes later */
    sprintf(text, "Attack.%sAgain.", esc);
    tvtts_set_extensions(OFF);
    say(s, text, &off);
    tvtts_set_extensions(TVTTS_EXT_ALL);
    say(s, text, &on);
    check(only_shorter(&off, &on) && off.n > on.n, "and so is one between two words");
    sink_free(&off);
    sink_free(&on);

    /* turned down all the way it takes as long as ever */
    tvtts_set_volume(s, 0);
    tvtts_set_extensions(OFF);
    say(s, TEXT, &off);
    tvtts_set_extensions(TVTTS_EXT_ALL);
    say(s, TEXT, &on);
    check(peak(&off) == 0 && on.ended && same(&off, &on), "at volume 0 it takes as long as it did");
    sink_free(&off);
    sink_free(&on);
    tvtts_set_volume(s, 0xffff);

    /* nothing to say, with a mark in it */
    say(s, "\x1b[5i ", &on);
    check(on.ended && on.marks == 1 && on.mark[0] == 5 && on.out_of_order == 0 && on.n == 0,
          "nothing at all to say still ends, and has its mark");
    sink_free(&on);

    /* stopped at the first sound, and spoken with again */
    tvtts_set_voice(s, 0);
    say(s, TEXT, &off);
    memset(&on, 0, sizeof on);
    on.stop_after = 1;
    check(tvtts_speak_bytes(s, TEXT, sizeof TEXT - 1, on_event, &on) == 1 && !on.ended,
          "it can be stopped at the first of it");
    sink_free(&on);
    say(s, TEXT, &on);
    check(same(&off, &on), "and the next utterance is whole");
    sink_free(&off);
    sink_free(&on);
    check(tvtts_speak_bytes(s, TEXT, sizeof TEXT - 1, NULL, NULL) == 0, "no callback is no harm");

    /* the phoneme and frame entry points count from the lead */
    memset(&on, 0, sizeof on);
    tvtts_speak_phonemes(s, "HeLO1", on_event, &on);
    check(quiet_before(&on) >= (TVTTS_LEAD_FRAMES - 2) * 110, "phonemes keep their lead");
    sink_free(&on);
    tvtts_destroy(s);
}

int main(void)
{
    /* TVTTS_EXT_DEFAULT is what a process starts with, which is currently all
     * of them; include/tvtts.h says why the two names are kept apart. */
    check(tvtts_get_extensions() == TVTTS_EXT_DEFAULT,
          "extensions are on by default");
    test_prompt();
    tvtts_set_extensions(WHOLE);
    test_define_voice();
    test_reuse();
    test_abort();
    test_marks();
    test_marks_late();
    test_text();
    test_voices();
    test_settings_across_languages();
    test_edges();
    test_phonemes();
    test_rate_extension();
    test_fine_rate();
    test_glide();
    test_glide_smooth();
    test_given_pulse();
    test_sample_rate();
    test_wide();
    test_clarity();
    test_pitch_ceiling();
    test_contour();
    test_pitch_floor();
    test_es_rate();
    test_custom_voices();
    test_textassist_voices();
    test_es_custom_voices();
    test_it_custom_voices();
    test_it_extensions();
    test_de_voices();
    test_de_extensions();
    test_fr_voices();
    test_1995_marks();
    test_fr_extensions();
    test_exclaim();
    test_fr_melody();
    test_fr_vowels();
    test_fr_rhythm();
    test_fr_consonants();
    test_fr_words();
    test_es_words();
    test_de_words();
    test_de_rhythm();
    test_de_vowels();
    test_it_words();
    test_it_vowels();
    test_it_rhythm();
    test_it_voices();
    test_es_consonants();
    test_es_rhythm();
    test_hard_spaces();
    test_best_fit();
    test_fr_speakers();
    test_speakers();
    test_es_noise();
    test_long();
    test_camel_case();
    test_pitch_after_escape();
    test_lexicon();
    test_words();
    test_bare_hold();
    test_speak_frames();
    test_frames_out();
    test_speak_frames_periods();
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures != 0;
}
