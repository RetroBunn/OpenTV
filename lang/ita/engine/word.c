/*
 * Stage 1, the driver: one word at a time.
 *
 * Stage 0 leaves each word as a mark node -- a '&', type 2 -- followed by its
 * letters, still type 2 and still capitals, with a '`' for a grave accent and
 * a '~' straight after the mark for a word the text asked to have emphasised.
 * Stage 1 turns the letters into phonemes.  For each word it tries, in order:
 *
 *   the exception lexicon         Stage1_Lexicon, in stage1.c
 *   the function-word dictionary  Stage1_Dict(1)
 *   the stem dictionary           Stage1_Dict(2), with the final vowel off
 *   the stress word list          Stage1_StressWord, in stress.c
 *   the stress rules              Stage1_Stress, in stress.c
 *
 * and then, unless one of the lexicons gave the phonemes outright, runs the
 * spelling rules over it (Stage1_Letters, in letters.c).
 *
 * None of this is in the Spanish engine, whose stage 1 is a single switch on
 * the letter.  Italian's is table-driven from end to end: two dictionaries
 * packed five bits to a letter and six to a phoneme, a list of words by their
 * stress, and the spelling rules as strings.
 *
 * Along the way each word is given a category and an ending class, and the
 * two before it are remembered, because the dictionaries hold words whose
 * reading depends on what came before -- see Stage1_Context.
 */
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];

static int32_t wd_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t wd_cls80(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x80);
}

/* The two dictionaries: twenty-six stored addresses, one a letter, and the
 * end of the last.  Each letter's is a table by length of where the words of
 * that length begin. */
/* @0x1005b500 */
extern const tv_ref g_s1_dict_words[27];
/* @0x100578c0 */
extern const tv_ref g_s1_dict_stems[27];

/* Packing a word: three states, and for each the mask and shift that put the
 * next letter into the byte being filled, the mask for what spills into the
 * byte after, the state that follows, the state the unpacking starts in when
 * the word ended here, and the mask over the last byte's used bits. */
/* @0x100488d8 */
extern const int32_t g_s1_pack[3][6];
/* Unpacking the phonemes: four states, six bits each out of three bytes. */
/* @0x10048920 */
extern const int32_t g_s1_unpack[4][4];
/* How many bytes that many phonemes take, by the state the word ended in. */
/* @0x10048960 */
extern const uint8_t g_s1_replen[3 * 17];

/* What may come before a word, sixteen lists of fifty. */
/* @0x100549c8 */
extern const uint8_t g_s1_context[16][50];

uint8_t TV_THISCALL Stage1_Word(Engine *self);
void TV_THISCALL Stage1_Shift(Engine *self);
uint8_t TV_THISCALL Stage1_Ahead(Engine *self);
Node *TV_THISCALL Stage1_Finish(Engine *self);
void TV_THISCALL Stage1_Marks(Engine *self);
uint8_t TV_THISCALL Stage1_Lookup(Engine *self);
uint8_t TV_THISCALL Stage1_Context(Engine *self);
uint8_t TV_THISCALL Stage1_Dict(Engine *self, int32_t which);
int32_t TV_THISCALL Stage1_Trill(Engine *self, int32_t unused);
/* stress.c */
int32_t TV_THISCALL Stage1_StressWord(Engine *self, Node *first);
void TV_THISCALL Stage1_Stress(Engine *self);
/* letters.c */
void TV_THISCALL Stage1_Letters(Engine *self);

/* @0x10011f60 */
void TV_THISCALL Stage1_Reset(Engine *self)
{
    self->stage_ctx[1].type_mask = 6;
    self->s1_334 = NULL;
    self->s1_338 = NULL;
    self->s1_33c = NULL;
    self->s1_328 = NULL;
    self->s1_32c = NULL;
    self->s1_318 = 0;
    self->s1_330 = 0;
    self->s1_348 = 0;
}

/*
 * One step: read a word, look far enough past it to know it is whole, then
 * finish the one before and hand it on.
 *
 * A word is not released until the next has been read, which is what lets
 * the context rules see both.  When there is no more to look at the step
 * passes on any pause phonemes it is standing on and stops.
 */
/* @0x10011fa0 */
uint8_t TV_THISCALL Stage1_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *n;

    Engine_StageBegin(self, st);
    if (st->cur == st->scan) {
        if (!Stage1_Word(self))
            return Engine_StageEnd(self);
        Stage1_Shift(self);
    }
    if (Stage1_Ahead(self)) {
        Stage1_Word(self);
        n = Stage1_Finish(self);
        st->ctl = n;
        st->cur = n;
        st->scan = Engine_StageNext(self, self->s1_33c);
        Stage1_Shift(self);
        return Engine_StageEnd(self);
    }
    while (st->cur != NULL) {
        if (!(g_100546c8[wd_cls80(st->cur->value)] & 0x40))
            break;
        self->s1_330 = 0;
        st->cur = Engine_StageNext(self, st->cur);
    }
    return Engine_StageEnd(self);
}

/*
 * Hand the finished word on: drop it when the rate class says to speak only
 * every so many, else take the '[' nodes out of it, soften its r's, and say
 * what its last phoneme was.
 */
/* @0x10012080 */
Node *TV_THISCALL Stage1_Finish(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *w = self->s1_328;
    Node *end, *p, *nx;

    if ((w->flags & 7) != 3 || (g_100546c8[wd_cls80(w->value)] & 0x40))
        return Engine_StageNext(self, w);

    if (st->p_30 != 0) {
        int drop = 1;

        if (w->b15 == 0 || w->b15 == 6) {
            self->s1_318 = (self->s1_318 + 1) % st->p_30;
            if (self->s1_318 == 0)
                drop = 0;
        }
        if (drop) {
            if (self->s1_32c != w) {
                do {
                    self->s1_328 = Engine_NodeFree(self, self->s1_328, 1);
                } while (self->s1_328 != self->s1_32c);
            }
            return Engine_NodeFree(self, self->s1_328, 1);
        }
    }

    end = Engine_StageNext(self, self->s1_32c);
    p = self->s1_328;
    if (p != end) {
        while (p != NULL) {
            nx = Engine_StageNext(self, p);
            if (p->value == 0x5b)
                Engine_NodeFree(self, p, 0);
            p = nx;
            if (nx == end)
                break;
        }
    }
    if ((st->p_34 & 0x100) || st->p_1c == 0)
        Stage1_Trill(self, 0);
    nx = Engine_StageNext(self, self->s1_32c);
    self->s1_330 = (int32_t)(int8_t)nx->prev->value;
    return nx;
}

/* The word just read becomes the word to finish. */
/* @0x100121b0 */
void TV_THISCALL Stage1_Shift(Engine *self)
{
    self->s1_344 = 0;
    self->s1_328 = self->s1_334;
    self->s1_334 = NULL;
    self->s1_340 = self->s1_33c;
    self->s1_32c = self->s1_33c;
    self->s1_33c = NULL;
}

/*
 * Look ahead for where the next word starts.  1 when there is something to
 * read -- a node of a type this stage takes, twelve nodes without one, or a
 * 'C' of type 0 -- and 0 when the window ran out first.
 */
/* @0x100121f0 */
uint8_t TV_THISCALL Stage1_Ahead(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *a;

    for (;;) {
        a = self->s1_340;
        if (st->last == a) {
            st->scan = self->s1_340;
            return 0;
        }
        a = Engine_StageNext(self, a);
        self->s1_340 = a;
        if (Engine_TypeSelected(self, a))
            break;
        self->s1_344++;
        if (self->s1_344 >= 0xc)
            break;
        a = self->s1_340;
        if ((a->flags & 7) == 0 && a->value == 0x43)
            break;
    }
    st->scan = self->s1_340;
    return 1;
}

/*
 * The spelling rules, on a word that has its stress.  OpenTV: with what better.c knows about
 * where the stress is and about the vowel that has it.  `word` is as it was read, and n is how
 * long it is, or 0 for the rules by themselves.
 */
static void s1_letters(Engine *self, const char *word, int n)
{
#if !defined(TV_HOOK_BUILD)
    int at = 0, to, open = -1;
    Node *p = self->s1_334->next, *q;

    if (n != 0) {
        while (p != NULL && p->value != '1' && p != self->s1_33c) {
            p = p->next;
            at++;
        }
        if (p != NULL && p->value == '1' && p != self->s1_33c && at < n && word[n - 1] != '`') {
            to = tv_it_ext_words ? tv_it_beside(word, n, at) : at;
            for (; at < to; at++) {             /* the mark changes places with its vowel */
                p->value = p->next->value;
                p = p->next;
                p->value = '1';
            }
            for (; at > to; at--) {
                q = p->prev;
                p->value = q->value;
                q->value = '1';
                p = q;
            }
        }
        if (tv_it_ext_vowels && at < n && p != NULL && p->value == '1' &&
            (word[at] == 'E' || word[at] == 'O'))
            open = tv_it_open(word, n, at);
    }
    Stage1_Letters(self);
    if (open >= 0)
        tv_it_set_open(self, open);
#else
    (void)word;
    (void)n;
    Stage1_Letters(self);
#endif
}

/*
 * Read the word at the scan cursor.
 *
 * A type 2 node is a word's mark, and what follows is its letters: they are
 * checked, looked up, stressed and turned into phonemes here.  A type 3 node
 * is something already in phonemes -- punctuation, a pause -- and the run of
 * them is taken as one item, with a category of its own when it is the
 * abbreviation mark '%' followed by a letter.
 */
/* @0x10012280 */
uint8_t TV_THISCALL Stage1_Word(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *n = st->scan;
    Node *f, *p;
    uint32_t type;
    int8_t c;
    char word[TV_IT_WORD + 1];
    int letters = 0;

    if (n == NULL)
        return 0;
    self->s1_334 = n;
    self->s1_33c = n;
    type = n->flags & 7;

    if (type == 3) {
        for (;;) {
            n = Engine_StageNext(self, n);
            if (n == NULL || (n->flags & 7) != 3)
                break;
            if (!(g_100546c8[wd_cls0(n->value)] & 0x80) &&
                !(g_100546c8[wd_cls80(n->value)] & 2))
                break;
            self->s1_33c = n;
        }
        p = Engine_StagePrev(self, self->s1_33c);
        if (p != NULL) {
            if (p->value == 0x25) {
                switch ((int8_t)self->s1_33c->value) {
                case 'A': case 'D':
                    self->s1_cat = 7;
                    self->s1_agr = 0;
                    break;
                case 'C': case 'M': case 'N': case 'S': case 'T': case 'V':
                    self->s1_cat = 0xb;
                    self->s1_agr = 0;
                    break;
                case 'E': case 'O':
                    self->s1_cat = 0x11;
                    self->s1_agr = 0;
                    break;
                case 'I':
                    self->s1_cat = 1;
                    self->s1_agr = 4;
                    break;
                case 'L':
                    self->s1_cat = 1;
                    self->s1_agr = 1;
                    break;
                default:
                    self->s1_agr = 0;
                    self->s1_cat = 0;
                    break;
                }
            } else {
                self->s1_agr = 0;
                self->s1_cat = 0;
            }
        }
        self->s1_prev2[0] = self->s1_prev[0];
        self->s1_prev2[1] = self->s1_prev[1];
        self->s1_prev[1] = self->s1_agr;
        self->s1_prev[0] = self->s1_cat;
        self->s1_334->b15 = self->s1_cat;
        Stage1_Marks(self);
        return 1;
    }
    if (type != 2)
        return 1;

    f = Engine_StageNext(self, n);
    if (f->value == 0x60)
        f->value = 0x49;
    if (f->value == 0x7e) {
        self->s1_322 = 1;
        f = Engine_NodeFree(self, f, 1);
    } else {
        self->s1_322 = 0;
    }
    if (!(self->s1_334->value == 0x26 && f != NULL && (f->flags & 7) == 2 &&
          (int8_t)f->value >= 0x41 && (int8_t)f->value <= 0x5a)) {
        if (f->value != 0x60)
            Engine_Error(self, 0x1b);
    }
    self->s1_334->flags = (self->s1_334->flags & ~4u) | 3u;
    self->s1_338 = f;
    do {
        self->s1_33c = f;
        c = (int8_t)f->value;
        if (!((c >= 0x41 && c <= 0x5a) || c == 0x60))
            Engine_Error(self, 0x1c);
        f = Engine_StageNext(self, f);
    } while (f != NULL && (f->flags & 7) == 2 && f->value != 0x26);

    self->s1_321 = 0;
    self->s1_324 = 0;
    self->s1_found = 0;
    self->s1_d1 = 0;
    self->s1_d2 = 0;
    self->s1_d3 = 0;
#if !defined(TV_HOOK_BUILD)
    if (tv_it_ext_words || tv_it_ext_vowels)
        letters = tv_it_letters(self, word);
#endif
    if (!Stage1_Lookup(self)) {
        if (Stage1_StressWord(self, self->s1_338) == 0)
            Stage1_Stress(self);
        s1_letters(self, word, letters);
    } else if (self->s1_found == 0) {
        if (self->s1_321 != 0)
            Stage1_Stress(self);
        s1_letters(self, word, letters);
    }
#if !defined(TV_HOOK_BUILD)
    if (tv_it_ext_words && letters != 0) {
        const char *as = tv_it_word(word);

        if (as != NULL)
            tv_it_put(self, as);
    }
#endif
    self->s1_334->b15 = self->s1_324;
    Stage1_Marks(self);
    return 1;
}

/*
 * Fold the stress digits into the phonemes they follow.
 *
 * A '1', a '2' or a '"' after a node is removed, and when the node is a vowel
 * it takes the stress level: 2, or 3 in a word the text emphasised.  Any node
 * with a level also gets bit 0x20.
 */
/* @0x10012570 */
void TV_THISCALL Stage1_Marks(Engine *self)
{
    Node *nx = self->s1_334;
    Node *n;

    do {
        n = nx;
        nx = Engine_StageNext(self, n);
        if (self->s1_33c != n) {
            int32_t c = (int32_t)(int8_t)nx->value;

            if (c == 0x31 || c == 0x32 || c == 0x22) {
                if (g_100546c8[(int32_t)(int8_t)n->value] & 1) {
                    uint32_t lv = self->s1_322 < 1 ? 2u : 3u;

                    n->flags = (((lv << 3) ^ n->flags) & 0x18u) ^ n->flags;
                }
                if (self->s1_33c == nx)
                    self->s1_33c = n;
                nx = Engine_NodeFree(self, nx, 1);
            }
        }
        if (n->flags & 0x18u)
            n->flags |= 0x20u;
    } while (self->s1_33c != n);
}

/* The word passes out of memory: what was the one before becomes the one two
 * back, and this one, having no category, leaves nothing. */
static uint8_t s1_forget(Engine *self)
{
    self->s1_prev2[0] = self->s1_prev[0];
    self->s1_prev2[1] = self->s1_prev[1];
    self->s1_prev[1] = 0;
    self->s1_prev[0] = 0;
    self->s1_321 = 0;
    self->s1_324 = 0;
    return 0;
}

/*
 * Look the word up: the exception lexicon, the function words, and then the
 * stems, with the word's final vowel taken off and remembered as its ending
 * class -- 1 for O, 2 for I, 3 for A, 4 for E.
 *
 * Returns 1 when something knew the word.  s1_found says whether what it knew
 * was the pronunciation; otherwise it was only the stress and the category,
 * and the spelling rules still run.
 */
/* @0x10012600 */
uint8_t TV_THISCALL Stage1_Lookup(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *last, *nx;
    uint8_t r, agr, cat, lvl;

    st->d18 = self->s1_33c;
    st->d14 = self->s1_338;
    self->s1_found = (uint8_t)(Stage1_Lexicon(self) == 1);

    if (self->s1_found == 0 && Stage1_Dict(self, 1) != 1) {
        if (Engine_StageNext(self, st->d14) == st->d18)
            return s1_forget(self);
        last = st->d18;
        switch ((int8_t)last->value) {
        case 'A': self->s1_agr = 3; break;
        case 'E': self->s1_agr = 4; break;
        case 'I': self->s1_agr = 2; break;
        case 'O': self->s1_agr = 1; break;
        default:
            return s1_forget(self);
        }
        last = Engine_StagePrev(self, last);
        st->d18 = last;
        self->s1_33c = last;
        r = Stage1_Dict(self, 2);
        nx = Engine_StageNext(self, st->d18);
        st->d18 = nx;
        self->s1_33c = nx;
        if (r != 1)
            return s1_forget(self);
        if (self->s1_found != 0)
            nx->flags = (nx->flags & ~4u) | 3u;
        lvl = self->s1_d1;
        agr = (uint8_t)(self->s1_d3 + self->s1_agr);
        cat = self->s1_d2;
        self->s1_lvl = lvl;
        self->s1_agr = agr;
        self->s1_cat = cat;
        self->s1_prev2[0] = self->s1_prev[0];
        self->s1_prev[0] = cat;
        self->s1_prev2[1] = self->s1_prev[1];
        self->s1_prev[1] = agr;
        self->s1_324 = cat;
        self->s1_321 = lvl;
        return 1;
    }

    if ((int8_t)self->s1_d1 <= 7 && (int8_t)self->s1_d1 >= 0) {
        self->s1_lvl = self->s1_d1;
        self->s1_cat = self->s1_d2;
        self->s1_agr = self->s1_d3;
    } else {
        Stage1_Context(self);
    }
    self->s1_prev2[0] = self->s1_prev[0];
    self->s1_prev2[1] = self->s1_prev[1];
    self->s1_prev[0] = self->s1_cat;
    self->s1_prev[1] = self->s1_agr;
    self->s1_324 = self->s1_cat;
    self->s1_321 = self->s1_lvl;
    return 1;
}

/*
 * A word with two readings, chosen by what came before it.
 *
 * The entry's two bytes hold two stress positions, a category and a list
 * number.  The list is of categories: one below 60 is matched against the
 * word before, 60 and up against the one two back, and 101 and 102 against a
 * word before of category 42 by its ending class.  When something in the
 * list matches -- and, for some categories, agrees with this word's ending --
 * the word takes its second stress position and keeps its category;
 * otherwise it takes the first, loses its ending class, and gets a category
 * that depends only on which list it was.
 */
/* @0x100128b0 */
uint8_t TV_THISCALL Stage1_Context(Engine *self)
{
    uint8_t d1 = self->s1_d1, d2 = self->s1_d2;
    uint8_t lvl_miss = (uint8_t)(d1 >> 5);
    uint8_t lvl_hit = (uint8_t)((d1 >> 2) & 7);
    int32_t set = ((d1 & 3) << 2) | (d2 >> 6);
    const uint8_t *p = g_s1_context[set];
    const uint8_t *q;
    uint8_t hit = 0, b;

    self->s1_cat = d2 & 0x3f;
    self->s1_agr = self->s1_d3;

    for (; *p != 0; p++) {
        if (hit != 0)
            break;
        b = *p;
        q = self->s1_prev;
        if (b > 0x64) {
            if (*q == 0x2a) {
                if (b == 0x65 && q[1] < 4)
                    hit = 1;
                else if (b == 0x66 && (q[1] == 0 || q[1] > 3))
                    hit = 1;
            }
        } else {
            if (b >= 0x3c) {
                q = self->s1_prev2;
                b -= 0x3c;
            }
            if (*q == b)
                hit = 1;
        }
        if (hit == 0)
            continue;
        if (b == 1 || b == 6 || b == 9 || b == 0xa ||
            (b > 0x19 && b < 0x1e) || (b > 0x21 && b < 0x27)) {
            int32_t x = self->s1_d3, y = q[1];

            if (x != y && x * y != 0) {
                if (x >= 3 && y >= 3)
                    hit = 0;
                else if (((x + y) & 1) != 0)
                    hit = 0;
            }
        }
        if (b > 0xc && b < 0x11) {
            if (q[1] != self->s1_d3 && self->s1_d3 != 0)
                hit = 0;
        }
    }

    if (hit != 0) {
        self->s1_lvl = lvl_hit;
    } else {
        self->s1_agr = 0;
        self->s1_lvl = lvl_miss;
        switch (set) {
        case 0: case 1: case 6: case 8: case 10: case 15:
            self->s1_cat = 0x2c;
            break;
        case 12: case 13:
            self->s1_cat = 0x16;
            break;
        default:
            self->s1_cat = 0;
            break;
        }
    }
    return hit;
}

/*
 * The word between d14 and d18, looked up in a packed dictionary.
 *
 * The first letter picks the dictionary's section and the count of the rest
 * picks the run of entries within it, so the key is only the letters after
 * the first: five bits each, three to two bytes, built in s1_key.  An entry
 * is a head byte, the key, and then either two bytes -- when the head's low
 * nibble is 0 -- or that many phonemes at six bits each followed by one.
 *
 * Two bytes are a stress position and a category, and the word stays as it
 * is.  Phonemes replace the word outright, the way the exception lexicon
 * does: a '1' or a '2' among them sets the level of the phoneme after it,
 * and a '0' is dropped.  The head's high nibble, when there is one and the
 * word was not emphasised, is the ending class.
 *
 * The original keeps the dictionary's address in a global while it works,
 * and while replacing a word it notes the first vowel that could carry a
 * stress, in two variables it never reads.  Neither is kept here.
 */
/* @0x10015c00 */
uint8_t TV_THISCALL Stage1_Dict(Engine *self, int32_t which)
{
    StageCtx *st = &self->stage_ctx[1];
    const tv_ref *dict = which == 1 ? g_s1_dict_words : g_s1_dict_stems;
    uint8_t *key = self->s1_key;
    uint8_t *out = key, *k;
    const uint8_t *e;
    int32_t flag_ctl = 0, flag_cur = 0;
    int32_t mode = 2, n = 0, cnt, used, state, i;
    uint8_t mask, mark = 0, c, head;
    tv_ref lt, p, end;
    int8_t first;
    Node *at;

    if (self->s1_33c != st->d18)
        flag_ctl = 1;
    if (self->s1_338 != st->d14)
        flag_cur = 1;

    key[0] = 0;
    for (at = st->d14->next; st->d18->next != at; at = at->next) {
        if (n >= 0x10)
            return 0;
        mode = (int8_t)g_s1_pack[mode][2];
        *out |= (uint8_t)(((uint8_t)g_s1_pack[mode][0] & at->value)
                          << (g_s1_pack[mode][3] & 0xff));
        if (mode != 0) {
            out++;
            *out = (uint8_t)g_s1_pack[mode][1] & at->value;
        }
        n++;
    }
    if (mode == 2)
        out--;

    first = (int8_t)(st->d14->value - 0x41);
    if (first < 0)
        return 0;
    lt = dict[first] + (tv_ref)n * 4;
    if (lt >= dict[26])
        return 0;
    p = TV_REF(tv_ref, lt)[0];
    end = TV_REF(tv_ref, lt)[1];
    if (end == p)
        return 0;
    if (TV_REF(tv_ref, dict[first + 1])[0] <= p)
        return 0;
    if (TV_REF(tv_ref, dict[26])[0] <= p)
        return 0;

    for (;;) {
        e = TV_REF(uint8_t, p);
        cnt = e[0] & 0xf;
        if (n != 0) {
            e++;
            k = key;
            if (out > k) {
                do {
                    if (*k != *e)
                        break;
                    e++;
                    k++;
                } while (k < out);
            }
            mask = (uint8_t)g_s1_pack[mode][5];
        } else {
            out = key;
            mask = 0;
            mode = 2;
            k = out;
        }
        if (k == out && (uint8_t)(*k & mask) == (uint8_t)(*e & mask))
            break;
        used = (int32_t)(out - key);
        if (cnt != 0)
            p += (tv_ref)(g_s1_replen[mode * 17 + cnt] + used + 1);
        else
            p += (tv_ref)(used + 4);
        if (end <= p)
            return 0;
    }

    if (cnt == 0) {
        self->s1_d1 = e[1];
        self->s1_d2 = e[2];
    } else {
        self->s1_found = 1;
        at = st->d14;
        while (st->d18 != at)
            at = Engine_NodeFree(self, at, 1);
        at = Engine_NodeFree(self, at, 0);
        st->d14 = at;
        if (mode == 2)
            e++;
        state = (int8_t)g_s1_pack[mode][4];
        for (i = cnt; i > 0; i--) {
            int32_t v;

            state = (int8_t)g_s1_unpack[state][2];
            v = ((int32_t)(int8_t)*e & g_s1_unpack[state][0])
                >> (g_s1_unpack[state][3] & 0xff);
            if (state == 1 || state == 2) {
                e++;
                v |= (uint8_t)g_s1_unpack[state][1] & *e;
            } else if (state == 3) {
                e++;
            }
            c = (uint8_t)v | 0x40;
            if (c == 0x60 || (c & 0x3c) == 0x1c)
                c -= 0x2c;
            if (c == 0x30) {
                /* dropped */
            } else if (c == 0x31) {
                mark = self->s1_322 == 1 ? 3 : 2;
            } else if (c == 0x32) {
                mark = 1;
            } else {
                at = Engine_NodeAlloc(self, at, 1, 3, c);
                if (mark != 0)
                    at->flags = ((((uint32_t)mark << 3) ^ at->flags) & 0x18u)
                                ^ at->flags;
                mark = 0;
            }
        }
        self->s1_d1 = 0;
        self->s1_d2 = state == 3 ? e[0] : e[1];
        {
            Node *before = st->d14;

            st->d18 = at;
            st->d14 = before->next;
            if (flag_cur == 0)
                self->s1_338 = before->next;
            if (flag_ctl == 0)
                self->s1_33c = at;
        }
    }

    head = *TV_REF(uint8_t, p) & 0xf0;
    if (head != 0 && self->s1_322 == 0)
        self->s1_d3 = head >> 4;
    return 1;
}

/*
 * The r's of a finished word.
 *
 * A 'q' before a 't' becomes a 't'.  Then an '@' goes in before every 'r'
 * that follows a phoneme row 1 marks 0x20, or the word's mark; and after
 * every 'R' that follows an 'r' and is itself followed by such a phoneme.
 * The last node is treated on its own, since the walk stops short of it: an
 * 'R' after an 'r' there gets its '@' unless the next word begins with 'R'.
 *
 * The argument is always 0 and is not looked at.
 */
/* @0x10018ae0 */
int32_t TV_THISCALL Stage1_Trill(Engine *self, int32_t unused)
{
    Node *n = self->s1_328;
    Node *p;
    uint8_t c, pc;

    (void)unused;
    if (n->value == 0x26 || n->value == 0x25)
        n = n->next;
    if (n == NULL)
        return 0;

    p = n;
    do {
        if (self->s1_32c == p)
            break;
        if (p->value == 0x71 && p->next->value == 0x74)
            p->value = 0x74;
        p = p->next;
    } while (p != NULL);

    do {
        if (self->s1_32c == n)
            break;
        c = n->value;
        if (c == 0x72) {
            pc = n->prev->value;
            if ((g_100546c8[wd_cls80(pc)] & 0x20) || pc == 0x26) {
                Engine_NodeAlloc(self, n, 0, 3, 0x40);
                n = n->next;
                continue;
            }
        }
        if (c == 0x52 && n->prev->value == 0x72 &&
            (g_100546c8[wd_cls80(n->next->value)] & 0x20))
            n = Engine_NodeAlloc(self, n, 1, 3, 0x40);
        else
            n = n->next;
    } while (n != NULL);

    if (n == NULL)
        return 0;
    if (n->value == 0x52 && n->prev->value == 0x72) {
        if (self->s1_334->next->value != 0x52)
            self->s1_32c = Engine_NodeAlloc(self, n, 1, 3, 0x40);
    }
    return 0;
}
