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
    RULE_AFTER   = 0x06a0,      /* and in 1,005, where the noughts in front have gone */
    RULE_TOKEN   = 0x0016,      /* something new is under the cursor */
    RULE_SUM     = 0x03e9,      /* what comes after a $ */
    RULE_UNIT    = 0x04cd,      /* the sum has been said and "dollars" has not */
    RULE_CENTS   = 0x0513       /* so have the cents, and there is not just one of them */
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

/*
 * Pounds.
 *
 * The rule program knows about dollars, and TextIn made a word of the pound sign before it
 * got there: "pound one point five zero".  In British English the sign comes through and
 * goes the way of the $, with these words for dollars and cents.  Besides that a sum with
 * no pounds in it is said in pence; a letter for thousands or millions right behind the
 * figures is said, which British papers write for a dollar too; and "a £5 note" is a five
 * pound note.
 */
enum { SUM_POUNDS = 1, SUM_ABUTS = 2, SUM_BEFORE_NOUN = 4, SUM_PENCE = 8 };

const char *tv_gb_money(Engine *self, const char *said)
{
    int pounds = (self->gb_money & SUM_POUNDS) != 0;

    if (tv_strcmp(said, "&Do1L3Z") == 0) {
        if (self->gb_money & SUM_BEFORE_NOUN)
            return pounds ? "&Pf1ND" : "&Do1L3";
        return pounds ? "&Pf1NDZ" : said;
    }
    if (!pounds)
        return said;
    if (tv_strcmp(said, "&Do1L3") == 0)
        return "&Pf1ND";
    if (tv_strcmp(said, "&Se1NT") == 0)     /* "a £1.50 deal" has "cent" as well */
        return self->gb_money & SUM_PENCE ? "&Pe1NS" : "&Pe1NE";
    if (tv_strcmp(said, "&Se1NTS") == 0)
        return "&Pe1NS";
    return said;
}

static const char *const sum_scale[][2] = {
    { "k",  "&Xf1Z@ND" }, { "m",  "&Mi1jY@N" },  { "mn", "&Mi1jY@N" },
    { "b",  "&Bi1jY@N" }, { "bn", "&Bi1jY@N" },
    { "t",  "&TRi1jY@N" }, { "tn", "&TRi1jY@N" },
};

/* "£5M" becomes "£5m" in the caller's text, before CamelCase is read as two words and
 * the M is taken for the start of one. */
void tv_gb_sums(char *text, uint32_t len)
{
    uint32_t i = 0, k, n;
    int32_t j;
    char word[3];

    while (i < len) {
        if ((uint8_t)text[i] != 0xa3 && text[i] != '$') {
            i++;
            continue;
        }
        k = ++i;
        while (i < len && ((text[i] >= '0' && text[i] <= '9') ||
                           (i > k && (text[i] == ',' || text[i] == '.'))))
            i++;
        if (i == k)
            continue;
        for (n = 0; i + n < len; n++) {
            char c = text[i + n];

            if (c >= 'A' && c <= 'Z')
                c += 0x20;
            if (c < 'a' || c > 'z')
                break;
            if (n < 2)
                word[n] = c;
        }
        if (n == 0 || n > 2)
            continue;
        word[n] = '\0';
        for (j = 0; j < TV_COUNT(sum_scale); j++)
            if (tv_strcmp(word, sum_scale[j][0]) == 0)
                for (k = 0; k < n; k++)
                    text[i + k] = word[k];
    }
}

/* The word between st->d14 and st->scan comes after a sum: how to say it if it is a letter
 * or two for a big number.  With pence or tenths the figures are still there in front of it;
 * without them they have gone, and SUM_ABUTS says whether there was a space. */
const char *tv_gb_sum_word(Engine *self)
{
    static const char *const noun[] = { "note", "notes", "coin", "coins", "bill", "bills" };
    StageCtx *st = &self->stage_ctx[0];
    const Node *n = st->d14, *before = n->prev;
    int figures = before != NULL && NODE_TYPE(before) == 1;
    char word[8];
    int32_t i, k = 0;

    for (; ; n = n->next) {
        if (n == NULL || k >= (int32_t)sizeof word - 1)
            return NULL;
        word[k++] = (char)(n->value >= 'A' && n->value <= 'Z' ? n->value + 0x20 : n->value);
        if (n == st->scan)
            break;
    }
    word[k] = '\0';
    if (figures ? is_digit(before) : (self->gb_money & SUM_ABUTS) != 0)
        for (i = 0; i < TV_COUNT(sum_scale); i++)
            if (tv_strcmp(word, sum_scale[i][0]) == 0)
                return sum_scale[i][1];
    if (!figures)
        for (i = 0; i < TV_COUNT(noun); i++)
            if (tv_strcmp(word, noun[i]) == 0)
                self->gb_money |= SUM_BEFORE_NOUN;
    return NULL;
}

/* Whether "million" or the like follows n, over any spaces.  -1 when more text has to come
 * before that can be told. */
static int sum_word_follows(const Engine *self, const Node *n)
{
    static const char *const big[] = { "thousand", "million", "billion", "trillion" };
    const Node *last = self->stage_ctx[0].last;
    char word[10];
    int32_t i, k = 0;

    for (; ; n = n->next) {
        uint8_t c = NODE_TYPE(n) == 1 ? n->value : 0;

        if (c >= 'A' && c <= 'Z')
            c += 0x20;
        if (c >= 'a' && c <= 'z') {
            word[k++] = (char)c;
            if (k == (int32_t)sizeof word)
                return 0;
        } else if (c != ' ' || k != 0) {
            break;
        }
        if (n == last)
            return -1;
    }
    word[k] = '\0';
    for (i = 0; i < TV_COUNT(big); i++)
        if (tv_strcmp(word, big[i]) == 0)
            return 1;
    return 0;
}

/* £0.50 is fifty pence: take the nought away, and what is left is read as $.50 is.
 * Returns 1 when more text has to come first. */
static int gb_only_pence(Engine *self)
{
    StageCtx *st = &self->stage_ctx[0];
    const Node *n = st->ctl;
    uint8_t c[5];
    int32_t i;

    if (n->value != '0')
        return 0;
    for (i = 0; i < 5; i++) {
        c[i] = NODE_TYPE(n) == 1 ? n->value : 0;
        if (i == 4)
            break;
        if (i == 1 ? c[i] != '.' : !is_digit(n))
            return 0;
        if (n == st->last)
            return 1;
        n = n->next;
    }
    if ((c[2] == '0' && c[3] == '0') || (c[4] >= '0' && c[4] <= '9') ||
        (c[4] >= 'A' && c[4] <= 'Z') || (c[4] >= 'a' && c[4] <= 'z'))
        return 0;
    i = sum_word_follows(self, n);
    if (i != 0)
        return i < 0;
    st->d14 = Engine_StageNext(self, st->ctl);
    st->ctl = st->d14;
    st->scan = Engine_NodeFree(self, st->scan, 1);
    return 0;
}

/* Before a condition of the rule program is tested, in a British voice.  Returns 1 when
 * stage 0 has to stop and wait for more text. */
int tv_gb_number(Engine *self)
{
    Node *n = self->stage_ctx[0].ctl;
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
    case RULE_TOKEN:
        if (n->value == 0xa3) {
            n->value = '$';
            self->gb_money = SUM_POUNDS;
        } else if (n->value == '$') {
            self->gb_money = 0;
        }
        break;
    case RULE_SUM:
        if (self->gb_money & SUM_POUNDS)
            return gb_only_pence(self);
        break;
    case RULE_UNIT:
        n = self->stage_ctx[0].scan;
        if (n == NULL)
            return 1;
        self->gb_money &= SUM_POUNDS;
        if (NODE_TYPE(n) == 1 && ((n->value >= 'a' && n->value <= 'z') ||
                                  (n->value >= 'A' && n->value <= 'Z')))
            self->gb_money |= SUM_ABUTS;
        break;
    case RULE_CENTS:
        self->gb_money |= SUM_PENCE;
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
