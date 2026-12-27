/*
 * What the French engine cannot read, written out before it sees the text
 * (OpenTV, TVTTS_EXT_WORDS).
 *
 * The engine is of 1995 and has no euro sign: it left it out, so "25 €" was "vingt-cinq".
 * "n° 5" was "enne o cinq", and "M. Dupont" was "emme Dupont".  It passed over the oe
 * ligature as well, so that "cœur" was "cur".  It says the words for all of them, so they
 * are given to it as words.
 *
 * French is typed with a space that does not break before a ? and inside 12 500.  The engine
 * does not take that one for a space: "12 500" was twelve and five hundred, and the S of
 * "vous venez" was said.  It gets a plain one.
 *
 * Everything here is in cp1252, where the euro sign is 0x80, the degree sign 0xb0 and a
 * space that does not break 0xa0.
 */
#include <string.h>


#include "symbols_fr.h"

#define EURO 0x80

typedef struct Text {
    const uint8_t *in;
    uint32_t len;
    char *out;                          /* or NULL, to count only */
    uint32_t n;
} Text;

static uint8_t at(const Text *t, uint32_t i)
{
    return i < t->len ? t->in[i] : 0;
}

static int is_digit(uint8_t c)
{
    return c >= '0' && c <= '9';
}

static int is_upper(uint8_t c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7) || c == 0x8c;
}

static int is_letter(uint8_t c)
{
    return is_upper(c) || (c >= 'a' && c <= 'z') || (c >= 0xdf && c != 0xf7) || c == 0x9c;
}

static int is_space(uint8_t c)
{
    return c == ' ' || c == 0xa0 || c == '\t' || c == '\r' || c == '\n';
}

static int is_quote(uint8_t c)
{
    return c == '\'' || c == 0x92;
}

static void put(Text *t, const char *s, uint32_t n)
{
    if (t->out != NULL)
        memcpy(t->out + t->n, s, n);
    t->n += n;
}

static void say(Text *t, const char *s)
{
    put(t, s, (uint32_t)strlen(s));
}

/* A part of a number, which may have thousands kept together by spaces that do not break. */
static void put_number(Text *t, uint32_t from, uint32_t to)
{
    for (; from < to; from++)
        put(t, t->in[from] == 0xa0 ? " " : (const char *)t->in + from, 1);
}

static uint32_t digits(const Text *t, uint32_t i)
{
    while (is_digit(at(t, i)))
        i++;
    return i;
}

/* One space or none, which is all that goes between a number and its sign. */
static uint32_t gap(const Text *t, uint32_t i)
{
    return at(t, i) == ' ' || at(t, i) == 0xa0 ? i + 1 : i;
}

/* ---- the euro ------------------------------------------------------------ */

typedef struct Sum {
    uint32_t from, whole, end;          /* 1 234,56: up to the comma, and up to its end */
    char unit;                          /* k, M or G (Md), or 0 */
} Sum;

/* A number, with its thousands apart or not.  Returns 0 if there is none here, or if it is
 * something with more points in it, such as a date. */
static int number(const Text *t, uint32_t i, Sum *s)
{
    uint32_t j = digits(t, i);

    if (j == i)
        return 0;
    s->from = i;
    if (j - i <= 3)
        while ((at(t, j) == ' ' || at(t, j) == 0xa0 || at(t, j) == '.') &&
               digits(t, j + 1) == j + 4)
            j += 4;
    s->whole = s->end = j;
    if ((at(t, j) == ',' || at(t, j) == '.') && is_digit(at(t, j + 1)))
        s->end = digits(t, j + 1);
    s->unit = 0;
    return !((at(t, s->end) == ',' || at(t, s->end) == '.') && is_digit(at(t, s->end + 1)));
}

/* "k", "M", "Md", "Mds" or "Mrd" before the sign. */
static uint32_t unit(const Text *t, uint32_t i, Sum *s)
{
    if (at(t, i) == 'k' || at(t, i) == 'K') {
        s->unit = 'k';
        return i + 1;
    }
    if (at(t, i) != 'M')
        return i;
    s->unit = 'M';
    i++;
    if (at(t, i) == 'r' && at(t, i + 1) == 'd')
        i++;
    if (at(t, i) == 'd') {
        s->unit = 'G';
        i++;
        if (at(t, i) == 's')
            i++;
    }
    return i;
}

/* Whether it is less than two, which is singular in French: 1,50 euro. */
static int is_single(const Text *t, const Sum *s)
{
    uint32_t i = s->from;

    while (i + 1 < s->whole && t->in[i] == '0')
        i++;
    return i + 1 == s->whole && t->in[i] <= '1';
}

/* The sum as it is said: "12 euros 50", "50 centimes", "5 millions d'euros". */
static void say_sum(Text *t, const Sum *s)
{
    const char *in = (const char *)t->in;
    uint32_t cents = s->end > s->whole ? s->end - s->whole - 1 : 0, i;
    int one = is_single(t, s);

    if (s->unit == 'k' && cents <= 3) {         /* 2,5 k is 2500 */
        int begun = 0;

        for (i = s->from; i < s->end; i++)
            if (is_digit(t->in[i]) && (begun || t->in[i] != '0')) {
                put(t, in + i, 1);
                begun = 1;
            }
        if (begun)
            put(t, "000", 3 - cents);
        else
            say(t, "0");
        say(t, begun ? " euros" : " euro");
        return;
    }
    if (s->unit != 0) {
        put_number(t, s->from, s->end);
        say(t, s->unit == 'k' ? " mille" : s->unit == 'M' ? " million" : " milliard");
        say(t, s->unit == 'k' ? " euros" : one ? " d'euros" : "s d'euros");
        return;
    }
    if (cents != 2) {
        put_number(t, s->from, s->end);
        say(t, one ? " euro" : " euros");
        return;
    }
    i = s->whole + 1;                           /* the two digits, without a nought before */
    if (t->in[i] == '0')
        i++;
    if (t->in[i] == '0') {
        put_number(t, s->from, s->whole);
        say(t, one ? " euro" : " euros");
    } else if (s->whole == s->from + 1 && t->in[s->from] == '0') {
        put(t, in + i, s->end - i);
        say(t, s->end - i == 1 && t->in[i] == '1' ? " centime" : " centimes");
    } else {
        put_number(t, s->from, s->whole);
        say(t, one ? " euro " : " euros ");
        put(t, in + i, s->end - i);
    }
}

/* What comes after a sum.  "25 €/mois" is by the month, and a number that comes next must
 * not run into the centimes.  Returns where to go on from. */
static uint32_t after_sum(Text *t, uint32_t i, int has_cents)
{
    uint32_t j = gap(t, i);

    if (at(t, j) == '/' && is_letter(at(t, gap(t, j + 1)))) {
        j = gap(t, j + 1);
        say(t, " par ");
        if (is_letter(at(t, j + 1)))
            return j;
        if (at(t, j) == 'h' || at(t, j) == 'j') {
            say(t, at(t, j) == 'h' ? "heure" : "jour");
            j++;
        } else if (at(t, j) == 'm' && (at(t, j + 1) == 0xb2 || at(t, j + 1) == 0xb3)) {
            say(t, at(t, j + 1) == 0xb2 ? "m\xe8tre carr\xe9" : "m\xe8tre cube");
            j += 2;
        }
        return j;
    }
    if (has_cents && is_digit(at(t, j)))
        say(t, ",");
    if (is_letter(at(t, i)) || is_digit(at(t, i)))
        say(t, " ");
    return i;
}

/* A sum in euros that begins here, with the sign on either side.  Returns its end, or 0. */
static uint32_t euros(Text *t, uint32_t i)
{
    Sum s, next;
    uint32_t j, k;

    if (at(t, i) == EURO) {
        if (!number(t, gap(t, i + 1), &s))
            return 0;
        j = unit(t, s.end, &s);
        if (is_letter(at(t, j))) {              /* the M of another word */
            s.unit = 0;
            j = s.end;
        }
        k = gap(t, j);                          /* or its own sign comes after it */
        if (at(t, k) == EURO && !number(t, gap(t, k + 1), &next))
            return 0;
    } else {
        if (!number(t, i, &s))
            return 0;
        j = unit(t, gap(t, s.end), &s);
        if (at(t, j) != EURO)
            return 0;
        j++;
    }
    say_sum(t, &s);
    return after_sum(t, j, s.end == s.whole + 3 && s.unit == 0);
}

/* The sign with no number that could be read. */
static uint32_t lone_euro(Text *t, uint32_t i)
{
    uint32_t j = i;

    while (j > 0 && is_space(t->in[j - 1]))
        j--;
    if (j == i && i > 0 && (is_letter(t->in[i - 1]) || is_digit(t->in[i - 1])))
        say(t, " ");
    if (j > 0 && t->in[j - 1] == 's')
        j--;
    if ((j >= 7 && memcmp(t->in + j - 7, "million", 7) == 0) ||
        (j >= 8 && memcmp(t->in + j - 8, "milliard", 8) == 0))
        say(t, "d'euros");
    else
        say(t, j > 0 && is_digit(t->in[j - 1]) ? "euros" : "euro");
    return after_sum(t, i + 1, 0);
}

/* ---- "M." ---------------------------------------------------------------- */

/* What a sentence begins with after one that ended in the letter M. */
static const char *const BEGINS[] = {
    "a", "alors", "apr\xe8s", "au", "aux", "avant", "avec", "car", "ce", "cela", "ces", "cet",
    "cette", "comme", "dans", "de", "des", "donc", "du", "elle", "elles", "en", "enfin",
    "ensuite", "et", "il", "ils", "je", "la", "le", "les", "leur", "leurs", "ma", "mais",
    "mes", "mon", "ne", "non", "notre", "nous", "on", "or", "o\xf9", "ou", "oui", "par",
    "pas", "pour", "puis", "quand", "que", "quel", "quelle", "qui", "sa", "sans", "ses", "si",
    "son", "sous", "sur", "tous", "tout", "tu", "un", "une", "voici", "voil\xe0", "votre",
    "vous", "y", "\xe0", "\xe7" "a",
};

static uint32_t spaces(const Text *t, uint32_t i)
{
    uint32_t j = i;

    while (j < i + 3 && is_space(at(t, j)))
        j++;
    return j;
}

static int is_word(const Text *t, uint32_t i, uint32_t n, const char *w)
{
    uint32_t k;

    if (strlen(w) != n)
        return 0;
    for (k = 0; k < n; k++) {
        uint8_t c = t->in[i + k];

        if ((is_upper(c) ? c + 0x20 : c) != (uint8_t)w[k])
            return 0;
    }
    return 1;
}

/* Whether what is here can follow "M." for monsieur: a name, "le" or "et Mme". */
static int is_name(const Text *t, uint32_t i, int dot)
{
    uint32_t j = i, n, next;
    size_t k;

    while (is_letter(at(t, j)))
        j++;
    n = j - i;
    next = spaces(t, j);
    if (n == 0)
        return 0;
    if (is_word(t, i, n, "et") && !is_upper(at(t, i)))
        return next > j && at(t, next) == 'M' &&
               (at(t, next + 1) == 'm' || at(t, next + 1) == 'l');
    if (!dot)
        return 0;
    if (is_quote(at(t, j)) && n == 1)           /* d'Artagnan, L'Hôte, l'abbé */
        return at(t, i) == 'l' || is_upper(at(t, j + 1));
    if (!is_upper(at(t, i))) {
        if (next == j)
            return 0;
        if (is_word(t, i, n, "le"))
            return 1;
        return (is_word(t, i, n, "de") || is_word(t, i, n, "du") || is_word(t, i, n, "des")) &&
               is_upper(at(t, next));
    }
    if (n == 1 && at(t, j) == '.')              /* another of the name's */
        return 1;
    for (k = 0; k < sizeof BEGINS / sizeof BEGINS[0]; k++)
        if (is_word(t, i, n, BEGINS[k]))
            return next > j && is_upper(at(t, next));   /* Le Pen */
    return 1;
}

/* "M." or "Mr" for monsieur.  Returns where the name is, or 0. */
static uint32_t monsieur(Text *t, uint32_t i)
{
    uint32_t j = i + 1, k = i, name;
    int dot = 0, mr = 0;

    if (at(t, j) == 'r') {
        mr = 1;
        j++;
    }
    if (is_letter(at(t, j)) || is_digit(at(t, j)))
        return 0;
    if (at(t, j) == '.') {
        dot = 1;
        j++;
    }
    name = spaces(t, j);
    if (mr) {
        if (dot && !(name > j && is_letter(at(t, name))))
            j--;                                /* the point ends the sentence */
        say(t, "Monsieur");
        return j;
    }
    /* an initial before it makes this one as well: S. M. Dupont */
    while (k > 0 && is_space(t->in[k - 1]))
        k--;
    if (k >= 2 && t->in[k - 1] == '.' && is_upper(t->in[k - 2]) &&
        (k == 2 || !is_letter(t->in[k - 3])))
        return 0;
    if (name == j || !is_name(t, name, dot))
        return 0;
    say(t, "Monsieur");
    return j;
}

/* ---- the text ------------------------------------------------------------ */

/* The text with all of it written out, and how long it is; `out` may be NULL. */
uint32_t tv_fr_symbols(const char *in, uint32_t len, char *out)
{
    Text t;
    uint32_t i = 0, j;
    uint8_t before = 0;                 /* what the text had last, or 0 at an escape */
    int phone = 0;

    t.in = (const uint8_t *)in;
    t.len = len;
    t.out = out;
    t.n = 0;
    while (i < len) {
        uint8_t c = t.in[i];
        int begins = !is_letter(before) && !is_digit(before);

        if (c == 0x1b) {
            /* an escape, whole; between ESC[1I and ESC[0I are phonemes */
            int val = 0;

            for (j = i; j < len; j++) {
                c = t.in[j];
                if (is_digit(c))
                    val = (val * 10 + (c - '0')) & 0xffff;
                else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))
                    break;
            }
            if (j < len) {
                j++;
                if (c == 'I')
                    phone = val != 0;
            }
            put(&t, in + i, j - i);
            i = j;
            before = 0;
            continue;
        }
        j = 0;
        if (phone)
            ;
        else if (is_digit(c)) {
            if (begins && before != '.' && before != ',')
                j = euros(&t, i);
            if (j == 0) {                       /* the whole of a number that is not one */
                j = digits(&t, i);
                put(&t, in + i, j - i);
            }
        } else if (c == EURO) {
            if (!is_digit(before))
                j = euros(&t, i);
            if (j == 0)
                j = lone_euro(&t, i);
        } else if ((c == 'n' || c == 'N') && begins &&
                   (at(&t, i + 1) == 0xb0 || at(&t, i + 1) == 0xba)) {
            j = i + 2;
            say(&t, "num\xe9ro");
            if (at(&t, j) == 's' && !is_letter(at(&t, j + 1))) {
                say(&t, "s");
                j++;
            }
            if (is_letter(at(&t, j)) || is_digit(at(&t, j)))
                say(&t, " ");
        } else if (c == 'M' && begins && before != '.' && before != '-' && before != '&' &&
                   before != '_' && before != '@' && before != '/' && !is_quote(before)) {
            j = monsieur(&t, i);
        } else if (c == 0xa0) {
            say(&t, " ");
            j = i + 1;
        } else if (c == 0x9c) {
            say(&t, "oe");
            j = i + 1;
        } else if (c == 0x8c) {
            say(&t, at(&t, i + 1) >= 'A' && at(&t, i + 1) <= 'Z' ? "OE" : "Oe");
            j = i + 1;
        }
        if (j == 0) {
            put(&t, in + i, 1);
            j = i + 1;
        }
        i = j;
        before = t.in[i - 1];
    }
    return t.n;
}
