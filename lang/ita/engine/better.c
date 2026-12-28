/*
 * What the Italian engine is told about words beyond its own rules
 * (OpenTV, TVTTS_EXT_WORDS and TVTTS_EXT_VOWELS).
 *
 * Stage 1 has two dictionaries and rules for the rest.  The rules are good at letters, and get
 * two things wrong that Italian does not write:
 *
 *   - the stress.  An infinitive with a pronoun on it keeps its own, "m\350ttersi", "and\340rsene",
 *     and so do "facendolo" and "prendetelo".  The engine works that out, in Stage1_VerbEnding, and
 *     then tests the answer for being negative, which it never is.  And its count of vowels takes
 *     in letters that are not vowels of their own, so "chiudi" had its stress on the first I,
 *     "squalo" on the U and "audio" on the U as well.
 *   - whether an E or an O with the stress is open or closed.  It has about twenty endings for
 *     that and makes the rest closed, one word in three wrongly.  The endings here, some nine
 *     hundred, are in lang/ita/data/it_endings.txt, and get nineteen words in twenty.
 *
 * And lang/ita/data/it_words.txt has the words that no rule gets right, most of them foreign.
 * They are looked up after the engine's own dictionaries have been asked, because those know
 * what kind of word it is, and with that how much a sentence makes of it.
 */
#include "it_engine.h"

int tv_it_ext_words = 0;
int tv_it_ext_vowels = 0;

#if !defined(TV_HOOK_BUILD)

#include <string.h>

typedef struct {
    const char *word, *as;
} TvWord;

#include "../data/it_words.h"
#include "../data/it_endings.h"

#define COUNT(t) ((int)(sizeof (t) / sizeof (t)[0]))

static int is_vowel(char c)
{
    return c == 'A' || c == 'E' || c == 'I' || c == 'O' || c == 'U';
}

/* The word between the two cursors in its letters, with '`' after a vowel that has an accent;
 * its length, or 0 if it is too long. */
int tv_it_letters(const Engine *self, char *word)
{
    const Node *p = self->s1_334->next;
    int n = 0;

    while (p != NULL) {
        if (n >= TV_IT_WORD)
            return 0;
        if (p->value != '1' && p->value != '2')
            word[n++] = (char)p->value;
        if (p == self->s1_33c)
            break;
        p = p->next;
    }
    word[n] = '\0';
    return p == NULL ? 0 : n;
}

static int ends(const char *word, int n, const char *with)
{
    int k = (int)strlen(with);

    return n >= k && memcmp(word + n - k, with, (size_t)k) == 0;
}

/* ---- the stress --------------------------------------------------------------- */

/* Pronouns that hang on a verb, the longest first. */
static const char *const PRONOUN[] = {
    "GLIELO", "GLIELA", "GLIELI", "GLIELE", "GLIENE", "MELO", "MELA", "MELI", "MELE", "MENE",
    "TELO", "TELA", "TELI", "TELE", "TENE", "SELO", "SELA", "SELI", "SELE", "SENE", "CELO", "CELA",
    "CELI", "CELE", "CENE", "VELO", "VELA", "VELI", "VELE", "VENE", "GLI", "MI", "TI", "SI", "CI",
    "VI", "LO", "LA", "LI", "LE", "NE"
};
/* Verbs in -ERE with the stress on the ending, by the end of their root. */
static const char *const ENDING[] = {
    "AV", "SAP", "POT", "DOV", "VOL", "TEN", "VED", "SED", "CAD", "TEM", "GOD", "IAC", "TAC",
    "VAL", "RIMAN", "PAR", "PERSUAD", "RIAV", "DOL", "SOL"
};
/* And with the stress on the root, where the word could be something else than a verb:
 * "diversi", "offerti", "taverne". */
static const char *const ROOT[] = {
    "ETT", "END", "OND", "ID", "UD", "VIV", "SCRIV", "CEV", "OV", "BATT", "OMP", "ORR", "OLG",
    "ORG", "ERG", "ARG", "ING", "UNG", "ANG", "INC", "IGG", "EGG", "UGG", "OLV", "UOT", "GLI", "OSC",
    "ESC", "ASC", "IED", "CED", "EGN", "AND", "OTT", "UC", "CRED", "PERD", "ESIST", "SIST", "PET", "IM", "UM", "ESS", "UOC", "IG", "EV",
    "NUOC", "ORC", "ELL", "EM", "ARD", "ORD", "EST"
};

static int among_ends(const char *word, int n, const char *const *list, int many)
{
    while (many-- > 0)
        if (ends(word, n, list[many]))
            return 1;
    return 0;
}

/*
 * A verb with a pronoun on it: which of its letters has the stress, or -1.  *stem is how long
 * the verb is without the pronoun, and of an infinitive without its last E.
 */
static int with_pronoun(const char *w, int n, int *stem)
{
    int k, m = 0, i;

    for (k = 0; k < COUNT(PRONOUN); k++) {
        m = n - (int)strlen(PRONOUN[k]);
        if (m < 3 || !ends(w, n, PRONOUN[k]))
            continue;
        *stem = m;
        if (m > 4 && (ends(w, m, "ANDO") || ends(w, m, "ENDO")))
            return m - 4;
        if (m > 3 && n - m >= 2 && ends(w, m, "IAMO"))
            return m - 3;
        if (m > 4 && (ends(w, m, "ATE") || ends(w, m, "ETE") || ends(w, m, "ITE")) &&
            (n - m > 2 || strchr("MLC", w[m]) != NULL))
            return m - 3;
        if (w[m - 1] != 'R')
            continue;
        if (w[m - 2] == 'A' || w[m - 2] == 'I')
            /* two pronouns leave no doubt; one, and the stress is there anyway */
            return m - 2;
        if (w[m - 2] != 'E')
            continue;
        if (among_ends(w, m - 2, ENDING, COUNT(ENDING)) && !ends(w, m - 2, "CRED") &&
            !ends(w, m - 2, "CHIED"))
            return m - 2;
        if ((m == n - 2 && strchr("STVN", w[m]) != NULL && !among_ends(w, m - 2, ROOT, COUNT(ROOT))) ||
            m < 5)
            continue;
        for (i = m - 3; i >= 0 && !is_vowel(w[i]); i--)
            ;
        if (i > 0 && w[i] == 'I' && w[i - 1] == 'L' && w[i + 1] == 'E')
            for (i--; i >= 0 && !is_vowel(w[i]); i--)     /* scegliere, cogliere */
                ;
        if (i >= 0)
            return i;
    }
    return -1;
}

/* What the character before `key` is in a sorted table of endings, or 0 if it is not there. */
static char find_ending(const char *const *table, int many, const char *key)
{
    int lo = 0, hi = many - 1;

    while (lo <= hi) {
        int mid = lo + ((hi - lo) >> 1);
        int d = strcmp(key, table[mid] + 1);

        if (d == 0)
            return table[mid][0];
        if (d < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return 0;
}

/* Which letter has the stress by the endings that settle it, or -1.  The longest one wins. */
static int by_stress(const char *word, int n)
{
    char w[TV_IT_WORD + 2];
    int i;

    w[0] = '^';
    memcpy(w + 1, word, (size_t)n + 1);
    for (i = 0; i < n; i++) {
        char q = find_ending(g_it_stress, COUNT(g_it_stress), w + i);

        if (q != 0 && q - '0' <= n)
            return n - (q - '0');
    }
    return -1;
}

/*
 * Which letter of a word without a written accent has the stress, or -1 to leave it to the
 * engine's rules.
 */
int tv_it_stress(const char *w, int n)
{
    int stem, at = by_stress(w, n);

    return at >= 0 ? at : n >= 6 ? with_pronoun(w, n, &stem) : -1;
}

/*
 * The engine's dictionaries and rules have the stress on the letter at `at`; where it goes.  An
 * ending of the table has the last word.  And on a letter that is not a vowel of its own it is
 * on the vowel beside it: "chiudi", "squalo", "audio".
 */
int tv_it_beside(const char *w, int n, int at)
{
    char before = at > 0 ? w[at - 1] : 0, after = at + 1 < n ? w[at + 1] : 0;
    int known = by_stress(w, n);

    if (known >= 0)
        return known;

    if (w[at] == 'I' && after == 'U' && at + 2 < n && before != 0)
        return at + 1;
    if (w[at] == 'U' && before == 'Q' && is_vowel(after))
        return at + 1;
    if (w[at] == 'U' && (before == 'A' || before == 'E') && at + 2 < n && !is_vowel(after) &&
        strstr(w, "PAUR") == NULL && strstr(w, "BAUL") == NULL)
        return at - 1;
    return at;
}

/* ---- open and closed ------------------------------------------------------------ */

/*
 * Is the E or the O at `at`, which has the stress, an open one?  The longest ending that has it
 * decides.  Without one it is open where two syllables or more follow it, after the U or the I
 * of a diphthong, and before a consonant that ends the word.
 */
int tv_it_open(const char *word, int n, int at)
{
    char w[TV_IT_WORD + 3];
    int i, q, stem, after = 0;

    if (at + 1 < n && word[at + 1] == '`')  /* "perche`", "ventitre`", but "caffe`" */
        return word[at] == 'O' || !(ends(word, n, "CHE`") || ends(word, n, "TRE`") ||
                                    ends(word, n, "NE`") || ends(word, n, "SE`"));
    w[0] = '^';
    memcpy(w + 1, word, (size_t)n + 1);
    if (n >= 6 && with_pronoun(word, n, &stem) == at) {
        if (word[stem - 1] == 'R') {
            if (at == stem - 2)
                return 0;               /* averlo, vedersi */
            w[stem + 1] = 'E';
            n = stem + 1;
        } else {
            n = stem;
        }
        w[n + 1] = '\0';
    }
    for (i = 0; i <= at + 1; i++)
        if ((q = find_ending(g_it_endings, COUNT(g_it_endings), w + i)) != 0)
            return q == '+';
    if (at > 0 && ((w[at + 1] == 'O' && w[at] == 'U') || (w[at + 1] == 'E' && w[at] == 'I')))
        return 1;
    for (i = at + 2; i <= n; i++)
        if (is_vowel(w[i]) && !((w[i] == 'I' || w[i] == 'U') && is_vowel(w[i + 1])))
            after++;
    if (after >= 2)
        return 1;
    return !is_vowel(w[n]) && w[n] != 'R' && w[n] != 'Y' && !(w[n] == 'N' && w[n - 1] == 'O');
}

/* Put it into the word, which is in phonemes by now with a '1' after the vowel. */
void tv_it_set_open(Engine *self, int open)
{
    Node *p;

    for (p = self->s1_334->next; p != NULL && p != self->s1_33c; p = p->next)
        if (p->next != NULL && p->next->value == '1') {
            if (p->value == 'E' || p->value == 'a')
                p->value = open ? 'a' : 'E';
            else if (p->value == 'O' || p->value == 'o')
                p->value = open ? 'o' : 'O';
            return;
        }
}

/* ---- the words that no rule gets right --------------------------------------------- */

const char *tv_it_word(const char *word)
{
    int lo = 0, hi = COUNT(g_it_words) - 1;

    while (lo <= hi) {
        int mid = lo + ((hi - lo) >> 1);
        int d = strcmp(word, g_it_words[mid].word);

        if (d == 0)
            return g_it_words[mid].as;
        if (d < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return NULL;
}

/* Put the word's phonemes in place of what the engine made of it. */
void tv_it_put(Engine *self, const char *as)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *p = self->s1_334->next, *before = self->s1_334, *last = self->s1_33c;

    while (p != last)
        p = Engine_NodeFree(self, p, 1);
    Engine_NodeFree(self, p, 0);
    p = before;
    for (; *as != '\0'; as++)
        p = Engine_NodeAlloc(self, p, 1, 3, *as == '\'' ? '1' : (uint8_t)*as);
    self->s1_338 = st->d14 = before->next;
    self->s1_33c = st->d18 = p;
}

#endif
