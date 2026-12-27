/*
 * OpenTV's own words: what the dictionary and the letter rules get wrong.
 *
 * Centigram's dictionary is of 1997 and has six thousand words in it.  A word it does not
 * have is taken apart -- *closets* is *closet* and an S -- and what is left is read by
 * letter rules, which are good ones, but start "closet" with "close", give "wounded" the
 * vowel of "found", and put the weight of "inbox" on its second half.  Lernout & Hauspie,
 * who had the engine next, added fourteen words to the dictionary.  Those are here, and so
 * are the others that came up when the common words of English were held against pronouncing
 * dictionaries.
 *
 * There are two lists, each the generated form of a text file in lang/eng/data:
 *
 *   en_words.txt   the words the engine gets wrong (TVTTS_EXT_WORDS)
 *   gb_words.txt   the words British English says its own way, whenever the voice is
 *                  British, and before the other list
 *
 * A pronunciation is written as in tvtts_add_lexicon, in the phonemes stage 1 works with,
 * so everything that is done to a word of the dictionary is done to these: the stress
 * moves with the sentence, and the T of "Labour party" and the L of "schedule" come out as
 * that place in the word has them.  Neither list has a word in it that the dictionary marks
 * as one of the small ones -- *what*, *of*, *than* -- because an entry has no way to say so.
 *
 * The lookup is from the front of Lexicon_Try, and so it is made for a whole word and for
 * every stem that is left when an ending comes off.  One line for *schedule* is enough for
 * *schedules* and *scheduled*.
 */
#include "engine.h"
#include "crt.h"

int tv_ext_words = 0;

#if !defined(TV_HOOK_BUILD)

typedef struct {
    const char *word;           /* upper case, with @ for an apostrophe, as stage 1 has it */
    const char *pron;
} TvWord;

#include "en_words.h"
#include "gb_words.h"

#define TV_COUNT(t) ((int32_t)(sizeof (t) / sizeof (t)[0]))

static const char *find(const TvWord *t, int32_t n, const char *word)
{
    int32_t lo = 0, hi = n - 1;

    while (lo <= hi) {
        int32_t mid = lo + ((hi - lo) >> 1);
        int d = tv_strcmp(word, t[mid].word);

        if (d == 0)
            return t[mid].pron;
        if (d < 0)
            hi = mid - 1;
        else
            lo = mid + 1;
    }
    return NULL;
}

/* Say the letters between st->d14 and st->d18 as a list has them, if one does. */
uint8_t tv_words_try(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    const char *pron = NULL;
    char word[TV_WORDS_LONGEST + 1];
    int32_t i = 0;
    Node *n;

    if (!tv_ext_words && !TV_GB(self))
        return 0;
    for (n = st->d14; ; n = n->next) {
        if (n == NULL || i >= TV_WORDS_LONGEST)
            return 0;
        word[i++] = (char)n->value;
        if (n == st->d18)
            break;
    }
    word[i] = '\0';

    if (TV_GB(self)) {
        pron = find(g_gb_words, TV_COUNT(g_gb_words), word);
        if (pron != NULL)
            self->gb_word = 1;
    }
    if (pron == NULL && tv_ext_words)
        pron = find(g_en_words, TV_COUNT(g_en_words), word);
    return pron != NULL ? UserLex_Put(self, pron) : 0;
}

/* The numbers a measure can come after, as stage 1 leaves the words for them.  Not *one*,
 * which is also *won*. */
static const char *const g_number_words[] = {
    "TB", "Tb", "XRE", "Fg", "FIV", "SiKS", "SeV|N", "AT", "NIN", "TeN", "ELeVn", "TWejV",
    "TWeLV", "TWeNTE", "TWvNE", "XRtE", "X3tE", "X3TE", "FgtE", "FgTE", "FiFTE", "HvNDR|D",
    "XfZnD", "XfZ@ND", "HaF", "KWgT3", NULL
};

/* And the articles, which nobody puts in front of "Fig. 5". */
static const char *const g_articles[] = { "@", "@N", "aN", "x@", "xE", NULL };

/* Is the word that has just gone past one of these, or, with `figures`, a number written
 * in figures?  Stage 1 has had it by now, so it is phonemes; a figure left a mark on the
 * node in front of them (s0_1c1c). */
static int comes_after(Node *n, const char *const *words, int figures)
{
    char said[16];
    int32_t k = 0, guard = 0;

    while (n != NULL && NODE_TYPE(n) != 3 && ++guard < 8)
        n = n->prev;
    for (; n != NULL && NODE_TYPE(n) == 3 && k < 15; n = n->prev) {
        if (n->value == '&' || n->value == '%')
            break;
        if (n->value != ' ' && n->value != '[' && n->value != 'R')
            said[k++] = (char)n->value;
    }
    if (n == NULL || k == 0 || (n->value != '&' && n->value != '%'))
        return 0;
    if (figures && n->b14 == 2)
        return 1;
    for (; *words != NULL; words++) {
        const char *w = *words;
        int32_t j = k;

        for (; *w != '\0'; w++) {
            if (*w == 'R')              /* the British voices have an R here to link with */
                continue;
            if (j == 0 || *w != said[j - 1])
                break;
            j--;
        }
        if (j == 0 && *w == '\0')
            return 1;
    }
    return 0;
}

/*
 * Stage 0 has nine abbreviations that are words as well, and looks at what is around the
 * days and the months among them but not at the rest: "Log in." was "log inches", and so
 * was every *in* that ended a text or a line, "a gal" was "a gallons" and "I ate a fig."
 * was "a figure".  `said` is what it would say; the answer is whether to leave the word
 * alone.  A measure needs a number in front of it.  A figure would have one after it, but
 * that has not arrived yet, so there it is an article in front that says it is the fruit.
 */
int tv_words_abbr(Engine *self, uint8_t list, const char *said)
{
    Node *before = self->stage_ctx[0].d14->prev;

    if (list != 17 || !tv_ext_words)
        return 0;
    switch (said[1]) {
    case 'i':                           /* &i1NC|Z */
    case 'G':                           /* &Ga1j@NZ */
        return !comes_after(before, g_number_words, 1);
    case 'F':                           /* &Fi1GY3 */
    case 'P':                           /* &PRoP|Zi1s@N */
        return comes_after(before, g_articles, 0);
    default:
        return 0;
    }
}

/* Numbers and abbreviations are written out in phonemes, so no rule for a word reaches
 * them, and they are written as Americans say them: 20 is "twunny" and 30 "thirdy". */
const char *tv_words_gb_text(const char *said)
{
    static const char *const gb[][2] = {
        { "&TWv1NE",     "&TWe1NTE" },
        { "&X31tE",      "&X31TE" },
        { "&Fg1tE",      "&Fg1TE" },
        { "&Fi1FDE",     "&Fi1FTE" },
        { "&Se1V|NDE",   "&Se1V|NTE" },
        { "&A1tE",       "&A1TE" },
        { "&NI1NDE",     "&NI1NTE" },
        { "&Fi1GY3",     "&Fi1G3" },            /* fig. */
        { "&LbTe2N@NT",  "&LeFTe2N@NT" },       /* lieut. */
        { "&Mo1RC",      "&Mr1C" },             /* Mar. */
        { "&Tb1ZDA",     "&CYb1ZDA" },          /* Tue. */
    };
    int32_t i;

    for (i = 0; i < TV_COUNT(gb); i++)
        if (tv_strcmp(said, gb[i][0]) == 0)
            return gb[i][1];
    return said;
}

#else

/* The original's own code, patched over it a function at a time, does as it did. */
int tv_words_abbr(Engine *self, uint8_t list, const char *said)
{
    (void)self;
    (void)list;
    (void)said;
    return 0;
}

const char *tv_words_gb_text(const char *said)
{
    return said;
}

#endif
