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

static void put(cmn_list *l, uint32_t item, uint32_t at)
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
    const uint8_t *chars, *trad, *groups, *words;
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
#define C_DE    0x5f97u
#define C_LE    0x4e86u
#define C_CHANG 0x957fu
#define C_ONLY  0x53eau
#define C_WEI   0x4e3au
#define C_SHEN  0x4ec0u
#define C_ME    0x4e48u
#define C_HE    0x4f55u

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

static const uint16_t BEFORE_DEI[] = { 0x6211, 0x4f60, 0x4ed6, 0x5979, 0x4e5f, 0x90fd, 0x5c31, 0x8fd8, 0x53ef, 0 };
static const uint16_t BEFORE_ONE[] = { 0x4e00, 0x4e8c, 0x4e24, 0x4e09, 0x56db, 0x4e94, 0x516d, 0x4e03, 0x516b,
                                       0x4e5d, 0x5341, 0x767e, 0x51e0, 0x8fd9, 0x90a3, 0x6bcf, 0 };
static const uint16_t AFTER_ORD[] = { 0x7b2c, 0x5341, 0x767e, 0x5343, 0x4e07, 0x96f6, 0x4e00, 0x4e8c, 0x4e09,
                                      0x56db, 0x4e94, 0x516d, 0x4e03, 0x516b, 0x4e5d, 0x521d, 0 };
static const uint16_t BEFORE_NUM[] = { 0x5341, 0x4e8c, 0x4e09, 0x56db, 0x4e94, 0x516d, 0x4e03, 0x516b, 0x4e5d,
                                       0x96f6, 0x4e00, 0x6708, 0x53f7, 0x65e5, 0x5e74, 0x70b9, 0 };

static int tone(uint32_t k) { return k >= CMN_SUFFIX ? -1 : (int)(k & 7u); }

/* One run of characters. */
static void phrase(const lexicon *x, const uint32_t *s, const uint32_t *at, size_t n, cmn_list *out)
{
    word *w = (word *)malloc(n * sizeof *w);
    uint16_t *k = (uint16_t *)malloc(n * sizeof *k);        /* a syllable for each character */
    uint32_t *c = (uint32_t *)malloc(n * 2 * sizeof *c);    /* the ones of words that are alive */
    uint32_t *of = c != NULL ? c + n : NULL;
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

    /* A character alone that is read by what is beside it. */
    for (i = 0; i < nw; i++) {
        uint32_t t = s[w[i].from];
        const uint32_t *nx = i + 1 < nw ? s + w[i + 1].from : NULL;
        uint32_t nl = i + 1 < nw ? w[i + 1].len : 0;
        const uint32_t *pv = i > 0 ? s + w[i - 1].from : NULL;
        uint32_t pl = i > 0 ? w[i - 1].len : 0;

        if (w[i].len != 1)
            continue;
        if (t == C_CHANG && nl >= 1 && nx[0] == C_DE)
            k[w[i].from] = CMN_S_ZHANG3;
        else if (t == C_DE && pl == 1 && in(pv[0], BEFORE_DEI) && nl >= 1)
            k[w[i].from] = CMN_S_DEI3;
        else if (t == C_ONLY && pl >= 1 && in(pv[pl - 1], BEFORE_ONE))
            k[w[i].from] = CMN_S_ZHI1;
        else if (t == C_WEI && ((nl == 2 && nx[0] == C_SHEN && nx[1] == C_ME) ||
                                (nl == 1 && (nx[0] == C_LE || nx[0] == C_HE))))
            k[w[i].from] = CMN_S_WEI4;
    }

    /* The tones that change: over the characters of the words that are said. */
    for (i = 0, m = 0; i < nw; i++)
        for (j = 0; j < w[i].len; j++, m++) {
            c[m] = w[i].from + (uint32_t)j;
            of[m] = (uint32_t)i;
        }
    for (i = 0; i < m; i++) {
        uint32_t ch = s[c[i]], nc = i + 1 < m ? s[c[i + 1]] : 0;
        int nt = i + 1 < m ? tone(k[c[i + 1]]) : -1;

        if (ch == C_BU && k[c[i]] == CMN_S_BU4 && nt == 4) {
            k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 2u);
        } else if (ch == C_YI && k[c[i]] == CMN_S_YI1 && i + 1 < m) {
            const word *o = &w[of[i]];
            int num = (i > 0 && in(s[c[i - 1]], AFTER_ORD)) || in(nc, BEFORE_NUM) ||
                      (o->len > 1 && c[i] == o->from + o->len - 1);

            if (!num) {
                if (nt == 4 || nc == C_GE)
                    k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 2u);
                else if (nt >= 1 && nt <= 3)
                    k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 4u);
            }
        }
    }
    for (i = 0; i + 1 < m; i++)
        if (of[i] != of[i + 1] && tone(k[c[i]]) == 3 && tone(k[c[i + 1]]) == 3 &&
            (w[of[i]].len == 1 || w[of[i + 1]].len == 1))
            k[c[i]] = (uint16_t)((k[c[i]] & ~7u) | 2u);

    for (i = 0; i < nw; i++) {
        for (j = 0; j < w[i].len; j++)
            put(out, k[w[i].from + j], at[w[i].from + j]);
        put(out, CMN_WORD, at[w[i].from + w[i].len - 1]);
    }
done:
    free(w);
    free(k);
    free(c);
}

static uint32_t punct(uint32_t c)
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

void cmn_analyse(const uint32_t *text, const uint32_t *at, size_t n, cmn_list *out)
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
        } else {
            size_t k;

            for (k = i; k < j; k++) {
                uint32_t p = punct(r.c[k]);

                if (p)
                    put(out, CMN_PUNCT | p, r.at[k]);
            }
        }
    }
    cmn_run_free(&r);
}
