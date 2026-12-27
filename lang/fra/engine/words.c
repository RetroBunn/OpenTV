/*
 * OpenTV: TVTTS_EXT_WORDS in French, the words the engine gets wrong.
 *
 * The dictionary has 1,179 words and the letter rules do the rest.  Three things go wrong
 * often enough to hear in any page of text, and "tous" and "tel" are looked after here too.
 *
 * A verb in -ent.  The rules leave the ending silent after "ils", or after a word that has
 * lost an s, and say "an" otherwise, so that "les gens peuvent" ends like "vent".  There are
 * some eight thousand such verbs and two hundred other words, not counting the ones in
 * -ment, which are nearly all adverbs and nouns.  So a word in -ent is a verb here unless it
 * is one of the two hundred, and one in -ment is not unless it is a verb that is listed.
 *
 * A word in -ente.  The dictionary has "vent", "lent" and "différent" without the T that
 * their feminines have, so "la vente" was "la van".
 *
 * And single words, "fatigué" and "secret" among them, which are in a list.
 *
 * lang/fra/data/fr_words.txt has the words and fr_ent.txt the endings, and
 * tools/gen_words.py makes the header from them.  A pronunciation is in stage 1's phonemes,
 * the same as the dictionary's, with a _ after a last consonant that is only spoken before a
 * vowel.  A word that the dictionary has keeps the category that it has there.
 */
#include "fr_engine.h"

int tv_fr_ext_words = 0;

typedef struct {
    const char *word;           /* capitals, an accent as a digit after its letter */
    const char *pron;
} TvWord;

#include "../data/fr_words.h"

#define WORD_ROOM 40                    /* a longer word is read by the rules */

#define BE_OR_HAVE 4                    /* the category of être and avoir in the dictionary */

#define TV_COUNT(t) ((int32_t)(sizeof (t) / sizeof (t)[0]))

static const char *find(const char *word)
{
    int32_t lo = 0, hi = TV_COUNT(g_fr_words) - 1;

    while (lo <= hi) {
        int32_t mid = lo + ((hi - lo) >> 1);
        int d = strcmp(word, g_fr_words[mid].word);

        if (d == 0)
            return g_fr_words[mid].pron;
        if (d < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return NULL;
}

static int listed(const char *word, const char *const *list, int32_t n)
{
    int32_t lo = 0, hi = n - 1;

    while (lo <= hi) {
        int32_t mid = lo + ((hi - lo) >> 1);
        int d = strcmp(word, list[mid]);

        if (d == 0)
            return 1;
        if (d < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return 0;
}

/* "Tel" is téléphone in the table of abbreviations and "app" is appartement, with a full stop
 * or without one.  They are words of their own unless a number comes next, or a colon. */
int tv_fr_not_abbrev(const Token *t)
{
    const char *after;

    if (!tv_fr_ext_words || t->text == NULL || t->trail == ':' ||
        (strcmp(t->text, "tel") != 0 && strcmp(t->text, "Tel") != 0 &&
         strcmp(t->text, "app") != 0 && strcmp(t->text, "App") != 0))
        return 0;
    if (t->next == NULL)
        return 1;
    after = t->next->text;
    if (after == NULL || after[0] == '\0')
        return t->next->trail != ':' && t->next->trail != '(' && t->next->trail != '+';
    return strchr("0123456789:(+", after[0]) == NULL;
}

/* The letters from one node to another.  How many, or nought if there are too many. */
static int32_t spell(Node *n, const Node *last, char *word)
{
    int32_t i = 0;

    for (; n != NULL; n = n->next) {
        if (i >= WORD_ROOM - 1)
            return 0;
        word[i++] = (char)n->value;
        if (n == last)
            break;
    }
    word[i] = '\0';
    return i;
}

/* A phoneme of stage 1, or a mark between words? */
static int sounded(const Node *n)
{
    uint8_t v = n->value;

    return (v >= 'A' && v <= 'Z') || (v >= 'a' && v <= 'z') || v == '@' || v == '~';
}

/* The phonemes of the word that begins after a mark, without a last consonant that is only
 * lent.  Nought if they do not fit. */
static int32_t sounds(const Node *mark, char *pron, int32_t room)
{
    const Node *n;
    int32_t i = 0;

    for (n = mark->next; n != NULL && (sounded(n) || n->value == '_'); n = n->next) {
        if (n->value == '_') {
            if (i > 0)
                i--;
            continue;
        }
        if (i >= room - 1)
            return 0;
        pron[i++] = (char)n->value;
    }
    pron[i] = '\0';
    return i;
}

/* Is that one of them, with or without a consonant that the word before has lent it? */
static int among(const char *pron, const char *const *list, int32_t n)
{
    while (n-- > 0)
        if (strcmp(pron, list[n]) == 0 ||
            (strchr("ZTN", pron[0]) != NULL && strcmp(pron + 1, list[n]) == 0))
            return 1;
    return 0;
}

/* The mark that the word before the one after this mark begins with. */
static const Node *word_before(const Node *mark)
{
    const Node *n = mark->prev;

    while (n != NULL && (sounded(n) || n->value == '_'))
        n = n->prev;
    return n != NULL && n->next != mark ? n : NULL;
}

int TV_THISCALL tv_fr_is_tous(const Engine *self)
{
    char pron[8];

    return self->s1_328 != NULL && sounds(self->s1_328, pron, 8) == 3 &&
           strcmp(pron, "TuS") == 0;
}

/* Is that "tous" all of them, as in "ils sont tous là", rather than every one of what comes
 * next?  After a verb or a pronoun it is, and at the end, and before "sont" and "ont"; but
 * never before an article or a number. */
int TV_THISCALL tv_fr_all_of_them(const Engine *self, int ends)
{
    static const char *const the[] = {
        "LE", "SE", "ME", "TE", "NO", "VO", "LqR", "SQ", "DQ", "TRWA", "KATR@", "SiK",
    };
    static const char *const they[] = { "Nu", "Vu", "Q" };
    static const char *const who[] = { "Nu", "Vu", "IL", "KI", "N@", "S@" };
    static const char *const verbs[] = { "Sc", "c", "ETe", "FUR", "FURT", "AVe", "bSbBL@", "bSbBL" };
    const Node *n = self->s1_328;
    char pron[16];

    if (ends)
        return 1;
    if (sounds(self->s1_334, pron, 16) > 0) {
        if (among(pron, the, TV_COUNT(the)))
            return 0;
        if (among(pron, verbs, TV_COUNT(verbs)))
            return 1;
    }
    if ((n = word_before(n)) == NULL)
        return 0;
    if (n->b15 == BE_OR_HAVE || (sounds(n, pron, 16) > 0 && among(pron, they, TV_COUNT(they))))
        return 1;
    n = word_before(n);                 /* ils veulent tous partir */
    return n != NULL && sounds(n, pron, 16) > 0 && among(pron, who, TV_COUNT(who));
}

/* Is the word before "à", "de", "dans" or "vers"?  Then "l'est" is where the sun comes up. */
static int compass(const Engine *self)
{
    static const char *const before[] = { "A", "D@", "Db", "VeR" };
    char pron[8];

    return self->s1_328 != NULL && sounds(self->s1_328, pron, 8) > 0 &&
           among(pron, before, TV_COUNT(before));
}

/* How the letters between stage 1's two cursors are said, if a list has them, or has them
 * without an s. */
const char *TV_THISCALL tv_fr_own(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    char word[WORD_ROOM];
    const char *pron;
    int32_t n;
    int before, after;

    if (!tv_fr_ext_words || (n = spell(st->d14, st->d18, word)) == 0)
        return NULL;
    after = (self->s1_334->flags & 0x80u) != 0;     /* a hyphen after it, and before it */
    before = self->s1_328 != NULL && (self->s1_328->flags & 0x80u) != 0;
    if (strcmp(word, "VINGT") == 0)                 /* but not quatre-vingt-deux */
        return after && !before ? "ViT" : NULL;
    if (strcmp(word, "VIS") == 0)
        return before ? "VIZ_" : after ? "VIZ" : NULL;
    if (strcmp(word, "EST") == 0)
        return before || compass(self) ? "eST" : NULL;
    if (strcmp(word, "CHEF") == 0 || strcmp(word, "CHEFS") == 0)
        return after && st->d18->next != NULL && st->d18->next->next != NULL &&
               st->d18->next->next->value == 'D' ? "Ce" : NULL;     /* chef-d'oeuvre */
    pron = find(word);
    if (pron == NULL && n > 3 && word[n - 1] == 'S') {
        word[n - 1] = '\0';
        pron = find(word);
    }
    return pron;
}

/* Put those phonemes in the place of what is between the cursors, as Stage1_Dict does. */
void TV_THISCALL tv_fr_put(Engine *self, const char *pron)
{
    StageCtx *st = &self->stage_ctx[1];
    int moved_end = self->s1_33c != st->d18, moved_start = self->s1_338 != st->d14;
    Node *at = st->d14;

    while (st->d18 != at)
        at = Engine_NodeFree(self, at, 1);
    at = Engine_NodeFree(self, at, 0);
    st->d14 = at;
    for (; *pron != '\0'; pron++)
        at = Engine_NodeAlloc(self, at, 1, 3, (uint8_t)*pron);
    st->d18 = at;
    st->d14 = st->d14->next;
    if (!moved_start)
        self->s1_338 = st->d14;
    if (!moved_end)
        self->s1_33c = at;
    self->s1_321 = 0;                   /* nothing is left to be read */
}

/* Is the word that has been got to, in letters still, a verb with a silent -ent? */
int TV_THISCALL tv_fr_silent_ent(Engine *self)
{
    char word[WORD_ROOM], *w = word, *p;
    int32_t n;

    if (!tv_fr_ext_words || (n = spell(self->s1_338, self->s1_33c, word)) < 5)
        return 0;
    for (p = word; *p != '\0'; p++)
        if (*p == '@')
            w = p + 1;                  /* s'arrêtent */
    n = (int32_t)strlen(w);
    if (n < 5 || strcmp(w + n - 3, "ENT") != 0 || (n > 5 && strcmp(w + n - 5, "AIENT") == 0))
        return 0;
    if (w[n - 4] == 'M')
        return listed(w, g_fr_ment, TV_COUNT(g_fr_ment));
    return !listed(w, g_fr_ent, TV_COUNT(g_fr_ent));
}

/* Do the letters up to stage 1's second cursor end in -ent, with an e after them? */
int TV_THISCALL tv_fr_ente(const Engine *self)
{
    const Node *n = self->stage_ctx[1].d18, *e = n->next;

    if (e != NULL && e->value == '[')   /* where the ending comes off */
        e = e->next;
    return tv_fr_ext_words && n->value == 'T' && e != NULL && e->value == 'E' &&
           n->prev->value == 'N' && n->prev->prev->value == 'E';
}
