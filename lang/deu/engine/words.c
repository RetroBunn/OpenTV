/*
 * The words the German engine gets wrong (TVTTS_EXT_WORDS), from lang/deu/data/de_words.txt.
 *
 * They are looked up by their letters before the rules have them, and put in place of what the
 * rules made of them.  The rules are still asked, because they know more of a word than its
 * sounds: which kind of word it is, and with that how much a sentence makes of it.
 *
 * A word can have endings.  A star in the list is a noun or an adjective, and a plus a verb.
 */
#include "de_engine.h"

#if !defined(TV_HOOK_BUILD)

#include <string.h>

#define CELLS   (self->s1_cells)
#define C_FIRST 0x08
#define C_HALF  0x10
#define C_VOWEL 0x40

typedef struct {
    const char *word;
    const char *as;             /* the kind, ' ', '*' or '+', and then the phonemes */
} TvWord;

#include "../data/de_words.h"

typedef struct {
    const char *is, *as;
} Ending;

/* the longest first */
static const Ending NOUN[] = {
    { "INNEN", "IN@N" }, { "ERER", "@R@r" }, { "EREN", "@R@N" }, { "ERES", "@R@S" },
    { "EREM", "@R@M" }, { "ESTE", "@ST@" }, { "ERE", "@R@" }, { "ERN", "@rN" }, { "ERS", "@rS" },
    { "ENS", "@NS" }, { "STE", "ST@" }, { "STEN", "ST@N" }, { "STER", "ST@r" }, { "STES", "ST@S" },
    { "EN", "@N" }, { "ER", "@r" }, { "ES", "@S" }, { "EM", "@M" }, { "NS", "NS" }, { "IN", "IN" },
    { "E", "@" }, { "N", "N" }, { "S", "S" }, { "R", "r" }, { "M", "M" }
};
static const Ending VERB[] = {
    { "ENDEN", "@ND@N" }, { "ENDER", "@ND@r" }, { "ENDES", "@ND@S" }, { "ENDEM", "@ND@M" },
    { "UNGEN", "U~@N" }, { "UNGS", "U~S" }, { "ENDE", "@ND@" }, { "ETEST", "@T@ST" },
    { "ETEN", "@T@N" }, { "ETET", "@T@T" }, { "ETER", "@T@r" }, { "ETES", "@T@S" },
    { "ETEM", "@T@M" }, { "TEST", "T@ST" }, { "ETE", "@T@" }, { "END", "@NT" }, { "UNG", "U~" },
    { "TEN", "T@N" }, { "TET", "T@T" }, { "TER", "T@r" }, { "TES", "T@S" }, { "TEM", "T@M" },
    { "EST", "@ST" }, { "BAR", "Bar" }, { "TE", "T@" }, { "ST", "ST" }, { "EN", "@N" },
    { "ET", "@T" }, { "E", "@" }, { "T", "T" }
};
#define COUNT(t) ((int)(sizeof (t) / sizeof (t)[0]))

static const char *find(const char *word)
{
    int lo = 0, hi = COUNT(g_de_words) - 1;

    while (lo <= hi) {
        int mid = lo + ((hi - lo) >> 1);
        int d = strcmp(word, g_de_words[mid].word);

        if (d == 0)
            return g_de_words[mid].as;
        if (d < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return NULL;
}

/* The word's phonemes in `out`, which has room for TV_DE_SOUNDS of them; 0 if it is not there. */
#define TV_DE_SOUNDS 56

static int sounds(const char *word, char *out)
{
    static const char soft[] = "BDGVZ", hard[] = "PTKFS";
    const char *as = find(word), *with = "", *p;
    char stem[TV_DE_WORD + 1];
    size_t n = strlen(word), k;
    int i, kind;

    for (kind = 0; as == NULL && kind < 2; kind++) {
        const Ending *e = kind ? VERB : NOUN;
        int many = kind ? COUNT(VERB) : COUNT(NOUN);

        for (i = 0; i < many; i++) {
            k = strlen(e[i].is);
            if (n < k + 3 || strcmp(word + n - k, e[i].is) != 0)
                continue;
            memcpy(stem, word, n - k);
            stem[n - k] = '\0';
            p = find(stem);
            if (p == NULL || p[0] != (kind ? '+' : '*'))
                continue;
            /* only an e of the word's own can have these after it, and it has no other e */
            if ((stem[n - k - 1] == 'E' && p[strlen(p) - 1] == '@')
                    ? e[i].as[0] == '@' : (!kind && (k == 1 && strchr("NRM", e[i].is[0]) != NULL)))
                continue;
            as = p;
            with = e[i].as;
            break;
        }
    }
    if (as == NULL)
        return 0;
    strcpy(out, as + 1);
    n = strlen(out);
    if (n != 0 && (with[0] == '\0' || strchr("@UI", with[0]) == NULL)) {
        if ((p = strchr(soft, out[n - 1])) != NULL)
            out[n - 1] = out[n - 1] == 'G' && n > 1 && out[n - 2] == 'I' ? 'x' : hard[p - soft];
    } else if (n != 0 && out[n - 1] == 'r') {
        out[n - 1] = 'R';
    }
    strcpy(out + n, with);
    return 1;
}

/* The word between stage 1's two cursors, which are its letters; 0 if it is not of the list. */
int tv_de_word(Engine *self, char *word)
{
    const StageCtx *st = &self->stage_ctx[1];
    const Node *p, *end;
    char out[TV_DE_SOUNDS];
    int n = 0;

    if (st->d14 == NULL || st->d18 == NULL)
        return 0;
    end = st->d18->next;
    for (p = st->d14; p != NULL && p != end; p = p->next) {
        if (p->value == '@')            /* a cut, which the rules put there */
            continue;
        if (n >= TV_DE_WORD)
            return 0;
        word[n++] = (char)p->value;
    }
    word[n] = '\0';
    return sounds(word, out);
}

/* The letters of the cells from one to another, as the list has them. */
static int from_cells(const Cell *c, const Cell *end, char *word)
{
    int n = 0;

    for (; c < end; c++) {
        if (n >= TV_DE_WORD)
            return 0;
        word[n] = (char)c->ch;
        if ((c->fl & C_HALF) && c + 1 < end) {  /* an umlaut is two cells, and so is a sharp s */
            word[n] = c->ch == 'A' ? '[' : c->ch == 'O' ? '\\' : c->ch == 'U' ? ']' : '^';
            c++;
        }
        n++;
    }
    word[n] = '\0';
    return n;
}

/*
 * The words of the list where they are parts of a longer one: "Statusanzeige", "Textmodus".
 * Only where the rules have a cut on both sides, and only words of four letters or more, but for
 * the English ones that are something else in German.
 */
static int is_german_too(const char *word)
{
    static const char *const LIST[] = {
        "BACK", "BANDS", "BURGER", "CAMP", "CHANGE", "DATE", "FAST", "FORM", "GAME", "HINZU",
        "HOST", "JACK", "LIKE", "NEWS", "ORTE", "OZEAN", "PATCH", "PORTR[T", "SHOW", "STAR",
        "STARS", "STORE", "STUDI", "STUDIE", "TOLL", "TOUR", "TREND", "WORD"
    };
    int i;

    for (i = 0; i < COUNT(LIST); i++)
        if (strcmp(word, LIST[i]) == 0)
            return 1;
    return 0;
}

void tv_de_parts(Engine *self)
{
    Cell *start = CELLS, *end = self->s1_end, *next, *to, *c;
    char word[TV_DE_WORD + 1], as[TV_DE_SOUNDS];
    const char *s;

    for (; start < end; start = next) {
        for (next = start + 1; next < end && !(next->fl & C_FIRST); next++)
            ;
        for (to = end; to >= next; to--) {
            int i, n = 0, stress = -1, st = 3;

            if ((to < end && !(to->fl & C_FIRST)) || (start == CELLS && to == end) ||
                from_cells(start, to, word) < 4 || is_german_too(word) || !sounds(word, as))
                continue;
            /* before the vowel of an ending its last sound is as the list has it */
            if (to < end && (to->fl & C_VOWEL) && (to->fl & 5) == 1 && (s = find(word)) != NULL &&
                s[strlen(s) - 1] != '\'')
                as[strlen(as) - 1] = s[strlen(s) - 1] == 'r' ? 'R' : s[strlen(s) - 1];
            for (i = 0; as[i] != '\0'; i++) {
                if (as[i] == '\'')
                    stress = n - 1;
                else
                    as[n++] = as[i];
            }
            if (stress < 0 || n > to - start) {
                next = to;
                break;
            }
            for (c = start, i = 0; c < to; c++) {
                if (c->st != 0 && c->st < st)
                    st = c->st;
                if (c->ph != 0 && i >= 0)
                    i = i < n && c->ph == (uint8_t)as[i] ? i + 1 : -1;
            }
            next = to;
            if (i == n)                 /* the rules have it right */
                break;
            for (c = start, i = 0; c < to; c++, i++) {
                c->ph = i < n ? (uint8_t)as[i] : 0;
                c->st = (uint8_t)(i == stress ? st : 0);
                /* a part inside it is no longer one */
                if (c > start)
                    c->fl &= (uint8_t)~C_FIRST;
            }
            break;
        }
    }
}

static int is_mark(int c)
{
    return c == '[' || c == '|' || c == '3';
}

static int is_vowel_sound(int c)
{
    return c != '\0' && strchr("@AEIOUWYCaehiouypdfgbwkv", c) != NULL;
}

/*
 * Put it in place of what the rules made of it.
 *
 * With its sounds the rules leave marks: '[' where a part of the word begins, '|' where a vowel
 * there has a stop before it, and '3' after a vowel with a stress that is not the first.  What
 * the rules have right already stays as it is, and where they have as many sounds, or as many
 * vowels, the marks go where they were.
 */
int tv_de_own(Engine *self, const char *word)
{
    char as[TV_DE_SOUNDS], was[TV_DE_WORD * 2 + 2];
    uint8_t mark[TV_DE_WORD * 2 + 2], third[TV_DE_SOUNDS];  /* a sound's marks, a vowel's */
    Node *at = self->s1_334, *p = self->s1_338, *next;
    int i, n = 0, vowels = 0, sounds_in = 0, vowels_in = 0, first = -1, stress = -1, same = 1;

    if (p == NULL || self->s1_33c == at || !sounds(word, as))
        return 0;
    memset(mark, 0, sizeof mark);
    memset(third, 0, sizeof third);
    for (next = p; next != NULL; next = next->next) {
        int c = next->value;

        if (c == '3') {
            if (vowels > 0 && vowels <= TV_DE_SOUNDS)
                third[vowels - 1] = 1;
        } else if (is_mark(c)) {
            if (n < (int)sizeof mark)
                mark[n] |= c == '[' ? 1 : 2;
        } else {
            if (n >= (int)sizeof was - 1)
                return 0;
            if ((next->flags & 0x18u) > 8u)
                first = n;
            was[n++] = (char)c;
            vowels += is_vowel_sound(c);
        }
        if (next == self->s1_33c)
            break;
    }
    for (i = 0; as[i] != '\0'; i++) {
        if (as[i] == '\'') {
            stress = sounds_in - 1;
            continue;
        }
        same &= sounds_in < n && was[sounds_in] == as[i];
        sounds_in++;
        vowels_in += is_vowel_sound(as[i]);
    }
    /* a word without a stress of its own is left the one that the rules gave it, or none */
    if (same && sounds_in == n && (stress == first || stress < 0))
        return 1;

    for (;;) {
        int last = p == self->s1_33c;

        next = Engine_NodeFree(self, p, 1);
        if (last || next == NULL)
            break;
        p = next;
    }
    vowels_in = vowels_in == vowels ? 0 : -1000;
    for (i = 0, stress = 0; as[i] != '\0'; i++) {
        if (as[i] == '\'')
            continue;
        if (sounds_in == n && stress > 0) {
            if (mark[stress] & 1)
                at = Engine_NodeAlloc(self, at, 1, 3, '[');
            if ((mark[stress] & 2) && is_vowel_sound(as[i]))
                at = Engine_NodeAlloc(self, at, 1, 3, '|');
        }
        stress++;
        at = Engine_NodeAlloc(self, at, 1, 3, (uint8_t)as[i]);
        if (!is_vowel_sound(as[i]))
            continue;
        vowels_in++;
        if (as[i + 1] == '\'')
            at->flags = (at->flags & ~0x18u) | (self->s1_322 == 1 ? 3u : 2u) << 3 | 0x20u;
        else if (vowels_in > 0 && third[vowels_in - 1] && as[i] != '@')
            at = Engine_NodeAlloc(self, at, 1, 3, '3');
    }
    self->s1_338 = Engine_StageNext(self, self->s1_334);
    self->s1_33c = at;
    return 1;
}

#endif
