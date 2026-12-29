/*
 * Mandarin: syllables to the synthesizer's frames.
 *
 * Shi (1990) by rule.  A syllable is an initial and a final, each of which is a few
 * elements in a row; an element has a target for each parameter, and how the parameter
 * goes from one element to the next is worked out from the two of them.  How long they are
 * and where the pitch goes is as it was measured on 130 speakers (cmn_m), but for a syllable
 * alone, whose tone is the thesis's piece of a cosine.  Then the parameters become the
 * engine's tracks, with Centigram's bandwidths, nasal zero and noise.
 *
 * tools/cmn_proto.py is the same in Python, and has the page of each thing.  The two make
 * the same bytes (tests/cmn_check.py), so the arithmetic here is the Python's, in its
 * order, in doubles, and rounding is floor(x + 0.5).
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cmn.h"

#define PI 3.14159265358979323846

#define CIT_L 27.0
#define CIT_R 23.0
#define CIT_D 28.0
#define MIDDLE 38.0             /* of the voice, in the thesis's units */
#define LEAD  2                 /* frames of silence before anything */
#define AV    10                /* what ALF is worth as track 0 */

static int rnd(double x) { return (int)floor(x + 0.5); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double mind(double a, double b) { return b < a ? b : a; }
static int mini(int a, int b) { return b < a ? b : a; }
static int maxi(int a, int b) { return b > a ? b : a; }

/* ---- segments ------------------------------------------------------------------ */

typedef struct {
    int      el, n, lou;
    const int16_t *form;        /* its first three formants, if they are not the element's */
    int      pitched;           /* its frames' pitches are in f0, from `first` on */
    size_t   first;
    uint32_t at;
} seg;

typedef struct {
    seg    *s;
    size_t  n, cap;
    double *f0;                 /* the pitches of the segments that have them */
    size_t  nf0, f0cap;
    int     oom;
} segs;

static seg *push(segs *q, int el, int n, int lou, uint32_t at)
{
    seg *s;

    if (q->n == q->cap) {
        size_t cap = q->cap ? q->cap * 2 : 128;

        s = (seg *)realloc(q->s, cap * sizeof *s);
        if (s == NULL) {
            q->oom = 1;
            return NULL;
        }
        q->s = s;
        q->cap = cap;
    }
    s = &q->s[q->n++];
    memset(s, 0, sizeof *s);
    s->el = el;
    s->n = n;
    s->lou = lou;
    s->at = at;
    s->first = q->nf0;
    return s;
}

static void pitch_of(segs *q, double v)
{
    if (q->nf0 == q->f0cap) {
        size_t cap = q->f0cap ? q->f0cap * 2 : 512;
        double *p = (double *)realloc(q->f0, cap * sizeof *p);

        if (p == NULL) {
            q->oom = 1;
            return;
        }
        q->f0 = p;
        q->f0cap = cap;
    }
    q->f0[q->nf0++] = v;
}

/* ---- a syllable alone ------------------------------------------------------------- */

typedef struct {
    double A, B, C, D, E, T;
} tone;

static void tone_set(tone *t, int n, double d, double r, double l)
{
    memset(t, 0, sizeof *t);
    switch (n) {
    case 0:
        t->B = 0.50 * r + l;
        t->D = t->E = d / 2;
        break;
    case 1:
        t->B = 0.81 * r + l;
        t->D = 1.10 * d;
        t->E = d;
        break;
    case 2:
        t->A = -1.13 * r;
        t->B = 1.50 * r + l;
        t->C = 1 / (3.20 * d);
        t->D = 1.29 * d;
        t->E = 1.14 * d;
        t->T = 5 * d / 28;
        break;
    case 3:
        t->A = -2.90 * r;
        t->B = 2.90 * r + l;
        t->C = 1 / (5.00 * d);
        t->D = 1.70 * d;
        t->E = 1.62 * d;
        t->T = 25 * d / 28;
        break;
    default:
        t->A = 0.50 * r;
        t->B = 0.50 * r + l;
        t->C = 1 / (0.70 * d);
        t->D = d;
        t->E = 0.85 * d;
        t->T = d / 7;
        break;
    }
}

static double tone_at(const tone *t, double x)
{
    return t->A * cos(t->C * PI * (mind(x, t->E) - t->T)) + t->B;
}

/* ---- words and phrases ------------------------------------------------------------- */

typedef struct {
    int      ini, fin, tone, er;
    int      at, of;            /* its place in its word, and how many are in it */
    uint32_t from;
} syl;

/* A consonant that no vowel comes after, in a word of Latin: it is before syllable `k`. */
typedef struct {
    int      ini, k;
    uint32_t from;
} loose;

/* A word's thirds, and where each syllable is in it. */
static void word_prosody(syl *w, int n)
{
    int i;

    if ((n == 2 || n == 3) && w[n - 1].tone == 3 && w[n - 2].tone == 3) {
        int first = w[0].tone;

        w[n - 2].tone = 2;
        if (n == 3 && first == 3)
            w[0].tone = 2;
    } else if (n == 4 && w[0].tone == 3 && w[1].tone == 3 && w[2].tone == 3 && w[3].tone == 3) {
        w[0].tone = w[2].tone = 2;
    }
    for (i = 0; i < n; i++) {
        w[i].at = i;
        w[i].of = n;
    }
}

static const cmn_final *final_of(const syl *s)
{
    return s->er ? &cmn_finals_r[s->fin] : &cmn_finals[s->fin];
}

/* An initial and a final in frames that are not yet whole.  `before` and `after` are the
 * syllables beside it or NULL, `k` how many are before it in the phrase and `left` after. */
static void lengths(const syl *s, const syl *before, const syl *after, int k, int left, double *li, double *lf)
{
    const cmn_measured *m = &cmn_m;
    const cmn_final *f = final_of(s);
    int kind = cmn_initials[s->ini].kind, last = left == 0, place = mini(left, 3);
    int ta = after ? after->tone : 5, tb = before ? before->tone : 5;
    int a = mini(s->at, 2), b = mini(s->of - 1 - s->at, 2), i, n;

    i = m->i_mean + m->i_base[s->ini] + m->i_before[kind][before ? final_of(before)->coda : 0] +
        m->i_medial[kind][f->medial] + m->i_place[place] + m->i_word[a][b][last] + m->i_tone[s->tone][last] +
        m->i_next[ta] + m->i_last[tb];
    n = m->f_mean + m->f_base[s->fin] + (s->er ? m->f_er : 0) + m->f_initial[kind][f->coda] +
        m->f_after[after ? cmn_initials[after->ini].kind : 8][f->coda] + m->f_place[k == 0][place] +
        m->f_word[a][b][last] + m->f_tone[s->tone][last] + m->f_next[ta] + m->f_last[tb];
    *li = kind ? 100 * exp(i / 1000.0) : 0.0;
    *lf = 100 * exp(n / 1000.0);
}

/* The pitch at the points of a final.  `mark` is what ends the phrase, or '?' only if the
 * pitch asks. */
static void melody(const syl *s, const syl *before, const syl *after, int k, int left, uint32_t mark, double *p)
{
    const cmn_measured *m = &cmn_m;
    int ta = after ? after->tone : 5, tb = before ? before->tone : 5;
    int a = mini(s->at, 2), b = mini(s->of - 1 - s->at, 2), i;
    int g = left ? mini(left, 2) : mark == ',' ? 3 : 0;
    int q = mark == '?' ? m->p_question[mini(left, 5)] : 0;

    for (i = 0; i < CMN_POINTS; i++)
        p[i] = MIDDLE + (m->p_mean[i] + m->p_before[s->tone][tb][i] + m->p_after[s->tone][ta][i] +
                         m->p_end[s->tone][g][i] + m->p_start[mini(k, 15)][i] + m->p_word[a][b][i] +
                         m->p_voiced[cmn_initials[s->ini].voiced][s->tone][i] + q) / 75.0;
}

/* Whether a question has its pitch raised.  Measured, one that ends in ma has, and one with
 * a question word, or a verb and its negative, or ba at the end, has not. */
static int asks(const syl *f, int n)
{
    static const uint8_t plain[CMN_NINI] = CMN_I_PLAIN;
    int i;

#define IS(j, I, F) ((j) < n && plain[f[j].ini] == (I) && f[j].fin == (F))
    if (f[n - 1].fin == CMN_F_A && f[n - 1].tone == 0) {
        if (plain[f[n - 1].ini] == CMN_I_M)
            return 1;
        if (plain[f[n - 1].ini] == CMN_I_B)
            return 0;
    }
    for (i = 0; i < n; i++) {
        int t = f[i].tone, next = i + 1 < n ? f[i + 1].tone : 5;

        if (IS(i, CMN_I_SH, CMN_F_EI) || (IS(i, CMN_I_SH, CMN_F_EN) && IS(i + 1, CMN_I_M, CMN_F_E) && next == 0) ||
            (IS(i, CMN_I_Z, CMN_F_EN) && t == 3))
            return 0;           /* who, what, how */
        if (f[i].at == 0 &&
            ((IS(i, CMN_I_N, CMN_F_A) && (t == 3 || (t == 2 && IS(i + 1, CMN_I_L, CMN_F_I) && next == 3))) ||
             (IS(i, CMN_I_J, CMN_F_I) && (t == 3 || (t == 2 && IS(i + 1, CMN_I_D, CMN_F_IAN) && next == 3)))))
            return 0;           /* which, where; how many, what time */
        if (IS(i, CMN_I_D, CMN_F_UO) && t == 1 &&
            (IS(i + 1, CMN_I_SH, CMN_F_AO) || IS(i + 1, CMN_I_J, CMN_F_IOU) || IS(i + 1, CMN_I_D, CMN_F_A) ||
             IS(i + 1, CMN_I_CH, CMN_F_ANG) || IS(i + 1, CMN_I_G, CMN_F_AO) || IS(i + 1, CMN_I_YU, CMN_F_VAN)))
            return 0;           /* how much, how long, how big, how far */
        if (i > 0 && i + 1 < n && (IS(i, CMN_I_B, CMN_F_U) || IS(i, CMN_I_M, CMN_F_EI)) &&
            plain[f[i - 1].ini] == plain[f[i + 1].ini] && f[i - 1].fin == f[i + 1].fin)
            return 0;           /* is it or is it not */
    }
#undef IS
    return 1;
}

static double along(const double *p, double u)
{
    double x = (u - 0.05) / 0.15;
    int i;

    if (x <= 0)
        return p[0];
    if (x >= CMN_POINTS - 1)
        return p[CMN_POINTS - 1];
    i = (int)x;
    return p[i] + (p[i + 1] - p[i]) * (x - i);
}

/* An initial's elements over m frames.  The bursts stay as they are (p. 210); the closure and
 * what follows the burst give way together.  `apical` is before the vowel of si and shi, or
 * before none, where the second half of an aspirated one is friction. */
static void initial(segs *q, const cmn_initial *ini, int m, int apical, uint32_t from)
{
    int keep = 0, give = 0, part = 0, was = 0, i;

    for (i = 0; i < ini->n; i++) {
        if (ini->part[i].alone <= 2)
            keep += ini->part[i].alone;
        else
            give += ini->part[i].alone;
    }
    for (i = 0; i < ini->n; i++) {
        int el = ini->part[i].el, d = ini->part[i].alone;

        if (d > 2) {
            int to;

            part += d;
            to = (2 * part * maxi(m - keep, 0) + give) / (2 * give);
            d = maxi(1, to - was);
            was = to;
        }
        if (apical)
            el = el == CMN_E_C2 ? CMN_E_S : el == CMN_E_C5 ? CMN_E_SH : el;
        push(q, el, d, ini->part[i].lou, from);
    }
}

/* The fewest frames an initial can have. */
static int least(const cmn_initial *ini)
{
    int n = 0, i;

    for (i = 0; i < ini->n; i++)
        n += mini(ini->part[i].alone, 3);
    return n;
}

static void phrase(segs *q, const syl *f, int n, const loose *c, int nc, uint32_t mark, uint32_t end, int how, int first, int last)
{
    /* What stands in for what is said separately at either side: a syllable with a stop and
     * the first tone after, and one with an open end and the fourth before. */
    static const syl then = { CMN_I_D, CMN_F_A, 1, 0, 0, 1, 0 }, since = { CMN_I_D, CMN_F_A, 4, 0, 0, 1, 0 };
    int joined = last && (how & CMN_JOIN_AFTER), joins = first && (how & CMN_JOIN_BEFORE);
    /* and 30 and 40 ms more, which a tone of the thesis's ended with */
    int pause = last && !(how & CMN_PAUSE_AFTER) ? CMN_LAST : mark == ',' || mark == ';' ? CMN_COMMA + 3 : CMN_STOP + 4;
    /* A syllable with a consonant beside it is not alone. */
    int alone = n == 1 && nc == 0 && !joined && !joins, sum = 0, k, i, j;
    double sofar = 0;           /* where the phrase has come to in its lengths, and `sum` in frames */

    if (mark == '?' && (joined || !asks(f, n)))
        mark = '.';
    for (k = 0; k <= n; k++) {
        const syl *s = &f[k];
        const cmn_initial *ini;
        const cmn_final *fin;
        int nf, front, done = 0, gap = 0, whole;
        double at = 0, p[CMN_POINTS];
        tone t;

        /* A consonant by itself is as long as its kind is, wherever it is. */
        for (; nc > 0 && c->k == k; c++, nc--) {
            int m;

            ini = &cmn_initials[c->ini];
            sofar += 100 * exp((cmn_m.i_mean + cmn_m.i_base[c->ini]) / 1000.0);
            m = maxi(least(ini), rnd(sofar) - sum);
            initial(q, ini, m, 1, c->from);
            sum += m;
        }
        if (k == n)
            break;
        ini = &cmn_initials[s->ini];
        fin = alone || s->er || !cmn_finals_spoken[s->fin].n ? final_of(s) : &cmn_finals_spoken[s->fin];
        memset(&t, 0, sizeof t);
        if (alone) {
            tone_set(&t, s->tone, CIT_D, CIT_R, CIT_L);
            nf = maxi(4, rnd(t.D));
            gap = rnd(t.D - t.E);
            front = s->ini == CMN_I_NONE || s->ini == CMN_I_YU ? 4 : 7;
            whole = nf;
        } else {
            const syl *before = k > 0 ? &f[k - 1] : joins ? &since : NULL;
            const syl *after = k + 1 < n ? &f[k + 1] : joined ? &then : NULL;
            int past = k + (joins ? 3 : 0), left = n - 1 - k + (joined ? 3 : 0);
            double li, lf;

            lengths(s, before, after, past, left, &li, &lf);
            melody(s, before, after, past, left, mark, p);
            sofar += li;
            if (ini->kind) {
                int m = maxi(least(ini), rnd(sofar) - sum);

                initial(q, ini, m, s->fin == CMN_F_IP || s->fin == CMN_F_IR, s->from);
                sum += m;
            }
            /* What is lost or won by whole frames goes to the next. */
            sofar += lf;
            nf = maxi(5, rnd(sofar) - sum);
            sum += nf;
            whole = nf;
            front = ini->glide ? maxi(2, rnd(nf * (ini->n ? 0.2 : 0.15))) : 0;
            nf -= front;
        }
        if (alone && !ini->glide)
            for (i = 0; i < ini->n; i++) {
                int el = ini->part[i].el;

                if (s->fin == CMN_F_IP || s->fin == CMN_F_IR)
                    el = el == CMN_E_C2 ? CMN_E_S : el == CMN_E_C5 ? CMN_E_SH : el;
                push(q, el, ini->part[i].alone, ini->part[i].lou, s->from);
            }
        if (ini->glide) {
            seg *g = push(q, ini->n ? ini->part[0].el : fin->part[0].el, front, s->ini == CMN_I_YU ? -8 : 0, s->from);

            if (g != NULL)
                g->pitched = 1;
            for (j = 0; j < front; j++)
                pitch_of(q, alone ? tone_at(&t, 0) : along(p, (j + 0.5) / whole));
        }
        for (i = 0; i < fin->n; i++) {
            seg *g;
            int to;

            at += fin->part[i].share;
            to = i == fin->n - 1 ? nf : rnd(at * nf);
            if (to <= done)
                continue;
            g = push(q, fin->part[i].el, to - done, fin->part[i].lou, s->from);
            if (g != NULL) {
                g->pitched = 1;
                g->form = fin->part[i].at[0] ? fin->part[i].at : NULL;
            }
            for (j = done; j < to; j++) {
                double u = (j + 0.5) / nf;

                pitch_of(q, alone ? tone_at(&t, u * t.D) : along(p, (front + u * (whole - front)) / whole));
            }
            done = to;
        }
        if (gap > 0)
            push(q, CMN_E_QQ, gap, 0, s->from);
    }
    if (joined)
        return;
    push(q, CMN_E_QQ, pause / 2, 0, end);
    push(q, CMN_E_Q, pause - pause / 2, 0, end);
}

/* ---- parameters -------------------------------------------------------------------- */

static double target(const seg *s, int row)
{
    double v = cmn_elements[s->el].row[row].tgt;

    if (s->form != NULL && (row == CMN_F1 || row == CMN_F2 || row == CMN_F3))
        return s->form[row == CMN_F1 ? 0 : row == CMN_F2 ? 1 : 2];
    if (row == CMN_A2 || row == CMN_A3 || row == CMN_AHF)
        v += 2 * s->lou;
    else if (row == CMN_ALF)
        v += s->lou;
    return v;
}

typedef struct {
    int    on;
    double bv;
    int    ta, tb;
} joint;

/* The value at the boundary of two, and how long it takes to get to and to get from. */
static joint join(const seg *a, const seg *b, int row)
{
    int ra = cmn_elements[a->el].rank, rb = cmn_elements[b->el].rank;
    const seg *dom = ra >= rb ? a : b, *sub = ra >= rb ? b : a;
    const cmn_row *r = &cmn_elements[dom->el].row[row];
    double fc = r->fc;
    joint j;

    if (dom->form != NULL && (row == CMN_F1 || row == CMN_F2 || row == CMN_F3))
        fc += (target(dom, row) - r->tgt) * (1 - r->prop8 / 8.0);
    memset(&j, 0, sizeof j);
    if (ra == rb && ra > 31)
        return j;
    j.on = 1;
    j.bv = target(sub, row) * (r->prop8 / 8.0) + fc;
    j.ta = dom == a ? r->in : r->out;
    j.tb = dom == a ? r->out : r->in;
    return j;
}

static void bandwidths(int kind, double f1, double f2, double f3, double *b)
{
    switch (kind) {
    case CMN_NASAL: b[0] = 160; b[1] = 150; b[2] = 200; return;
    case CMN_S:     b[0] = 200; b[1] = 140; b[2] = 220; return;
    case CMN_SH:
        if (f2 < 1800) {
            b[0] = 200; b[1] = 110; b[2] = 270;
        } else {
            b[0] = 320; b[1] = 260; b[2] = 132;
        }
        return;
    case CMN_RETRO: b[0] = 200; b[1] = 110; b[2] = 120; return;
    case CMN_ASP:   b[0] = 260; b[1] = 150; b[2] = 260; return;
    case CMN_SHUT:  b[0] = 162; b[1] = 108; b[2] = 150; return;
    default:
        break;
    }
    b[0] = f1 < 300 ? 46 : 46 + (f1 - 300) * 0.16;
    b[1] = f2 < 1400 ? 80 : 80 + (f2 - 1400) * 0.03;
    b[2] = clampd(90 + (f3 - 2000) * 0.11, 70, 210);
    b[0] = mind(b[0], 130);
}

static double power3(double a, double b, double c)
{
    return 10 * log10(pow(10, a / 10) + pow(10, b / 10) + pow(10, c / 10));
}

typedef struct {
    double b[3];
    int    nz;
} extra;

void cmn_frames_free(cmn_frames *f)
{
    free(f->frame);
    free(f->hz);
    free(f->at);
    free(f->hiss);
    memset(f, 0, sizeof *f);
}

static void render(const segs *q, double pitch, int tail, cmn_frames *out)
{
    size_t total = 0, i, at = 0;
    extra *x = NULL;
    double *f0 = NULL;

    for (i = 0; i < q->n; i++)
        total += (size_t)q->s[i].n;
    out->cap = total + (size_t)tail + 1;
    out->frame = (uint8_t *)calloc(out->cap, CMN_TRACKS);
    out->hz = (double *)calloc(out->cap, sizeof *out->hz);
    out->at = (uint32_t *)calloc(out->cap, sizeof *out->at);
    out->hiss = (uint8_t *)calloc(out->cap, 1);
    x = (extra *)malloc((total + 1) * sizeof *x);
    f0 = (double *)malloc((total + 1) * sizeof *f0);
    if (out->frame == NULL || out->hz == NULL || out->at == NULL || out->hiss == NULL || x == NULL || f0 == NULL) {
        out->oom = 1;
        goto done;
    }

    /* Pitch: a consonant's goes from the end of one final to the start of the next. */
    {
        size_t p = 0, prev = 0, k;
        int have = 0;

        for (i = 0; i < q->n; i++) {
            const seg *s = &q->s[i];

            for (k = 0; k < (size_t)s->n; k++, p++) {
                if (!s->pitched) {
                    f0[p] = -1;
                    continue;
                }
                f0[p] = q->f0[s->first + k];
                if (!have || p > prev + 1) {
                    size_t g;

                    for (g = have ? prev + 1 : 0; g < p; g++)
                        f0[g] = have ? f0[prev] + (f0[p] - f0[prev]) * (double)(g - prev) / (double)(p - prev)
                                     : f0[p];
                }
                prev = p;
                have = 1;
            }
        }
        for (k = have ? prev + 1 : 0; k < total; k++)
            f0[k] = have ? f0[prev] : 0;
    }

    for (i = 0; i < q->n; i++) {
        const seg *s = &q->s[i];
        const cmn_element *e = &cmn_elements[s->el];
        joint L[CMN_NROW], R[CMN_NROW];
        double own = 0;
        int row, j;

        memset(L, 0, sizeof L);
        memset(R, 0, sizeof R);
        for (row = 0; row < CMN_NROW; row++) {
            if (i > 0)
                L[row] = join(&q->s[i - 1], s, row);
            if (i + 1 < q->n)
                R[row] = join(s, &q->s[i + 1], row);
        }
        if (e->noisy)
            own = power3(e->row[CMN_A2].tgt, e->row[CMN_A3].tgt, e->row[CMN_AHF].tgt);
        for (j = 0; j < s->n; j++, at++) {
            uint8_t *f = out->frame + at * CMN_TRACKS;
            double t = j + 0.5, p[CMN_NROW], w = 1 - t / s->n, hz;
            int kind = e->kind == CMN_NASAL ? CMN_NASAL : CMN_VOWEL, voiced, v;

            for (row = 0; row < CMN_NROW; row++) {
                double tg = target(s, row), a = tg, b = tg;

                if (L[row].on && L[row].tb > 0)
                    a = L[row].bv + (tg - L[row].bv) * mind(1.0, t / L[row].tb);
                if (R[row].on && R[row].ta > 0)
                    b = R[row].bv + (tg - R[row].bv) * mind(1.0, (s->n - t) / R[row].ta);
                p[row] = w * a + (1 - w) * b;
            }
            f[3] = f[4] = f[5] = f[6] = f[7] = 60;
            x[at].nz = e->kind == CMN_NASAL ? 64 : 14;
            voiced = p[CMN_V] >= 32;
            if (e->noisy) {
                /* A half is as often as not a hair under or over it, by the width of the build. */
                int step = rnd(power3(p[CMN_A2], p[CMN_A3], p[CMN_AHF]) - own + 1e-9);

                f[2] = e->noise[1] ? (uint8_t)clampi(e->noise[1] + step, 0, 60) : 0;
                f[1] = e->noise[0] + step > 30 ? (uint8_t)clampi(e->noise[0] + step, 0, 80) : 0;
                f[3] = e->noise[2];
                f[4] = e->noise[3];
                f[5] = e->noise[4];
                f[6] = f[7] = e->noise[5];
                f[8] = e->noise[6];
                out->hiss[at] = (uint8_t)e->noisy;
                kind = e->kind;
                voiced = 0;
            } else if (!voiced || p[CMN_ALF] < 8) {
                kind = CMN_SHUT;
                voiced = 0;
            }
            if (voiced)
                f[0] = (uint8_t)clampi(rnd(p[CMN_ALF] + AV), 0, 63);
            f[9] = (uint8_t)clampi(rnd(p[CMN_F1] / 4), 0, 255);
            f[10] = (uint8_t)clampi(rnd((p[CMN_F2] - 500) / 8), 0, 255);
            f[11] = (uint8_t)clampi(rnd(p[CMN_F3] / 16), 0, 255);
            v = f[11] + 20;
            f[12] = (uint8_t)clampi(v > 219 ? v : 219, 0, 255);
            bandwidths(kind, p[CMN_F1], p[CMN_F2], p[CMN_F3], x[at].b);
            hz = 25.0 * pow(2, (f0[at] + 1) / 16) * pitch;
            f[17] = voiced ? (uint8_t)clampi(rnd(hz / 2), 25, 255) : 0;
            f[18] = 17;
            f[19] = 8;
            out->hz[at] = hz;
            out->at[at] = s->at;
        }
    }

    /* Bandwidths and the nasal zero do not jump. */
    for (i = 0; i < total; i++) {
        uint8_t *f = out->frame + i * CMN_TRACKS;
        size_t a = i > 0 ? i - 1 : 0, b = i + 1 < total ? i + 1 : i, g;
        int k;

        for (k = 0; k < 3; k++) {
            double sum = 0;

            for (g = a; g <= b; g++)
                sum += x[g].b[k];
            f[13 + k] = (uint8_t)clampi(rnd(sum / (double)(b - a + 1) / 2), 22, 204);
        }
        if (x[i].nz == 64) {
            f[16] = 64;
        } else {
            int sum = 0;

            for (g = a; g <= b; g++)
                sum += x[g].nz;
            f[16] = (uint8_t)rnd(sum / (double)(b - a + 1));
        }
    }
    for (i = 0; i < (size_t)tail && total > 0; i++) {
        uint8_t *f = out->frame + (total + i) * CMN_TRACKS;

        memcpy(f + 9, out->frame + (total - 1) * CMN_TRACKS + 9, 8);
        f[18] = 17;
        f[19] = 8;
        out->at[total + i] = out->at[total - 1];
    }
    out->n = total > 0 ? total + (size_t)tail : 0;
done:
    free(x);
    free(f0);
}

/* Whether nothing is said after this item. */
static int ends(const cmn_list *l, size_t i)
{
    for (; i < l->n; i++)
        if (l->item[i] != CMN_WORD && l->item[i] != CMN_SUFFIX && !CMN_IS_PUNCT(l->item[i]))
            return 0;
    return 1;
}

void cmn_build(const cmn_list *l, double pitch, int how, cmn_frames *out)
{
    segs q;
    syl *f = (syl *)malloc((l->n ? l->n : 1) * sizeof *f);
    loose *c = (loose *)malloc((l->n ? l->n : 1) * sizeof *c);
    size_t i;
    int n = 0, w = 0, nc = 0;   /* syllables in the phrase, where its last word began, and
                                 * consonants by themselves */
    int first = 1;

    memset(&q, 0, sizeof q);
    memset(out, 0, sizeof *out);
    if (f == NULL || c == NULL) {
        free(f);
        free(c);
        out->oom = 1;
        return;
    }
    if (!(how & CMN_JOIN_BEFORE))
        push(&q, CMN_E_Q, LEAD, 0, l->n ? l->at[0] : 0);
    for (i = 0; i <= l->n; i++) {
        uint32_t x = i < l->n ? l->item[i] : CMN_PUNCT | '.';
        uint32_t at = i < l->n ? l->at[i] : l->n ? l->at[l->n - 1] : 0;

        if (x == CMN_SUFFIX) {
            if (n > 0)
                f[n - 1].er = 1;
        } else if (x == CMN_WORD) {
            if (n > w)
                word_prosody(f + w, n - w);
            w = n;
        } else if (CMN_IS_PUNCT(x)) {
            if (n > 0) {
                phrase(&q, f, n, c, nc, x & 0x7fu, at, how, first, ends(l, i));
                first = 0;
            }
            n = w = nc = 0;
        } else if ((x >> 3 & 63u) == CMN_BARE) {
            c[nc].ini = (int)(x >> 9);
            c[nc].k = n;
            c[nc].from = at;
            if (c[nc].ini < CMN_NINI && cmn_initials[c[nc].ini].n > 0)
                nc++;
        } else {
            memset(&f[n], 0, sizeof f[n]);
            f[n].ini = (int)(x >> 9);
            f[n].fin = (int)(x >> 3 & 63u);
            f[n].tone = (int)(x & 7u);
            f[n].from = at;
            f[n].of = 1;
            if (f[n].ini < CMN_NINI && f[n].fin < CMN_NFIN)
                n++;
        }
    }
    if (q.oom)
        out->oom = 1;
    else if (!first)
        render(&q, pitch, how & (CMN_JOIN_AFTER | CMN_PAUSE_AFTER) ? 0 : CMN_TAIL, out);
    free(q.s);
    free(q.f0);
    free(f);
    free(c);
}
