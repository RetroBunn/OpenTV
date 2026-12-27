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

/*
 * British numbers.
 *
 * The rule program (stage0.c) has two ways to read three or four digits.  105 and 2450 it
 * reads in pairs, "one oh five" and "twenty-four fifty", which is how a year is read in both
 * countries and a quantity only in one; and $105 and 105th it reads whole, without the "and"
 * that British English has after a hundred, and after a thousand with no hundreds behind it.
 * So here a number that is not a year goes the second way, and gets its "and".
 *
 * Years are what is from 1010 to 1999 and from 2010 to 2099.  2005 is "two thousand and
 * five" as a year too.  What stays as it was besides is a number with a letter in front of
 * it (A105), one that begins with a nought, and a telephone number.
 *
 * These are places in the rule program, where it is about to test the condition there.
 */
extern const uint8_t g_stage0_rules[];
enum {
    RULE_DIGITS  = 0x0957,      /* a number with no comma, s0_vars[0] digits long */
    RULE_PAIRS   = 0x097c,      /* it has three or four, and nothing has said how to read it */
    RULE_WHOLE   = 0x0a4d,      /* the way $105 is read */
    RULE_HUNDRED = 0x091e,      /* "hundred" has been said, and two digits are left */
    RULE_AFTER_4 = 0x0a88,      /* "thousand" has been said in 1005, and three are left */
    RULE_AFTER   = 0x06a0       /* and in 1,005, where the noughts in front have gone */
};
enum { GB_AS_IT_WAS = 1, GB_GROUPS = 8 };

static int is_digit(const Node *n)
{
    return NODE_TYPE(n) == 1 && n->value >= '0' && n->value <= '9';
}

static int between_digits(const Node *n)
{
    return NODE_TYPE(n) == 1 &&
           (n->value == ' ' || n->value == '-' || n->value == '(' || n->value == ')');
}

/*
 * Look at the number under the cursor and what other numbers follow it, and mark the digits
 * that are to be read the way they were.  Returns 1 when more text has to come first; it has
 * changed nothing then, and is asked again.
 *
 * A telephone number is seven digits or more, in groups of which two have three or more, and
 * it has a nought at the front of one, or a plus before it, or ends in three and four; or it
 * is three fours and up, which is a card.  "2400-2500" and "in 2005 105 people" are not.
 */
static int gb_mark_digits(Engine *self)
{
    StageCtx *st = &self->stage_ctx[0];
    Node *n = st->ctl, *own = NULL, *end = NULL;
    int32_t len[GB_GROUPS], groups = 0, big = 0, fours = 0, total = 0, nought = 0, gap, k;

    if (n == NULL || !is_digit(n) || n->b19 == GB_AS_IT_WAS)
        return 0;
    while (groups < GB_GROUPS && is_digit(n)) {
        if (n->value == '0')
            nought = 1;
        for (k = 0; is_digit(n); k++) {
            end = n;
            if (n == st->last)
                return 1;
            n = n->next;
        }
        if (own == NULL)
            own = end;
        len[groups++] = k;
        total += k;
        big += k >= 3;
        fours += k == 4;
        for (gap = 0; gap < 3 && between_digits(n); gap++) {
            if (n == st->last)
                return 1;
            n = n->next;
        }
        if (gap == 0)
            break;
    }
    if (!(big >= 2 && total >= 7 &&
          (nought || self->s0_vars[6] == 7 || (fours == groups && groups >= 3) ||
           (len[groups - 2] == 3 && len[groups - 1] == 4)))) {
        /* by itself, then: s0_vars[6] is 2 when what it follows, with no space, is a word */
        if (self->s0_vars[6] != 2 && (st->ctl->value != '0' || len[0] == 1))
            return 0;
        end = own;
    }
    for (n = st->ctl; ; n = n->next) {
        if (is_digit(n))
            n->b19 = GB_AS_IT_WAS;
        if (n == end)
            break;
    }
    return 0;
}

static void gb_and(Engine *self)
{
    const char *p;

    for (p = "%@ND"; *p != '\0'; p++)
        Stage0_Emit(self, 3, (uint8_t)*p);
}

/* Before a condition of the rule program is tested, in a British voice.  Returns 1 when
 * stage 0 has to stop and wait for more text. */
int tv_gb_number(Engine *self)
{
    const Node *n = self->stage_ctx[0].ctl;
    int32_t v, i;

    switch ((int32_t)(self->s0_ip - g_stage0_rules)) {
    case RULE_DIGITS:
        return gb_mark_digits(self);
    case RULE_PAIRS:
        if (n->b19 == GB_AS_IT_WAS)
            break;
        for (v = 0, i = 0; i < self->s0_vars[0]; i++, n = n->next)
            v = v * 10 + n->value - '0';
        if (v < 1010 || (v >= 2000 && v < 2010) || v >= 2100)
            self->s0_ip = g_stage0_rules + RULE_WHOLE;
        break;
    case RULE_HUNDRED:
        if (n->value != '0' || n->next->value != '0')
            gb_and(self);
        break;
    case RULE_AFTER_4:
        if (n->value == '0')
            gb_and(self);
        break;
    case RULE_AFTER:
        if (self->s0_vars[1] == 0 && !(is_digit(n->next) && is_digit(n->next->next)))
            gb_and(self);
        break;
    default:
        break;
    }
    return 0;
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
