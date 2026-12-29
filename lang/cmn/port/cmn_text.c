/*
 * Mandarin: text to syllables.
 *
 * Numbers are put into characters, traditional characters into simplified ones, a run of
 * characters is made of the words that are likeliest, words have their readings from the
 * dictionary, and then the tones that change in company are changed.  tools/cmn_ref.py is
 * the same, line by line, and what its comments say is not said again here.
 *
 * The dictionary is lang/cmn/data/lexicon.bin, compiled by tools/gen_cmn_dict.py, which
 * has its format, and built into the library.
 */
#include <stdlib.h>
#include <string.h>

#include "cmn.h"

extern const uint8_t cmn_lexicon[];

#define UNKNOWN 223
#define MAXLEN  15

static uint32_t u16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p + 2) << 16; }

/* ---- the list --------------------------------------------------------------- */

void cmn_put(cmn_list *l, uint32_t item, uint32_t at)
{
    if (l->n == l->cap) {
        size_t cap = l->cap ? l->cap * 2 : 64;
        uint16_t *a = (uint16_t *)realloc(l->item, cap * sizeof *a);
        uint32_t *b;

        if (a == NULL) {
            l->oom = 1;
            return;
        }
        l->item = a;
        b = (uint32_t *)realloc(l->at, cap * sizeof *b);
        if (b == NULL) {
            l->oom = 1;
            return;
        }
        l->at = b;
        l->cap = cap;
    }
    l->item[l->n] = (uint16_t)item;
    l->at[l->n++] = at;
}

void cmn_list_free(cmn_list *l)
{
    free(l->item);
    free(l->at);
    memset(l, 0, sizeof *l);
}

/* ---- the dictionary ---------------------------------------------------------- */

typedef struct {
    const uint8_t *chars, *trad, *groups, *words, *context;
    uint32_t       nc, nt, ng;
} lexicon;

static lexicon lex(void)
{
    lexicon x;
    const uint8_t *p = cmn_lexicon + 8;

    x.nc = u32(p);
    x.nt = u32(p + 4);
    x.ng = u32(p + 8);
    x.chars = p + 16;
    x.trad = x.chars + 5 * x.nc;
    x.groups = x.trad + 4 * x.nt;
    x.words = x.groups + 6 * x.ng;
    x.context = x.words + u32(p + 12);
    return x;
}

/* The record a sorted table has for a character, or NULL. */
static const uint8_t *find(const uint8_t *tab, uint32_t n, uint32_t size, uint32_t c)
{
    uint32_t lo = 0, hi = n;

    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2, v = u16(tab + mid * size);

        if (v == c)
            return tab + mid * size;
        if (v < c)
            lo = mid + 1;
        else
            hi = mid;
    }
    return NULL;
}

static uint32_t single(const lexicon *x, uint32_t c, int *cost)
{
    const uint8_t *r = c < 0x10000u ? find(x->chars, x->nc, 5, c) : NULL;

    *cost = r != NULL ? r[4] : UNKNOWN;
    if (c >= CMN_PUA) {
        *cost = 0;
        return (c - CMN_PUA) & 0xffffu;
    }
    return r != NULL ? u16(r + 2) : CMN_NONE;
}

#define C_YI    0x4e00u         /* one */
#define C_BU    0x4e0du         /* not */
#define C_GE    0x4e2au
#define C_TEN   0x5341u
#define C_DIAN  0x70b9u         /* o'clock, point, and a little */
#define C_NIAN  0x5e74u
#define C_JI    0x7ea7u
#define C_BA    0x628au
#define C_SHOU  0x624bu
#define C_XIAN  0x7ebfu
#define C_HAI   0x8fd8u         /* still, or to give back */

/* 0 for what is not a character, 1 for what is, 2 for a syllable said outright. */
static int is_han(uint32_t c)
{
    return c >= CMN_PUA ? 2 : (c >= 0x3400u && c <= 0x9fffu) || (c >= 0xf900u && c <= 0xfaffu);
}

/* ---- words ------------------------------------------------------------------- */

/* A word of a run: where it starts, how many characters, and its own readings. */
typedef struct {
    uint32_t       from, len;
    const uint8_t *own;
    int            dead;        /* it has a character nobody has a reading for */
} word;

static size_t segment(const lexicon *x, const uint32_t *s, size_t n, word *w)
{
    int32_t *best = (int32_t *)malloc((n + 1) * sizeof *best);
    uint32_t *back = (uint32_t *)malloc((n + 1) * sizeof *back);
    const uint8_t **own = (const uint8_t **)malloc((n + 1) * sizeof *own);
    size_t i, m = 0;

    if (best == NULL || back == NULL || own == NULL) {
        free(best);
        free(back);
        free((void *)own);
        return 0;
    }
    for (i = 0; i <= n; i++)
        best[i] = 1 << 30;
    best[0] = 0;
    /* Syllables said outright are a word. */
    if (s[0] >= CMN_PUA) {
        w[0].from = 0;
        w[0].len = (uint32_t)n;
        w[0].own = NULL;
        w[0].dead = 0;
        free(best);
        free(back);
        free((void *)own);
        return 1;
    }
    for (i = 0; i < n; i++) {
        int q;
        const uint8_t *g;

        (void)single(x, s[i], &q);
        if (best[i] + q < best[i + 1]) {
            best[i + 1] = best[i] + q;
            back[i + 1] = (uint32_t)i;
            own[i + 1] = NULL;
        }
        g = find(x->groups, x->ng - 1, 6, s[i] < 0xffffu ? s[i] : 0xffffu);
        if (g != NULL) {
            const uint8_t *p = x->words + u32(g + 2), *end = x->words + u32(g + 8);

            while (p < end) {
                size_t len = p[0] & 0x7fu, k;
                const uint8_t *r = p + 2 * len;

                if (i + len <= n) {
                    for (k = 1; k < len; k++)
                        if (u16(p + 2 * k) != s[i + k])
                            break;
                    if (k == len && best[i] + p[1] < best[i + len]) {
                        best[i + len] = best[i] + p[1];
                        back[i + len] = (uint32_t)i;
                        own[i + len] = p[0] & 0x80u ? r : NULL;
                    }
                }
                p = p[0] & 0x80u ? r + 2 * len : r;
            }
        }
    }
    for (i = n; i > 0; i = back[i])
        m++;
    {
        size_t k = m;

        for (i = n; i > 0; i = back[i]) {
            k--;
            w[k].from = back[i];
            w[k].len = (uint32_t)(i - back[i]);
            w[k].own = own[i];
            w[k].dead = 0;
        }
    }
    free(best);
    free(back);
    free((void *)own);
    return m;
}

static int in(uint32_t c, const uint16_t *set)
{
    for (; *set; set++)
        if (*set == c)
            return 1;
    return 0;
}

static const uint16_t ORDINAL[] = { 0x7b2c, 0x521d, 0 };
static const uint16_t DIGITS[] = { 0x96f6, 0x4e00, 0x4e8c, 0x4e09, 0x56db, 0x4e94, 0x516d, 0x4e03, 0x516b,
                                   0x4e5d, 0x5341, 0 };
static const uint16_t HUNDREDS[] = { 0x767e, 0x5343, 0x4e07, 0x4ebf, 0 };
static const uint16_t DATES[] = { 0x6708, 0x53f7, 0x65e5, 0 };
/* The first of its kind, and not one of them: first class, the first quarter, the first trial. */
static const uint16_t RANKS[] = { 0x7b49, 0x7ea7, 0x6d41, 0x5ba1, 0x5b63, 0x4e2d, 0 };
static const uint16_t HOURS_BEFORE[] = { 0x5348, 0x6668, 0x65e9, 0x665a, 0x591c, 0 };
static const uint16_t HOURS_AFTER[] = { 0x949f, 0x6574, 0x534a, 0x5de6, 0 };
static const uint16_t HOPE[] = { 0x5e0c, 0x751f, 0x66d9, 0x5149, 0x5929, 0 };
/* Before these it is to give back, and not still. */
static const uint16_t BACK[] = { 0x4e86, 0x94b1, 0x6b3e, 0x503a, 0x6e05, 0x8d37, 0 };

/* ---- what a character is read as beside others --------------------------------- */

#define MOST 8                  /* readings of one */

/* What tools/cmn_context.py learned about a character, or NULL. */
static const uint8_t *context(const lexicon *x, uint32_t c)
{
    const uint8_t *p = x->context + 4;
    uint32_t n = u32(x->context);

    for (; n > 0; n--) {
        if (u16(p) == c)
            return p;
        p += 5 + 2 * p[2] + 2 * (p[2] - 1) + (uint32_t)(2 + p[2]) * u16(p + 3);
    }
    return NULL;
}

/* The reading that its neighbours ask for.  `ch` is the characters of the run, `n` of
 * them, and it is the one at `k`. */
static uint32_t choose(const uint8_t *r, const uint32_t *ch, size_t n, size_t k)
{
    int m = r[2] > MOST ? MOST : r[2], i, best = 0;
    uint32_t left = u16(r + 3), by[4];
    const uint8_t *p = r + 5 + 2 * r[2];
    int32_t sum[MOST];

    by[0] = k > 0 ? ch[k - 1] : 0;
    by[1] = k + 1 < n ? ch[k + 1] : 0;
    by[2] = k > 1 ? ch[k - 2] : 0;
    by[3] = k + 2 < n ? ch[k + 2] : 0;
    for (i = 1; i < m; i++, p += 2)
        sum[i] = (int16_t)u16(p);
    p = r + 5 + 2 * r[2] + 2 * (r[2] - 1);
    for (; left > 0; left--, p += 2 + r[2])
        if (p[0] < 4 && u16(p + 1) == by[p[0]])
            for (i = 1; i < m; i++)
                sum[i] += (int8_t)p[2 + i];
    for (i = 1; i < m; i++)
        if (sum[i] > (best > 0 ? sum[best] : 0))
            best = i;
    return u16(r + 5 + 2 * best);
}

/* Whether the one at `k` has its first tone.  `last` is whether it ends a word. */
static int keeps(const lexicon *x, const uint32_t *ch, size_t n, size_t k, int last)
{
    uint32_t before = k > 0 ? ch[k - 1] : 0, after, then = k + 2 < n ? ch[k + 2] : 0;
    const uint8_t *r;

    if (k + 1 == n)
        return 1;
    after = ch[k + 1];
    if (in(after, HUNDREDS))
        return in(before, ORDINAL) || before == C_TEN;
    if (in(after, RANKS) || (after == C_NIAN && then == C_JI) || (after == C_BA && then == C_SHOU) ||
        (after == C_XIAN && !in(then, HOPE)) ||
        (after == C_DIAN && (in(then, DIGITS) || in(then, HOURS_AFTER) || in(before, HOURS_BEFORE))))
        return 1;
    if (last)
        return after != C_GE;
    if (in(before, ORDINAL) || in(before, DIGITS) || in(before, HUNDREDS) || in(after, DIGITS) || in(after, DATES))
        return 1;
    r = context(x, C_YI);
    return r != NULL && choose(r, ch, n, k) == CMN_S_YI1;
}

static int tone(uint32_t k) { return k >= CMN_SUFFIX ? -1 : (int)(k & 7u); }

/* One run of characters. */
static void phrase(const lexicon *x, const uint32_t *s, const uint32_t *at, size_t n, cmn_list *out)
{
    word *w = (word *)malloc(n * sizeof *w);
    uint16_t *k = (uint16_t *)malloc(n * sizeof *k);        /* a syllable for each character */
    uint32_t *c = (uint32_t *)malloc(n * 3 * sizeof *c);    /* the ones of words that are alive, */
    uint32_t *of = c != NULL ? c + n : NULL;                /* the word of each, */
    uint32_t *ch = c != NULL ? of + n : NULL;               /* and the characters */
    size_t nw = 0, i, j, m;

    if (w == NULL || k == NULL || c == NULL) {
        out->oom = 1;
        goto done;
    }
    nw = segment(x, s, n, w);
    if (nw == 0) {
        out->oom = 1;
        goto done;
    }
    for (i = 0, m = 0; i < nw; i++) {
        for (j = 0; j < w[i].len; j++) {
            int q;

            k[w[i].from + j] = (uint16_t)(w[i].own != NULL ? u16(w[i].own + 2 * j)
                                                          : single(x, s[w[i].from + j], &q));
            if (k[w[i].from + j] == CMN_NONE)
                w[i].dead = 1;
        }
        if (!w[i].dead)
            w[m++] = w[i];
    }
    nw = m;

    for (i = 0, m = 0; i < nw; i++)
        for (j = 0; j < w[i].len; j++, m++) {
            c[m] = w[i].from + (uint32_t)j;
            of[m] = (uint32_t)i;
            ch[m] = s[c[m]];
        }

    /* A character alone that is read by what is beside it. */
    for (i = 0; i < m; i++)
        if (w[of[i]].len == 1 && ch[i] != C_YI) {
            const uint8_t *r = context(x, ch[i]);

            if (ch[i] == C_HAI && i + 1 < m && in(ch[i + 1], BACK))
                k[c[i]] = CMN_S_HUAN2;
            else if (r != NULL)
                k[c[i]] = (uint16_t)choose(r, ch, m, i);
        }

    /* The tones that change: over the characters of the words that are said. */
    for (i = 0; i < m; i++) {
        int nt = i + 1 < m ? tone(k[c[i + 1]]) : -1;

        /* Between a verb and itself both are light: have a look, is it or not. */
        if ((k[c[i]] == CMN_S_YI1 || k[c[i]] == CMN_S_BU4) && (ch[i] == C_YI || ch[i] == C_BU) && i > 0 &&
            i + 1 < m && ch[i - 1] == ch[i + 1] && !in(ch[i - 1], DIGITS) && (i < 2 || ch[i - 2] != ch[i])) {
            k[c[i]] = (uint16_t)(k[c[i]] & ~7u);
        } else if (ch[i] == C_BU && k[c[i]] == CMN_S_BU4 && nt == 4) {
            k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 2u);
        } else if (ch[i] == C_YI && k[c[i]] == CMN_S_YI1) {
            const word *o = &w[of[i]];

            if (!keeps(x, ch, m, i, o->len > 1 && c[i] == o->from + o->len - 1)) {
                if (nt == 4 || ch[i + 1] == C_GE)
                    k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 2u);
                else if (nt >= 1 && nt <= 3)
                    k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 4u);
            }
        }
    }
    /* Thirds: in each word, and then from word to word. */
    for (i = 0; i < nw; i++) {
        uint16_t *t = k + w[i].from;

        if (w[i].len == 4 && tone(t[0]) == 3 && tone(t[1]) == 3 && tone(t[2]) == 3 && tone(t[3]) == 3) {
            t[0] = (uint16_t)((t[0] & ~7u) | 2u);
            t[2] = (uint16_t)((t[2] & ~7u) | 2u);
        }
        for (j = 0; j + 1 < w[i].len; j++)
            if (tone(t[j]) == 3 && tone(t[j + 1]) == 3)
                t[j] = (uint16_t)((t[j] & ~7u) | 2u);
    }
    for (i = 0; i + 1 < m; i++)
        if (of[i] != of[i + 1] && tone(k[c[i]]) == 3 && tone(k[c[i + 1]]) == 3)
            k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 2u);

    for (i = 0; i < nw; i++) {
        for (j = 0; j < w[i].len; j++)
            cmn_put(out, k[w[i].from + j], at[w[i].from + j]);
        cmn_put(out, CMN_WORD, at[w[i].from + w[i].len - 1]);
    }
done:
    free(w);
    free(k);
    free(c);
}

uint32_t cmn_punct(uint32_t c)
{
    switch (c) {
    case 0x3002: case 0xff0e: case '.': case 0x2026:
        return '.';
    case 0xff01: case '!':
        return '!';
    case 0xff1f: case '?':
        return '?';
    case 0xff1b: case ';':
        return ';';
    case 0xff0c: case ',': case 0x3001: case 0xff1a: case ':': case 0x2014:
        return ',';
    default:
        return 0;
    }
}

void cmn_analyse(const uint32_t *text, const uint32_t *at, size_t n, cmn_say say, void *ctx, cmn_list *out)
{
    lexicon x = lex();
    cmn_run r;
    size_t i, j;

    memset(&r, 0, sizeof r);
    cmn_normalise(text, at, n, &r);
    if (r.oom)
        out->oom = 1;
    for (i = 0; i < r.n; i++) {
        const uint8_t *t = r.c[i] < 0x10000u ? find(x.trad, x.nt, 4, r.c[i]) : NULL;

        if (t != NULL)
            r.c[i] = u16(t + 2);
    }
    for (i = 0; i < r.n && !out->oom; i = j) {
        j = i;
        while (j < r.n && is_han(r.c[j]) == is_han(r.c[i]))
            j++;
        if (is_han(r.c[i])) {
            phrase(&x, r.c + i, r.at + i, j - i, out);
        } else if (say != NULL) {
            cmn_latin(r.c + i, r.at + i, j - i, say, ctx, out);
        } else {
            size_t k;

            for (k = i; k < j; k++) {
                uint32_t p = cmn_punct(r.c[k]);

                if (p)
                    cmn_put(out, CMN_PUNCT | p, r.at[k]);
            }
        }
    }
    cmn_run_free(&r);
}
