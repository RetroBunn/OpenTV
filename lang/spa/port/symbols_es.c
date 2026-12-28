/*
 * What the Spanish engine reads wrong, written out before it sees the text
 * (OpenTV, TVTTS_EXT_WORDS).
 *
 * Its letter rules are good, and so are its numbers where they stand alone.  What goes wrong
 * is around them:
 *
 *   - "1,000" was "uno", and "12,500" twelve and a comma, which is how Mexico and Central
 *     America write a thousand; "3.14" was fourteen minutes past three, and "$5.25" pesos at
 *     25 past five;
 *   - "3/12/2026" was a fraction, and "28-12-2026" two subtractions;
 *   - a number did not agree with what it counts: "uno archivo", "veintiuno a\361os" and
 *     "doscientos p\341ginas";
 *   - the euro sign, degrees, and most units were left out or spelled;
 *   - "p\341g. 5" was "pag", a pause and five, and "1er" and "2do" were numbers and letters;
 *   - Y by itself is the word for "and", and sounds as I does, so it could not be told
 *     from it in a word that is spelled;
 *   - V by itself was "cero", in "Carlos V" and in "Ctrl+V";
 *   - short words in capitals were spelled, "LA CASA DE MI T\315O" with four letters in it;
 *   - initials with their points, "O.N.U.", were passed over at the end of a text;
 *   - and foreign words were read as if they were Spanish.  Those are in a list,
 *     lang/spa/data/es_words.txt, each with a spelling that Spanish reads right.
 *
 * Everything is in cp1252: 0x80 is the euro sign, 0xb0 a degree, 0xba and 0xaa the ordinals.
 */
#include <string.h>

#include "symbols_es.h"

typedef struct {
    const char *word;           /* small letters; or capitals, for a word only in capitals */
    const char *as;
} TvWord;

#include "../data/es_words.h"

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

/* ---- numbers as words ----------------------------------------------------- */

/* What a number is said with: nothing, or a noun of either gender. */
enum { BARE, MASC, FEM };

static const char *const UNITS[] = {
    "", "uno", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve", "diez",
    "once", "doce", "trece", "catorce", "quince", "diecis\351is", "diecisiete", "dieciocho",
    "diecinueve", "veinte", "veintiuno", "veintid\363s", "veintitr\351s", "veinticuatro",
    "veinticinco", "veintis\351is", "veintisiete", "veintiocho", "veintinueve"
};
static const char *const TENS[] = {
    "", "", "", "treinta", "cuarenta", "cincuenta", "sesenta", "setenta", "ochenta", "noventa"
};
static const char *const HUNDREDS[] = {
    "", "ciento", "doscient", "trescient", "cuatrocient", "quinient", "seiscient",
    "setecient", "ochocient", "novecient"
};

static void say_under_1000(Text *t, uint32_t v, int with)
{
    uint32_t h = v / 100, r = v % 100;

    if (v == 100) {
        say(t, "cien");
        return;
    }
    if (h != 0) {
        say(t, HUNDREDS[h]);
        if (h > 1)
            say(t, with == FEM ? "as" : "os");
        if (r != 0)
            say(t, " ");
    }
    if (r >= 30) {
        say(t, TENS[r / 10]);
        r %= 10;
        if (r != 0)
            say(t, " y ");
    }
    if (r == 0)
        return;
    if (r == 1 && with != BARE)
        say(t, with == FEM ? "una" : "un");
    else if (r == 21 && with != BARE)
        say(t, with == FEM ? "veintiuna" : "veinti\372n");
    else
        say(t, UNITS[r]);
}

/* A number under a thousand million, agreeing with what it counts. */
static void say_number(Text *t, uint32_t v, int with)
{
    uint32_t m = v / 1000000, k = v / 1000 % 1000, r = v % 1000;

    if (v == 0) {
        say(t, "cero");
        return;
    }
    if (m != 0) {
        if (m >= 1000) {
            if (m / 1000 > 1) {
                say_under_1000(t, m / 1000, MASC);
                say(t, " ");
            }
            say(t, m % 1000 ? "mil " : "mil");
        }
        if (m % 1000)
            say_under_1000(t, m % 1000, MASC);
        say(t, m == 1 ? " mill\363n" : " millones");
        if (k != 0 || r != 0)
            say(t, " ");
    }
    if (k != 0) {
        if (k > 1) {
            say_under_1000(t, k, with == FEM ? FEM : MASC);
            say(t, " ");
        }
        say(t, "mil");
        if (r != 0)
            say(t, " ");
    }
    if (r != 0)
        say_under_1000(t, r, with);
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
 * and so they are after a point: "1,250.50" and "1.250,50" are the same sum.  "0,125" is not.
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

/* The figures after the point: a number up to three of them, and one by one past that. */
static void say_fraction(Text *t, const Number *n)
{
    uint32_t i = n->from, v = 0;

    say(t, n->point == ',' ? " coma" : " punto");
    while (i < n->to && t->in[i] == '0') {
        say(t, " cero");
        i++;
    }
    if (i == n->to)
        return;
    say(t, " ");
    if (n->to - i > 3) {
        for (; i < n->to; i++) {
            put(t, t->in + i, 1);
            if (i + 1 < n->to)
                say(t, " ");
        }
        return;
    }
    for (; i < n->to; i++)
        v = v * 10 + (uint32_t)(t->in[i] - '0');
    say_number(t, v, BARE);
}

static void say_all(Text *t, const Number *n, int with)
{
    say_number(t, n->value, n->point ? BARE : with);
    if (n->point)
        say_fraction(t, n);
}

/* ---- what is counted ------------------------------------------------------- */

/* What follows a number and is not what it counts. */
static const char *const NOT_NOUNS[] = {
    "a", "al", "ante", "antes", "aqu\355", "bajo", "como", "con", "contra", "cuando", "da", "de",
    "del", "desde", "despu\351s", "donde", "dos", "durante", "e", "el", "ella", "ellos", "en",
    "entonces", "entre", "era", "es", "eso", "est\341", "est\341n", "este", "esto", "fue", "ha",
    "hace", "hacia", "han", "hasta", "hay", "la", "las", "le", "les", "lo", "los", "luego",
    "mas", "m\341s", "me", "menos", "mi", "mil", "mis", "mientras", "muy", "ni", "no", "nos", "o",
    "para", "pero", "por", "porque", "pues", "que", "qu\351", "se", "seg\372n", "seis", "ser",
    "si", "sin", "sobre", "son", "su", "sus", "tal", "tambi\351n", "te", "tiene", "tras", "tres",
    "tu", "tus", "u", "y", "ya", "coma", "punto", "entero", "enteros", "por ciento", "p\372blicos"
};
/* What a number names and does not count: "nivel 1". */
static const char *const NAMED[] = {
    "anexo", "apartado", "art\355culo", "bloque", "bot\363n", "canal", "cap\355tulo", "carril",
    "categor\355a", "clase", "columna", "control", "cuadro", "cuarto", "disco", "ejemplo",
    "ejercicio", "elemento", "episodio", "equipo", "escena", "escritorio", "etapa", "fase",
    "figura", "fila", "gr\341fico", "grado", "grupo", "habitaci\363n", "hoja", "imagen",
    "inciso", "jugador", "l\355nea", "lecci\363n", "libro", "lista", "lote", "mesa", "m\363dulo",
    "nivel", "nota", "n\372mero", "opci\363n", "p\341gina", "p\341rrafo", "parte", "paso",
    "pesta\361a", "piso", "planta", "pregunta", "puerta", "puerto", "punto", "ruta", "sala",
    "secci\363n", "semana", "semestre", "serie", "sesi\363n", "t\355tulo", "tabla", "tarea",
    "tema", "temporada", "tipo", "tomo", "torre", "unidad", "ventana", "versi\363n", "volumen",
    "windows", "word", "zona"
};
static const char *const FEMININE[] = {
    "apps", "aves", "bases", "calles", "c\341rceles", "clases", "claves", "crisis", "cruces",
    "especies", "flores", "fotos", "frases", "fuentes", "im\341genes", "jaulas", "leyes",
    "llaves", "luces", "manos", "motos", "mujeres", "narices", "naves", "noches", "nubes",
    "\363rdenes", "paredes", "partes", "pieles", "ra\355ces", "redes", "sales", "sedes",
    "se\361ales", "series", "suites", "tardes", "torres", "veces", "voces", "webs",
    "app", "base", "calle", "c\341rcel", "clase", "clave", "cruz", "especie", "flor", "foto",
    "frase", "fuente", "gente", "imagen", "ley", "llave", "luz", "mano", "moto", "mujer",
    "nariz", "nave", "noche", "nube", "orden", "pared", "parte", "piel", "ra\355z", "red",
    "sede", "se\361al", "serie", "suite", "tarde", "torre", "vez", "voz", "web"
};
static const char *const MASCULINE[] = {
    "d\355a", "mapa", "planeta", "cometa", "tranv\355a", "sof\341", "pijama", "gorila", "cura",
    "avi\363n", "aviones", "cami\363n", "camiones", "guion", "guiones", "mill\363n", "millones",
    "bill\363n", "billones", "sill\363n", "sillones",
    "\341rea", "aula", "arma", "\341guila", "alma", "ala", "hacha", "agua", "ave", "ama", "ancla"
};
/* Ending in S and single. */
static const char *const SINGLE[] = {
    "an\341lisis", "autob\372s", "bus", "campus", "mes", "pa\355s", "virus", "\363mnibus",
    "par\351ntesis", "\351nfasis", "atlas"
};

/* What the word at i is to a number before it: MASC, FEM, or BARE if it is not counted. */
static int counted(const Text *t, uint32_t i, uint32_t value)
{
    char w[WORD_ROOM], one[WORD_ROOM];
    size_t n = word_at(t, i, w, 0);
    int many;

    if (n < 2 || is_upper(at(t, i)) || among(w, NOT_NOUNS, COUNT(NOT_NOUNS)))
        return BARE;
    many = w[n - 1] == 's' && !among(w, SINGLE, COUNT(SINGLE));
    if (many != (value != 1))
        return BARE;
    memcpy(one, w, n + 1);
    if (many && n > 2)
        one[n - 1] = '\0';              /* "d\355as" without its S */
    if (among(w, FEMININE, COUNT(FEMININE)))
        return FEM;
    if (among(w, MASCULINE, COUNT(MASCULINE)))
        return MASC;
    if (many && (ends(w, "ciones") || ends(w, "siones") || ends(w, "giones") ||
                 ends(w, "dades") || ends(w, "tades") || ends(w, "tudes") || ends(w, "umbres")))
        return FEM;
    if (!many && (ends(w, "ci\363n") || ends(w, "si\363n") || ends(w, "gi\363n") ||
                  ends(w, "dad") || ends(w, "tad") || ends(w, "tud") || ends(w, "umbre")))
        return FEM;
    if (ends(one, "a")) {
        /* from Greek, and people of either gender */
        if (ends(one, "ema") || ends(one, "oma") || ends(one, "rama") || ends(one, "asma") ||
            ends(one, "igma") || ends(one, "ista") || ends(one, "auta") || ends(one, "crata") ||
            strcmp(one, "clima") == 0 || strcmp(one, "drama") == 0 ||
            strcmp(one, "atleta") == 0 || strcmp(one, "poeta") == 0)
            return strcmp(one, "crema") == 0 || strcmp(one, "broma") == 0 ||
                   strcmp(one, "goma") == 0 || strcmp(one, "rama") == 0 ||
                   strcmp(one, "lista") == 0 || strcmp(one, "vista") == 0 ||
                   strcmp(one, "pista") == 0 || strcmp(one, "revista") == 0 ||
                   strcmp(one, "entrevista") == 0 || strcmp(one, "yema") == 0 ||
                   strcmp(one, "coma") == 0 || strcmp(one, "paloma") == 0 ? FEM : MASC;
        if (many && (strcmp(one, "d\355a") == 0 || strcmp(one, "mapa") == 0 ||
                     strcmp(one, "planeta") == 0 || strcmp(one, "cometa") == 0 ||
                     strcmp(one, "tranv\355a") == 0 || strcmp(one, "pijama") == 0 ||
                     strcmp(one, "gorila") == 0 || strcmp(one, "polic\355a") == 0 ||
                     strcmp(one, "guardia") == 0))
            return MASC;
        return FEM;
    }
    return MASC;
}

/* Is the word before i one that a number names, as in "nivel 1"? */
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
    int gender;
} Unit;

static const Unit UNIT[] = {
    { "km\262", "kil\363metro cuadrado", "kil\363metros cuadrados", MASC },
    { "cm\262", "cent\355metro cuadrado", "cent\355metros cuadrados", MASC },
    { "m\262", "metro cuadrado", "metros cuadrados", MASC },
    { "cm\263", "cent\355metro c\372bico", "cent\355metros c\372bicos", MASC },
    { "m\263", "metro c\372bico", "metros c\372bicos", MASC },
    { "km", "kil\363metro", "kil\363metros", MASC },
    { "m", "metro", "metros", MASC },
    { "cm", "cent\355metro", "cent\355metros", MASC },
    { "mm", "mil\355metro", "mil\355metros", MASC },
    { "kg", "kilo", "kilos", MASC },
    { "g", "gramo", "gramos", MASC },
    { "gr", "gramo", "gramos", MASC },
    { "mg", "miligramo", "miligramos", MASC },
    { "l", "litro", "litros", MASC },
    { "L", "litro", "litros", MASC },
    { "ml", "mililitro", "mililitros", MASC },
    { "mL", "mililitro", "mililitros", MASC },
    { "lb", "libra", "libras", FEM },
    { "lbs", "libra", "libras", FEM },
    { "oz", "onza", "onzas", FEM },
    { "h", "hora", "horas", FEM },
    { "hs", "hora", "horas", FEM },
    { "hrs", "hora", "horas", FEM },
    { "min", "minuto", "minutos", MASC },
    { "s", "segundo", "segundos", MASC },
    { "seg", "segundo", "segundos", MASC },
    { "ms", "milisegundo", "milisegundos", MASC },
    { "KB", "kilob\341it", "kilob\341its", MASC },
    { "MB", "megab\341it", "megab\341its", MASC },
    { "GB", "gigab\341it", "gigab\341its", MASC },
    { "TB", "terab\341it", "terab\341its", MASC },
    { "Mbps", "megabit por segundo", "megabits por segundo", MASC },
    { "Hz", "hercio", "hercios", MASC },
    { "kHz", "kilohercio", "kilohercios", MASC },
    { "MHz", "megahercio", "megahercios", MASC },
    { "GHz", "gigahercio", "gigahercios", MASC },
    { "W", "vatio", "vatios", MASC },
    { "kW", "kilovatio", "kilovatios", MASC },
    { "V", "voltio", "voltios", MASC },
    { "dB", "decibel", "decibeles", MASC },
    { "px", "p\355xel", "p\355xeles", MASC },
    { "\260C", "grado cent\355grado", "grados cent\355grados", MASC },
    { "\260F", "grado Farenjeit", "grados Farenjeit", MASC },
    { "\260", "grado", "grados", MASC },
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
    const char *sign, *one, *many, *cent, *cents;
    int gender;
} Money;

static const Money MONEY[] = {
    { "US$", "d\363lar", "d\363lares", "centavo", "centavos", MASC },
    { "USD", "d\363lar", "d\363lares", "centavo", "centavos", MASC },
    { "MXN", "peso", "pesos", "centavo", "centavos", MASC },
    { "EUR", "euro", "euros", "c\351ntimo", "c\351ntimos", MASC },
    { "$", "peso", "pesos", "centavo", "centavos", MASC },
    { "\200", "euro", "euros", "c\351ntimo", "c\351ntimos", MASC },
    { "\243", "libra", "libras", "penique", "peniques", FEM },
    { "\245", "yen", "yenes", "", "", MASC },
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

/* "mil", "millones" or "mdp" after a sum, or a K or an M against it.  Returns its end. */
static uint32_t scale_at(const Text *t, uint32_t i, const char **scale)
{
    char w[WORD_ROOM];
    uint32_t j = gap(t, i), n;

    if ((at(t, i) == 'K' || at(t, i) == 'k' || at(t, i) == 'M') && !is_letter(at(t, i + 1)) &&
        !is_digit(at(t, i + 1))) {
        *scale = at(t, i) == 'M' ? "millones" : "mil";
        return i + 1;
    }
    n = word_at(t, j, w, 0);
    if (n == 0)
        return 0;
    if (strcmp(w, "mil") == 0)
        *scale = "mil";
    else if (strcmp(w, "mill\363n") == 0 || strcmp(w, "millones") == 0 ||
             strcmp(w, "millon") == 0)
        *scale = "millones";
    else if (strcmp(w, "billones") == 0)
        *scale = "billones";
    else
        return 0;
    return j + n;
}

static void say_money(Text *t, const Number *n, const Money *m, const char *scale)
{
    uint32_t cents = 0, k = n->to - n->from;

    if (n->point && k <= 2 && scale == NULL && m->cent[0] != '\0') {
        cents = (uint32_t)(t->in[n->from] - '0') * 10;
        if (k == 2)
            cents += (uint32_t)(t->in[n->from + 1] - '0');
        if (n->value != 0 || cents == 0) {
            say_number(t, n->value, m->gender);
            if (n->value != 0 && n->value % 1000000 == 0)
                say(t, " de");
            say(t, " ");
            say(t, n->value == 1 ? m->one : m->many);
        }
        if (cents != 0) {
            if (n->value != 0)
                say(t, " con ");
            say_number(t, cents, MASC);
            say(t, " ");
            say(t, cents == 1 ? m->cent : m->cents);
        }
        return;
    }
    if (scale != NULL) {
        int one = n->value == 1 && !n->point;

        if (!(one && strcmp(scale, "mil") == 0)) {
            say_all(t, n, MASC);
            say(t, " ");
        }
        say(t, one && strcmp(scale, "millones") == 0 ? "mill\363n" : scale);
        say(t, strcmp(scale, "mil") == 0 ? " " : " de ");
        say(t, m->many);
        return;
    }
    say_all(t, n, m->gender);
    if (!n->point && n->value != 0 && n->value % 1000000 == 0)
        say(t, " de");
    say(t, " ");
    say(t, n->value == 1 && !n->point ? m->one : m->many);
}

/* "$50/mes" is by the month; and a letter or a figure must not run into the sum. */
static uint32_t after_money(Text *t, uint32_t i)
{
    if (at(t, i) == '/' && is_letter(at(t, i + 1))) {
        say(t, " por ");
        return i + 1;
    }
    if (is_letter(at(t, i)) || is_digit(at(t, i)))
        say(t, " ");
    return i;
}

/* A sum that begins with its sign.  Returns its end, or 0. */
static uint32_t sum(Text *t, uint32_t i)
{
    const Money *m, *after;
    const char *scale = NULL;
    uint32_t j, k;
    Number n;

    m = money_at(t, i, &j);
    if (m == NULL)
        return 0;
    if (!number(t, gap(t, j), &n) || n.big || goes_on(t, &n))
        return 0;
    k = scale_at(t, n.end, &scale);
    j = k != 0 ? k : n.end;
    if (m->sign[0] == '$') {                    /* "$20 USD" */
        after = money_at(t, gap(t, j), &k);
        if (after != NULL && is_upper((uint8_t)after->sign[0])) {
            m = after;
            j = k;
        }
    }
    say_money(t, &n, m, scale);
    return after_money(t, j);
}

/* ---- dates and fractions ----------------------------------------------------- */

static const char *const MONTHS[] = {
    "enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre",
    "octubre", "noviembre", "diciembre"
};

static uint32_t value_of(const Text *t, uint32_t from, uint32_t to)
{
    uint32_t v = 0;

    for (; from < to; from++)
        v = v * 10 + (uint32_t)(t->in[from] - '0');
    return v;
}

/* "28/12/2026", "28-12-2026", "28.12.2026" and "2026-12-28"; and "12/28/2026", which can be
 * nothing else.  Returns the end, or 0. */
static uint32_t date(Text *t, uint32_t i)
{
    uint32_t a = digits(t, i), b, c, d, m, y, x;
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
        if (m > 12 && d <= 12) {
            x = m;
            m = d;
            d = x;
        }
    }
    if (d < 1 || d > 31 || m < 1 || m > 12)
        return 0;
    if (d == 1)
        say(t, "primero");
    else
        say_number(t, d, BARE);
    say(t, " de ");
    say(t, MONTHS[m - 1]);
    say(t, y < 100 ? " del " : " de ");
    say_number(t, y, BARE);
    return c;
}

/* Is it "1 de mayo", which is "primero de mayo"? */
static int day_one(const Text *t, uint32_t i)
{
    char w[WORD_ROOM];

    return i + 4 < t->len && memcmp(t->in + i, " de ", 4) == 0 && word_at(t, i + 4, w, 0) != 0 &&
           among(w, MONTHS, COUNT(MONTHS));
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
    if (n == 1 && d == 2) {
        int with = at(t, b) == ' ' ? counted(t, b + 1, 1) : BARE;

        say(t, with == FEM ? "media" : with == MASC ? "medio" : "un medio");
    }
    else if (n == 1 && (d == 3 || d == 4))
        say(t, d == 3 ? "un tercio" : "un cuarto");
    else if (n == 2 && d == 3)
        say(t, "dos tercios");
    else if (n == 3 && d == 4)
        say(t, "tres cuartos");
    else {
        say_number(t, n, BARE);
        say(t, " barra ");
        say_number(t, d, BARE);
    }
    return b;
}

/* ---- "1er" and the like -------------------------------------------------------- */

static uint32_t ordinal(Text *t, uint32_t i)
{
    static const char *const ORDINAL[] = {
        "", "primer", "segund", "tercer", "cuart", "quint", "sext", "s\351ptim", "octav",
        "noven", "d\351cim"
    };
    static const char *const SUFFIX[][4] = {
        { "", "", "", "" }, { "er", "ro", "ra", "" }, { "do", "da", "", "" },
        { "er", "ro", "ra", "" }, { "to", "ta", "", "" }, { "to", "ta", "", "" },
        { "to", "ta", "", "" }, { "mo", "ma", "", "" }, { "vo", "va", "", "" },
        { "no", "na", "", "" }, { "mo", "ma", "", "" }
    };
    char w[WORD_ROOM];
    uint32_t a = digits(t, i), v, n;
    int k;

    if (a - i > 2 || (v = value_of(t, i, a)) < 1 || v > 10)
        return 0;
    n = word_at(t, a, w, 0);
    if (n < 2 || n > 3)
        return 0;
    if (n == 3) {                               /* 1ros, 2das */
        if (w[2] != 's')
            return 0;
        w[2] = '\0';
    }
    for (k = 0; k < 4 && strcmp(w, SUFFIX[v][k]) != 0; k++)
        ;
    if (k == 4)
        return 0;
    say(t, ORDINAL[v]);
    if (strcmp(w, "er") != 0) {
        put(t, w + 1, 1);
        if (n == 3)
            say(t, "s");
    }
    return at(t, a + n) == '.' && is_letter(at(t, gap(t, a + n + 1))) ? a + n + 1 : a + n;
}

/* ---- a number, whatever it is --------------------------------------------------- */

/* The rest of something that figures and marks make: a time, a range, a telephone. */
static uint32_t whole_of(const Text *t, uint32_t i)
{
    for (;;) {
        i = digits(t, i);
        if (strchr(".,:-/", at(t, i)) == NULL || at(t, i) == 0 || !is_digit(at(t, i + 1)))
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

    if ((j = date(t, i)) != 0 || (j = fraction(t, i)) != 0 || (j = ordinal(t, i)) != 0)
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
        j = gap(t, end);                        /* "10:30 h" */
        if (memchr(t->in + i, ':', end - i) != NULL && (u = unit_at(t, j, &k)) != NULL &&
            u->sign[0] == 'h') {
            say(t, " horas");
            return k;
        }
        return end;
    }
    if (n.big) {
        end = whole_of(t, i);
        put(t, t->in + i, end - i);
        return end;
    }
    end = n.end;

    /* a sum, a unit, or something that is counted */
    if (!n.groups || n.value >= 1000)
        if ((k = scale_at(t, end, &scale)) != 0 && !is_letter(at(t, end))) {
            m = money_at(t, gap(t, k), &j);
            if (m != NULL) {
                say_money(t, &n, m, scale);
                return after_money(t, j);
            }
        }
    m = money_at(t, gap(t, end), &j);
    if (m != NULL && !(m->sign[0] == '$' && is_digit(at(t, gap(t, j))))) {
        say_money(t, &n, m, NULL);
        return after_money(t, j);
    }
    u = unit_at(t, gap(t, end), &j);
    if (u != NULL) {
        say_all(t, &n, u->gender);
        say(t, " ");
        say(t, n.value == 1 && !n.point ? u->one : u->many);
        return j;
    }
    if (at(t, end) == 0xbd) {                   /* 3 1/2 in one sign */
        say_number(t, n.value, BARE);
        say(t, " y medio");
        return end + 1;
    }
    if (n.point) {
        /* a point and two figures is a time after "las", and nowhere else */
        char w[4] = "";

        if (i >= 4 && t->in[i - 1] == ' ')
            memcpy(w, t->in + i - 4, 3);
        if (n.point == '.' && (small((uint8_t)w[1]) == 'l' || small((uint8_t)w[0]) == 'l') &&
            (strcmp(w, "las") == 0 || strcmp(w + 1, "la") == 0))
            put(t, t->in + i, end - i);
        else
            say_all(t, &n, BARE);
        return end;
    }
    if (n.value == 1 && day_one(t, end)) {
        say(t, "primero");
        return end;
    }
    with = BARE;
    if (at(t, end) == ' ' && !is_named(t, i))
        with = counted(t, end + 1, n.value);
    if (with == BARE && at(t, end) == ' ' && n.value % 10 == 1 && n.value % 100 != 11 &&
        n.value > 1) {
        char w[WORD_ROOM];

        word_at(t, end + 1, w, 0);
        if (strcmp(w, "mil") == 0)
            with = MASC;
    }
    if (n.groups != 0 || (with != BARE && ((n.value % 10 == 1 && n.value % 100 != 11) ||
                                           (with == FEM && n.value % 1000 >= 200) ||
                                           (with == FEM && n.value >= 200000))))
        say_number(t, n.value, with);
    else
        put(t, t->in + i, end - i);
    return end;
}

/* ---- words --------------------------------------------------------------------- */

typedef struct Short {
    const char *is, *as;
    char next;                  /* '0' a number must follow, 'A' a capital, or 0 */
} Short;

/* Small letters and the points of it, but for the last one. */
static const Short SHORT[] = {
    { "p\341g", "p\341gina", '0' }, { "pag", "p\341gina", '0' }, { "p\341gs", "p\341ginas", '0' },
    { "pags", "p\341ginas", '0' }, { "p", "p\341gina", '0' }, { "pp", "p\341ginas", '0' },
    { "cap", "cap\355tulo", '0' }, { "caps", "cap\355tulos", '0' }, { "vol", "volumen", '0' },
    { "tel", "tel\351fono", '0' }, { "t\351l", "tel\351fono", '0' }, { "cel", "celular", '0' },
    { "ext", "extensi\363n", '0' }, { "secc", "secci\363n", '0' }, { "ed", "edici\363n", '0' },
    { "col", "colonia", 'A' }, { "depto", "departamento", 0 }, { "fco", "francisco", 'A' },
    { "ma", "mar\355a", 'A' }, { "vs", "versus", 0 }, { "m\351x", "m\351xico", 0 },
    { "a.c", "antes de Cristo", 'c' }, { "d.c", "despu\351s de Cristo", 'c' },
    { "a. c", "antes de Cristo", 'c' }, { "d. c", "despu\351s de Cristo", 'c' },
    { "ee. uu", "estados unidos", 0 }, { "bs. as", "buenos aires", 0 },
    { "c.v", "ce ve", 0 }, { "c. v", "ce ve", 0 }, { "km", "kil\363metro", '0' },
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
        if (SHORT[k].next == '0' && !is_digit(at(t, next)) && at(t, next) != '(' &&
            at(t, next) != '+')
            continue;
        if (SHORT[k].next == 'A' && !(is_upper(at(t, next)) && is_letter(at(t, next + 1)) &&
                                      !is_upper(at(t, next + 1))))
            continue;
        if (SHORT[k].next == 'c' && at(t, i + n - 1) != 'C')
            continue;
        say(t, SHORT[k].as);
        /* the point ends the sentence as well, if nothing or a capital comes after it */
        return next >= t->len || (SHORT[k].next == 0 && is_upper(at(t, next))) ? i + n : i + n + 1;
    }
    return 0;
}

static const char *find(const char *word)
{
    int lo = 0, hi = COUNT(g_es_words) - 1;

    while (lo <= hi) {
        int mid = lo + ((hi - lo) >> 1);
        int d = strcmp(word, g_es_words[mid].word);

        if (d == 0)
            return g_es_words[mid].as;
        if (d < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return NULL;
}

/* An R after "sub" is rolled, as at the beginning of a word: "subrayado", "subrutina". */
static int rolls_after_sub(const char *w)
{
    static const char *const REST[] = {
        "raya", "rayo", "raye", "ray\363", "ray\351", "regi", "ruti", "roga", "red", "repti",
        "rept", "repr"
    };
    int k;

    if (strncmp(w, "sub", 3) != 0)
        return 0;
    for (k = 0; k < COUNT(REST); k++)
        if (strncmp(w + 3, REST[k], strlen(REST[k])) == 0)
            return 1;
    return 0;
}

/* Y as the letter: alone in the text, among other letters, or a capital inside a sentence. */
static int is_letter_y(const Text *t, uint32_t i)
{
    uint32_t a = i, b = i + 1, n = 0;
    int line = 0;

    while (a > 0 && is_space(t->in[a - 1])) {
        a--;
        line |= t->in[a] == '\n' || t->in[a] == '\r';
    }
    while (is_space(at(t, b)))
        b++;
    if (a == 0 && (b >= t->len || at(t, b) == 0))
        return 1;
    if (t->in[i] != 'Y' || a == 0 || line)
        return 0;
    if (a == i || !is_letter(t->in[a - 1]))     /* after a point it begins a sentence */
        return a != i && strchr(".!?\"\n", t->in[a - 1]) == NULL;
    while (a > 0 && is_letter(t->in[a - 1])) {
        a--;
        n++;
    }
    /* but not in a text that is all in capitals */
    return n == 1 || !is_upper(t->in[a + 1]);
}

/*
 * Short words that the engine spells when they are in capitals, as it does initials: a heading
 * such as "LA CASA DE MI T\315O" had two words in it and four letters.  The second list is of
 * those that can be initials, and are words only beside another word in capitals.
 */
static const char *const IN_CAPITALS[] = {
    "ac\341", "ah\355", "all\341", "all\355", "as\355", "ay", "ayer", "a\372n", "cae", "da",
    "de", "dio", "doy", "d\351", "d\355a", "el", "ella", "en", "est\341", "feo", "fue", "fui",
    "hace", "haga", "hay", "haz", "hija", "hijo", "hizo", "hoja", "hola", "hora", "hoy",
    "huy\363", "ir\341", "la", "lea", "lee", "leer", "leo", "ley", "lo", "mi", "mis", "muy",
    "m\341s", "m\355a", "m\355o", "ni", "no", "oh", "oye", "oy\363", "o\355r", "pie", "que",
    "qu\351", "rey", "r\355o", "se", "sea", "si", "soy", "su", "s\351", "s\355", "tu", "t\351",
    "t\355a", "t\355o", "t\372", "un", "va", "ve", "vea", "veo", "vio", "voy", "v\355a", "ya",
    "yo", "\351l",
};
static const char *const OR_INITIALS[] = {
    "al", "di", "d\355", "es", "fe", "ha", "has", "he", "ir", "le", "me", "os", "r\355e", "te",
    "ti",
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

    if (!in_capitals(t, i, i + n))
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

static int is_roman(const Text *t, uint32_t i, uint32_t end)
{
    if (end < i + 2)
        return 0;
    for (; i < end; i++)
        if (strchr("IVXLC", t->in[i]) == NULL)
            return 0;
    return 1;
}

/* What a chapter, a century or the like is numbered with. */
static const char *const PARTS[] = {
    "acto", "art\355culo", "cap\355tulo", "escena", "fase", "guerra", "libro", "mundial",
    "parte", "secci\363n", "siglo", "t\355tulo", "tomo", "volumen"
};

/* Is the word before i one of them? */
static int after_part(const Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    uint32_t a;

    if (i < 2 || t->in[i - 1] != ' ')
        return 0;
    for (a = i - 1; a > 0 && is_letter(t->in[a - 1]); a--)
        ;
    return word_at(t, a, w, 0) != 0 && among(w, PARTS, COUNT(PARTS));
}

/*
 * A capital V by itself.  The engine takes it for a Roman numeral, makes nought of it and says
 * "cero", in "Carlos V" as in "Ctrl+V".  It is the fifth of a king, a five after a chapter or
 * a century or beside another numeral, and otherwise the letter.
 */
static const char *lone_v(const Text *t, uint32_t i)
{
    static const char *const KINGS[] = {
        "alfonso", "benedicto", "calixto", "carlos", "clemente", "cristi\341n", "enrique",
        "esteban", "federico", "felipe", "fernando", "guillermo", "gustavo", "jacobo", "jorge",
        "juan", "le\363n", "luis", "mart\355n", "mohamed", "nicol\341s", "pablo", "pedro",
        "p\355o", "ramiro", "ricardo", "sancho", "urbano"
    };
    char w[WORD_ROOM];
    uint32_t a = i, b = i + 1, end;

    while (a > 0 && (is_space(t->in[a - 1]) || t->in[a - 1] == ','))
        a--;
    if (a > 1 && t->in[a - 1] == 'y' && is_space(t->in[a - 2]))
        for (a--; a > 0 && is_space(t->in[a - 1]); a--)
            ;
    for (end = a; a > 0 && is_letter(t->in[a - 1]); a--)
        ;
    if (is_roman(t, a, end))
        return "cinco";
    if (end + 1 == i && word_at(t, a, w, 0) != 0 && among(w, KINGS, COUNT(KINGS)))
        return "quinto";
    if (after_part(t, i))
        return "cinco";
    while (is_space(at(t, b)) || at(t, b) == ',')
        b++;
    if (at(t, b) == 'y' && is_space(at(t, b + 1)))
        b += 2;
    if (b > i + 1 && is_roman(t, b, letters(t, b)))
        return "cinco";
    return "ve corta";
}

/* "O.N.U.": three initials or more, each with its point.  The engine says nothing at all for
 * them at the end of a text.  Without the points it knows them.  Returns the end, or 0. */
static uint32_t pointed(Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    const char *as;
    uint32_t n = 0, next;

    while (n < WORD_ROOM - 1 && is_upper(at(t, i + 2 * n)) && at(t, i + 2 * n + 1) == '.') {
        w[n] = (char)t->in[i + 2 * n];
        n++;
    }
    w[n] = '\0';
    next = i + 2 * n;
    if (n < 3 || is_letter(at(t, next)) || is_digit(at(t, next)))
        return 0;
    as = find(w);
    say(t, as != NULL ? as : w);
    while (is_space(at(t, next)))
        next++;
    return next >= t->len || is_upper(at(t, next)) ? i + 2 * n - 1 : i + 2 * n;
}

/* The word at i.  Returns its end, or 0 to leave it as it is. */
static uint32_t word(Text *t, uint32_t i)
{
    char w[WORD_ROOM];
    const char *as;
    uint32_t j, n = word_at(t, i, w, 0), k;

    if ((j = shortened(t, i)) != 0 || (j = pointed(t, i)) != 0)
        return j;
    if (n == 0)
        return 0;
    if (n == 1 && w[0] == 'y' && is_letter_y(t, i)) {
        say(t, "i griega");
        return i + 1;
    }
    if (n == 1 && (t->in[i] == 'I' || t->in[i] == 'X') && after_part(t, i)) {
        say(t, t->in[i] == 'I' ? "uno" : "diez");
        return i + 1;
    }
    if (n == 1 && (w[0] == 'v' || w[0] == 'w')) {
        if (!is_digit(at(t, i + 1)))
            say(t, w[0] == 'w' ? "doble \372" : t->in[i] == 'V' ? lone_v(t, i) : "ve corta");
        else {
            j = digits(t, i + 1);
            say(t, w[0] == 'w' ? "doble \372 " : t->in[i] == 'v' && at(t, j) == '.' &&
                   is_digit(at(t, j + 1)) ? "versi\363n " : "ve ");
        }
        return i + 1;
    }
    if (n == 1 && (w[0] == 'n') && (at(t, i + 1) == 0xb0 ||
        (at(t, i + 1) == '.' && (at(t, i + 2) == 0xb0 || at(t, i + 2) == 0xba)))) {
        say(t, "n\372mero");
        j = i + (at(t, i + 1) == '.' ? 3 : 2);
        if (is_digit(at(t, j)))
            say(t, " ");
        return j;
    }
    /* two words and a hyphen, for "wi-fi" and "e-mail" */
    if (at(t, i + n) == '-' && is_letter(at(t, i + n + 1))) {
        char two[WORD_ROOM];

        k = word_at(t, i + n + 1, two, 0);
        if (k != 0 && n + 1 + k < WORD_ROOM) {
            char both[WORD_ROOM];

            memcpy(both, w, n);
            both[n] = '-';
            memcpy(both + n + 1, two, k + 1);
            if ((as = find(both)) != NULL) {
                say(t, as);
                return i + n + 1 + k;
            }
        }
    }
    as = find(w);
    if (as == NULL && n > 1) {
        word_at(t, i, w, 1);
        for (k = 0; k < n && is_upper((uint8_t)w[k]); k++)
            ;
        if (k == n)
            as = find(w);
        word_at(t, i, w, 0);
    }
    if (as != NULL) {
        say(t, as);
        return i + n;
    }
    if (n > 1 && is_shouted(t, i, n, w)) {
        say(t, w);
        return i + n;
    }
    if (rolls_after_sub(w)) {
        put(t, t->in + i, 3);
        say(t, "r");
        put(t, t->in + i + 3, n - 3);
        return i + n;
    }
    return 0;
}

/* ---- the text ------------------------------------------------------------------- */

/* The text with all of it written out, and how long it is; `out` may be NULL. */
uint32_t tv_es_symbols(const char *in, uint32_t len, char *out)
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
            say(&t, "menos ");
            j = i + 1;
            before = ' ';
        } else if (was && (c == 'x' || c == 'X' || c == 0xd7) && is_digit(at(&t, gap(&t, i + 1)))) {
            say(&t, before == ' ' ? "por " : " por ");      /* 50 cm x 20 cm, 1920x1080 */
            i = gap(&t, i + 1);
            before = ' ';
            continue;
        } else if (begins && money_at(&t, i, &end) != NULL) {
            j = sum(&t, i);
            if (j == 0 && c == EURO) {
                say(&t, "euros");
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
        if (j == 0) {
            put(&t, in + i, 1);
            j = i + 1;
        }
        i = j;
        before = t.in[i - 1];
    }
    return t.n;
}
