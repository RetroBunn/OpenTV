/*
 * Stage 1: where the stress falls in a word no dictionary knew.
 *
 * Italian spelling marks the stress only on a final vowel, so everything
 * else has to be worked out, and the engine does it in three layers.
 *
 * Stage1_StressWord knows about 600 words by sight -- mostly imperatives
 * with a pronoun on the end, BUTTALA and DECIDITI and INSEGUITELA, where the
 * stress stays where the verb had it -- and for each a pattern of digits,
 * one for each vowel.  It also has a routine for the ending of an infinitive
 * with pronouns attached, Stage1_VerbEnding, whose answer it then does
 * nothing with: the test on the result can only pass for a negative number
 * and the routine never returns one.
 *
 * Stage1_Stress is the rules.  It collects the word's vowels from the end
 * and then: a written grave settles it; a dictionary's stress position
 * settles it; a word ending in a consonant is stressed on its last vowel and
 * a word of one or two vowels on its first; otherwise a table of endings is
 * tried (Stage1_StressPattern), and failing that the stress goes on the
 * third vowel from the end, or the fourth when the third is an I or a U
 * leaning on the vowel after it.
 *
 * A stress is written as a '1' node in front of the vowel.  Stage1_Letters
 * carries it through the spelling rules and Stage1_Marks folds it into the
 * vowel at the end.
 */
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];

static int32_t sx_cls80(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x80);
}

/* One word of the list: its length, the word, and a digit for each vowel. */
typedef struct {
    int32_t len;
    char word[16];
    char pat[8];
} StressWord;

/* The list by first letter, each in order of length and ended by a length of
 * 999.  J, K, Q and W to Z have none. */
/* @0x100533c0 */
extern const tv_ref g_s1_stress_words[26];
/* Which letters are vowels, a byte each from 'A'. */
/* @0x10053428 */
extern const uint8_t g_s1_vowel[26];
/* The stems of the verbs in -ere that are stressed on the ending, each
 * spelled backwards from the consonant before it, and for each consonant
 * where its stems start and how many there are. */
/* @0x10053448 */
extern const tv_ref g_s1_stems[19];
/* @0x10053498 */
extern const int32_t g_s1_stem_first[26];
/* @0x10053500 */
extern const int32_t g_s1_stem_count[26];
/* The ending rules by the word's second-to-last letter: for each a list of
 * strings, ended by "$". */
/* @0x1004e658 */
extern const tv_ref g_s1_stress_pat[26];

int32_t TV_CDECL Stage1_VerbEnding(int32_t len, const char *end);
int32_t TV_THISCALL Stage1_StressWord(Engine *self, Node *first);
void TV_THISCALL Stage1_Stress(Engine *self);
uint8_t TV_THISCALL Stage1_StressFinal(Engine *self);
uint8_t TV_THISCALL Stage1_StressPattern(Engine *self);
void TV_THISCALL Stage1_StressPenult(Engine *self);

/* A '1' in front of a vowel; and when that vowel was the word's first node,
 * the word now starts one node earlier. */
static void sx_mark(Engine *self, Node **slot)
{
    StageCtx *st = &self->stage_ctx[1];

    Engine_NodeAlloc(self, *slot, 0, 3, 0x31);
    if (*slot == st->d14)
        st->d14 = Engine_StagePrev(self, st->d14);
}

/*
 * The ending of an infinitive, or of an imperative, with pronouns on it:
 * how many vowels from the end the verb's own stress is.  `end` is the
 * word's last letter and the word is read backwards from there; 0 is no
 * answer, and so is any word under six letters.
 *
 * First the pronouns come off: -CI -MI -SI -TI -VI -LI, -GLI, and -LA -LE
 * -LO -NE, which may themselves follow -CE -ME -SE -VE, -TE after an R, or
 * -GLIE.  What is left has to end the way a verb does.  After an R it is an
 * infinitive, and -ERE is the hard one: the stems in g_s1_stems are stressed
 * on the ending and the rest on the root.
 *
 * The search through those stems does not start over at the next one: the
 * place in the word stays wherever the last comparison left it.
 */
/* @0x10011c80 */
int32_t TV_CDECL Stage1_VerbEnding(int32_t len, const char *end)
{
    int32_t hit = 0, skip = 0, more = 0, k;
    const char *p;
    char c;

    if (len < 6)
        return 0;

    c = end[0];
    if (c == 'I') {
        switch (end[-1]) {
        case 'C': case 'M': case 'S': case 'T': case 'V':
            skip = 2;
            break;
        case 'L':
            if (end[-2] == 'G') {
                skip = 3;
            } else {
                skip = 2;
                more = 1;
            }
            break;
        default:
            break;
        }
    } else if (end[-1] == 'L') {
        if (c == 'E' || c == 'A' || c == 'O') {
            more = 1;
            skip = 2;
        }
    } else if (end[-1] == 'N') {
        if (c == 'E') {
            more = 1;
            skip = 2;
        }
    }
    if (skip == 0)
        return 0;

    p = end - skip;
    if (more != 0 && p[0] == 'E') {
        switch (p[-1]) {
        case 'C': case 'M': case 'S': case 'V':
            skip += 2;
            break;
        case 'I':
            if (p[-2] == 'L' && p[-3] == 'G')
                skip += 4;
            break;
        case 'T':
            if (p[-2] == 'R')
                skip += 2;
            else if (p[-2] == 'I')
                return 4;
            break;
        default:
            break;
        }
    }

    end -= skip;
    c = *end;
    if (c != 'R') {
        if (skip > 3)
            return 4;
        switch (c) {
        case 'E':
            if (end[-1] != 'T')
                return 0;
            if (end[-2] == 'A' || end[-2] == 'E' || end[-2] == 'I')
                return 3;
            return 0;
        case 'I':
            if (end[-1] == 'S' && end[-2] == 'C' && end[-3] == 'I')
                return 3;
            return 0;
        case 'O':
            if (end[-1] == 'D') {
                if (end[-2] != 'N')
                    return 0;
                if (end[-3] == 'A' || end[-3] == 'E')
                    return 3;
                return 0;
            }
            if (end[-1] == 'M' && end[-2] == 'A' && end[-3] == 'I')
                return 3;
            return 0;
        default:
            return 0;
        }
    }

    end--;
    c = *end;
    if (c == 'A' || c == 'I') {
        if (skip == 6)
            return 4;
        return skip < 4 ? 2 : 3;
    }
    if (c != 'E')
        return 0;

    end--;
    if (len - skip < 2)
        return 0;
    k = (int8_t)*end - 'A';
    if (g_s1_stem_first[k] != 0) {
        int32_t cnt = g_s1_stem_count[k];
        const tv_ref *lp = &g_s1_stems[g_s1_stem_first[k]];

        end--;
        while (cnt > 0) {
            const char *s = TV_REF(char, *lp);

            lp++;
            cnt--;
            while (*s != 0) {
                if (*s != *end)
                    break;
                end--;
                s++;
            }
            if (*s == 0) {
                hit = 1;
                break;
            }
        }
        if (hit != 0) {
            if (skip == 6)
                return 4;
            return skip < 4 ? 2 : 3;
        }
    }
    if (skip == 6)
        return 5;
    return skip < 4 ? 3 : 4;
}

/*
 * The word from `first`, looked up in the list of words known by their
 * stress.  1 when it was there, and its '1's and '2's are then in place.
 *
 * The letters are copied out first, at most twenty-six, skipping any stress
 * digits already among them.  A word of five to fifteen letters is then
 * searched for among the words of its first letter and its length.  When it
 * is found, any digits it had are taken out and the pattern's are put in:
 * the pattern has a character for each vowel, and one above '0' goes in
 * front of that vowel as a node.
 *
 * Two things here are the original's and are kept.  The loop that puts the
 * pattern in counts nodes, not letters, so a digit it removes uses up one of
 * the word's turns.  And the test for a first letter past 'Z' looks at the
 * byte in front of the copy, which is always zero.
 */
/* @0x10011a40 */
int32_t TV_THISCALL Stage1_StressWord(Engine *self, Node *first)
{
    StageCtx *st = &self->stage_ctx[1];
    /* eight zero bytes and a sentinel in front of the copy, as the original's
     * frame has: Stage1_VerbEnding reads backwards off the start of a short
     * word */
    char buf[12 + 28];
    char *w = buf + 12;
    const StressWord *list = NULL, *e;
    Node *at = first, *nd = first;
    int32_t n = 0, count = 0, k;
    int8_t c;

    memset(buf, 0, 12);
    c = (int8_t)at->value;
    for (;;) {
        if (!((c >= 0x41 && c <= 0x5a) || c == 0x60 || c == 0x31 || c == 0x32))
            break;
        if (n > 0x19)
            return 0;
        if (c != 0x31 && c != 0x32)
            w[n++] = (char)c;
        at = at->next;
        if (at == NULL)
            break;
        c = (int8_t)at->value;
    }
    w[n] = 0;

    k = Stage1_VerbEnding(n, &w[n - 1]);
    if (k < 0) {
        /* never: see the top of the file */
        for (at = at->prev; at != NULL; at = at->prev) {
            c = (int8_t)at->value;
            if (c >= 0x41 && c <= 0x5a && g_s1_vowel[c - 'A'] != 0) {
                count++;
                if (k == count) {
                    Engine_NodeAlloc(self, at, 0, 3, 0x31);
                    if (at == st->d14)
                        st->d14 = Engine_StagePrev(self, st->d14);
                    return 1;
                }
            }
        }
    }

    if (n < 5 || n > 0xf)
        return 0;
    if ((int8_t)w[0] >= 0x41 && (int8_t)w[-1] <= 0x5a) {
        tv_ref r = g_s1_stress_words[(int8_t)w[0] - 'A'];

        if (TV_REF_OK(r))
            list = TV_REF(StressWord, r);
    }
    if (list == NULL)
        return 0;

    e = list;
    while (e->len < n)
        e++;
    if (e->len != n)
        return 0;
    while (strcmp(w, e->word) != 0) {
        e++;
        if (e->len != n)
            return 0;
    }

    for (; n > 0; n--) {
        if (nd->value == 0x31 || nd->value == 0x32)
            Engine_NodeFree(self, nd, 1);
        if (g_s1_vowel[(int32_t)(int8_t)nd->value - 'A'] != 0) {
            char d = e->pat[count];

            if ((int8_t)d > 0x30) {
                Engine_NodeAlloc(self, nd, 0, 3, (uint8_t)d);
                if (nd == st->d14)
                    st->d14 = Engine_StagePrev(self, st->d14);
            }
            count++;
        }
        nd = nd->next;
    }
    return 1;
}

/*
 * The rules.  See the top of the file.
 *
 * The vowels are collected walking back from the word's last letter to the
 * scan cursor, twelve at most.  A '`' on the way is a written accent: it and
 * the vowel before it change places, the vowel's old node becoming the '1',
 * and nothing more is done.
 */
/* @0x100115e0 */
void TV_THISCALL Stage1_Stress(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    uint8_t grave = 0;
    Node *at;
    int i;

    for (i = 0; i < 13; i++)
        self->s1_vowel[i] = NULL;
    self->s1_nvowel = 0;
    self->s1_at = st->d18;
    if (st->scan != st->d18) {
        do {
            if (self->s1_nvowel >= 0xc)
                break;
            at = self->s1_at;
            switch (at->value) {
            case 'A': case 'E': case 'I': case 'O': case 'U':
                self->s1_vowel[self->s1_nvowel] = at;
                self->s1_nvowel++;
                break;
            case 0x60:
                grave = 1;
                at->value = at->prev->value;
                self->s1_at->prev->value = 0x31;
                self->s1_at->prev->flags =
                    (self->s1_at->prev->flags & ~4u) | 3u;
                break;
            default:
                break;
            }
            self->s1_at = Engine_StagePrev(self, self->s1_at);
        } while (self->s1_at != st->scan);
    }
    if (grave != 0)
        return;

    if (self->s1_321 != 0) {
        sx_mark(self, &self->s1_vowel[self->s1_321 - 1]);
        return;
    }
#if !defined(TV_HOOK_BUILD)
    if (tv_it_ext_words) {              /* OpenTV: better.c */
        char word[TV_IT_WORD + 1];
        int n = tv_it_letters(self, word), k = n != 0 ? tv_it_stress(word, n) : -1;

        if (k >= 0) {
            for (at = self->s1_334->next; k > 0; k--)
                at = at->next;
            sx_mark(self, &at);
            return;
        }
    }
#endif
    if (Stage1_StressFinal(self) == 1)
        return;
    if (Stage1_StressPattern(self) == 1)
        return;
    Stage1_StressPenult(self);
}

/*
 * The short cases.  A word that ends in a consonant -- an R, or a phoneme
 * row 1 marks 0x20 -- and has two vowels or more is stressed on its last,
 * or on the one before when the consonant is an S.  Otherwise a word of two
 * vowels is stressed on the first of them and a word of one on that one.
 *
 * The first case does not move the word's start when it marks the first
 * node, which the other two do.
 */
/* @0x10011720 */
uint8_t TV_THISCALL Stage1_StressFinal(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    uint8_t c = st->d18->value;

    if ((g_100546c8[sx_cls80(c)] & 0x20) || c == 0x52) {
        if (self->s1_nvowel >= 2) {
            if (c == 0x53)
                Engine_NodeAlloc(self, self->s1_vowel[1], 0, 3, 0x31);
            else
                Engine_NodeAlloc(self, self->s1_vowel[0], 0, 3, 0x31);
            return 1;
        }
    }
    if (self->s1_nvowel == 2) {
        sx_mark(self, &self->s1_vowel[1]);
        return 1;
    }
    if (self->s1_nvowel == 1) {
        sx_mark(self, &self->s1_vowel[0]);
        return 1;
    }
    return 0;
}

/*
 * The endings table.
 *
 * A word ending in A or O plus a vowel other than E is stressed on that A or
 * O at once.  Otherwise the second-to-last letter picks a list of rules,
 * each a string read against the word backwards from its last letter:
 *
 *   letters    must match, one node back for each
 *   #xyz=      matches any letter that is not one of xyz
 *   ,          ends the rule without a match
 *   =d         the rule matched: stress the d'th vowel from the end
 *   %...       the rule starts one letter further back
 *
 * and the list ends with "$".  A rule whose vowel the word does not have is
 * passed over.
 */
/* @0x10011800 */
uint8_t TV_THISCALL Stage1_StressPattern(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *at = Engine_StagePrev(self, st->d18);
    const tv_ref *tab;
    const uint8_t *s;
    int32_t hit = 0, rule = 0, idx;
    uint8_t c, v;

    self->s1_at = at;
    c = at->value;
    if ((c == 0x41 || c == 0x4f) && st->d18->value != 0x45) {
        Engine_NodeAlloc(self, at, 0, 3, 0x31);
        return 1;
    }
    if (c < 0x41 || c > 0x5a)
        return 0;               /* the original reads past the table */

    tab = &g_s1_stress_pat[(int8_t)(c - 0x41)];
    s = TV_REF(uint8_t, TV_REF(tv_ref, *tab)[0]);
    if (s[0] == 0x25) {
        s += 4;
        self->s1_at = Engine_StagePrev(self, at);
    } else {
        self->s1_at = st->d18;
    }

    for (;;) {
        if (*s == 0x24)
            return 0;
        for (;;) {
            at = self->s1_at;
            c = *s;
            if (at->value == c) {
                if (c != 0x2c) {
                    for (;;) {
                        if (*s == 0x3d) {
                            hit = 1;
                            break;
                        }
                        s++;
                        if (*s == 0x2c)
                            break;
                    }
                }
                if (hit == 1)
                    break;
                s++;
                self->s1_at = Engine_StagePrev(self, at);
                if (st->cur != self->s1_at)
                    continue;
                break;
            }
            if (c == 0x2c || c == 0)
                break;
            if (c != 0x23) {
                s++;
                continue;
            }
            hit = 1;
            s++;
            if (*s == 0x3d)
                break;
            v = self->s1_at->value;
            for (;;) {
                if (*s == v) {
                    hit = 0;
                    break;
                }
                s++;
                if (*s == 0x3d)
                    break;
            }
            break;
        }
        if (hit == 1) {
            idx = (int32_t)(int8_t)s[1] - 0x31;
            if (self->s1_vowel[idx] != NULL) {
                sx_mark(self, &self->s1_vowel[idx]);
                return 1;
            }
            hit = 0;
        }
        rule++;
        s = TV_REF(uint8_t, TV_REF(tv_ref, *tab)[rule]);
        self->s1_at = st->d18;
        if (s[0] == 0x25) {
            s += 4;
            self->s1_at = Engine_StagePrev(self, st->d18);
            self->s1_at = Engine_StagePrev(self, self->s1_at);
        }
    }
}

/*
 * What is left: the third vowel from the end, unless it is an I or a U
 * standing right before the second and the word has a fourth, which then
 * takes it.
 */
/* @0x100119b0 */
void TV_THISCALL Stage1_StressPenult(Engine *self)
{
    Node *v = self->s1_vowel[2];
    uint8_t c;

    if (v == NULL)
        return;                 /* nothing to stress; the original faults */
    c = v->value;

    if ((c == 0x55 || c == 0x49) && self->s1_vowel[1] == v->next &&
        self->s1_nvowel > 3) {
        sx_mark(self, &self->s1_vowel[3]);
        return;
    }
    sx_mark(self, &self->s1_vowel[2]);
}
