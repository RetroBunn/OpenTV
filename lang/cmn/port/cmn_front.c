/*
 * Mandarin: syllables to the synthesiser's frames.
 *
 * Shi (1990) by rule.  A syllable is an initial and a final, each of which is a few
 * elements in a row; an element has a target for each parameter, and how the parameter
 * goes from one element to the next is worked out from the two of them.  The tone is a
 * piece of a cosine over the final, in a range that a word's prominence and the place in
 * the phrase make wider or narrower.  Then the parameters become the engine's tracks, with
 * Centigram's bandwidths, nasal zero and noise.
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
#define SHORTER (2401 / 3155.0)
#define LEAD  2                 /* frames of silence before anything */
#define AV    10                /* what ALF is worth as track 0 */

static int rnd(double x) { return (int)floor(x + 0.5); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double mind(double a, double b) { return b < a ? b : a; }

/* ---- segments ------------------------------------------------------------------ */

typedef struct {
    int      el, n, lou;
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

/* ---- tones --------------------------------------------------------------------- */

typedef struct {
    double A, B, C, D, E, T;
    double hold;                /* the half third: its curve goes no further */
    int    light;
    double from, to;
} tone;

static void tone_set(tone *t, int n, double d, double r, double l)
{
    memset(t, 0, sizeof *t);
    t->hold = -1;
    switch (n) {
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
    /* The curve stops at its own end, whatever the half third makes of the length. */
    double end = t->E;

    if (t->light)
        return t->from + (t->to - t->from) * mind(x / t->D, 1);
    if (t->hold >= 0) {
        x = mind(x, t->T);
        end = t->hold;
    }
    return t->A * cos(t->C * PI * (mind(x, end) - t->T)) + t->B;
}

/* ---- words and phrases ------------------------------------------------------------- */

typedef struct {
    int      ini, fin, tone, er, P;
    uint32_t at;
} syl;

/* A word's thirds, and how prominent each syllable is. */
static void word_prosody(syl *w, int n)
{
    static const uint8_t P[4][3] = { { 0, 0, 0 }, { 2, 0, 0 }, { 4, 2, 0 }, { 3, 5, 2 } };
    int i;

    if ((n == 2 || n == 3) && w[n - 1].tone == 3 && w[n - 2].tone == 3) {
        int first = w[0].tone;

        w[n - 2].tone = 2;
        if (n == 3 && first == 3)
            w[0].tone = 2;
    } else if (n == 4 && w[0].tone == 3 && w[1].tone == 3 && w[2].tone == 3 && w[3].tone == 3) {
        w[0].tone = w[2].tone = 2;
    }
    for (i = 0; i < n; i++)
        w[i].P = n <= 3 ? P[n][i] : i == 0 ? 3 : i == n - 1 ? 2 : 5;
}

static void phrase(segs *q, syl *f, int n, uint32_t mark, uint32_t end, int how, int first, int last)
{
    double prev_end = 0;
    int have_prev = 0, ptone = 1, k, i, j;
    int joined = last && (how & CMN_JOIN_AFTER);
    int pause = last && !(how & CMN_PAUSE_AFTER) ? CMN_LAST : mark == ',' || mark == ';' ? CMN_COMMA : CMN_STOP;

    /* The end of a phrase is prominent, and in the middle of one the end of a word is
     * as prominent as that. */
    if (!joined)
        f[n - 1].P = 1;
    for (k = 0; k < n; k++) {
        const syl *s = &f[k];
        const cmn_initial *ini = &cmn_initials[s->ini];
        const cmn_final *fin = s->er ? &cmn_finals_r[s->fin] : &cmn_finals[s->fin];
        int alone = n == 1 && !joined && !(first && (how & CMN_JOIN_BEFORE)), nf, done = 0, gap;
        double d, r, l, at = 0;
        tone t;

        d = CIT_D * (alone ? 1 : SHORTER) * (1.0 - 0.1 * (s->P - 1));
        r = CIT_R * (1 - 0.15 * (s->P - 1) - 0.2 * k / n);
        l = CIT_L * (1 + 0.08 * (s->P - 1) - 0.1 * k / n);
        if (s->tone == 3 && (k != n - 1 || joined)) {
            tone_set(&t, 3, d, r, l);
            t.hold = t.E;
            t.D = d * 111 / 115;
            t.E = 0.9 * t.D;
            ptone = 3;
        } else if (s->tone) {
            tone_set(&t, s->tone, d, r, l);
            ptone = s->tone;
        } else {
            memset(&t, 0, sizeof t);
            t.light = 1;
            t.to = (ptone % 4 + 1) * 0.25 * r + l;
            t.from = have_prev ? prev_end : t.to;
            t.D = t.E = d / 2;
        }
        prev_end = tone_at(&t, t.D);
        have_prev = 1;
        nf = rnd(t.D);
        if (nf < 4)
            nf = 4;

        for (i = 0; i < ini->n; i++) {
            int el = ini->part[i].el;

            if (s->fin == CMN_F_IP || s->fin == CMN_F_IR)
                el = el == CMN_E_C2 ? CMN_E_S : el == CMN_E_C5 ? CMN_E_SH : el;
            push(q, el, alone ? ini->part[i].alone : ini->part[i].running, ini->part[i].lou, s->at);
        }
        if (s->ini == CMN_I_NONE || s->ini == CMN_I_YU) {
            int m = alone ? 4 : 3;
            seg *g = push(q, fin->part[0].el, m, s->ini == CMN_I_YU ? -8 : 0, s->at);

            if (g != NULL)
                g->pitched = 1;
            for (i = 0; i < m; i++)
                pitch_of(q, tone_at(&t, 0));
        }
        for (i = 0; i < fin->n; i++) {
            seg *g;
            int to;

            at += fin->part[i].share;
            to = i == fin->n - 1 ? nf : rnd(at * nf);
            if (to <= done)
                continue;
            g = push(q, fin->part[i].el, to - done, fin->part[i].lou, s->at);
            if (g != NULL)
                g->pitched = 1;
            for (j = done; j < to; j++)
                pitch_of(q, tone_at(&t, (j + 0.5) * t.D / nf));
            done = to;
        }
        gap = rnd(t.D - t.E);
        if (gap > 0 && !(joined && k == n - 1))
            push(q, CMN_E_QQ, gap, 0, s->at);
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
    joint j;

    memset(&j, 0, sizeof j);
    if (ra == rb && ra > 31)
        return j;
    j.on = 1;
    j.bv = target(sub, row) * (r->prop8 / 8.0) + r->fc;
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
                int step = rnd(power3(p[CMN_A2], p[CMN_A3], p[CMN_AHF]) - own);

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
    size_t i;
    int n = 0, w = 0;           /* syllables in the phrase, and where its last word began */
    int first = 1;

    memset(&q, 0, sizeof q);
    memset(out, 0, sizeof *out);
    if (f == NULL) {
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
                phrase(&q, f, n, x & 0x7fu, at, how, first, ends(l, i));
                first = 0;
            }
            n = w = 0;
        } else {
            memset(&f[n], 0, sizeof f[n]);
            f[n].ini = (int)(x >> 9);
            f[n].fin = (int)(x >> 3 & 63u);
            f[n].tone = (int)(x & 7u);
            f[n].at = at;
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
}
