/*
 * What the German engine reads wrong, written out before it sees the text
 * (OpenTV, TVTTS_EXT_WORDS).
 *
 * It knows a good deal: times, sums, most of the common abbreviations, and that a figure with a
 * point is an ordinal inside a sentence.  What goes wrong is around that:
 *
 *   - "24.12.2026" was three numbers, "24.12." a time, and "3. Oktober" at the beginning of a
 *     line three, a full stop and October;
 *   - "1" was "ein" whatever came after it: "Seite ein von f\374nf", "ein Datei", "ein Million";
 *   - the figures after a comma were a number of their own, "3,14159" fourteen thousand and
 *     so on, and "0,5" had no nought;
 *   - a point between figures or in an address was not said: "1.2.3", "www.example.de";
 *   - the euro sign, degrees and most units were left out or spelled, and "5,50 euros" was five
 *     comma fifty;
 *   - "20-30" was two numbers, and "5 x 3" had the letter in it;
 *   - Roman numerals were spelled, or read as a word;
 *   - and a word of up to three letters in capitals was spelled: "DER MANN IST DA".
 *
 * Everything is in cp1252: 0x80 is the euro sign, 0x96 a dash, 0xb0 a degree, 0xb2 a square.
 * Single words that it says wrong are in lang/deu/data/de_words.txt instead.
 */
#include <string.h>

#include "symbols_de.h"

#define EURO 0x80
#define DASH 0x96
#define COUNT(t) ((int)(sizeof (t) / sizeof (t)[0]))
#define WORD_ROOM 32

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

/* The word that ends just before i, with one space or none between, in small letters.  Where it
 * begins, or i if there is none.  `w` is empty then. */
static uint32_t word_before(const Text *t, uint32_t i, char *w)
{
    uint32_t a, end = i;

    w[0] = '\0';
    if (end > 0 && t->in[end - 1] == ' ')
        end--;
    for (a = end; a > 0 && is_letter(t->in[a - 1]) && end - a < WORD_ROOM; a--)
        ;
    if (a == end || word_at(t, a, w, 0) != end - a) {
        w[0] = '\0';
        return i;
    }
    return a;
}

/* Does the word end in one of these? */
static int ends_among(const char *word, const char *const *list, int n)
{
    while (n-- > 0)
        if (ends(word, list[n]))
            return 1;
    return 0;
}

/* ---- numbers ---------------------------------------------------------------- */

typedef struct Number {
    uint32_t end;                       /* past the last of it */
    uint32_t value;                     /* its whole part */
    int plain;                          /* no nought before it, and not too big */
    int groups;                         /* its thousands were kept apart */
    uint32_t from, to;                  /* the figures after a comma; none if they are the same */
} Number;

static void put_value(Text *t, uint32_t v)
{
    char s[24];
    int n = sizeof s;

    do {
        s[--n] = (char)('0' + v % 10);
        v /= 10;
    } while (v != 0);
    put(t, s + n, (uint32_t)sizeof s - (uint32_t)n);
}

/* A whole number.  `one` is what a one is at the end of it: "eins", "ein" or "eine". */
static void say_value(Text *t, uint32_t v, const char *one)
{
    static const char *const BIG[] = { " Milliarde", " Million" };
    uint32_t size = 1000000000u;
    int k;

    for (k = 0; k < 2; k++, size /= 1000) {
        uint32_t m = v / size;

        if (m == 0)
            continue;
        if (m == 1)
            say(t, "eine");
        else
            put_value(t, m);
        say(t, BIG[k]);
        if (m > 1)
            say(t, k ? "en" : "n");
        v %= size;
        if (v == 0)
            return;
        say(t, " ");
    }
    if (v % 100 == 1) {                 /* the engine says "ein" for each of them */
        if (v > 1) {
            put_value(t, v - 1);
            say(t, " ");
        }
        say(t, one);
    } else {
        put_value(t, v);
    }
}

/* A number of things, which is "tausendzweihundert" and not "zwoelfhundert" as a year is. */
static void say_count(Text *t, uint32_t v, const char *one)
{
    uint32_t k = v % 1000000;

    if (k > 1000 && k < 2000) {
        if (v > k) {
            say_value(t, v - k, one);
            say(t, " ");
        }
        say(t, "tausend ");
        v = k - 1000;
    }
    say_value(t, v, one);
}

/* More figures for a number, or 0 if it does not hold them.  The 32-bit build has no library
 * to divide anything longer with. */
static int add_digits(Number *n, const Text *t, uint32_t i, uint32_t end)
{
    for (; i < end; i++) {
        if (n->value >= 400000000u)
            return 0;
        n->value = n->value * 10 + (uint32_t)(t->in[i] - '0');
    }
    return 1;
}

/* The number at i, whose thousands can be kept apart with points or spaces. */
static int number(const Text *t, uint32_t i, Number *n)
{
    uint32_t j = digits(t, i), k;
    uint8_t sep;

    memset(n, 0, sizeof *n);
    if (j == i)
        return 0;
    n->plain = (t->in[i] != '0' || j == i + 1) && add_digits(n, t, i, j);
    sep = at(t, j);
    if (j - i <= 3 && t->in[i] != '0' && (sep == '.' || sep == ' ')) {
        for (k = j; at(t, k) == sep && digits(t, k + 1) == k + 4; k += 4)
            ;
        /* "192.168.1.1" has no thousands, nor has "12.345.67" */
        if (k > j && !(at(t, k) == '.' && is_digit(at(t, k + 1))) && k - i <= 15) {
            n->groups = 1;
            for (; j < k; j += 4)
                if (!add_digits(n, t, j + 1, j + 4))
                    return 0;
        }
    }
    n->end = j;
    if (at(t, j) == ',' && is_digit(at(t, j + 1))) {
        k = digits(t, j + 1);
        if (at(t, k) != ',' || !is_digit(at(t, k + 1))) {   /* not a list, "1,2,3" */
            n->from = j + 1;
            n->to = n->end = k;
        }
    }
    return 1;
}

/* The figures after the comma, one by one. */
static void say_fraction(Text *t, const Number *n)
{
    static const char *const FIGURES[] = {
        "null", "eins", "zwei", "drei", "vier", "f\374nf", "sechs", "sieben", "acht", "neun"
    };
    uint32_t i;

    if (n->from == n->to)
        return;
    say(t, " Komma");
    for (i = n->from; i < n->to; i++) {
        say(t, " ");
        say(t, FIGURES[t->in[i] - '0']);
    }
}

static void say_whole(Text *t, const Number *n, uint32_t i, const char *one)
{
    if (!n->plain)
        put(t, t->in + i, digits(t, i) - i);
    else if (n->value == 0)
        say(t, "null");
    else if (n->groups || n->value >= 1000000)
        say_count(t, n->value, n->from == n->to ? one : "eins");
    else
        say_value(t, n->value, n->from == n->to ? one : "eins");
}

static void say_all(Text *t, const Number *n, uint32_t i, const char *one)
{
    say_whole(t, n, i, one);
    say_fraction(t, n);
}

/* ---- what is counted ---------------------------------------------------------- */

enum { NONE, MASC, FEM, NEUT };

/* Beginnings of a word are left out, so that compounds are in it as well. */
static const char *const FEMININE[] = {
    "ung", "heit", "keit", "schaft", "tion", "sion", "gion", "t\344t", "enz", "anz", "ie", "ik",
    "atur", "ultur", "gur", "e", "ei", "erin", "tin", "nachricht", "ansicht", "absicht", "sicht",
    "schrift", "fahrt", "stadt", "frau", "bank", "zahl", "t\374r", "mutter", "tochter",
    "schwester", "nummer", "mail", "arbeit", "antwort", "kraft", "macht", "nacht", "hand",
    "wand", "person", "zeit", "form", "art", "regel", "tafel", "mark", "app", "post", "wahl",
    "bahn", "million", "wurst", "kuh", "maus", "braut", "haut", "luft", "lust", "angst",
    "kunst", "feder", "leiter", "mauer", "steuer", "ziffer", "gabel", "schachtel", "insel",
    "kartoffel", "zwiebel", "sms", "cd", "dvd", "pflicht", "geburt", "flucht", "sucht", "tat",
    "naht", "burg", "gro\337stadt", "website", "aufsicht", "\374bersicht", "vorschau", "schau",
    "schuld", "bucht", "last", "mannschaft", "auskunft", "unterkunft", "zukunft", "vernunft"
};
static const char *const NOT_FEMININE[] = {
    "name", "junge", "kunde", "buchstabe", "ende", "auge", "interesse", "geb\344ude",
    "gebirge", "l\366we", "hase", "affe", "kollege", "experte", "zeuge", "gedanke", "friede",
    "wille", "k\344se", "franzose", "russe", "t\374rke", "neffe", "bote", "kilogramme",
    "gem\344lde", "gewebe", "getriebe", "gel\344nde", "gem\374se", "riese", "biologe",
    "psychologe", "pole", "chinese", "rabe", "ochse", "knabe",
    "brei", "papagei", "geschrei", "termin", "magazin",
    "urin", "wein", "stein", "bein", "schein", "verein", "schwein", "benzin",
    "kamin", "delfin", "pinguin", "rubin", "gewinn", "sinn", "beginn", "kinn", "zinn", "plugin",
    "login", "wort", "bart", "start", "atlantik", "pazifik", "genie", "knie", "vieh",
    "standard", "klavier", "hotel", "monat", "salat", "automat", "format", "zitat", "referat",
    "plakat", "kandidat", "soldat", "palast", "ballast", "kompost", "rost", "frost", "schwanz",
    "kranz", "tanz", "glanz", "franz", "lenz", "stern", "sparschwein", "maskottchen",
    "attentat", "apparat", "resultat", "wohnort", "standort", "passwort", "stichwort",
    "kennwort", "ort", "sport", "export", "import", "transport", "ventil", "volumen", "komma",
    "uhr", "beispiele", "caf\351"
};
/* What stands before a number that is a name for something, and not how many there are. */
static const char *const LABELS[] = {
    "seite", "kapitel", "teil", "nummer", "nr", "zeile", "spalte", "version", "platz", "gleis",
    "zimmer", "punkt", "abschnitt", "band", "typ", "ebene", "stufe", "kanal", "raum", "klasse",
    "tabelle", "abbildung", "bild", "anlage", "artikel", "absatz", "paragraf", "folge",
    "staffel", "schritt", "option", "linie", "tor", "phase", "gruppe", "liga", "tag", "akt",
    "szene", "buch", "satz", "aufgabe", "\374bung", "lektion", "beispiel", "variante", "index",
    "level", "runde", "spieler", "bundesliga", "laufwerk", "datei", "ordner", "monitor",
    "stimme", "profil", "windows", "formel"
};

static int gender(const char *w)
{
    if (ends_among(w, NOT_FEMININE, COUNT(NOT_FEMININE)) || strcmp(w, "ei") == 0)
        return MASC;
    return ends_among(w, FEMININE, COUNT(FEMININE)) ? FEM : MASC;
}

/* What a one is that stands at i and ends at `end`: "eins" by itself and in a name, and
 * "ein" or "eine" where something is counted. */
static const char *one_of(const Text *t, uint32_t i, uint32_t end)
{
    static const char *const WITH[] = {
        "aus", "in", "mit", "nach", "seit", "von", "vor", "zu", "bei"
    };
    char w[WORD_ROOM];
    uint32_t j = end + 1, n;
    int kind = NONE, k, dative;

    word_before(t, i, w);
    if (ends_among(w, LABELS, COUNT(LABELS)) || at(t, end) != ' ')
        return "eins";
    dative = among(w, WITH, COUNT(WITH));
    for (k = 0; k < 3; k++) {
        n = word_at(t, j, w, 0);
        if (n < 2 && at(t, j + n) != '-')
            return "eins";
        if (is_upper(at(t, j))) {
            uint32_t m = n;

            /* "1 E-Mail": what counts is the last part */
            while (at(t, j + m) == '-' && is_letter(at(t, j + m + 1))) {
                j += m + 1;
                m = word_at(t, j, w, 0);
                if (m == 0)
                    return "ein";
            }
            if (kind == NONE)
                kind = gender(w);
            if (strcmp(w, "uhr") == 0)
                return "ein";
            return kind == FEM ? (dative ? "einer" : "eine") : dative ? "einem" : "ein";
        }
        /* an adjective, and then what it goes with */
        if (n < 4 || strcmp(w, "ohne") == 0 || strcmp(w, "oder") == 0 || strcmp(w, "\374ber") == 0
                || strcmp(w, "unter") == 0 || at(t, j + n) != ' ')
            return "eins";
        if (w[n - 1] == 'e')
            kind = FEM;
        else if (ends(w, "er") || ends(w, "es"))
            kind = MASC;
        else
            return "eins";
        j += n + 1;
    }
    return "eins";
}

/* ---- ordinals and dates --------------------------------------------------------- */

static const char *const ORDINALS[] = {
    "", "erst", "zweit", "dritt", "viert", "f\374nft", "sechst", "siebt", "acht", "neunt",
    "zehnt", "elft", "zw\366lft", "dreizehnt", "vierzehnt", "f\374nfzehnt", "sechzehnt",
    "siebzehnt", "achtzehnt", "neunzehnt", "zwanzigst", "einundzwanzigst", "zweiundzwanzigst",
    "dreiundzwanzigst", "vierundzwanzigst", "f\374nfundzwanzigst", "sechsundzwanzigst",
    "siebenundzwanzigst", "achtundzwanzigst", "neunundzwanzigst", "drei\337igst",
    "einunddrei\337igst"
};
static const char *const MONTHS[] = {
    "", "Januar", "Februar", "M\344rz", "April", "Mai", "Juni", "Juli", "August", "September",
    "Oktober", "November", "Dezember"
};

typedef struct Noun {
    const char *is;
    int gender;
} Noun;

/* What is numbered with an ordinal, even where nothing goes before the number. */
static const Noun NUMBERED[] = {
    { "januar", MASC }, { "j\344nner", MASC }, { "februar", MASC }, { "m\344rz", MASC },
    { "april", MASC }, { "mai", MASC }, { "juni", MASC }, { "juli", MASC }, { "august", MASC },
    { "september", MASC }, { "oktober", MASC }, { "november", MASC }, { "dezember", MASC },
    { "jan", MASC }, { "feb", MASC }, { "apr", MASC }, { "aug", MASC }, { "sep", MASC },
    { "sept", MASC }, { "okt", MASC }, { "nov", MASC }, { "dez", MASC },
    { "abschnitt", MASC }, { "advent", MASC }, { "akt", MASC }, { "auflage", FEM },
    { "ausgabe", FEM }, { "band", MASC }, { "bezirk", MASC }, { "bundesliga", FEM },
    { "etage", FEM }, { "folge", FEM }, { "geburtstag", MASC }, { "generation", FEM },
    { "halbzeit", FEM }, { "jahr", NEUT }, { "jahrhundert", NEUT }, { "jahrtausend", NEUT },
    { "jh", NEUT }, { "jhd", NEUT }, { "jhdt", NEUT }, { "kapitel", NEUT }, { "klasse", FEM },
    { "lektion", FEM }, { "liga", FEM }, { "mal", NEUT }, { "monat", MASC }, { "platz", MASC },
    { "quartal", NEUT }, { "reihe", FEM }, { "runde", FEM }, { "satz", MASC },
    { "schritt", MASC }, { "semester", NEUT }, { "sinfonie", FEM }, { "spieltag", MASC },
    { "staffel", FEM }, { "stock", MASC }, { "stockwerk", NEUT }, { "stunde", FEM },
    { "symphonie", FEM }, { "tag", MASC }, { "teil", MASC }, { "versuch", MASC },
    { "weltkrieg", MASC }, { "woche", FEM }, { "zeile", FEM }
};

static int numbered(const Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    int k;

    if (word_at(t, i, w, 0) != 0)
        for (k = 0; k < COUNT(NUMBERED); k++)
            if (strcmp(w, NUMBERED[k].is) == 0)
                return NUMBERED[k].gender;
    return NONE;
}

/* The ending of an ordinal that begins at i and goes with a noun of this gender, which the
 * words before it have a say in: "am dritten", "der dritte", "ein dritter". */
static const char *ending(const Text *t, uint32_t i, int kind)
{
    static const char *const WEAK[] = {
        "am", "beim", "dem", "den", "des", "diesem", "diesen", "dieses", "einem", "einen",
        "eines", "einer", "im", "jedem", "jeden", "ihrem", "ihren", "meinem", "meinen",
        "seinem", "seinen", "unserem", "unseren", "vom", "zum", "zur", "ans", "ab", "seit",
        "nach", "vor", "bis"
    };
    static const char *const THE[] = {
        "der", "die", "das", "diese", "dieser", "jede", "jeder", "jedes", "eine", "ihre",
        "meine", "seine", "unsere", "ins", "aufs", "f\374rs"
    };
    static const char *const AT[] = {
        "an", "auf", "aus", "bei", "in", "mit", "nach", "neben", "seit", "von", "vor", "zu",
        "zwischen", "ab", "w\344hrend", "wegen"
    };
    char w[WORD_ROOM];
    uint32_t a = word_before(t, i, w);

    if (among(w, WEAK, COUNT(WEAK)))
        return "en";
    if (among(w, THE, COUNT(THE))) {
        if (strcmp(w, "der") == 0 || strcmp(w, "dieser") == 0 || strcmp(w, "jeder") == 0) {
            word_before(t, a, w);
            if (among(w, AT, COUNT(AT)))
                return "en";
        }
        return "e";
    }
    /* "am Montag, dem 3. Mai" has its article; "am 1. und 2. Mai" does not */
    if (strcmp(w, "und") == 0 || strcmp(w, "bis") == 0 || strcmp(w, "oder") == 0) {
        while (a > 0 && (t->in[a - 1] == ' ' || t->in[a - 1] == '.' || is_digit(t->in[a - 1])))
            a--;
        word_before(t, a, w);
        if (among(w, WEAK, COUNT(WEAK)))
            return "en";
        if (among(w, THE, COUNT(THE)))
            return "e";
    }
    return kind == FEM ? "e" : kind == NEUT ? "es" : "er";
}

static void say_ordinal(Text *t, uint32_t v, const char *with)
{
    say(t, ORDINALS[v]);
    say(t, with);
}

static uint32_t value(const Text *t, uint32_t i, uint32_t end)
{
    uint32_t v = 0;

    for (; i < end; i++)
        v = v * 10 + (uint32_t)(t->in[i] - '0');
    return v;
}

/* The date at i, "24.12.2026", "24.12.", "24/12/2026" or "2026-12-24".  Its end, or 0. */
static uint32_t date(Text *t, uint32_t i)
{
    static const char *const NOT_AFTER[] = {
        "abschnitt", "kapitel", "version", "punkt", "nr", "nummer", "abbildung", "tabelle",
        "teil", "windows", "ios", "android", "aufgabe", "satz", "beispiel"
    };
    char w[WORD_ROOM];
    uint32_t a = digits(t, i), b, c, d, m, from = 0, to = 0, end;
    uint8_t sep = at(t, a);

    if (sep != '.' && sep != '/' && sep != '-')
        return 0;
    b = digits(t, a + 1);
    if (b == a + 1)
        return 0;
    c = at(t, b) == sep ? digits(t, b + 1) : b;
    if (a - i == 4 && sep == '-') {
        if (b != a + 3 || c != b + 3)
            return 0;
        d = value(t, b + 1, c);
        m = value(t, a + 1, b);
        from = i;
        to = a;
        end = c;
    } else {
        if (a - i > 2 || b - a > 3 || at(t, b) != sep || (sep == '-' && c != b + 5))
            return 0;
        d = value(t, i, a);
        m = value(t, a + 1, b);
        end = b + 1;
        if (c == b + 5 || (c == b + 3 && sep == '.')) {
            from = b + 1;
            to = end = c;
        } else if (c != b + 1 || sep != '.') {
            return 0;
        }
    }
    if (d < 1 || d > 31 || m < 1 || m > 12 || is_letter(at(t, end)) ||
        ((at(t, end) == '.' || at(t, end) == '-' || at(t, end) == '/') && is_digit(at(t, end + 1))))
        return 0;
    word_before(t, i, w);
    if (from == to && w[0] == '\0' && i > 0 && t->in[i - 1] == ' ' && i > 1 && t->in[i - 2] == '.')
        word_before(t, i - 2, w);
    if (from == to && among(w, NOT_AFTER, COUNT(NOT_AFTER)))
        return 0;
    say_ordinal(t, d, ending(t, i, MASC));
    say(t, " ");
    say(t, MONTHS[m]);
    if (from != to) {
        say(t, " ");
        put(t, t->in + from, to - from);
    } else {
        /* its last point ends the sentence as well, before nothing or a new line */
        for (c = end; at(t, c) == ' '; c++)
            ;
        if (c >= t->len || at(t, c) == 0 || at(t, c) == '\n' || at(t, c) == '\r')
            say(t, ".");
    }
    return end;
}

/* An ordinal at i, "3. Oktober" or "2.-4. Mai".  Its end, or 0. */
static uint32_t ordinal(Text *t, uint32_t i, const Number *n)
{
    static const char *const THE[] = {
        "der", "die", "das", "am", "beim", "dem", "den", "des", "im", "jeder", "jede", "jedes",
        "jeden", "jedem", "vom", "zum", "zur", "diese", "dieser", "dieses", "eine"
    };
    char w[WORD_ROOM];
    uint32_t j = n->end + 1, k;
    int kind;

    if (n->from != n->to || n->groups || !n->plain || n->value < 1 || n->value > 31 ||
        at(t, n->end) != '.')
        return 0;
    if (at(t, j) == '-' || at(t, j) == DASH) {          /* 2.-4. Mai */
        k = digits(t, j + 1);
        if (k == j + 1 || at(t, k) != '.' || at(t, k + 1) != ' ' ||
            (kind = numbered(t, k + 2)) == NONE)
            return 0;
        say_ordinal(t, n->value, ending(t, i, kind));
        say(t, " bis ");
        return j + 1;
    }
    if (at(t, j) != ' ')
        return 0;
    kind = numbered(t, j + 1);
    if (kind == NONE) {                                 /* 2. bis 4. Mai */
        k = word_at(t, j + 1, w, 0);
        if (k != 0 && (strcmp(w, "bis") == 0 || strcmp(w, "und") == 0 || strcmp(w, "oder") == 0)
                && at(t, j + 1 + k) == ' ') {
            uint32_t a = j + 2 + k, b = digits(t, a);

            if (b > a && at(t, b) == '.' && at(t, b + 1) == ' ')
                kind = numbered(t, b + 2);
        }
    }
    if (kind == NONE) {
        /* any other noun, after an article: "die 3. Wahl", "der 2. Mann" */
        word_before(t, i, w);
        if (!is_upper(at(t, j + 1)) || !among(w, THE, COUNT(THE)))
            return 0;
        word_at(t, j + 1, w, 0);
        kind = gender(w);
    }
    say_ordinal(t, n->value, ending(t, i, kind));
    return j;
}

/* ---- money, units ------------------------------------------------------------- */

typedef struct Money {
    const char *is, *one, *cent;
} Money;

static const Money MONEY[] = {
    { "\200", "Euro", "Cent" }, { "$", "Dollar", "Cent" }, { "\243", "Pfund", "Pence" },
    { "\245", "Yen", NULL }, { "EUR", "Euro", "Cent" }, { "USD", "Dollar", "Cent" },
    { "US$", "Dollar", "Cent" }, { "GBP", "Pfund", "Pence" }, { "CHF", "Franken", "Rappen" },
    { "DM", "Mark", "Pfennig" }, { "Euro", "Euro", "Cent" }, { "Dollar", "Dollar", "Cent" },
    { "Franken", "Franken", "Rappen" }
};

static const Money *money_at(const Text *t, uint32_t i, uint32_t *end)
{
    int k;

    for (k = 0; k < COUNT(MONEY); k++) {
        uint32_t n = (uint32_t)strlen(MONEY[k].is);

        if (i + n <= t->len && memcmp(t->in + i, MONEY[k].is, n) == 0 &&
            !(is_letter(t->in[i + n - 1]) && is_letter(at(t, i + n)))) {
            *end = i + n;
            return &MONEY[k];
        }
    }
    return NULL;
}

/* A sum with its sign on either side of it: "5,50 \200", "$5.25", "5,- \200".  Its end, or 0. */
static uint32_t sum(Text *t, uint32_t i)
{
    Number n;
    const Money *m;
    uint32_t j = i, end = 0, cents = 0;
    int whole = 1;

    m = money_at(t, i, &j);
    if (m != NULL)
        j = gap(t, j);
    if (!number(t, j, &n) || !n.plain)
        return 0;
    end = n.end;
    if (n.from != n.to) {
        whole = n.to - n.from == 2;
        cents = value(t, n.from, n.from + 2 < n.to ? n.from + 2 : n.to);
    } else if (at(t, end) == '.' && digits(t, end + 1) == end + 3 &&
               !(at(t, end + 3) == '.' && is_digit(at(t, end + 4)))) {
        cents = value(t, end + 1, end + 3);             /* 5.25 */
        end += 3;
    } else if (at(t, end) == ',' && at(t, end + 1) == '-') {
        for (end++; at(t, end) == '-'; end++)
            ;
    }
    if (m == NULL) {
        uint32_t after;

        m = money_at(t, gap(t, end), &after);
        if (m == NULL)
            return 0;
        end = after;
    }
    if (!whole || (cents != 0 && m->cent == NULL)) {
        say_all(t, &n, j, "ein");
        say(t, " ");
        say(t, m->one);
        return end;
    }
    if (n.value != 0 || cents == 0) {
        if (n.value == 0)
            say(t, "null");
        else
            say_count(t, n.value, "ein");
        say(t, " ");
        say(t, m->one);
        if (cents != 0) {
            say(t, " ");
            say_value(t, cents, "eins");
        }
    } else {
        say_value(t, cents, "ein");
        say(t, " ");
        say(t, m->cent);
    }
    return end;
}

typedef struct Unit {
    const char *is, *one, *many;        /* many is NULL where it is the same */
    int fem;
} Unit;

/* Those that the engine does not know.  Capitals and small letters count. */
static const Unit MEASURES[] = {
    { "\260C", "Grad Celsius", NULL, 0 }, { "\260F", "Grad Fahrenheit", NULL, 0 },
    { "\260", "Grad", NULL, 0 }, { "\211", "Promille", NULL, 0 },
    { "km\262", "Quadratkilometer", NULL, 0 }, { "m\262", "Quadratmeter", NULL, 0 },
    { "cm\262", "Quadratzentimeter", NULL, 0 }, { "mm\262", "Quadratmillimeter", NULL, 0 },
    { "m\263", "Kubikmeter", NULL, 0 }, { "cm\263", "Kubikzentimeter", NULL, 0 },
    { "km\263", "Kubikkilometer", NULL, 0 }, { "qm", "Quadratmeter", NULL, 0 },
    { "qkm", "Quadratkilometer", NULL, 0 }, { "ccm", "Kubikzentimeter", NULL, 0 },
    { "m", "Meter", NULL, 0 }, { "dm", "Dezimeter", NULL, 0 }, { "nm", "Nanometer", NULL, 0 },
    { "\265m", "Mikrometer", NULL, 0 }, { "g", "Gramm", NULL, 0 }, { "\265g", "Mikrogramm", NULL, 0 },
    { "t", "Tonne", "Tonnen", 1 }, { "l", "Liter", NULL, 0 }, { "dl", "Deziliter", NULL, 0 },
    { "cl", "Zentiliter", NULL, 0 }, { "h", "Stunde", "Stunden", 1 },
    { "min", "Minute", "Minuten", 1 }, { "s", "Sekunde", "Sekunden", 1 },
    { "ms", "Millisekunde", "Millisekunden", 1 }, { "V", "Volt", NULL, 0 },
    { "kV", "Kilovolt", NULL, 0 }, { "mV", "Millivolt", NULL, 0 }, { "W", "Watt", NULL, 0 },
    { "kW", "Kilowatt", NULL, 0 }, { "MW", "Megawatt", NULL, 0 }, { "GW", "Gigawatt", NULL, 0 },
    { "Wh", "Wattstunde", "Wattstunden", 1 }, { "kWh", "Kilowattstunde", "Kilowattstunden", 1 },
    { "MWh", "Megawattstunde", "Megawattstunden", 1 }, { "mA", "Milliampere", NULL, 0 },
    { "mAh", "Milliamperestunde", "Milliamperestunden", 1 }, { "dB", "Dezibel", NULL, 0 },
    { "kHz", "Kilohertz", NULL, 0 }, { "MHz", "Megahertz", NULL, 0 }, { "GHz", "Gigahertz", NULL, 0 },
    { "kB", "Kilobyte", NULL, 0 }, { "KB", "Kilobyte", NULL, 0 }, { "MB", "Megabyte", NULL, 0 },
    { "GB", "Gigabyte", NULL, 0 }, { "TB", "Terabyte", NULL, 0 }, { "KiB", "Kibibyte", NULL, 0 },
    { "MiB", "Mebibyte", NULL, 0 }, { "GiB", "Gibibyte", NULL, 0 },
    { "kbit", "Kilobit", NULL, 0 }, { "Mbit", "Megabit", NULL, 0 }, { "Gbit", "Gigabit", NULL, 0 },
    { "kbit/s", "Kilobit pro Sekunde", NULL, 0 }, { "Mbit/s", "Megabit pro Sekunde", NULL, 0 },
    { "Gbit/s", "Gigabit pro Sekunde", NULL, 0 }, { "MB/s", "Megabyte pro Sekunde", NULL, 0 },
    { "KB/s", "Kilobyte pro Sekunde", NULL, 0 }, { "kB/s", "Kilobyte pro Sekunde", NULL, 0 },
    { "GB/s", "Gigabyte pro Sekunde", NULL, 0 }, { "px", "Pixel", NULL, 0 },
    { "kcal", "Kilokalorie", "Kilokalorien", 1 }, { "kJ", "Kilojoule", NULL, 0 },
    { "hPa", "Hektopascal", NULL, 0 }, { "ct", "Cent", NULL, 0 }, { "Stk", "St\374ck", NULL, 0 },
    { "Tsd", "Tausend", NULL, 0 }
};

static const Unit *unit_at(const Text *t, uint32_t i, uint32_t *end)
{
    const Unit *best = NULL;
    uint32_t most = 0;
    int k;

    for (k = 0; k < COUNT(MEASURES); k++) {
        uint32_t n = (uint32_t)strlen(MEASURES[k].is);
        uint8_t c;

        if (n <= most || i + n > t->len || memcmp(t->in + i, MEASURES[k].is, n) != 0)
            continue;
        c = at(t, i + n);
        if (is_letter(c) || is_digit(c) || c == 0xb2 || c == 0xb3)
            continue;
        /* "km/h" and "m/s" are the engine's; "g-Moll" and "s." are no units */
        if (c == '/' && n < 3 && is_letter(at(t, i + n + 1)))
            continue;
        if (n == 1 && (c == '-' || c == '\'' || (c == '.' && is_letter(at(t, gap(t, i + n + 1))) &&
                                                 !is_upper(at(t, gap(t, i + n + 1))))))
            continue;
        best = &MEASURES[k];
        most = n;
    }
    if (best != NULL) {
        *end = i + most;
        if (at(t, *end) == '.' && (strcmp(best->is, "Tsd") == 0 || strcmp(best->is, "Stk") == 0))
            ++*end;
    }
    return best;
}

/* ---- the rest that begins with a figure --------------------------------------------- */

/* Figures with points between them, "1.2.3".  Its end, or 0. */
static uint32_t with_points(Text *t, uint32_t i)
{
    static const char *const TIMES[] = { "um", "ab", "gegen", "bis", "von", "seit", "vor", "nach" };
    char w[WORD_ROOM];
    uint32_t j = digits(t, i), k, parts = 1;

    for (k = j; at(t, k) == '.' && is_digit(at(t, k + 1)); parts++)
        k = digits(t, k + 1);
    if (parts == 1)
        return 0;
    if (parts == 2 && k == j + 3 && j - i <= 2 && value(t, i, j) <= 24 && value(t, j + 1, k) < 60) {
        word_at(t, gap(t, k), w, 0);                    /* 14.30 Uhr */
        if (strcmp(w, "uhr") == 0)
            return 0;
        word_before(t, i, w);
        if (among(w, TIMES, COUNT(TIMES)))
            return 0;
    }
    for (;;) {
        if (j == i + 1 && t->in[i] == '1')
            say(t, "eins");
        else
            put(t, t->in + i, j - i);
        if (j == k)
            return k;
        say(t, " Punkt ");
        i = j + 1;
        j = digits(t, i);
    }
}

/* The number at i and what belongs to it.  Returns where to go on, or 0 to leave it alone. */
static uint32_t say_as_number(Text *t, uint32_t i)
{
    Number n, m;
    const Unit *u;
    uint32_t j, end;
    uint8_t c;

    if ((j = date(t, i)) != 0)
        return j;
    if (!number(t, i, &n))
        return 0;
    if ((j = sum(t, i)) != 0)
        return j;
    if (n.groups == 0 && n.from == n.to && (j = with_points(t, i)) != 0)
        return j;
    if ((j = ordinal(t, i, &n)) != 0)
        return j;
    end = n.end;
    c = at(t, end);
    if (!n.plain) {
        /* a telephone number, whose stroke is only there to be seen */
        if (c == '/' && is_digit(at(t, end + 1)) && t->in[i] == '0' && end - i > 2) {
            put(t, t->in + i, end - i);
            say(t, " ");
            return end + 1;
        }
        if (n.from == n.to)
            return 0;
    }
    j = gap(t, end);
    if ((at(t, j) == '%') && at(t, j + 1) == 'i' && at(t, j + 2) == 'g') {
        say_all(t, &n, i, "ein");
        say(t, " prozent");
        return j + 1;
    }
    u = unit_at(t, j, &j);
    if (u != NULL) {
        int one = n.value == 1 && n.from == n.to;

        say_all(t, &n, i, u->fem ? "eine" : "ein");
        say(t, " ");
        say(t, one || u->many == NULL ? u->one : u->many);
        return j;
    }
    if (is_letter(c) || (c == ':' && is_digit(at(t, end + 1)))) {
        /* a score has one figure after its colon, and a time two */
        if (c == ':' && n.from == n.to && digits(t, end + 1) == end + 2 && at(t, end + 2) != ':') {
            say_all(t, &n, i, "eins");
            say(t, " zu ");
            return end + 1;
        }
        if (c == ':' && n.plain && n.value == 0 && digits(t, end + 1) == end + 3) {
            say(t, "null Uhr ");
            return end + 1;
        }
        if ((c == 'x' || c == 'X') && !is_letter(at(t, end + 1))) {
            say_all(t, &n, i, "ein");
            say(t, " mal");
            if (is_digit(at(t, end + 1)))
                say(t, " ");
            return end + 1;
        }
        return 0;
    }
    if (c == '/' && is_digit(at(t, end + 1)))
        return 0;                               /* a fraction, or two years */
    if (c == '-' || c == DASH || (c == ' ' && at(t, end + 1) == DASH && at(t, end + 2) == ' ')) {
        uint32_t k = c == ' ' ? end + 3 : end + 1;

        /* from one to another, but not in a telephone number or a sum */
        if (n.plain && number(t, k, &m) && m.plain && m.value > n.value && m.value < 10000 &&
            at(t, m.end) != '-' && at(t, m.end) != '/' && !is_letter(at(t, m.end)) &&
            !(at(t, m.end) == '.' && is_digit(at(t, m.end + 1)))) {
            say_all(t, &n, i, "eins");
            say(t, " bis ");
            return k;
        }
        if (is_letter(at(t, end + 1)) || c == '-')
            return 0;
    }
    if (at(t, j) == 0xbd) {
        say_all(t, &n, i, "ein");
        say(t, " einhalb");
        return j + 1;
    }
    if (n.from != n.to || n.value == 0) {
        say_all(t, &n, i, "eins");
        return end;
    }
    if (n.value % 100 == 1 || n.value >= 1000000 || (n.groups && n.value < 2000)) {
        const char *one = n.value % 100 == 1 ? one_of(t, i, end) : "ein";

        if (!n.groups && n.value > 100 && n.value < 1000000 && one[3] != 's' && one[0] == 'e') {
            put(t, t->in + i, end - i);         /* 201 pages: the engine's "ein" is right */
            return end;
        }
        say_all(t, &n, i, one);
        return end;
    }
    put(t, t->in + i, end - i);
    return end;
}

/* ---- words --------------------------------------------------------------------- */

typedef struct Short {
    const char *is, *as;
    char next;                  /* '0' a number must follow, 'A' a capital, or 0 */
} Short;

/* As it is written, but for its last point.  The first letter can be a capital. */
static const Short SHORT[] = {
    { "u. a", "unter anderem", 0 }, { "u.a", "unter anderem", 0 },
    { "o. \304", "oder \304hnliches", 0 }, { "o.\304", "oder \304hnliches", 0 },
    { "o. \344", "oder \344hnlich", 0 }, { "o.\344", "oder \344hnlich", 0 },
    { "u. \304", "und \304hnliches", 0 }, { "u.\304", "und \304hnliches", 0 },
    { "i. d. R", "in der Regel", 0 }, { "i.d.R", "in der Regel", 0 },
    { "z. T", "zum Teil", 0 }, { "z.T", "zum Teil", 0 }, { "z. Zt", "zur Zeit", 0 },
    { "z.Zt", "zur Zeit", 0 }, { "z. Hd", "zu H\344nden", 0 }, { "z.Hd", "zu H\344nden", 0 },
    { "d. h", "das hei\337t", 0 }, { "u. U", "unter Umst\344nden", 0 },
    { "u.U", "unter Umst\344nden", 0 }, { "s. o", "siehe oben", 0 }, { "s.o", "siehe oben", 0 },
    { "s. u", "siehe unten", 0 }, { "s.u", "siehe unten", 0 }, { "m. E", "meines Erachtens", 0 },
    { "m.E", "meines Erachtens", 0 }, { "v. a", "vor allem", 0 }, { "v.a", "vor allem", 0 },
    { "v. Chr", "vor Christus", 0 }, { "v.Chr", "vor Christus", 0 },
    { "n. Chr", "nach Christus", 0 }, { "n.Chr", "nach Christus", 0 },
    { "e. V", "E V", 0 }, { "e.V", "E V", 0 }, { "zzgl", "zuz\374glich", 0 },
    { "MwSt", "Mehrwertsteuer", 0 }, { "Mwst", "Mehrwertsteuer", 0 }, { "max", "maximal", 0 },
    { "min", "mindestens", '0' }, { "Abb", "Abbildung", '0' }, { "Abs", "Absatz", '0' },
    { "Art", "Artikel", '0' }, { "Bd", "Band", '0' }, { "Hrsg", "Herausgeber", 0 },
    { "gest", "gestorben", '0' }, { "Tab", "Tabelle", '0' }, { "Mio", "Millionen", 0 },
    { "Mrd", "Milliarden", 0 }, { "Tsd", "Tausend", 0 }, { "bspw", "beispielsweise", 0 },
    { "insb", "insbesondere", 0 }, { "mind", "mindestens", 0 }, { "vgl", "vergleiche", 0 },
    { "ugs", "umgangssprachlich", 0 }, { "engl", "englisch", 0 }, { "dt", "deutsch", 0 },
    { "ff", "folgende", 0 }, { "Hptst", "Hauptstadt", 0 }, { "Jhd", "Jahrhundert", 0 },
    { "Jhdt", "Jahrhundert", 0 }, { "Jan", "Januar", '0' }, { "Feb", "Februar", '0' },
    { "Apr", "April", '0' }, { "Aug", "August", '0' }, { "Sep", "September", '0' },
    { "Sept", "September", '0' }, { "Okt", "Oktober", '0' }, { "Nov", "November", '0' },
    { "Dez", "Dezember", '0' }, { "St", "Sankt", 'A' }, { "Std", "Stunden", 0 }
};

/* A word that is cut short and has a point.  Returns its end, or 0. */
static uint32_t shortened(Text *t, uint32_t i)
{
    int k;

    for (k = 0; k < COUNT(SHORT); k++) {
        const char *is = SHORT[k].is;
        uint32_t n = (uint32_t)strlen(is), next;

        if (i + n >= t->len || at(t, i + n) != '.' ||
            memcmp(t->in + i + 1, is + 1, n - 1) != 0 ||
            (t->in[i] != (uint8_t)is[0] && small(t->in[i]) != (uint8_t)is[0]))
            continue;
        next = i + n + 1;
        while (is_space(at(t, next)))
            next++;
        if (SHORT[k].next == '0' && !is_digit(at(t, next)))
            continue;
        if (SHORT[k].next == 'A' && !is_upper(at(t, next)))
            continue;
        say(t, SHORT[k].as);
        /* the point ends the sentence as well, if nothing comes after it on its line */
        for (next = i + n + 1; at(t, next) == ' '; next++)
            ;
        return next >= t->len || at(t, next) == '\n' || at(t, next) == '\r' ? i + n : i + n + 1;
    }
    return 0;
}

/*
 * Words of up to three letters, which the engine spells when they are in capitals, as it does
 * initials.  Those of the second list can be initials, and are words only beside another word
 * in capitals.
 */
static const char *const IN_CAPITALS[] = {
    "ab", "ach", "als", "alt", "am", "an", "arm", "art", "auf", "aus", "bei", "bin", "bis", "da",
    "das", "dem", "den", "der", "des", "die", "dir", "du", "ehe", "eis", "elf", "er",
    "f\374r", "gab", "gar", "geh", "gib", "gut", "hab", "hat", "hin", "hof", "ich", "ihm",
    "ihn", "ihr", "im", "ist", "ja", "je", "kam", "lag", "lob", "mai", "mal", "man", "mir",
    "mit", "mut", "nah", "neu", "nie", "nun", "nur", "ob", "oft", "oh", "ohr", "oma", "opa",
    "ort", "rat", "rot", "ruf", "sag", "sah", "see", "sei", "sie", "so", "tag", "tat", "tee",
    "tod", "tor", "tot", "tun", "tut", "t\374r", "uhr", "um", "uns", "vom", "von", "vor", "war",
    "was", "weg", "wem", "wen", "wer", "wie", "wir", "wo", "zog", "zu", "zug", "zum", "zur",
    "\366l", "\374b"
};
static const char *const OR_INITIALS[] = {
    "bad", "bar", "bus", "ei", "ein", "es", "eva", "hut", "in", "kuh", "los", "not", "rad",
    "reh", "tal", "tip", "und", "ums", "w\344r", "z\344h", "gel", "nix", "not"
};

static int in_capitals(const Text *t, uint32_t i, uint32_t end)
{
    for (; i < end; i++)
        if (!is_upper(t->in[i]))
            return 0;
    return 1;
}

static int is_shouted(const Text *t, uint32_t i, uint32_t n, const char *small_one)
{
    uint32_t a = i, b = i + n;

    if (n > 3 || !in_capitals(t, i, i + n))
        return 0;
    if (among(small_one, IN_CAPITALS, COUNT(IN_CAPITALS)))
        return at(t, i + n) != '.' || !is_upper(at(t, i + n + 1));
    if (!among(small_one, OR_INITIALS, COUNT(OR_INITIALS)))
        return 0;
    if (at(t, b) == ' ' && letters(t, b + 1) > b + 2 && in_capitals(t, b + 1, letters(t, b + 1)))
        return 1;
    if (a < 3 || t->in[a - 1] != ' ')
        return 0;
    for (b = --a; a > 0 && is_letter(t->in[a - 1]); a--)
        ;
    return b > a + 1 && in_capitals(t, a, b);
}

/* The value of a Roman numeral under 40 from i to end, or 0. */
static uint32_t roman(const Text *t, uint32_t i, uint32_t end)
{
    static const char *const ONES[] = {
        "", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX"
    };
    uint32_t v = 0;
    int k;

    if (end <= i || end - i > 7)
        return 0;
    while (i < end && t->in[i] == 'X' && v < 30) {
        v += 10;
        i++;
    }
    for (k = 0; k < 10; k++)
        if (strlen(ONES[k]) == end - i && memcmp(t->in + i, ONES[k], end - i) == 0)
            return v + (uint32_t)k;
    return 0;
}

/* A Roman numeral: of a king, "Ludwig XIV.", of a war, "II. Weltkrieg", or a plain one,
 * "Kapitel IV".  Returns its end, or 0. */
static uint32_t in_roman(Text *t, uint32_t i, uint32_t n)
{
    static const char *const KINGS[] = {
        "alexander", "alfons", "august", "benedikt", "christian", "elisabeth", "ferdinand",
        "franz", "friedrich", "georg", "gregor", "gustav", "heinrich", "innozenz", "iwan",
        "jakob", "johannes", "joseph", "josef", "karl", "katharina", "konrad", "leo", "leopold",
        "ludwig", "margarethe", "maximilian", "napoleon", "nikolaus", "otto", "paul", "peter",
        "philipp", "pius", "rudolf", "ramses", "richard", "urban", "wilhelm"
    };
    static const char *const FROM[] = {
        "von", "mit", "unter", "bei", "zu", "nach", "k\366nig", "kaiser", "papst"
    };
    char w[WORD_ROOM];
    uint32_t v = roman(t, i, i + n), a, next;
    size_t k;
    int kind;

    if (v == 0)
        return 0;
    if (at(t, i + n) == '.' && at(t, i + n + 1) == ' ' && v < 32 &&
        (kind = numbered(t, i + n + 2)) != NONE) {
        say_ordinal(t, v, ending(t, i, kind));
        return i + n + 1;
    }
    a = word_before(t, i, w);
    k = strlen(w);
    if (k > 0 && a < i && v < 32) {
        int of = 0;

        if (!among(w, KINGS, COUNT(KINGS)) && w[k - 1] == 's') {
            w[k - 1] = '\0';
            of = 1;
        }
        if (among(w, KINGS, COUNT(KINGS))) {
            int she = strcmp(w, "elisabeth") == 0 || strcmp(w, "katharina") == 0 ||
                      strcmp(w, "margarethe") == 0;

            while (!of && a > 0) {
                a = word_before(t, a, w);
                if (w[0] == '\0' || !among(w, FROM, COUNT(FROM)))
                    break;
                if (strcmp(w, "k\366nig") != 0 && strcmp(w, "kaiser") != 0 &&
                    strcmp(w, "papst") != 0) {
                    of = 2;
                    break;
                }
            }
            say(t, she ? "die " : of == 1 ? "des " : of == 2 ? "dem " : "der ");
            say_ordinal(t, v, of && !she ? "en" : "e");
            if (at(t, i + n) != '.')
                return i + n;
            next = i + n + 1;
            while (is_space(at(t, next)))
                next++;
            return next >= t->len || is_upper(at(t, next)) ? i + n : i + n + 1;
        }
        if (of)
            w[k - 1] = 's';
        if (among(w, LABELS, COUNT(LABELS))) {
            say_value(t, v, "eins");
            return i + n;
        }
    }
    /* by itself only what is no word and no initials: "XX" and "IX" are names as well */
    if (n < 2 || t->in[i + n - 1] == 'X')
        return 0;
    say_value(t, v, "eins");
    return i + n;
}

/* The word at i.  Returns its end, or 0 to leave it as it is. */
static uint32_t word(Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    uint32_t j, n;

    if ((j = shortened(t, i)) != 0)
        return j;
    n = word_at(t, i, w, 0);
    if (n == 0)
        return 0;
    if (strchr("IVX", t->in[i]) != NULL && (j = in_roman(t, i, n)) != 0)
        return j;
    if (n > 1 && is_shouted(t, i, n, w)) {
        say(t, w);
        return i + n;
    }
    return 0;
}

/* A point in an address or the name of a file, and the part after it.  Its end, or 0. */
static uint32_t dotted(Text *t, uint32_t i)
{
    static const char *const SAID[] = { "com", "org", "net", "bat", "zip", "bin", "log", "tar", "biz" };
    static const char *const AS[] = { "komm", "org", "nett", "b\344tt", "sipp", "binn", "log", "tahr", "bis" };
    char w[WORD_ROOM];
    uint32_t a = i, n;
    int k;

    while (a > 0 && (is_letter(t->in[a - 1]) || is_digit(t->in[a - 1])))
        a--;
    n = word_at(t, i + 1, w, 0);
    if (is_digit(at(t, i + 1)) && is_letter(t->in[i - 1]) && i - a > 1) {
        say(t, " Punkt ");
        return i + 1;
    }
    /* one letter on each side is an abbreviation, and a capital a sentence without its space */
    if (n == 0 || (n < 2 && i - a < 2) || is_upper(at(t, i + 1)) ||
        (i - a < 2 && at(t, i + 1 + n) == '.' && n < 2))
        return 0;
    say(t, " Punkt ");
    if (is_digit(at(t, i + 1 + n)))
        return i + 1;
    for (k = 0; k < COUNT(SAID); k++)
        if (strcmp(w, SAID[k]) == 0) {
            say(t, AS[k]);
            return i + 1 + n;
        }
    if (n > 3)
        return i + 1;
    for (a = 0; a < n; a++) {                   /* "de", "pdf": spelled */
        char c = (char)(is_upper((uint8_t)w[a]) || !is_letter((uint8_t)w[a]) || (uint8_t)w[a] > 0xdf
                            ? w[a] : w[a] - 0x20);

        if ((uint8_t)w[a] == 0xdf)
            c = w[a];
        if (a > 0)
            say(t, " ");
        put(t, &c, 1);
    }
    return i + 1 + n;
}

/* ---- the text ------------------------------------------------------------------- */

/* The text with all of it written out, and how long it is; `out` may be NULL. */
uint32_t tv_de_symbols(const char *in, uint32_t len, char *out)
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
            if ((begins || was) && before != ',' && !(before == '.' && i > 1 && is_digit(t.in[i - 2])))
                j = say_as_number(&t, i);
            counting = j != 0;
            if (j == 0) {
                j = digits(&t, i);
                put(&t, in + i, j - i);
            }
        } else if (was && (c == 'x' || c == 'X' || c == 0xd7) && is_digit(at(&t, gap(&t, i + 1)))) {
            say(&t, before == ' ' ? "mal " : " mal ");  /* 50 cm x 20 cm, 1920x1080 */
            i = gap(&t, i + 1);
            before = ' ';
            continue;
        } else if (c == '.' && i > 0 && !begins) {
            j = dotted(&t, i);
        } else if (c == '@' && !begins && is_letter(at(&t, i + 1))) {
            say(&t, " \344t ");
            j = i + 1;
            before = ' ';
            i = j;
            continue;
        } else if (begins && money_at(&t, i, &end) != NULL) {
            j = sum(&t, i);
            if (j == 0 && (c == EURO || c == 0xa3)) {
                say(&t, before == 0 || is_space(before) ? "" : " ");
                say(&t, c == EURO ? "Euro" : "Pfund");
                j = i + 1;
            }
        } else if ((c == EURO || c == 0xa3) && is_digit(before) == 0) {
            say(&t, c == EURO ? " Euro" : " Pfund");
            j = i + 1;
        }
        if (j == 0 && is_letter(c)) {
            if (begins)
                j = word(&t, i);
            if (j == 0) {
                j = letters(&t, i);
                put(&t, in + i, j - i);
            }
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
