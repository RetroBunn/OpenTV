/*
 * Mandarin: words in Latin letters, in its own sounds.
 *
 * They are not left to the English engine, which has the same speakers: a voice would be
 * another language's as soon as there was a word of English, and Wei could not be told from
 * Peter.  A word is a word like any other here.  Its sounds are asked of the English engine,
 * as phonemes and not as audio, and each is Mandarin's nearest, with the tones that stress
 * has in words that Mandarin has borrowed.  Letters have the names that Mandarin gives them.
 *
 * The tables are lang/cmn/data/latin.txt, and tools/cmn_ref.py is the same in Python.
 */
#include <string.h>

#include "cmn.h"

#define MOST 1024               /* phonemes of a word, and syllables */

static int full(uint32_t k)
{
    return k < CMN_SUFFIX && (k >> 3 & 63u) != CMN_BARE;
}

typedef struct {
    uint16_t k[MOST];
    size_t   n;
} word;

static void add(word *w, uint32_t k)
{
    if (w->n < MOST)
        w->k[w->n++] = (uint16_t)k;
}

static const cmn_vowel *vowel_of(int c)
{
    const cmn_vowel *v;

    for (v = cmn_vowels; v->ph != 0; v++)
        if (v->ph == c)
            return v;
    return NULL;
}

static const cmn_consonant *consonant_of(int c)
{
    const cmn_consonant *q;

    for (q = cmn_consonants; q->ph != 0; q++)
        if (q->ph == c)
            return q;
    return NULL;
}

/* A stretch of phonemes in syllables.  Of the consonants before a vowel the last is its
 * initial, and the others are said alone. */
static void sounds(const char *ph, size_t len, word *w)
{
    char q[MOST];
    size_t n = 0, i = 0, k;
    int held = 0;

    for (k = 0; k < len && n + 2 < sizeof q; k++) {
        int c = ph[k], next = k + 1 < len ? ph[k + 1] : 0;

        if ((c == 'C' && next == 's') || (c == 'J' && next == 'z')) {
            k++;
            next = k + 1 < len ? ph[k + 1] : 0;
        } else if (c == 'Y' && next == 'b') {
            k++;
            c = 'U';
        }
        if (next == 'R' && (c == 'C' || c == 'J'))
            c = c == 'C' ? 'T' : 'D';
        if (c == 'l' || c == 'n' || c == 'm') {
            q[n++] = '@';
            c = c == 'l' ? 'j' : c == 'n' ? 'N' : 'M';
        }
        if (c == '1' || c == '2' || vowel_of(c) != NULL || consonant_of(c) != NULL)
            q[n++] = (char)c;
    }
    while (i < n) {
        int c = q[i++], t = 0, nx, then, ng, col, after;
        const cmn_vowel *v = vowel_of(c);
        const cmn_nasal *a;

        if (c == '1' || c == '2')
            continue;
        if (v == NULL) {
            if (held)
                add(w, consonant_of(held)->alone);
            held = c;
            continue;
        }
        if (i < n && (q[i] == '1' || q[i] == '2')) {
            t = 1;
            i++;
        }
        col = v->col;
        after = v->after;
        /* The vowel's n or ng, unless it is the next one's.  An m before b or p is an n. */
        nx = i < n ? q[i] : 0;
        then = i + 1 < n ? q[i + 1] : 0;
        ng = nx == '~' ? '~' : (nx == 'N' && vowel_of(then) == NULL) || (nx == 'M' && (then == 'B' || then == 'P')) ? 'N' : 0;
        for (a = cmn_nasals; ng != 0 && a->ph != 0; a++)
            if (a->ph == c && a->n == ng) {
                col = a->col;
                after = 0;
                i++;
                break;
            }
        if (held == 'V' && c == 'U') {      /* there is no initial for it before that */
            add(w, CMN_S_WEI0);
            held = 0;
        }
        add(w, cmn_cells[held ? consonant_of(held)->row : 0][col] + (uint32_t)t);
        held = 0;
        if (after != 0)
            add(w, (uint32_t)after);
    }
    if (held)
        add(w, consonant_of(held)->alone);
}

static int capital_or_letter(uint32_t c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

/* A word as the English engine has it, `&` or `%` before each part, in syllables. */
static void one(const uint32_t *c, size_t n, cmn_say say, void *ctx, word *w)
{
    char ph[MOST];
    size_t i, k, parts = 0, last = MOST;
    int spelled;

    w->n = 0;
    if (say(ctx, c, n, ph, sizeof ph) != 0)
        return;
    for (i = k = 0; ph[i] != 0; i++)        /* the marks between parts are all & */
        if (ph[i] != '.')
            ph[k++] = ph[i] == '%' ? '&' : ph[i];
    ph[k] = 0;
    for (i = 0; ph[i] != 0; i++)
        parts += ph[i] != '&' && (i == 0 || ph[i - 1] == '&');
    spelled = parts == n;
    for (i = 0; ph[i] != 0; i += k) {
        const cmn_letter *l;
        size_t was = w->n;

        k = strcspn(ph + i, "&");
        if (k == 0) {
            k = 1;
            continue;
        }
        /* A letter's name, if the word is one letter, or letters and no more, or has it as a
         * capital. */
        for (l = cmn_letters; l->ch != 0; l++) {
            int is_i = k == 1 && ph[i] == 'I', has = spelled || is_i;
            size_t m;

            if (!(strlen(l->ph) == k && memcmp(l->ph, ph + i, k) == 0) && !(is_i && l->ch == 'I'))
                continue;
            for (m = 0; m < n && !has; m++)
                has = capital_or_letter(c[m]) && c[m] == (uint32_t)l->ch;
            if (has)
                break;
        }
        if (l->ch != 0) {
            for (last = 0; l->says[last] != 0xffffu; last++)
                add(w, l->says[last]);
            continue;
        }
        sounds(ph + i, k, w);
        for (last = was; last < w->n && !full(w->k[last]); last++)
            ;
        if (last == w->n)                   /* nothing but consonants */
            for (last = was; last < w->n; last++)
                w->k[last] = (uint16_t)((w->k[last] & ~511u) | CMN_F_E * 8u);
    }
    for (last = w->n; last > 0 && !full(w->k[last - 1]); last--)
        ;
    if (last > 0 && (w->k[last - 1] & 7u) == 1 && !spelled && parts == 1)
        w->k[last - 1] += 3;                /* the fourth tone for a stress at the end */
}

/* A word's syllables into the list, spread over where it was. */
static void give(const word *w, uint32_t from, uint32_t to, cmn_list *out)
{
    size_t i;

    for (i = 0; i < w->n; i++)
        cmn_put(out, w->k[i], from + (uint32_t)((to - from) * i / w->n));
    if (w->n > 0)
        cmn_put(out, CMN_WORD, w->n > 1 && to > from ? to - 1 : from);
}

static void say_word(const char *t, uint32_t at, cmn_say say, void *ctx, cmn_list *out)
{
    uint32_t c[8];
    size_t n = 0;
    word w;

    for (; t[n] != 0; n++)
        c[n] = (uint32_t)t[n];
    one(c, n, say, ctx, &w);
    give(&w, at, at + 1, out);
}

void cmn_latin(const uint32_t *s, const uint32_t *at, size_t n, cmn_say say, void *ctx, cmn_list *out)
{
    size_t k = 0;

#define LETTER(m) ((m) < n && cmn_is_letter(s[m]))
    while (k < n) {
        uint32_t c = s[k], p;

        if (LETTER(k)) {
            const cmn_name *q;
            size_t e = k + 1, m = 0;
            word w;

            for (q = cmn_names; q->name[0] != 0; q++) {
                for (m = 0; q->name[m] != 0 && k + m < n && s[k + m] == (uint32_t)q->name[m]; m++)
                    ;
                if (q->name[m] == 0 && !LETTER(k + m))
                    break;
            }
            if (q->name[0] != 0) {
                e = k + m;
                for (w.n = 0; q->says[w.n] != 0xffffu; w.n++)
                    w.k[w.n] = q->says[w.n];
            } else {
                while (LETTER(e) || (e < n && (s[e] == '\'' || s[e] == 0x2019u) && LETTER(e + 1)))
                    e++;
                one(s + k, e - k, say, ctx, &w);
            }
            give(&w, at[k], e < n ? at[e] : at[e - 1] + 1, out);
            k = e;
            continue;
        }
        p = cmn_punct(c);
        if (k > 0 && (c == '&' || c == '@' || c == '#')) {
            /* What English has a word for, beside a word. */
            size_t near = k - 1;

            while (c != '#' && near > 0 && s[near] == ' ')
                near--;
            if (LETTER(near))
                say_word(c == '&' ? "and" : c == '@' ? "at" : "sharp", at[k], say, ctx, out);
        } else if (c == '+' && ((k > 0 && LETTER(k - 1)) || (k > 1 && s[k - 1] == c && LETTER(k - 2)))) {
            cmn_put(out, CMN_S_JIA1, at[k]);
            cmn_put(out, CMN_WORD, at[k]);
        } else if (c == '.' && k > 0 && LETTER(k - 1) && LETTER(k + 1)) {
            /* A point inside a name, and none between the letters of an abbreviation. */
            if (k > 1 && LETTER(k - 2) && LETTER(k + 2)) {
                cmn_put(out, CMN_S_DIAN3, at[k]);
                cmn_put(out, CMN_WORD, at[k]);
            }
        } else if ((c == ':' || c == '?' || c == '!' || c == ',') && k > 0 && LETTER(k - 1) &&
                   (LETTER(k + 1) || (k + 1 < n && s[k + 1] == '/'))) {
            ;                               /* in an address, and no pause */
        } else if (p != 0) {
            cmn_put(out, CMN_PUNCT | p, at[k]);
        }
        k++;
    }
#undef LETTER
}
