/*
 * What the Italian engine reads wrong, written out before it sees the text
 * (OpenTV, TVTTS_EXT_WORDS).
 *
 * It reads numbers well where they stand alone, and its words are a matter for words.c.  What
 * goes wrong is around them:
 *
 *   - "1 mese" and "1 pagina" were "uno mese" and "uno pagina";
 *   - the euro sign was not said at all, and a pound was still a lira;
 *   - "28/12/2026" was a number and a fraction, "28-12-2026" a subtraction, and "3.14" and
 *     "2.5.1" lost their points;
 *   - "ore 9:30" was "ore le nove e trenta", and "30\260" a thirtieth;
 *   - "3 m", "200 g", "5 GB" and most units were spelled;
 *   - "a.C." was "a ci" at the end of a text, and "n. 5" "enne cinque";
 *   - an address that ends in ".it" ended in "italiano";
 *   - "XX secolo" was "venti secolo", and "Luigi XIV" "Luigi quattordici";
 *   - short words in capitals were spelled, "Il MIO file", or were the province they are the
 *     code of: "COME VA IL TRENO" was "come Varese il treno".
 *
 * Everything is in cp1252: 0x80 is the euro sign, 0xb0 a degree, 0xba and 0xaa the ordinals.
 */
#include <string.h>

#include "symbols_it.h"

#define EURO 0x80
#define COUNT(t) ((int)(sizeof (t) / sizeof (t)[0]))
#define WORD_ROOM 24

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
    return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7);
}

static int is_letter(uint8_t c)
{
    return is_upper(c) || (c >= 'a' && c <= 'z') || (c >= 0xdf && c != 0xf7);
}

static int is_space(uint8_t c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static uint8_t small(uint8_t c)
{
    return is_upper(c) ? (uint8_t)(c + 0x20) : c;
}

static void put(Text *t, const void *s, uint32_t n)
{
    if (t->out != NULL)
        memcpy(t->out + t->n, s, n);
    t->n += n;
}

static void say(Text *t, const char *s)
{
    put(t, s, (uint32_t)strlen(s));
}

static uint32_t digits(const Text *t, uint32_t i)
{
    while (is_digit(at(t, i)))
        i++;
    return i;
}

static uint32_t letters(const Text *t, uint32_t i)
{
    while (is_letter(at(t, i)))
        i++;
    return i;
}

/* One space or none, which is all that goes between a number and its sign. */
static uint32_t gap(const Text *t, uint32_t i)
{
    return at(t, i) == ' ' ? i + 1 : i;
}

/* The word at i in small letters, or as it is.  How long it is, or 0 if it is too long. */
static uint32_t word_at(const Text *t, uint32_t i, char *word, int as_is)
{
    uint32_t end = letters(t, i), k;

    if (end - i >= WORD_ROOM)
        return 0;
    for (k = i; k < end; k++)
        word[k - i] = (char)(as_is ? t->in[k] : small(t->in[k]));
    word[end - i] = '\0';
    return end - i;
}

static int among(const char *word, const char *const *list, int n)
{
    while (n-- > 0)
        if (strcmp(word, list[n]) == 0)
            return 1;
    return 0;
}

static int ends(const char *word, const char *with)
{
    size_t n = strlen(word), k = strlen(with);

    return n >= k && strcmp(word + n - k, with) == 0;
}

/* ---- a number in the text -------------------------------------------------- */

typedef struct Number {
    uint32_t end;                       /* past the last of it */
    uint32_t value;                     /* its whole part */
    int big;                            /* that does not fit, or begins with a nought */
    int groups;                         /* its thousands were kept apart */
    uint8_t point;                      /* '.' or ',' before a fraction, or 0 */
    uint32_t from, to;                  /* and the figures of the fraction */
} Number;

static void add_digits(Number *n, const Text *t, uint32_t i, uint32_t end)
{
    for (; i < end; i++) {
        if (n->value >= 400000000u)
            n->big = 1;
        else
            n->value = n->value * 10 + (uint32_t)(t->in[i] - '0');
    }
}

/*
 * The number at i.  Three figures after a comma are thousands when one to three come before,
 * and so they are after a point: "1,250.50" and "1.250,50" are the same sum.  "0,125" is not, and neither is "1,250", which is
 * a comma in Italian.
 */
static int number(const Text *t, uint32_t i, Number *n)
{
    uint32_t j = digits(t, i), k;
    uint8_t sep;

    memset(n, 0, sizeof *n);
    if (j == i)
        return 0;
    add_digits(n, t, i, j);
    sep = at(t, j);
    if (sep == ',' && !(digits(t, j + 1) == j + 4 && at(t, j + 4) == '.' && is_digit(at(t, j + 5))))
        sep = 0;
    if (j - i <= 3 && t->in[i] != '0' && (sep == ',' || sep == '.' || sep == ' '))
        while (at(t, j) == sep && digits(t, j + 1) == j + 4) {
            add_digits(n, t, j + 1, j + 4);
            n->groups++;
            j += 4;
        }
    if (j - i > 1 && t->in[i] == '0')
        n->big = 1;
    n->end = j;
    if ((at(t, j) == '.' || at(t, j) == ',') && is_digit(at(t, j + 1)) &&
        !(n->groups != 0 && at(t, j) == sep)) {
        k = digits(t, j + 1);
        n->point = t->in[j];
        n->from = j + 1;
        n->to = n->end = k;
    }
    return 1;
}

/* Does something go on after the number that makes it part of something else: a second
 * point, a time, a range or a telephone number? */
static int goes_on(const Text *t, const Number *n)
{
    uint8_t c = at(t, n->end);

    return (c == '.' || c == ',' || c == ':' || c == '-' || c == '/') &&
           is_digit(at(t, n->end + 1));
}

/* The whole part in figures, which the engine reads well, without what kept them apart. */
static void say_figures(Text *t, uint32_t v)
{
    char f[12];
    int n = 0;

    do {
        f[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v != 0);
    while (n > 0)
        put(t, f + --n, 1);
}

/* The figures after the point: a number up to three of them, and one by one past that. */
static void say_fraction(Text *t, const Number *n)
{
    uint32_t i = n->from;

    say(t, n->point == ',' ? " virgola" : " punto");
    while (i < n->to && t->in[i] == '0') {
        say(t, " zero");
        i++;
    }
    if (i == n->to)
        return;
    say(t, " ");
    if (n->to - i <= 3) {
        put(t, t->in + i, n->to - i);
        return;
    }
    for (; i < n->to; i++) {
        put(t, t->in + i, 1);
        if (i + 1 < n->to)
            say(t, " ");
    }
}

static void say_all(Text *t, const Number *n)
{
    say_figures(t, n->value);
    if (n->point)
        say_fraction(t, n);
}

/* ---- what is counted ------------------------------------------------------- */

/* What a number is said with: nothing, or a noun of either gender. */
enum { BARE, MASC, FEM };

/* What follows a number and is not what it counts. */
static const char *const NOT_NOUNS[] = {
    "a", "ad", "agli", "ai", "al", "alla", "alle", "allo", "anche", "ancora", "che", "chi", "ci",
    "come", "con", "contro", "cosa", "cui", "da", "dagli", "dai", "dal", "dalla", "dalle",
    "dallo", "degli", "dei", "del", "della", "delle", "dello", "di", "dopo", "dove", "due", "e",
    "ed", "entro", "era", "fa", "fino", "fra", "gli", "ha", "hanno", "i", "il", "in", "invece",
    "la", "le", "lo", "ma", "me", "meno", "mentre", "mi", "mila", "molto", "ne", "negli", "nei",
    "nel", "nella", "nelle", "nello", "non", "o", "od", "oggi", "ogni", "oppure", "per",
    "perch\351", "pi\371", "poi", "presso", "prima", "punto", "quando", "quasi", "se", "senza",
    "si", "solo", "sono", "sotto", "sta", "su", "sugli", "sui", "sul", "sulla", "sulle",
    "sullo", "tra", "tre", "un", "una", "uno", "vi", "virgola", "volte", "\350", "per cento"
};
/* What a number names and does not count: "pagina 1". */
static const char *const NAMED[] = {
    "allegato", "articolo", "atto", "binario", "blocco", "camera", "canale", "canto",
    "capitolo", "classe", "colonna", "disco", "domanda", "elemento", "episodio", "esempio",
    "esercizio", "fase", "figura", "file", "foglio", "formula", "grado", "gruppo", "immagine",
    "indice", "lezione", "libro", "linea", "lista", "livello", "lotto", "modulo", "nota",
    "numero", "opzione", "pagina", "paragrafo", "parte", "passo", "piano", "porta", "posto",
    "punto", "quadro", "riga", "sala", "scena", "scheda", "scuola", "sezione", "settimana",
    "sezioni", "stagione", "stanza", "tabella", "tappa", "tavola", "tema", "tipo", "titolo",
    "tomo", "unit\340", "uscita", "versione", "volume", "windows", "word", "zona", "ora", "ore"
};
/* Those that do not end in A or O and are feminine. */
static const char *const FEMININE[] = {
    "analisi", "app", "arte", "automobile", "base", "canzone", "carne", "chat", "chiave",
    "classe", "corrente", "cornice", "crisi", "diagnosi", "directory", "email", "e-mail",
    "estate", "fase", "fede", "fine", "foce", "fonte", "foto", "frase", "fronte", "gente",
    "immagine", "indagine", "ipotesi", "lapide", "legge", "lente", "lite", "luce", "madre",
    "mail", "mano", "mente", "moglie", "morte", "moto", "nave", "neve", "newsletter", "notte",
    "nube", "origine", "pagine", "parete", "parentesi", "parte", "pace", "patente", "pelle",
    "pianta", "playlist", "polvere", "prole", "radio", "rete", "sede", "sera", "serie",
    "siepe", "sintesi", "sorte", "specie", "tesi", "torre", "traccia", "valle", "veste", "vite",
    "voce", "volpe", "webcam", "password", "query", "sorgente", "schermata", "tigre", "auto",
    "cooperativa", "gru", "opinione", "ragione", "regione", "stagione", "religione", "eco"
};
/* Those that end in A and are masculine. */
static const char *const MASCULINE[] = {
    "aroma", "capolavoro", "clima", "cinema", "collega", "delta", "diploma", "dramma", "duca",
    "enigma", "fantasma", "gorilla", "mantra", "messia", "nulla", "papa", "pianeta", "pigiama",
    "pilota", "poema", "poeta", "problema", "profeta", "programma", "puma", "schema", "sistema",
    "sosia", "stemma", "tema", "teorema", "trauma", "boa", "karma", "plasma", "panda", "koala",
    "atleta", "idiota", "telegramma", "diagramma", "gramma", "chilogramma", "melodramma"
};

/* What the word at i is to a number before it: MASC, FEM, or BARE if it is not counted. */
static int counted(const Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    size_t n = word_at(t, i, w, 0);
    uint8_t last;

    if (n < 2 || is_upper(at(t, i)) || at(t, i + (uint32_t)n) == '\'' ||
        among(w, NOT_NOUNS, COUNT(NOT_NOUNS)))
        return BARE;
    if (among(w, FEMININE, COUNT(FEMININE)))
        return FEM;
    if (among(w, MASCULINE, COUNT(MASCULINE)))
        return MASC;
    last = (uint8_t)w[n - 1];
    if (last == 'a')
        return ends(w, "ista") && strcmp(w, "lista") != 0 && strcmp(w, "vista") != 0 &&
               strcmp(w, "pista") != 0 && strcmp(w, "rivista") != 0 &&
               strcmp(w, "intervista") != 0 ? MASC : FEM;
    if (last == 'i')                    /* a plural, which a one does not count */
        return BARE;
    if (ends(w, "zione") || ends(w, "sione") || ends(w, "gione") || ends(w, "t\340") ||
        ends(w, "t\371") || ends(w, "udine") || ends(w, "aggine") || ends(w, "trice"))
        return FEM;
    return MASC;
}

/* "un", "uno", "una" or "un'", as the word at i would have it, with the space after it. */
static void say_one(Text *t, uint32_t i, int with)
{
    uint8_t c = small(at(t, i)), d = small(at(t, i + 1));
    int vowel = strchr("aeiou\340\350\351\354\362\371", c) != NULL;

    if (with == FEM) {
        say(t, vowel && !(c == 'i' && d == 'a') ? "un'" : "una ");
        return;
    }
    say(t, c == 'z' || c == 'x' || c == 'y' || (c == 's' && strchr("aeiouhl\340\350\351\354\362\371w", d) == NULL) ||
           (c == 'g' && d == 'n') || (c == 'p' && (d == 'n' || d == 's')) ? "uno " : "un ");
}

/* Is the word before i one that a number names, as in "livello 1"? */
static int is_named(const Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    uint32_t j = i;

    if (j == 0 || t->in[j - 1] != ' ')
        return 0;
    j--;
    i = j;
    while (i > 0 && is_letter(t->in[i - 1]))
        i--;
    return i < j && word_at(t, i, w, 0) != 0 && among(w, NAMED, COUNT(NAMED));
}

typedef struct Unit {
    const char *sign, *one, *many;
} Unit;

static const Unit UNIT[] = {
    { "km/h", "chilometro all'ora", "chilometri all'ora" },
    { "m/s", "metro al secondo", "metri al secondo" },
    { "km\262", "chilometro quadrato", "chilometri quadrati" },
    { "cm\262", "centimetro quadrato", "centimetri quadrati" },
    { "m\262", "metro quadrato", "metri quadrati" },
    { "mq", "metro quadrato", "metri quadrati" },
    { "cm\263", "centimetro cubo", "centimetri cubi" },
    { "m\263", "metro cubo", "metri cubi" },
    { "mc", "metro cubo", "metri cubi" },
    { "km", "chilometro", "chilometri" },
    { "m", "metro", "metri" },
    { "cm", "centimetro", "centimetri" },
    { "mm", "millimetro", "millimetri" },
    { "kg", "chilo", "chili" },
    { "Kg", "chilo", "chili" },
    { "g", "grammo", "grammi" },
    { "gr", "grammo", "grammi" },
    { "mg", "milligrammo", "milligrammi" },
    { "hg", "etto", "etti" },
    { "l", "litro", "litri" },
    { "L", "litro", "litri" },
    { "ml", "millilitro", "millilitri" },
    { "cl", "centilitro", "centilitri" },
    { "h", "ora", "ore" },
    { "min", "minuto", "minuti" },
    { "s", "secondo", "secondi" },
    { "sec", "secondo", "secondi" },
    { "ms", "millisecondo", "millisecondi" },
    { "KB", "chilob\340it", "chilob\340it" },
    { "kB", "chilob\340it", "chilob\340it" },
    { "MB", "megab\340it", "megab\340it" },
    { "Mb", "megabit", "megabit" },
    { "GB", "gigab\340it", "gigab\340it" },
    { "Gb", "gigabit", "gigabit" },
    { "TB", "terab\340it", "terab\340it" },
    { "Mbps", "megabit al secondo", "megabit al secondo" },
    { "Hz", "hertz", "hertz" },
    { "kHz", "chilohertz", "chilohertz" },
    { "MHz", "megahertz", "megahertz" },
    { "GHz", "gigahertz", "gigahertz" },
    { "W", "watt", "watt" },
    { "kW", "chilowatt", "chilowatt" },
    { "kWh", "chilowattora", "chilowattora" },
    { "V", "volt", "volt" },
    { "mA", "milliampere", "milliampere" },
    { "mAh", "milliamperora", "milliamperora" },
    { "dB", "decibel", "decibel" },
    { "px", "pixel", "pixel" },
    { "\260C", "grado", "gradi" },
    { "\260F", "grado Faren\340it", "gradi Faren\340it" },
};

/* The unit at i.  Its end in *end. */
static const Unit *unit_at(const Text *t, uint32_t i, uint32_t *end)
{
    int k;

    for (k = 0; k < COUNT(UNIT); k++) {
        uint32_t n = (uint32_t)strlen(UNIT[k].sign);
        uint8_t after = at(t, i + n);

        if (i + n > t->len || memcmp(t->in + i, UNIT[k].sign, n) != 0 || is_letter(after) ||
            is_digit(after) || after == 0xb2 || after == 0xb3 || after == '/' ||
            after == '\'' || after == 0xb0)
            continue;
        *end = i + n;
        return &UNIT[k];
    }
    return NULL;
}

/* ---- money ----------------------------------------------------------------- */

typedef struct Money {
    const char *sign, *one, *many;
    int gender;
} Money;

static const Money MONEY[] = {
    { "US$", "dollaro", "dollari", MASC },
    { "USD", "dollaro", "dollari", MASC },
    { "EUR", "euro", "euro", MASC },
    { "GBP", "sterlina", "sterline", FEM },
    { "CHF", "franco svizzero", "franchi svizzeri", MASC },
    { "$", "dollaro", "dollari", MASC },
    { "\200", "euro", "euro", MASC },
    { "\243", "sterlina", "sterline", FEM },
    { "\245", "yen", "yen", MASC },
};

static const Money *money_at(const Text *t, uint32_t i, uint32_t *end)
{
    int k;

    for (k = 0; k < COUNT(MONEY); k++) {
        uint32_t n = (uint32_t)strlen(MONEY[k].sign);

        if (i + n > t->len || memcmp(t->in + i, MONEY[k].sign, n) != 0 ||
            (is_upper((uint8_t)MONEY[k].sign[n - 1]) && is_letter(at(t, i + n))))
            continue;
        *end = i + n;
        return &MONEY[k];
    }
    return NULL;
}

/* "mila", "milioni" or "mld" after a sum.  Returns its end. */
static uint32_t scale_at(const Text *t, uint32_t i, const char **scale)
{
    static const char *const SCALE[][2] = {
        { "mila", "mila" }, { "milioni", "milioni" }, { "milione", "milione" },
        { "mln", "milioni" }, { "miliardi", "miliardi" }, { "miliardo", "miliardo" },
        { "mld", "miliardi" }
    };
    char w[WORD_ROOM];
    uint32_t j = gap(t, i), n = word_at(t, j, w, 0);
    int k;

    for (k = 0; n != 0 && k < COUNT(SCALE); k++)
        if (strcmp(w, SCALE[k][0]) == 0) {
            *scale = SCALE[k][1];
            return j + n;
        }
    return 0;
}

static void say_money(Text *t, const Number *n, const Money *m, const char *scale)
{
    uint32_t cents = 0, k = n->to - n->from;

    if (scale != NULL) {
        say_all(t, n);
        if (strcmp(scale, "mila") != 0)
            say(t, " ");
        say(t, scale);
        say(t, strcmp(scale, "mila") == 0 ? " " : " di ");
        say(t, m->many);
        return;
    }
    if (n->point && k > 2) {
        say_all(t, n);
        say(t, " ");
        say(t, m->many);
        return;
    }
    if (n->point) {
        cents = (uint32_t)(t->in[n->from] - '0') * 10;
        if (k == 2)
            cents += (uint32_t)(t->in[n->from + 1] - '0');
    }
    if (n->value != 0 || cents == 0) {
        if (n->value == 1) {
            say(t, m->gender == FEM ? "una " : "un ");
        } else {
            say_figures(t, n->value);
            say(t, n->value != 0 && n->value % 1000000 == 0 ? " di " : " ");
        }
        say(t, n->value == 1 ? m->one : m->many);
    }
    if (cents != 0) {
        if (n->value != 0)
            say(t, " e ");
        if (cents == 1)
            say(t, "un");
        else
            say_figures(t, cents);
        if (n->value == 0 || cents < 10)
            say(t, cents == 1 ? " centesimo" : " centesimi");
    }
}

/* "50 euro/mese" is by the month; and a letter or a figure must not run into the sum. */
static uint32_t after_money(Text *t, uint32_t i)
{
    if (at(t, i) == '/' && is_letter(at(t, i + 1))) {
        say(t, " a ");
        return i + 1;
    }
    if (is_letter(at(t, i)) || is_digit(at(t, i)))
        say(t, " ");
    return i;
}

/* A sum that begins with its sign.  Returns its end, or 0. */
static uint32_t sum(Text *t, uint32_t i)
{
    const Money *m;
    const char *scale = NULL;
    uint32_t j, k;
    Number n;

    m = money_at(t, i, &j);
    if (m == NULL || !number(t, gap(t, j), &n) || n.big || goes_on(t, &n))
        return 0;
    k = scale_at(t, n.end, &scale);
    say_money(t, &n, m, scale);
    return after_money(t, k != 0 ? k : n.end);
}

/* ---- dates, times and fractions ---------------------------------------------- */

static const char *const MONTHS[] = {
    "gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto",
    "settembre", "ottobre", "novembre", "dicembre"
};

static uint32_t value_of(const Text *t, uint32_t from, uint32_t to)
{
    uint32_t v = 0;

    for (; from < to; from++)
        v = v * 10 + (uint32_t)(t->in[from] - '0');
    return v;
}

/* "28/12/2026", "28-12-2026", "28.12.2026" and "2026-12-28".  Returns the end, or 0. */
static uint32_t date(Text *t, uint32_t i)
{
    uint32_t a = digits(t, i), b, c, d, m, y;
    uint8_t sep = at(t, a);

    if ((sep != '/' && sep != '-' && sep != '.') || (a - i > 2 && a - i != 4))
        return 0;
    b = digits(t, a + 1);
    if (b == a + 1 || b - a > 3 || at(t, b) != sep)
        return 0;
    c = digits(t, b + 1);
    if (c == b + 1 || is_letter(at(t, c)) || (at(t, c) == sep && is_digit(at(t, c + 1))))
        return 0;
    m = value_of(t, a + 1, b);
    if (a - i == 4) {
        if (sep == '.' || c - b > 3)
            return 0;
        y = value_of(t, i, a);
        d = value_of(t, b + 1, c);
    } else {
        if (c - b != 5 && !(c - b == 3 && sep == '/'))
            return 0;
        d = value_of(t, i, a);
        y = value_of(t, b + 1, c);
    }
    if (d < 1 || d > 31 || m < 1 || m > 12)
        return 0;
    if (d == 1)
        say(t, "primo");
    else
        say_figures(t, d);
    say(t, " ");
    say(t, MONTHS[m - 1]);
    say(t, " ");
    if (y < 10 && c - b == 3)
        say(t, "0");
    say_figures(t, y);
    return c;
}

/* Is it "1 maggio", which is "primo maggio"? */
static int day_one(const Text *t, uint32_t i)
{
    char w[WORD_ROOM];

    return at(t, i) == ' ' && word_at(t, i + 1, w, 0) != 0 && among(w, MONTHS, COUNT(MONTHS));
}

/* The word that ends at i, past a space, in small letters. */
static uint32_t word_before(const Text *t, uint32_t i, char *w)
{
    uint32_t j;

    w[0] = '\0';
    if (i == 0 || t->in[i - 1] != ' ')
        return 0;
    for (j = --i; j > 0 && is_letter(t->in[j - 1]); j--)
        ;
    return j < i ? word_at(t, j, w, 0) : 0;
}

/*
 * "9:30", which the engine reads with an article of its own.  That is right by itself, and
 * after "alle", which it knows; after "ore" there is none.  Returns the end, or 0.
 */
static uint32_t hour(Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    uint32_t a = digits(t, i), b = digits(t, a + 1), h = value_of(t, i, a), m, end = b;

    if (a - i > 2 || b != a + 3 || (at(t, a) != ':' && at(t, a) != '.') || h > 24 ||
        (m = value_of(t, a + 1, b)) > 59 || (strchr(":.,", at(t, b)) != NULL && at(t, b) != 0 &&
                                             is_digit(at(t, b + 1))))
        return 0;
    if (word_before(t, i, w) == 0 || (strcmp(w, "ore") != 0 && strcmp(w, "ora") != 0))
        return 0;
    say_figures(t, h);
    if (m != 0) {
        say(t, " e ");
        say_figures(t, m);
    }
    return end;
}

/* "3/4" and the other few that are fractions; anything else has the bar said. */
static uint32_t fraction(Text *t, uint32_t i)
{
    uint32_t a = digits(t, i), b, n, d;

    if (at(t, a) != '/' || a - i > 4)
        return 0;
    b = digits(t, a + 1);
    if (b == a + 1 || b - a > 5 || at(t, b) == '/' || is_letter(at(t, b)) ||
        ((at(t, b) == '.' || at(t, b) == ',') && is_digit(at(t, b + 1))))
        return 0;
    n = value_of(t, i, a);
    d = value_of(t, a + 1, b);
    if (n != 0 && n < d && (d == 3 || d == 4 || d == 5 || d == 8 || d == 10 || (n == 1 && d == 2)))
        put(t, t->in + i, b - i);
    else {
        put(t, t->in + i, a - i);
        say(t, " barra ");
        put(t, t->in + a + 1, b - a - 1);
    }
    return b;
}

/* ---- a number, whatever it is --------------------------------------------------- */

/* The rest of something that figures and marks make: a time, a range, a telephone. */
static uint32_t whole_of(const Text *t, uint32_t i)
{
    for (;;) {
        i = digits(t, i);
        if (at(t, i) == 0 || strchr(".,:-/", at(t, i)) == NULL || !is_digit(at(t, i + 1)))
            return i;
        i++;
    }
}

static uint32_t say_as_number(Text *t, uint32_t i)
{
    Number n;
    const Unit *u;
    const Money *m;
    const char *scale = NULL;
    uint32_t j, k, end;
    int with;

    if ((j = date(t, i)) != 0 || (j = hour(t, i)) != 0 || (j = fraction(t, i)) != 0)
        return j;
    if (!number(t, i, &n))
        return 0;
    if (goes_on(t, &n)) {
        end = whole_of(t, i);
        if (at(t, n.end) == '.' && n.point != ',') {        /* 2.5.1, and 192.168.1.1 */
            for (; i < end; i = j) {
                j = digits(t, i);
                put(t, t->in + i, j - i);
                if (j < end) {
                    say(t, " punto ");
                    j++;
                }
            }
            return end;
        }
        put(t, t->in + i, end - i);
        return end;
    }
    if (n.big) {
        end = whole_of(t, i);
        put(t, t->in + i, end - i);
        return end;
    }
    end = n.end;

    /* a sum, a unit, or something that is counted */
    if ((k = scale_at(t, end, &scale)) != 0) {
        m = money_at(t, gap(t, k), &j);
        if (m != NULL) {
            say_money(t, &n, m, scale);
            return after_money(t, j);
        }
        if (at(t, k - 1) == 'n' || at(t, k - 1) == 'd') {  /* mln, mld */
            say_all(t, &n);
            say(t, " ");
            say(t, scale);
            return k;
        }
    }
    m = money_at(t, gap(t, end), &j);
    if (m != NULL && !is_digit(at(t, gap(t, j)))) {
        say_money(t, &n, m, NULL);
        return after_money(t, j);
    }
    u = unit_at(t, gap(t, end), &j);
    if (u != NULL) {
        if (n.value == 1 && !n.point) {
            say(t, u->one[0] == 'o' ? "un'" : "un ");
            say(t, u->one);
        } else {
            say_all(t, &n);
            say(t, " ");
            say(t, u->many);
        }
        return j;
    }
    if (at(t, end) == 0xb0 && !n.point) {
        /* degrees, unless a noun or a month has the ordinal: "30\260", "il 30\260 anniversario" */
        char w[WORD_ROOM];
        uint32_t next = gap(t, end + 1), is = word_at(t, next, w, 0);

        if ((n.value > 10 && (is == 0 || among(w, NOT_NOUNS, COUNT(NOT_NOUNS)))) ||
            (i > 0 && t->in[i - 1] == '-')) {
            say_figures(t, n.value);
            say(t, n.value == 1 ? " grado" : " gradi");
            return end + 1;
        }
    }
    if (at(t, end) == 0xbd) {                   /* 3 1/2 in one sign */
        say_figures(t, n.value);
        say(t, " e mezzo");
        return end + 1;
    }
    if (n.point) {
        /* a point and two figures is a time after "alle", and nowhere else */
        char w[WORD_ROOM];

        if (n.point == '.' && word_before(t, i, w) != 0 && strlen(w) >= 4 && ends(w, "alle"))
            put(t, t->in + i, end - i);
        else
            say_all(t, &n);
        return end;
    }
    if (n.value == 1 && day_one(t, end)) {
        say(t, "primo");
        return end;
    }
    with = at(t, end) == ' ' && !is_named(t, i) && n.value == 1 ? counted(t, end + 1) : BARE;
    if (with != BARE) {
        say_one(t, end + 1, with);
        return end + 1;
    }
    put(t, t->in + i, end - i);
    return end;
}

/* ---- words --------------------------------------------------------------------- */

typedef struct Short {
    const char *is, *as;
    char next;                  /* '0' a number must follow, 'A' a capital, or 0 */
} Short;

/* Small letters and the points of it, but for the last one.  The engine has the rest. */
static const Short SHORT[] = {
    { "a.c", "avanti Cristo", 'c' }, { "d.c", "dopo Cristo", 'c' }, { "a. c", "avanti Cristo", 'c' },
    { "d. c", "dopo Cristo", 'c' }, { "n", "numero", '0' }, { "nn", "numeri", '0' },
    { "p", "pagina", '0' }, { "vol", "volume", '0' }, { "voll", "volumi", '0' },
    { "sez", "sezione", '0' }, { "min", "minimo", '0' }, { "max", "massimo", '0' },
    { "int", "interno", '0' }, { "vs", "versus", 0 }, { "gent.mo", "gentilissimo", 0 },
    { "gent.ma", "gentilissima", 0 }, { "egr", "egregio", 0 }, { "spett.le", "spettabile", 0 },
    { "sec", "secolo", 'r' }, { "tab", "tabella", '0' }, { "par", "paragrafo", '0' },
    { "cell", "cellulare", '0' }, { "fasc", "fascicolo", '0' }, { "s.p.a", "esse pi \340", 0 },
};

/* A word that is cut short and has a point.  Returns its end, or 0. */
static uint32_t shortened(Text *t, uint32_t i)
{
    int k;

    for (k = 0; k < COUNT(SHORT); k++) {
        uint32_t n = (uint32_t)strlen(SHORT[k].is), j, next;

        for (j = 0; j < n && small(at(t, i + j)) == (uint8_t)SHORT[k].is[j]; j++)
            ;
        if (j < n || at(t, i + n) != '.')
            continue;
        next = i + n + 1;
        while (is_space(at(t, next)))
            next++;
        if (SHORT[k].next == '0' && !is_digit(at(t, next)))
            continue;
        if (SHORT[k].next == 'c' && at(t, i + n - 1) != 'C')
            continue;
        if (SHORT[k].next == 'r' && !(i > 1 && t->in[i - 1] == ' ' && is_upper(t->in[i - 2])))
            continue;
        say(t, SHORT[k].as);
        /* the point ends the sentence as well, if nothing or a capital comes after it */
        return next >= t->len || (SHORT[k].next != '0' && is_upper(at(t, next))) ? i + n : i + n + 1;
    }
    return 0;
}

/*
 * Short words that the engine spells when they are in capitals, as it does initials: "Il MIO
 * file".  The second list is of those that are also initials or the code of a province, and
 * are words only beside another in capitals: "COME VA?", but "Varese (VA)".
 */
static const char *const IN_CAPITALS[] = {
    "abbi", "ah", "alla", "alle", "allo", "anni", "anno", "asse", "atti", "atto", "avr\340", "beh",
    "che", "chi", "ci\362", "cui", "dai", "dei", "dell", "dio", "due", "d\340", "ecco", "eh", "ehi",
    "essa", "esse", "essi", "esso", "et\340", "fai", "fui", "gi\340", "gi\371", "ha", "hai", "ho",
    "il", "la", "lei", "lui", "l\340", "l\354", "ma", "mai", "mia", "mie", "mio", "nei", "no", "noi",
    "n\351", "oggi", "ok", "orso", "ossa", "osso", "otto", "pi\371", "poi", "pu\362", "qua", "qui",
    "sai", "sei", "si", "sia", "sii", "sta", "su", "sua", "sue", "sui", "suo", "s\351", "s\354", "tua",
    "tue", "tuo", "un", "vai", "via", "vie", "voi", "zia", "zie", "zii", "zio", "\350",
};
static const char *const OR_INITIALS[] = {
    "a", "ad", "al", "ce", "ci", "da", "di", "e", "ed", "fa", "fu", "gli", "i", "in", "io", "le",
    "li", "lo", "me", "mi", "ne", "o", "od", "pi", "po", "re", "sa", "se", "so", "te", "ti",
    "tra", "tu", "va", "ve", "vi",
};

static int in_capitals(const Text *t, uint32_t i, uint32_t end)
{
    for (; i < end; i++)
        if (!is_upper(t->in[i]))
            return 0;
    return 1;
}

/* Is there a word in capitals beside the one from i to end, and not an initialism of two? */
static int beside_capitals(const Text *t, uint32_t i, uint32_t end)
{
    char w[WORD_ROOM];
    uint32_t a = i, b = end, to;

    while (at(t, b) == ' ' || at(t, b) == '\'')
        b++;
    to = letters(t, b);
    if (b > end && to > b && in_capitals(t, b, to) &&
        (to > b + 2 || (word_at(t, b, w, 0) != 0 && (among(w, IN_CAPITALS, COUNT(IN_CAPITALS)) ||
                                                    among(w, OR_INITIALS, COUNT(OR_INITIALS))))))
        return 1;
    while (a > 0 && (t->in[a - 1] == ' ' || t->in[a - 1] == '\''))
        a--;
    if (a == i)
        return 0;
    for (to = a; a > 0 && is_letter(t->in[a - 1]); a--)
        ;
    return to > a && in_capitals(t, a, to) &&
           (to > a + 2 || (word_at(t, a, w, 0) != 0 && (among(w, IN_CAPITALS, COUNT(IN_CAPITALS)) ||
                                                       among(w, OR_INITIALS, COUNT(OR_INITIALS)))));
}

static int is_shouted(const Text *t, uint32_t i, uint32_t n, const char *small_one)
{
    if (!in_capitals(t, i, i + n))
        return 0;
    if (at(t, i + n) == '.' && is_upper(at(t, i + n + 1)))
        return 0;
    if (n > 1 && among(small_one, IN_CAPITALS, COUNT(IN_CAPITALS)))
        return !(i > 0 && t->in[i - 1] == '(' && at(t, i + n) == ')');
    return among(small_one, OR_INITIALS, COUNT(OR_INITIALS)) && beside_capitals(t, i, i + n);
}

/* What a Roman numeral is, or 0 if the letters are not one of up to thirty-nine. */
static uint32_t roman(const Text *t, uint32_t i, uint32_t end)
{
    static const char *const ONES[] = { "", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX" };
    uint32_t v = 0, k;

    while (i < end && t->in[i] == 'X' && v < 30) {
        v += 10;
        i++;
    }
    for (k = 9; k > 0; k--)
        if (end - i == strlen(ONES[k]) && memcmp(t->in + i, ONES[k], end - i) == 0)
            return v + k;
    return i == end ? v : 0;
}

static const char *const ORDINAL[] = {
    "", "prim", "second", "terz", "quart", "quint", "sest", "settim", "ottav", "non", "decim",
    "undicesim", "dodicesim", "tredicesim", "quattordicesim", "quindicesim", "sedicesim",
    "diciassettesim", "diciottesim", "diciannovesim", "ventesim", "ventunesim", "ventiduesim",
    "ventitreesim", "ventiquattresim"
};

/* Kings, queens and popes, whose numeral is an ordinal. */
static const char *const KINGS[] = {
    "adriano", "alessandro", "alfonso", "amedeo", "bonifacio", "carlo", "caterina", "clemente",
    "costantino", "cristina", "elisabetta", "emanuele", "enrico", "eugenio", "federico",
    "ferdinando", "filippo", "francesco", "giacomo", "gioacchino", "giorgio", "giovanni",
    "giulio", "giuseppe", "gregorio", "guglielmo", "gustavo", "innocenzo", "leone", "leopoldo",
    "ludovico", "luigi", "margherita", "maria", "massimiliano", "napoleone", "nicola",
    "nicol\362", "onorio", "ottone", "paolo", "pietro", "pio", "ramses", "riccardo", "sisto",
    "umberto", "urbano", "vittorio", "xvi", "benedetto", "federica"
};

/* "XX secolo", "Luigi XIV", "II guerra mondiale".  Returns the end, or 0. */
static uint32_t numeral(Text *t, uint32_t i, uint32_t end)
{
    char w[WORD_ROOM];
    uint32_t v = roman(t, i, end), k;
    int with = BARE;

    if (v == 0 || v >= (uint32_t)COUNT(ORDINAL))
        return 0;
    if (at(t, end) == ' ' && (k = word_at(t, end + 1, w, 0)) != 0) {
        if (strcmp(w, "secolo") == 0 || (strcmp(w, "sec") == 0 && at(t, end + 1 + k) == '.') ||
            strcmp(w, "millennio") == 0 || strcmp(w, "congresso") == 0 ||
            strcmp(w, "municipio") == 0 || strcmp(w, "piano") == 0)
            with = MASC;
        else if (strcmp(w, "guerra") == 0 || strcmp(w, "edizione") == 0 ||
                 strcmp(w, "elementare") == 0 || strcmp(w, "legislatura") == 0 ||
                 strcmp(w, "dinastia") == 0 || strcmp(w, "repubblica") == 0)
            with = FEM;
    }
    if (with == BARE && word_before(t, i, w) != 0 && among(w, KINGS, COUNT(KINGS)) &&
        (end > i + 1 || t->in[i] != 'X'))
        with = strcmp(w, "caterina") == 0 || strcmp(w, "cristina") == 0 ||
               strcmp(w, "elisabetta") == 0 || strcmp(w, "margherita") == 0 ||
               strcmp(w, "maria") == 0 ? FEM : MASC;
    if (with == BARE)
        return 0;
    say(t, ORDINAL[v]);
    say(t, with == FEM ? "a" : "o");
    return end;
}

/* The word at i.  Returns its end, or 0 to leave it as it is. */
static uint32_t word(Text *t, uint32_t i)
{
    char w[WORD_ROOM], next[WORD_ROOM];
    uint32_t j, n = word_at(t, i, w, 0);

    if ((j = shortened(t, i)) != 0)
        return j;
    if (n == 0)
        return 0;
    if (is_upper(t->in[i]) && (j = numeral(t, i, i + n)) != 0)
        return j;
    if (n == 1 && w[0] == 'n' && (at(t, i + 1) == 0xb0 || at(t, i + 1) == 0xba)) {
        say(t, "numero");
        if (is_digit(at(t, i + 2)))
            say(t, " ");
        return i + 2;
    }
    /* the engine has "it" for "italiano", and says the end of an address with it */
    if (strcmp(w, "it") == 0 && i > 1 && t->in[i - 1] == '.' &&
        (is_letter(t->in[i - 2]) || is_digit(t->in[i - 2]))) {
        say(t, "itt");
        return i + n;
    }
    /* two that the engine takes for provinces, and are not beside a town */
    if (n == 2 && (strcmp(w, "tv") == 0 || strcmp(w, "pc") == 0) && t->in[i + 1] < 'a' &&
        at(t, i + n) != '.' && !(i > 0 && t->in[i - 1] == '(') &&
        !(i > 1 && t->in[i - 1] == ' ' && t->in[i - 2] == ',')) {
        say(t, w[0] == 't' ? "tiv\371" : "pi ci");
        return i + n;
    }
    if (strcmp(w, "ctrl") == 0) {
        say(t, "control");
        return i + n;
    }
    /* a hyphen that is not between two words */
    if (at(t, i + n) == '-' && word_at(t, i + n + 1, next, 0) != 0) {
        if (strcmp(w, "e") == 0 && strncmp(next, "mail", 4) == 0) {
            say(t, "e");
            return i + n + 1;
        }
        if (strcmp(w, "wi") == 0 && strcmp(next, "fi") == 0) {
            say(t, "wifi");
            return i + n + 3;
        }
    }
    if (strcmp(w, "www") == 0) {
        say(t, "vu vu vu");
        return i + n;
    }
    if (is_shouted(t, i, n, w)) {
        say(t, w);
        return i + n;
    }
    return 0;
}

/* Is the point at i one in an address or in the name of a file?  "esempio.it", "nota.txt". */
static int is_dot(const Text *t, uint32_t i)
{
    static const char *const AFTER[] = {
        "bat", "biz", "cfg", "com", "de", "dll", "doc", "docx", "edu", "es", "eu", "exe", "fr", "gov",
        "htm", "html", "info", "ini", "it", "jpg", "log", "mp", "net", "org", "pdf", "php", "png", "py",
        "rar", "tv", "txt", "uk", "wav", "xls", "xlsx", "xml", "zip"
    };
    char w[WORD_ROOM];
    uint32_t a = i, k;

    if (word_at(t, i + 1, w, 0) == 0 || is_upper(at(t, i + 1)))
        return 0;
    while (a > 0 && (is_letter(t->in[a - 1]) || is_digit(t->in[a - 1]) || t->in[a - 1] == '-'))
        a--;
    if (i - a > 1 && among(w, AFTER, COUNT(AFTER)))
        return 1;
    /* and those before it in the same address */
    if (a == i)
        return 0;
    for (; a > 0 && !is_space(t->in[a - 1]); a--)
        if (t->in[a - 1] == '@')
            return 1;
    if (t->in[a] == 'w' && at(t, a + 1) == 'w' && at(t, a + 2) == 'w' && at(t, a + 3) == '.')
        return 1;
    for (k = i + 1; k < t->len && !is_space(t->in[k]); k++)
        if (t->in[k] == '@')
            return 1;
    return 0;
}

/* ---- the text ------------------------------------------------------------------- */

/* The text with all of it written out, and how long it is; `out` may be NULL. */
uint32_t tv_it_symbols(const char *in, uint32_t len, char *out)
{
    Text t;
    uint32_t i = 0, j, end;
    uint8_t before = 0;                 /* what the text had last, or 0 at an escape */
    int counting = 0;                   /* and whether that was a number, or a space after one */

    t.in = (const uint8_t *)in;
    t.len = len;
    t.out = out;
    t.n = 0;
    while (i < len) {
        uint8_t c = t.in[i];
        int begins = !is_letter(before) && !is_digit(before), was = counting;

        counting = was && c == ' ';
        if (c == 0x1b) {                        /* an escape, whole */
            for (j = i + 1; j < len && !is_letter(t.in[j]); j++)
                ;
            j = j < len ? j + 1 : j;
            put(&t, in + i, j - i);
            i = j;
            before = 0;
            continue;
        }
        j = 0;
        if (is_digit(c)) {
            if ((begins || was) && before != '.' && before != ',')
                j = say_as_number(&t, i);
            counting = j != 0 && !(c == '0' && j == i + 1);
            if (j == 0) {
                j = digits(&t, i);
                put(&t, in + i, j - i);
            }
        } else if (c == '-' && is_digit(at(&t, i + 1)) &&
                   (before == 0 || is_space(before) || before == '(')) {
            say(&t, "meno ");
            j = i + 1;
            before = ' ';
        } else if (was && (c == 'x' || c == 'X' || c == 0xd7) && is_digit(at(&t, gap(&t, i + 1)))) {
            say(&t, before == ' ' ? "per " : " per ");      /* 50 cm x 20 cm, 1920x1080 */
            i = gap(&t, i + 1);
            before = ' ';
            continue;
        } else if (begins && money_at(&t, i, &end) != NULL) {
            j = sum(&t, i);
            if (j == 0 && c == EURO) {
                say(&t, "euro");
                j = i + 1;
            }
        }
        if (j == 0 && is_letter(c)) {
            if (begins)
                j = word(&t, i);
            if (j == 0) {
                j = letters(&t, i);
                put(&t, in + i, j - i);
            }
        }
        if (j == 0 && c == '.' && (is_letter(before) || is_digit(before)) && is_dot(&t, i)) {
            say(&t, " punto ");
            before = ' ';
            i++;
            continue;
        }
        if (j == 0 && c == '@' && (is_letter(before) || is_digit(before)) &&
            is_letter(at(&t, i + 1))) {
            say(&t, " chiocciola ");
            before = ' ';
            i++;
            continue;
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
