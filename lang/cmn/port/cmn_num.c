/*
 * Mandarin: numbers, in characters, as they are said.
 *
 * A number is Chinese whatever it stands beside, so this comes before anything else looks
 * at the text, and after it there are no digits.  Dates, times, money, percentages,
 * fractions, ranges, scores, telephones, units, sums.  And Pinyin with its tones over it,
 * which is Chinese in Latin letters: each syllable becomes one character of a private
 * plane, which says what it is.
 *
 * tools/cmn_ref.py is the same thing, and the words are its, in cmn_tab.c.
 */
#include <stdlib.h>
#include <string.h>

#include "cmn.h"

void cmn_run_add(cmn_run *r, uint32_t c, uint32_t at)
{
    if (r->n == r->cap) {
        size_t cap = r->cap ? r->cap * 2 : 128;
        uint32_t *a = (uint32_t *)realloc(r->c, cap * sizeof *a);
        uint32_t *b;

        if (a == NULL) {
            r->oom = 1;
            return;
        }
        r->c = a;
        b = (uint32_t *)realloc(r->at, cap * sizeof *b);
        if (b == NULL) {
            r->oom = 1;
            return;
        }
        r->at = b;
        r->cap = cap;
    }
    r->c[r->n] = c;
    r->at[r->n++] = at;
}

void cmn_run_free(cmn_run *r)
{
    free(r->c);
    free(r->at);
    memset(r, 0, sizeof *r);
}

/* ---- saying ------------------------------------------------------------------ */

/* Where it is written to, and where in the text it is from. */
typedef struct {
    cmn_run *r;
    uint32_t at;
} pen;

static void put(const pen *p, uint32_t c)
{
    cmn_run_add(p->r, c, p->at);
}

static void say(const pen *p, const uint16_t *w)
{
    for (; *w; w++)
        put(p, *w);
}

/* A number's digits: up to the most there is room for, which is more than is said as one. */
#define MAXD 64

typedef struct {
    int d[MAXD];
    int n;
} num;

static int is_digit(uint32_t c) { return c >= '0' && c <= '9'; }

int cmn_is_letter(uint32_t c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xc0u && c <= 0x24fu);
}

static void digits(const pen *p, const int *d, int n, int yao)
{
    int i;

    for (i = 0; i < n; i++)
        put(p, yao && d[i] == 1 ? cmn_w_yao[0] : cmn_w_dig[d[i]]);
}

static int any(const int *d, int n)
{
    while (n-- > 0)
        if (d[n] != 0)
            return 1;
    return 0;
}

static void number(const pen *p, const int *d, int n, int lead)
{
    size_t was;
    int i, zero = 0;

    while (n > 1 && d[0] == 0) {
        d++;
        n--;
    }
    if (n > 12) {
        digits(p, d, n, 0);
        return;
    }
    if (n > 4) {
        int cut = n > 8 ? 8 : 4, top = n - cut;

        if (top == 1 && d[0] == 2 && lead)
            say(p, cmn_w_liang);
        else
            number(p, d, top, lead);
        put(p, cut == 8 ? cmn_w_unit[4] : cmn_w_unit[3]);
        if (any(d + top, cut)) {
            if (d[top] == 0)
                put(p, cmn_w_dig[0]);
            number(p, d + top, cut, 0);
        }
        return;
    }
    was = p->r->n;
    for (i = 0; i < n; i++) {
        int k = n - 1 - i;

        if (d[i] == 0) {
            zero = 1;
            continue;
        }
        if (zero && p->r->n > was)
            put(p, cmn_w_dig[0]);
        zero = 0;
        if (d[i] == 2 && k >= 2 && p->r->n == was && lead)
            say(p, cmn_w_liang);
        else if (!(d[i] == 1 && k == 1 && n == 2))
            put(p, cmn_w_dig[d[i]]);
        if (k > 0)
            put(p, cmn_w_unit[k - 1]);
    }
    if (p->r->n == was)
        put(p, cmn_w_dig[0]);
}

static void number_of(const pen *p, const num *a) { number(p, a->d, a->n, 1); }

/* ---- reading ----------------------------------------------------------------- */

typedef struct {
    const uint32_t *c;
    long            n;
} src;

static uint32_t get(const src *s, long i) { return i >= 0 && i < s->n ? s->c[i] : 0; }

static long span(const src *s, long i)
{
    while (is_digit(get(s, i)))
        i++;
    return i;
}

static long letters(const src *s, long i)
{
    while (cmn_is_letter(get(s, i)))
        i++;
    return i;
}

/* The digits between, without what is not one; false if there are too many to hold. */
static int take(const src *s, long i, long j, num *a)
{
    a->n = 0;
    for (; i < j; i++)
        if (is_digit(get(s, i))) {
            if (a->n == MAXD)
                return 0;
            a->d[a->n++] = (int)(get(s, i) - '0');
        }
    return 1;
}

static long val(const num *a)
{
    long v = 0;
    int i;

    for (i = 0; i < a->n; i++) {
        v = v * 10 + a->d[i];
        if (v > 100000000L)
            v = 100000000L;
    }
    return v;
}

/* A whole number, with commas by the thousand. */
static long whole(const src *s, long i, int *commas)
{
    long j = span(s, i), k = j;

    *commas = 0;
    if (j - i >= 1 && j - i <= 3)
        while (get(s, k) == ',' && span(s, k + 1) == k + 4) {
            k += 4;
            *commas = 1;
        }
    return *commas ? k : j;
}

static int in(uint32_t c, const uint16_t *set)
{
    for (; *set; set++)
        if (*set == c)
            return 1;
    return 0;
}

static void plain_number(const pen *p, const src *s, long j, int commas, const num *a)
{
    /* One o'clock, and not a little: the one of cheques, which never changes its tone. */
    static const uint16_t one[] = { 0x58f9, 0 };
    const int *d = a->d;
    int n = a->n;

    if (commas)
        number_of(p, a);
    else if (n == 4 && get(s, j) == cmn_w_nian[0])
        digits(p, d, n, 0);
    else if (n > 1 && d[0] == 0)
        digits(p, d, n, n >= 3);
    else if ((n == 11 && d[0] == 1) || n > 12 || (n >= 7 && any(d + n - 3, 3)))
        digits(p, d, n, n <= 12);
    else if (n == 1 && d[0] == 2 && in(get(s, j), cmn_w_measure))
        say(p, cmn_w_liang);
    else if (n == 1 && d[0] == 1 && get(s, j) == cmn_w_dian[0])
        say(p, one);
    else
        number_of(p, a);
}

static const uint16_t *unit_of(const src *s, long i, long j)
{
    const cmn_unit *u;

    for (u = cmn_units; u->name[0]; u++) {
        long k;

        for (k = 0; i + k < j && u->name[k] && get(s, i + k) == (unsigned char)u->name[k]; k++)
            ;
        if (i + k == j && !u->name[k])
            return u->says;
    }
    return NULL;
}

static int ordinal(const src *s, long i, long j)
{
    uint32_t a = get(s, i) | 32, b = get(s, i + 1) | 32;

    return j - i == 2 && ((a == 's' && b == 't') || (a == 'n' && b == 'd') ||
                          (a == 'r' && b == 'd') || (a == 't' && b == 'h'));
}

/* Every digit from i, one by one: for what is longer than anything that is a number. */
static long run_on(const pen *p, const src *s, long i)
{
    for (; is_digit(get(s, i)); i++)
        put(p, cmn_w_dig[get(s, i) - '0']);
    return i;
}

static int date(const pen *p, const num *y, const num *mo, const num *d)
{
    if (val(mo) < 1 || val(mo) > 12 || val(d) < 1 || val(d) > 31)
        return 0;
    digits(p, y->d, y->n, 0);
    say(p, cmn_w_nian);
    number_of(p, mo);
    say(p, cmn_w_yue);
    number_of(p, d);
    say(p, cmn_w_ri);
    return 1;
}

static long at_number(const pen *p, const src *s, long i)
{
    long j = span(s, i), k, m, e;
    uint32_t c = get(s, j);
    num a, b, d;
    int commas, frac, n2, dummy;
    size_t was;

    if (!take(s, i, j, &a))
        return run_on(p, s, i);

    /* dates */
    if (a.n == 4 && (c == '-' || c == '/' || c == '.')) {
        k = span(s, j + 1);
        m = span(s, k + 1);
        if (k - j - 1 >= 1 && k - j - 1 <= 2 && get(s, k) == c && m - k - 1 >= 1 && m - k - 1 <= 2 &&
            get(s, m) != c) {
            take(s, j + 1, k, &b);
            take(s, k + 1, m, &d);
            if (date(p, &a, &b, &d))
                return m;
        }
    }
    if (a.n <= 2 && c == '/') {
        k = span(s, j + 1);
        m = span(s, k + 1);
        if (k - j - 1 >= 1 && k - j - 1 <= 2 && get(s, k) == '/' && m - k - 1 == 4) {
            num y;

            take(s, j + 1, k, &b);
            take(s, k + 1, m, &y);
            if (val(&a) > 12 ? date(p, &y, &b, &a) : date(p, &y, &a, &b))
                return m;
        }
    }
    /* times, and scores */
    if (c == ':' && is_digit(get(s, j + 1))) {
        k = span(s, j + 1);
        if (a.n <= 2 && val(&a) <= 24 && k - j - 1 == 2 && take(s, j + 1, k, &b) && val(&b) < 60) {
            int sec = 0;

            m = k;
            if (get(s, k) == ':' && span(s, k + 1) == k + 3 && take(s, k + 1, k + 3, &d) && val(&d) < 60) {
                sec = 1;
                m = k + 3;
            }
            if (get(s, m) != ':') {
                long q = m + (get(s, m) == ' ');
                uint32_t h = get(s, q) | 32;

                if (h == 'a' || h == 'p') {
                    int dot = get(s, q + 1) == '.';
                    long r = q + 1 + dot;

                    if ((get(s, r) | 32) == 'm' && !cmn_is_letter(get(s, r + 1))) {
                        say(p, h == 'p' ? cmn_w_pm : cmn_w_am);
                        m = r + 1 + (dot && get(s, r + 1) == '.');
                    }
                }
                if (val(&a) == 2)
                    say(p, cmn_w_liang);
                else
                    number_of(p, &a);
                say(p, cmn_w_dian);
                if (any(b.d, b.n) || sec) {
                    if (b.d[0] == 0 && any(b.d, b.n))
                        put(p, cmn_w_dig[0]);
                    number_of(p, &b);
                    say(p, cmn_w_fen);
                }
                if (sec) {
                    if (d.d[0] == 0 && any(d.d, d.n))
                        put(p, cmn_w_dig[0]);
                    number_of(p, &d);
                    say(p, cmn_w_miao);
                }
                return m;
            }
        }
        if (a.n <= 3 && k - j - 1 <= 3 && get(s, k) != ':') {
            take(s, j + 1, k, &b);
            number_of(p, &a);
            say(p, cmn_w_bi);
            number_of(p, &b);
            return k;
        }
    }
    /* telephones */
    if (c == '-' && is_digit(get(s, j + 1))) {
        int g = 1;
        long first2 = span(s, j + 1) - j - 1;

        k = j;
        while (get(s, k) == '-' && is_digit(get(s, k + 1))) {
            k = span(s, k + 1);
            g++;
        }
        if (g >= 3 || (a.n >= 3 && first2 >= 4 && (a.d[0] == 0 || a.n + first2 >= 7) &&
                       !(a.n == 4 && first2 == 4))) {
            for (m = i; m < k; m++)
                if (is_digit(get(s, m)))
                    put(p, get(s, m) == '1' ? cmn_w_yao[0] : cmn_w_dig[get(s, m) - '0']);
            return k;
        }
    }

    j = whole(s, i, &commas);
    if (!take(s, i, j, &a))
        return run_on(p, s, i);
    k = j;
    while (get(s, k) == '.' && is_digit(get(s, k + 1)))
        k = span(s, k + 1);
    frac = k > j;
    c = get(s, k);

    if (c == '%' || c == 0x2030u)
        say(p, c == '%' ? cmn_w_percent : cmn_w_permille);
    if (c == '/' && !frac && !commas && is_digit(get(s, k + 1))) {
        m = span(s, k + 1);
        if (get(s, m) != '/' && m - k - 1 <= 4 && a.n <= 4) {
            take(s, k + 1, m, &b);
            number_of(p, &b);
            say(p, cmn_w_of);
            number_of(p, &a);
            return m;
        }
    }
    e = 0;
    if ((c == '-' || c == '~') && is_digit(get(s, k + 1))) {
        e = whole(s, k + 1, &dummy);
        if (get(s, e) == '%')
            say(p, cmn_w_percent);
    }
    if (letters(s, k) > k && !frac && ordinal(s, k, letters(s, k)) && unit_of(s, k, letters(s, k)) == NULL) {
        say(p, cmn_w_di);
        number_of(p, &a);
        return letters(s, k);
    }

    was = p->r->n;
    (void)was;
    if (frac) {
        long q = j;

        number_of(p, &a);
        while (q < k) {
            m = span(s, q + 1);
            say(p, cmn_w_dian);
            for (q++; q < m; q++)
                put(p, cmn_w_dig[get(s, q) - '0']);
        }
    } else if (c == '%' || c == 0x2030u || (e > 0 && get(s, e) == '%')) {
        number_of(p, &a);
    } else if (e > 0 && a.n == 4 && e - k - 1 == 4 && get(s, e) == cmn_w_nian[0]) {
        digits(p, a.d, a.n, 0);
    } else {
        plain_number(p, s, j, commas, &a);
    }
    if (c == '%' || c == 0x2030u)
        return k + 1;
    if (e > 0) {
        if (take(s, k + 1, e, &b) && val(&a) <= val(&b)) {
            say(p, cmn_w_dao);
            return k + 1;
        }
        return k;
    }
    if (c == 0xb0u) {
        uint32_t q = get(s, k + 1);

        say(p, q == 'C' ? cmn_w_celsius : q == 'F' ? cmn_w_fahrenheit : cmn_w_degree);
        return k + (q == 'C' || q == 'F' ? 2 : 1);
    }
    m = letters(s, k);
    n2 = 1;
    if (m == k && c == ' ') {
        m = letters(s, k + 1);
        n2 = m - k - 1 >= 2 ? 2 : 0;
    }
    if (n2 > 0 && m > k) {
        const uint16_t *u = unit_of(s, n2 == 2 ? k + 1 : k, m);

        if (u != NULL && !is_digit(get(s, m))) {
            say(p, u);
            return m;
        }
    }
    return k;
}

/* ---- Pinyin ------------------------------------------------------------------ */

/* A letter without its tone, and the tone. */
static uint32_t bare(uint32_t c, int *tone)
{
    static const uint16_t M[6][9] = {
        { 'a', 0x101, 0xe1, 0x1ce, 0xe0, 0x100, 0xc1, 0x1cd, 0xc0 },
        { 'e', 0x113, 0xe9, 0x11b, 0xe8, 0x112, 0xc9, 0x11a, 0xc8 },
        { 'i', 0x12b, 0xed, 0x1d0, 0xec, 0x12a, 0xcd, 0x1cf, 0xcc },
        { 'o', 0x14d, 0xf3, 0x1d2, 0xf2, 0x14c, 0xd3, 0x1d1, 0xd2 },
        { 'u', 0x16b, 0xfa, 0x1d4, 0xf9, 0x16a, 0xda, 0x1d3, 0xd9 },
        { 'v', 0x1d6, 0x1d8, 0x1da, 0x1dc, 0x1d5, 0x1d7, 0x1d9, 0x1db },
    };
    int i, j;

    *tone = 0;
    if (c >= 'A' && c <= 'Z')
        return c | 32;
    if (c < 0x80)
        return c;
    if (c == 0xfcu || c == 0xdcu)
        return 'v';
    for (i = 0; i < 6; i++)
        for (j = 1; j < 9; j++)
            if (M[i][j] == c) {
                *tone = (j - 1) % 4 + 1;
                return M[i][0];
            }
    return c;
}

#define MAXW 48

typedef struct {
    char ch[MAXW + 1];
    int  tn[MAXW];
    int  n;
    uint16_t k[MAXW];
    char dead[MAXW + 1];
} pin;

static int pin_go(pin *w, int i, int nk)
{
    int m;

    if (i == w->n)
        return nk;
    if (w->dead[i])
        return -1;
    for (m = w->n - i < 6 ? w->n - i : 6; m > 0; m--) {
        int lo = 0, hi = CMN_NPIN, t = 0, marks = 0, j, r;
        const cmn_syllable *y = NULL;

        while (lo < hi && y == NULL) {
            int mid = (lo + hi) / 2, d = strncmp(cmn_pinyin[mid].name, w->ch + i, (size_t)m);

            if (d == 0 && cmn_pinyin[mid].name[m] != 0)
                d = 1;
            if (d == 0)
                y = &cmn_pinyin[mid];
            else if (d < 0)
                lo = mid + 1;
            else
                hi = mid;
        }
        for (j = i; j < i + m; j++)
            if (w->tn[j]) {
                t = marks ? t : w->tn[j];
                marks++;
            }
        if (y == NULL || marks > 1)
            continue;
        w->k[nk] = (uint16_t)(y->code + t);
        r = pin_go(w, i + m, nk + 1);
        if (r >= 0)
            return r;
    }
    w->dead[i] = 1;
    return -1;
}

static int pinyin(const src *s, long i, long j, pin *w)
{
    int marked = 0;

    memset(w, 0, sizeof *w);
    if (j - i > MAXW)
        return -1;
    for (; i < j; i++, w->n++) {
        uint32_t c = bare(get(s, i), &w->tn[w->n]);

        marked |= w->tn[w->n];
        if (c >= 0x80)
            return -1;
        w->ch[w->n] = (char)c;
    }
    return marked ? pin_go(w, 0, 0) : -1;
}

/* ---- all of it ---------------------------------------------------------------- */

static void subst(cmn_run *o, uint32_t c, uint32_t at)
{
    const char *t = NULL;
    char b[8];

    switch (c) {
    case 0x2212: case 0x2013: t = "-"; break;
    case 0x301c: case 0xff5e: t = "~"; break;
    case 0x3000: case 0xa0: case 0x2009: case 0x202f: t = " "; break;
    case 0x2103: cmn_run_add(o, 0xb0, at); cmn_run_add(o, 'C', at); return;
    case 0x2109: cmn_run_add(o, 0xb0, at); cmn_run_add(o, 'F', at); return;
    case 0xbd: t = "1/2"; break;
    case 0xbc: t = "1/4"; break;
    case 0xbe: t = "3/4"; break;
    case 0x2153: t = "1/3"; break;
    case 0x2154: t = "2/3"; break;
    case 0xffe5: cmn_run_add(o, 0xa5, at); return;
    case 0xffe1: cmn_run_add(o, 0xa3, at); return;
    default: break;
    }
    if (t == NULL) {
        int v = c >= 0x2460 && c < 0x2474 ? (int)(c - 0x2460) + 1
                : c >= 0x2160 && c < 0x216c ? (int)(c - 0x2160) + 1
                : c >= 0x2170 && c < 0x217c ? (int)(c - 0x2170) + 1 : 0;

        if (v > 0) {
            int n = 0;

            b[n++] = ' ';
            if (v >= 10)
                b[n++] = (char)('0' + v / 10);
            b[n++] = (char)('0' + v % 10);
            b[n++] = ' ';
            b[n] = 0;
            t = b;
        }
    }
    if (t != NULL) {
        for (; *t; t++)
            cmn_run_add(o, (unsigned char)*t, at);
        return;
    }
    if (c >= 0xff01u && c <= 0xff5du && c != 0xff0cu && c != 0xff0eu)
        c -= 0xfee0u;
    cmn_run_add(o, c, at);
}

void cmn_normalise(const uint32_t *text, const uint32_t *at, size_t n, cmn_run *out)
{
    cmn_run t;
    src s;
    long i = 0;
    size_t k;

    memset(&t, 0, sizeof t);
    for (k = 0; k < n; k++)
        subst(&t, text[k], at[k]);
    if (t.oom)
        out->oom = 1;
    s.c = t.c;
    s.n = (long)t.n;
    while (i < s.n && !out->oom) {
        uint32_t c = s.c[i];
        pen p;
        const uint16_t *w;
        long a, b;
        int before;

        p.r = out;
        p.at = t.at[i];
        if (is_digit(c)) {
            i = at_number(&p, &s, i);
            continue;
        }
        w = c == '$' ? cmn_w_dollar : c == 0xa5u ? cmn_w_yuan : c == 0x20acu ? cmn_w_euro
            : c == 0xa3u ? cmn_w_pound : NULL;
        b = i + 1 + (get(&s, i + 1) == ' ');
        if (w != NULL && is_digit(get(&s, b))) {
            i = at_number(&p, &s, b);
            while (get(&s, i) == cmn_w_unit[3] || get(&s, i) == cmn_w_unit[4])
                put(&p, s.c[i++]);
            say(&p, w);
            continue;
        }
        a = i - 1;
        b = i + 1;
        while (get(&s, a) == ' ')
            a--;
        while (get(&s, b) == ' ')
            b++;
        before = is_digit(get(&s, a)) || get(&s, a) == ')' || get(&s, a) == '%';
        w = c == '+' ? cmn_w_plus : c == '*' || c == 0xd7u ? cmn_w_times : c == 0xf7u ? cmn_w_over
            : c == '=' ? cmn_w_equals : c == '<' ? cmn_w_less : c == '>' ? cmn_w_more : NULL;
        if (w != NULL && is_digit(get(&s, b)) && (before || (c == '+' && b == i + 1))) {
            say(&p, w);
            i++;
            continue;
        }
        if (c == '-' && is_digit(get(&s, b))) {
            if (before && a < i - 1 && b > i + 1) {
                say(&p, cmn_w_minus);
                i++;
                continue;
            }
            if (b == i + 1 && !before && !cmn_is_letter(get(&s, i - 1)) && get(&s, i - 1) != '-') {
                say(&p, cmn_w_negative);
                i++;
                continue;
            }
        }
        if (cmn_is_letter(c)) {
            long j = letters(&s, i);
            pin y;
            int m = pinyin(&s, i, j, &y), q;

            if (m > 0)
                for (q = 0; q < m; q++)
                    cmn_run_add(out, CMN_PUA + y.k[q], t.at[i]);
            else
                for (; i < j; i++)
                    cmn_run_add(out, s.c[i], t.at[i]);
            i = j;
            continue;
        }
        put(&p, c);
        i++;
    }
    cmn_run_free(&t);
}
