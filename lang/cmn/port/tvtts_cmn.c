/*
 * Mandarin, as the dispatcher sees it.
 *
 * A Mandarin synth is an English one, whose voices, rate, pitch, volume and sample rate
 * are all its own; what differs is what it does with text.  Chinese becomes frames, which
 * the 1997 synthesiser says as it says English's.  A word in Latin letters is English's
 * to say, in the same voice, and so is heard and not left out.
 *
 * So text is taken apart into pieces, Chinese and Latin, and the pieces are put together
 * again as one stream of frames: there is no gap where one meets another, because the
 * synthesiser never stops.  English's frames are the ones English would have said
 * (en_phonemes_to_frames), without the silence round them, and before anything but the end
 * of a sentence they end as they do at a comma, which is without the fall.
 *
 * A long text is not put together whole before any of it is said.  It is said as far as
 * the pause after a sentence whenever there is enough of it, and the synthesiser starts
 * again in that pause, which has that much less of its own.
 *
 * The escapes are the engines' own: ESC[<n>i a mark, ESC[<n>s a pause of n - 49 hundredths
 * of a second, ESC[<n>p a pitch of 2n, ESC[<n>r a rate in words a minute.  The others mean
 * nothing here and are dropped.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "tvtts.h"
#include "tvtts_port.h"
#include "cmn.h"
#include "tv_common.h"

/* What the thesis's speaker's pitch is multiplied by, at a pitch of 85, Peter's own:
 * his register is 84 to 228 hertz, and this is 65 to 176. */
#define PITCH_AT_85 0.77
#define PERIOD_HZ   45.0        /* below it the engine's own pitch track says the period */

/* The lowest and the highest that a phrase comes to, at 1, and what the engine can say. */
#define LOWEST  74.8
#define HIGHEST 227.7
#define FLOOR   50.0
#define CEILING 500.0

#define F3_8K       169         /* 2704 Hz */

/*
 * The levels of noise are Peter's, and the engine gives each voice a different amount of it
 * in different places, so that some have more hiss in Mandarin than the same speaker has in
 * English.  This much comes off tracks 1 and 2, for CMN_H_S to CMN_H_ASP.  It is more than
 * the decibels it makes where a formant of noise is at its ceiling.  tools/cmn_voices.py
 * looks for it.
 */
static const uint8_t zh_quieter[][4] = {
    /*             s sh  x  breath */
    /* Peter    */ { 0, 0, 0, 0 },
    /* Sidney   */ { 0, 0, 0, 2 },
    /* Eddie    */ { 0, 0, 12, 5 },
    /* Douglas  */ { 0, 0, 7, 7 },
    /* Biff     */ { 0, 0, 6, 4 },
    /* Amos     */ { 3, 0, 7, 10 },
    /* Melvin   */ { 0, 0, 18, 13 },
    /* Alex     */ { 0, 0, 0, 5 },
    /* Wanda    */ { 0, 16, 20, 13 },
    /* Julia    */ { 0, 0, 10, 4 },
    /* Frank    */ { 0, 0, 4, 9 },
    /* Kit      */ { 0, 0, 0, 0 },
    /* Harry    */ { 2, 0, 2, 6 },
    /* Johnny   */ { 0, 0, 0, 0 },
    /* Rita     */ { 2, 0, 0, 0 },
    /* Timmy    */ { 0, 0, 0, 0 },
    /* Wendy    */ { 0, 0, 0, 0 },
};

#define ESC_CH 0x1bu

/* ---- text, with the escapes out of it ------------------------------------------- */

typedef struct {
    size_t   pos;               /* before this character */
    char     kind;              /* 'i', 's', 'p', 'r' */
    uint32_t n;
} event;

typedef struct {
    uint32_t *c, *at;           /* as it is said, and where each was as it was given */
    size_t    n, end;           /* how many, and how many there were */
    event    *ev;
    size_t    nev;
} text;

static uint32_t utf8(const unsigned char *s, uint32_t len, uint32_t *i)
{
    uint32_t c = s[*i], n, k, v;

    if (c < 0x80 || c < 0xc2 || c > 0xf4) {
        (*i)++;
        return c < 0x80 ? c : 0xfffdu;
    }
    n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    v = c & (0x3fu >> n);
    for (k = 1; k <= n; k++) {
        if (*i + k >= len || (s[*i + k] & 0xc0u) != 0x80u) {
            (*i)++;
            return 0xfffdu;
        }
        v = v << 6 | (s[*i + k] & 0x3fu);
    }
    *i += n + 1;
    return v;
}

static int line_end(uint32_t c)
{
    return c == 0x0a || c == 0x0d || c == 0x85u || c == 0x2028u || c == 0x2029u;
}

static int blank(uint32_t c)
{
    return c == ' ' || c == 0x09 || c == 0xa0u || c == 0x3000u;
}

static int han(uint32_t c)
{
    return (c >= 0x3400u && c <= 0x9fffu) || c == 0x3007u || (c >= 0xf900u && c <= 0xfaffu) || (c >= 0x20000u && c <= 0x3ffffu);
}

/* Past the end of a line, which can be two characters. */
static size_t next_line(const text *t, size_t i, size_t n)
{
    uint32_t c = t->c[i++];

    if (i < n && ((c == 0x0d && t->c[i] == 0x0a) || (c == 0x0a && t->c[i] == 0x0d)))
        i++;
    return i;
}

/*
 * The ends of lines.  The other engines end a line of fewer than forty characters with a full
 * stop, if it has no mark at its end, for it is a heading, or an item of a list, or a line of
 * a poem, and the next is not the rest of it; and an empty line ends what is before it.  A
 * longer line goes on in the next.
 *
 * Their forty is in bytes, and a character of Chinese was two, so that it is two here: twenty of
 * them are forty.  And where the others have a space between one line and the next there
 * is none between two characters of Chinese, and what is divided is a word as often as not.
 */
#define LINE_SHORT 40

static int ends(uint32_t c);
static int closing(uint32_t c);

static void take_lines(text *t)
{
    size_t i = 0, n = 0, k;
    const size_t all = t->n;

    while (i < all) {
        size_t e = i, a, b, q, wide = 0, empty = 0;

        while (e < all && !line_end(t->c[e]))
            e++;
        for (a = i; a < e && blank(t->c[a]); a++)
            ;
        for (b = e; b > a && blank(t->c[b - 1]); b--)
            ;
        for (k = a; k < b; k++)
            wide += t->c[k] >= 0x2000u ? 2 : 1;
        /* what is at the end of the text stays, and what is at the end of a line goes */
        for (k = e == all || a < b ? i : e; k < (e == all ? e : b); k++) {
            uint32_t c = t->c[k], at = t->at[k];

            t->c[n] = c;
            t->at[n++] = at;
        }
        if (e == all)
            break;
        /* the next line that has something on it */
        q = next_line(t, e, all);
        for (;;) {
            size_t p = q;

            while (p < all && blank(t->c[p]))
                p++;
            if (p == all || !line_end(t->c[p])) {
                q = p;
                break;
            }
            empty = 1;
            q = next_line(t, p, all);
        }
        if (a < b && q < all) {
            uint32_t mark = ' ';

            for (k = b; k > a && closing(t->c[k - 1]); k--)
                ;
            if ((k == a || !ends(t->c[k - 1])) && (wide < LINE_SHORT || empty))
                mark = 0x3002u;
            else if (han(t->c[b - 1]) && han(t->c[q]))
                mark = 0;
            if (mark != 0) {
                uint32_t at = t->at[e];

                t->c[n] = mark;
                t->at[n++] = at;
            }
        }
        i = q;
    }
    t->n = n;
}

static int take(const void *bytes, uint32_t len, text *t)
{
    const unsigned char *s = (const unsigned char *)bytes;
    uint32_t i = 0;

    cmn_run r;

    memset(t, 0, sizeof *t);
    memset(&r, 0, sizeof r);
    t->c = (uint32_t *)malloc(((size_t)len + 1) * sizeof *t->c);
    t->at = (uint32_t *)malloc(((size_t)len + 1) * sizeof *t->at);
    t->ev = (event *)malloc(((size_t)len / 3 + 1) * sizeof *t->ev);
    if (t->c == NULL || t->at == NULL || t->ev == NULL)
        return -1;
    while (i < len) {
        if (s[i] == ESC_CH) {
            uint32_t j = i + 1, n = 0, d = 0;

            if (j < len && s[j] == '[')
                j++;
            while (j < len && s[j] >= '0' && s[j] <= '9') {
                if (n < 100000000u)
                    n = n * 10 + (s[j] - '0');
                j++;
                d++;
            }
            /* not one of ours, with more than a number in it: up to its letter */
            while (j < len && (s[j] == ';' || s[j] == '-' || s[j] == '.' || (s[j] >= '0' && s[j] <= '9')))
                j++;
            if (j < len && d > 0 && (s[j] == 'i' || s[j] == 's' || s[j] == 'p' || s[j] == 'r')) {
                event *e = &t->ev[t->nev++];

                e->pos = t->n;
                e->kind = (char)s[j];
                e->n = n;
            }
            i = j < len ? j + 1 : len;
            continue;
        }
        t->at[t->n] = (uint32_t)t->n;
        t->c[t->n++] = utf8(s, len, &i);
    }
    t->end = t->n;
    take_lines(t);
    cmn_normalise(t->c, t->at, t->n, &r);
    if (r.oom) {
        cmn_run_free(&r);
        return -1;
    }
    free(t->c);
    free(t->at);
    t->c = r.c;
    t->at = r.at;
    t->n = r.n;
    return 0;
}

/* ---- what is said, on its way out --------------------------------------------- */

/* Marks wait for the sample they are at. */
typedef struct {
    tvtts_callback  cb;
    void           *user;
    uint32_t        pos;        /* samples handed on */
    int             stop;
    const uint32_t *mark_at, *mark;
    size_t          nmark, next;
    uint32_t        got;        /* samples of this stream that have come */
} out;

static void give(out *o, int32_t type, const int16_t *x, uint32_t n, uint32_t mark)
{
    tvtts_event e;

    if (o->stop || o->cb == NULL || (type == TVTTS_AUDIO && n == 0))
        return;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.count = n;
    e.samples = x;
    e.mark = mark;
    e.sample_pos = o->pos;
    if (o->cb(&e, o->user))
        o->stop = 1;
    o->pos += n;
}

static int TVTTS_CALL on_event(const tvtts_event *e, void *user)
{
    out *o = (out *)user;
    const int16_t *x = e->samples;
    uint32_t n = e->count;

    if (e->type != TVTTS_AUDIO)
        return o->stop;
    while (n > 0 && !o->stop) {
        uint32_t k = n;

        while (o->next < o->nmark && o->mark_at[o->next] <= o->got)
            give(o, TVTTS_MARK, NULL, 0, o->mark[o->next++]);
        if (o->next < o->nmark && o->mark_at[o->next] - o->got < k)
            k = o->mark_at[o->next] - o->got;
        give(o, TVTTS_AUDIO, x, k, 0);
        o->got += k;
        x += k;
        n -= k;
    }
    return o->stop;
}

/* ---- the stream ----------------------------------------------------------------- */

typedef struct {
    uint8_t  *frame;
    double   *hz;               /* 0 for the pitch that is in the frame */
    uint32_t *at;               /* twice where it was in the text */
    size_t    n, cap;
    int       oom, longer;      /* of a long text */
} stream;

#define LONG_TEXT   4000        /* characters, more than which are a long one */
#define LONG_ENOUGH 1500        /* frames, to say at once of that */
#define LONG_PAUSE  20          /* frames of silence after them */

static int room(stream *q, size_t more)
{
    if (q->n + more > q->cap) {
        size_t cap = q->cap ? q->cap * 2 : 512;
        uint8_t *f;
        double *h;
        uint32_t *a;

        while (cap < q->n + more)
            cap *= 2;
        f = (uint8_t *)realloc(q->frame, cap * CMN_TRACKS);
        if (f != NULL)
            q->frame = f;
        h = (double *)realloc(q->hz, cap * sizeof *h);
        if (h != NULL)
            q->hz = h;
        a = (uint32_t *)realloc(q->at, cap * sizeof *a);
        if (a != NULL)
            q->at = a;
        if (f == NULL || h == NULL || a == NULL) {
            q->oom = 1;
            return 0;
        }
        q->cap = cap;
    }
    return 1;
}

static void add(stream *q, const uint8_t *f, double hz, uint32_t at)
{
    if (!room(q, 1))
        return;
    memcpy(q->frame + q->n * CMN_TRACKS, f, CMN_TRACKS);
    q->hz[q->n] = hz;
    q->at[q->n++] = at;
}

/* Silent frames, with everything else where it was. */
static void rest(stream *q, size_t n, uint32_t at)
{
    uint8_t f[CMN_TRACKS];

    if (q->n > 0) {
        memcpy(f, q->frame + (q->n - 1) * CMN_TRACKS, sizeof f);
        memset(f, 0, 9);
        f[17] = 0;
    } else {
        memset(f, 0, sizeof f);
        f[9] = 100;
        f[10] = 112;
        f[11] = 150;
        f[12] = 219;
        f[13] = 70;
        f[14] = 45;
        f[15] = 55;
        f[16] = 14;
    }
    f[18] = 17;
    f[19] = 8;
    while (n-- > 0)
        add(q, f, 0, at);
}

static int sounding(const uint8_t *f)
{
    return f[0] || f[1] || f[2];
}

/* Where two pieces meet with sound on both sides, formants and bandwidths go from the one
 * to the other over four frames and not in none. */
static void blend(stream *q, size_t j)
{
    size_t i;
    int k;

    if (j < 3 || j + 3 > q->n || !sounding(q->frame + (j - 1) * CMN_TRACKS) ||
        !sounding(q->frame + j * CMN_TRACKS))
        return;
    for (k = 9; k <= 16; k++) {
        int a = q->frame[(j - 3) * CMN_TRACKS + (size_t)k], b = q->frame[(j + 2) * CMN_TRACKS + (size_t)k];

        for (i = 0; i < 4; i++)
            q->frame[(j - 2 + i) * CMN_TRACKS + (size_t)k] = (uint8_t)((a * (4 - (int)i) + b * (1 + (int)i) + 2) / 5);
    }
}

/* Where in the text, as it was given, a character of it as it is said was. */
static size_t where(const text *t, size_t i)
{
    return i < t->n ? t->at[i] : t->end;
}

/* Where a run of Latin that starts at i ends: letters, and what stands between them.  There
 * are no digits: a number is Chinese whatever it stands beside. */
static size_t latin(const text *t, size_t i, size_t end)
{
    size_t last = i;

    while (i < end) {
        uint32_t c = t->c[i];

        if (cmn_is_letter(c))
            last = ++i;
        else if (c < 0x80u ? c != 0 && strchr(" '-.,;:!?&_/@()\"+#", (int)c) != NULL : c == 0x2019u)
            i++;
        else
            break;
    }
    return last;
}

/* What a character ends: '.', '?' or ',', or 0 for nothing. */
static int ends(uint32_t c)
{
    switch (c) {
    case '.': case '!': case 0x3002u: case 0xff01u: case 0x2026u: case 0xff0eu:
        return '.';
    case '?': case 0xff1fu:
        return '?';
    case ',': case ';': case ':': case 0xff0cu: case 0x3001u: case 0xff1bu: case 0xff1au: case 0x2014u:
        return ',';
    default:
        return 0;
    }
}

/* What there can be between the end of a sentence and what is next: a space, a line's end, a
 * quotation's or a parenthesis's. */
static int closing(uint32_t c)
{
    switch (c) {
    case 0x09: case 0x0a: case 0x0d: case ' ': case '"': case ')': case 0x3000u: case 0x201du:
    case 0x2019u: case 0xff09u: case 0x300du: case 0x300fu: case 0x300bu: case 0x3011u:
        return 1;
    default:
        return 0;
    }
}

static size_t spaces(const text *t, size_t i)
{
    while (i < t->n && closing(t->c[i]))
        i++;
    return i;
}

/* How many silent frames there are at the end of the stream, counted to `most`. */
static size_t silent(const stream *q, size_t most)
{
    size_t n = 0;

    while (n < most && n < q->n && !sounding(q->frame + (q->n - 1 - n) * CMN_TRACKS))
        n++;
    return n;
}

static int full_stop(uint32_t c)
{
    return c == 0x3002u || c == 0xff01u || c == 0xff1fu || c == 0x2026u || c == '!' || c == '?';
}

/* Of a long text, where a piece is to end at the latest: after what ends a sentence, or, if it
 * goes on and on, after a comma or a space.  A full stop in Latin has to have a word before
 * it that is no abbreviation, and something begin after it. */
static size_t sentence(const text *t, size_t i, size_t end)
{
    size_t k;

    for (k = i; k < end; k++) {
        uint32_t c = t->c[k], d = k + 1 < t->n ? t->c[k + 1] : ' ';

        if (full_stop(c) && (c > 0x7fu || d == ' ' || full_stop(d))) {
            while (k + 1 < end && full_stop(t->c[k + 1]))
                k++;
            return k + 1;
        }
        if (c == '.' && d == ' ' && k >= i + 4 && cmn_is_letter(t->c[k - 1]) && cmn_is_letter(t->c[k - 2]) &&
            cmn_is_letter(t->c[k - 3]) && cmn_is_letter(t->c[k - 4]) && k + 2 < t->n && !(t->c[k + 2] >= 'a' && t->c[k + 2] <= 'z'))
            return k + 1;
        if (k - i >= 400 && (c == ',' || c == 0xff0cu || c == 0x3001u || c == 0xff1bu) && (c > 0x7fu || d == ' '))
            return k + 1;
        if (k - i >= 4000 && c == ' ')
            return k + 1;
    }
    return end;
}

/* A break: where the next escape is that changes something or pauses.  Marks do not. */
static size_t next_break(const text *t, size_t ev, size_t i)
{
    while (ev < t->nev && t->ev[ev].kind == 'i')
        ev++;
    if (ev == t->nev)
        return t->n;
    for (i++; i < t->n && t->at[i] < t->ev[ev].pos; i++)
        ;
    return i;
}

/*
 * A pitch that the engine can say.  A voice whose range goes out of what there is has it
 * made narrower, in proportion, so that every tone keeps its shape: cut off, the low ones
 * of a low voice would all be the one flat line.  `width` is how much of the range a voice
 * that a caller has made has, about the middle of it: 1 for all, and 0 is a monotone.
 */
static double within(double hz, double by, double width)
{
    double middle = by * sqrt(LOWEST * HIGHEST), half = sqrt(HIGHEST / LOWEST);
    double lo = LOWEST * by, hi = HIGHEST * by;
    double to_lo, to_hi;

    if (width != 1) {
        half = pow(half, width);
        lo = middle / half;
        hi = middle * half;
        hz = middle * pow(hz / middle, width);
    }
    to_lo = lo < FLOOR ? FLOOR : lo;
    to_hi = hi > CEILING ? CEILING : hi;
    if (to_lo > CEILING * 0.8)
        to_lo = CEILING * 0.8;
    if (to_hi < FLOOR * 1.25)
        to_hi = FLOOR * 1.25;
    if (to_lo == lo && to_hi == hi)
        return hz;
    if (hi <= lo * 1.001)
        return hz < FLOOR ? FLOOR : hz > CEILING ? CEILING : hz;
    return to_lo * pow(hz / lo, log(to_hi / to_lo) / log(hi / lo));
}

static int add_chinese(void *s, const text *t, size_t a, size_t b, stream *q)
{
    double by = en_get_pitch(s) * (PITCH_AT_85 / 85.0);
    cmn_list l;
    cmn_frames fr;
    size_t i, from = q->n, head = spaces(t, a), tail = b;
    int rc = -1, how = 0, after = b < t->n, voice = (int)tv_v_like(en_get_voice(s));
    double width = en_voice_tones(en_get_voice(s)) / 100.0;

    memset(&l, 0, sizeof l);
    memset(&fr, 0, sizeof fr);
    /* A stop that comes after something that was said another way. */
    if (q->n > 0 && head < b && ends(t->c[head]) && !(q->longer && silent(q, 1)))
        rest(q, ends(t->c[head]) == ',' ? CMN_COMMA : CMN_STOP, (uint32_t)where(t, head) * 2);
    cmn_analyse(t->c + a, t->at + a, b - a, &l);
    if (l.oom)
        goto done;
    while (tail > a && closing(t->c[tail - 1]))
        tail--;
    if (q->longer && silent(q, LONG_PAUSE) == LONG_PAUSE) {
        /* A sentence after a sentence: it begins by itself, with two frames of silence
         * (cmn_front.c), and they are out of the pause there is. */
        q->n -= 2;
        from = q->n;
    } else if (q->n > 0 && !ends(t->c[head])) {
        how |= CMN_JOIN_BEFORE;
    }
    if (after)
        how |= tail > a && ends(t->c[tail - 1]) ? CMN_PAUSE_AFTER : CMN_JOIN_AFTER;
    cmn_build(&l, by, how, &fr);
    if (fr.oom)
        goto done;
    if (room(q, fr.n))
        for (i = 0; i < fr.n; i++) {
            uint8_t *f = fr.frame + i * CMN_TRACKS;
            double hz = fr.hz[i] > 0 ? within(fr.hz[i], by, width) : 0;
            int h = fr.hiss[i];

            if (h >= CMN_H_S && h <= CMN_H_ASP && voice >= 0 &&
                voice < (int)(sizeof zh_quieter / sizeof zh_quieter[0])) {
                int cut = zh_quieter[voice][h - CMN_H_S];

                f[1] = (uint8_t)(f[1] > cut ? f[1] - cut : 0);
                f[2] = (uint8_t)(f[2] > cut ? f[2] - cut : 0);
            }
            if (f[17] != 0) {
                int v = (int)(hz / 2 + 0.5);

                f[17] = (uint8_t)(v < 25 ? 25 : v > 250 ? 250 : v);
            }
            add(q, f, hz, fr.at[i] * 2);
        }
    if (how & CMN_JOIN_BEFORE)
        blend(q, from);
    rc = 0;
done:
    cmn_frames_free(&fr);
    cmn_list_free(&l);
    return rc;
}

static int TVTTS_CALL on_frame(const tvtts_frame_event *e, void *user)
{
    if (e->type == TVTTS_FRAME)
        add((stream *)user, e->tracks, 0, 0);
    return ((stream *)user)->oom;
}

/* English's frames for a run of Latin, at the rate and the volume that a frame is itself. */
static int add_latin(void *s, const text *t, size_t a, size_t b, stream *q)
{
    stream e;
    char *x = (char *)malloc(b - a + 2), *ph = NULL;
    size_t i, n = 0, first, last, from = q->n, next = spaces(t, b);
    int need, rc = -1, stop = next < t->n ? ends(t->c[next]) : '.', rate = en_get_rate(s);
    uint32_t vol = en_get_volume(s);

    memset(&e, 0, sizeof e);
    if (x == NULL)
        return -1;
    for (i = a; i < b; i++) {
        uint32_t c = t->c[i];

        /* English reads cp1252, whose letters with accents are Latin-1's. */
        x[n++] = c == 0x2019u ? '\'' : c < 0x100u ? (char)c : '?';
    }
    x[n] = 0;
    en_set_rate(s, 150);
    en_set_volume(s, 0xffffu);
    need = en_text_to_phonemes(s, x, NULL, 0);
    if (need <= 0)
        goto done;
    ph = (char *)malloc((size_t)need + 2);
    if (ph == NULL)
        goto done;
    if (en_text_to_phonemes(s, x, ph, (uint32_t)need) < 0)
        goto done;
    n = strlen(ph);
    while (n > 0 && (ph[n - 1] == '.' || ph[n - 1] == '?' || ph[n - 1] == '!' || ph[n - 1] == ',' || ph[n - 1] == ' '))
        n--;
    if (n == 0) {
        rc = 0;
        goto done;
    }
    ph[n++] = (char)(stop == 0 ? ',' : stop);
    ph[n] = 0;
    if (en_phonemes_to_frames(s, ph, on_frame, &e) < 0 || e.oom)
        goto done;
    for (first = 0; first < e.n && !sounding(e.frame + first * CMN_TRACKS); first++)
        ;
    for (last = e.n; last > first && !sounding(e.frame + (last - 1) * CMN_TRACKS); last--)
        ;
    /* A vowel at the end is let go of with a breath, which is for silence to come after. */
    if (stop == 0)
        while (last > first + 8) {
            const uint8_t *f = e.frame + (last - 1) * CMN_TRACKS;

            if (f[0] != 0 && f[1] == 0 && (f[2] != 0 || f[17] == 0))
                last--;
            else
                break;
        }
    for (i = first; i < last; i++)
        add(q, e.frame + i * CMN_TRACKS, 0,
            (uint32_t)(where(t, a) + (where(t, b) - where(t, a)) * (i - first) / (last - first)) * 2);
    if (from > 0)
        blend(q, from);
    rc = q->oom ? -1 : 0;
done:
    en_set_rate(s, rate);
    en_set_volume(s, vol);
    free(x);
    free(ph);
    free(e.frame);
    free(e.hz);
    free(e.at);
    return rc;
}

/* Say what there is of the stream, with the marks from `ev` on that are in it. */
static int flush(void *s, const text *t, stream *q, size_t ev, size_t evend, out *o)
{
    uint32_t hz = en_get_rate_hz(s), *msamp, *mval;
    int atten = en_volume_atten(s), voice = en_get_voice(s), rc = 0;
    uint16_t *per;
    size_t i, k, nm = 0;

    if (q->n == 0) {
        for (i = ev; i < evend; i++)
            if (t->ev[i].kind == 'i')
                give(o, TVTTS_MARK, NULL, 0, t->ev[i].n);
        return 0;
    }
    per = (uint16_t *)malloc(q->n * sizeof *per);
    msamp = (uint32_t *)malloc((evend - ev + 1) * sizeof *msamp);
    mval = (uint32_t *)malloc((evend - ev + 1) * sizeof *mval);
    if (per == NULL || msamp == NULL || mval == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < q->n; i++) {
        uint8_t *f = q->frame + i * CMN_TRACKS;
        int c;

        per[i] = 0;
        if (f[0] != 0 && q->hz[i] > PERIOD_HZ) {
            double v = (double)hz / q->hz[i] * 256 + 0.5;

            per[i] = v < 65535.0 ? (uint16_t)v : 0;
        }
        for (c = 0; c < 3; c++)
            f[c] = (uint8_t)(f[c] > atten ? f[c] - atten : 0);
        f[21] = (uint8_t)TV_V_TRACK(voice);
        /* At 8 kHz a voice with a short tract has the third formant of some noise up
         * against the fourth, which is held under 4 kHz, and the two together are louder
         * than 16 bits. */
        if (hz < 10000u && f[1] != 0 && f[11] > F3_8K && q->hz[i] > 0)
            f[11] = F3_8K;
    }
    {
        int32_t st[TVTTS_FRAME_STATE];
        uint32_t samp = 0;
        size_t f = 0;

        en_frame_clock_start(s, st);
        for (i = 0; i < TVTTS_LEAD_FRAMES; i++)
            samp += (uint32_t)en_frame_clock(s, st);
        for (i = ev; i < evend; i++) {
            uint32_t key = (uint32_t)t->ev[i].pos * 2;

            if (t->ev[i].kind != 'i')
                continue;
            /* A pause that is after it and at the same place is after it. */
            for (k = i + 1; k < evend && t->ev[k].pos == t->ev[i].pos; k++)
                if (t->ev[k].kind == 's' && key == (uint32_t)t->ev[i].pos * 2 && key > 0)
                    key--;
            while (f < q->n && q->at[f] < key) {
                samp += (uint32_t)en_frame_clock(s, st);
                f++;
            }
            msamp[nm] = samp;
            mval[nm++] = t->ev[i].n;
        }
    }
    o->mark_at = msamp;
    o->mark = mval;
    o->nmark = nm;
    o->next = 0;
    o->got = 0;
    rc = en_speak_frames_rate(s, q->frame, per, (uint32_t)q->n, on_event, o);
    while (o->next < o->nmark)
        give(o, TVTTS_MARK, NULL, 0, o->mark[o->next++]);
    o->nmark = o->next = 0;
done:
    q->n = 0;
    free(per);
    free(msamp);
    free(mval);
    return rc;
}

int zh_speak_bytes(void *s, const void *bytes, uint32_t len, tvtts_callback cb, void *user)
{
    text t;
    out o;
    stream q;
    size_t i = 0, ev = 0, from = 0;
    int rc = 0, rate, pitch;

    if (s == NULL || (bytes == NULL && len != 0))
        return -1;
    memset(&o, 0, sizeof o);
    memset(&q, 0, sizeof q);
    o.cb = cb;
    o.user = user;
    if (take(bytes, len, &t) != 0) {
        free(t.c);
        free(t.at);
        free(t.ev);
        return -1;
    }
    q.longer = (tvtts_get_extensions() & TVTTS_EXT_LONG) != 0 && t.n > LONG_TEXT;
    rate = en_get_rate(s);
    pitch = en_get_pitch(s);
    while ((i < t.n || ev < t.nev) && !o.stop && rc >= 0) {
        size_t j;

        /* Escapes that are here, before anything more is said. */
        if (ev < t.nev && t.ev[ev].pos <= where(&t, i)) {
            const event *v = &t.ev[ev++];

            switch (v->kind) {
            case 'p':
                en_set_pitch(s, (int)(v->n < 1000 ? v->n : 1000) * 2);
                break;
            case 'r':
                /* A stream goes at one rate. */
                rc = flush(s, &t, &q, from, ev - 1, &o);
                from = ev;
                en_set_rate(s, (int)(v->n < 10000 ? v->n : 10000));
                break;
            case 's':
                if (v->n > 49) {
                    uint32_t want = (v->n < 255 ? v->n - 49 : 206) * en_get_rate_hz(s) / 100u, got = 0;
                    int32_t st[TVTTS_FRAME_STATE];

                    en_frame_clock_start(s, st);
                    while (got < want && !q.oom) {
                        got += (uint32_t)en_frame_clock(s, st);
                        rest(&q, 1, v->pos > 0 ? (uint32_t)v->pos * 2 - 1 : 0);
                    }
                }
                break;
            default:
                break;
            }
            continue;
        }
        {
            size_t brk = next_break(&t, ev, i);

            if (q.longer)
                brk = sentence(&t, i, brk);
            if (cmn_is_letter(t.c[i])) {
                j = latin(&t, i, brk);
                rc = add_latin(s, &t, i, j, &q);
            } else {
                for (j = i; j < brk && !cmn_is_letter(t.c[j]); j++)
                    ;
                rc = add_chinese(s, &t, i, j, &q);
            }
        }
        while (ev < t.nev && t.ev[ev].kind == 'i' && (t.ev[ev].pos < where(&t, j) || j == t.n))
            ev++;
        i = j;
        if (q.oom)
            rc = -1;
        if (rc >= 0 && q.longer && q.n >= LONG_ENOUGH && i < t.n && silent(&q, LONG_PAUSE) == LONG_PAUSE) {
            q.n -= TVTTS_LEAD_FRAMES + 2;
            rc = flush(s, &t, &q, from, ev, &o);
            from = ev;
        }
    }
    if (rc >= 0 && !o.stop) {
        /* What rings, and it is done. */
        if (q.n > 0)
            rest(&q, CMN_TAIL, (uint32_t)t.end * 2);
        rc = flush(s, &t, &q, from, t.nev, &o);
    }
    en_set_rate(s, rate);
    en_set_pitch(s, pitch);
    if (!o.stop && rc >= 0)
        give(&o, TVTTS_END, NULL, 0, 0);
    free(t.c);
    free(t.at);
    free(t.ev);
    free(q.frame);
    free(q.hz);
    free(q.at);
    return rc < 0 ? rc : o.stop;
}

/* ---- voices ------------------------------------------------------------------- */

/* The speakers are the American ones, each with a Chinese name in its place. */
static const char *const g_names[] = {
    "Wei",              /* 0, for Peter */
    "Shan",             /* 1, for Sidney */
    "Xiao Le",          /* 2, for Eager Eddie: little and cheerful */
    "Da Gang",          /* 3, for Deep Douglas: big and steel */
    "Qiang",            /* 4, for Biff: strong */
    "Lao Wang",         /* 5, for Grandpa Amos: old Wang */
    "Ming",             /* 6, for Melvin */
    "Tao",              /* 7, for Alex */
    "Fang",             /* 8, for Wanda */
    "Mei",              /* 9, for Julia */
    "Hao",              /* 10, for Frank, the deep voice OpenTV added */
    "Xiao Kai",         /* 11, for Kit: little, as the children are */
    "Han",              /* 12, for Harry */
    "Xiao Bao",         /* 13, for Johnny */
    "Li",               /* 14, for Rita */
    "Xiao Tian",        /* 15, for Timmy */
    "Wen",              /* 16, for Wendy */
};

#define NAMES ((int)(sizeof g_names / sizeof g_names[0]))

/* As many as there are names for, and noise measured for (zh_quieter). */
int zh_voice_count(void)
{
    int n = en_voice_count();

    return n < NAMES ? n : NAMES;
}

const char *zh_voice_name(int voice)
{
    if (voice >= 0 && voice < NAMES)
        return g_names[voice];
    return en_voice_name(voice);
}
