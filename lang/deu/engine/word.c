/*
 * Stage 1, the driver: one word at a time.
 *
 * Stage 0 leaves each word as a mark node -- a '&', type 2 -- followed by its
 * letters, still type 2 and still capitals, with a '~' straight after the mark
 * for a word the text asked to have emphasised.  Stage 1 turns the letters into
 * phonemes.  For each word it tries, in order:
 *
 *   the exception lexicon         Stage1_Lexicon, in stage1.c
 *   the packed list of words      Word_Find, in morph.c
 *   the same less an ending       Morph_Split, in morph.c
 *   prefixes, stems and endings   Morph_Split, in morph.c
 *   the letter rules              Letters_Word, in letters.c
 *
 * with a list of cuts (Stage1_Cuts, here) consulted before the second.  Then
 * each phoneme is gone over with its neighbours (Stage1_Allophone).
 *
 * None of this is in the Spanish or the Italian engine.
 */
#include "de_engine.h"
uint8_t TV_THISCALL Stage1_Ahead(Engine *self);

/* @0x1001a360 */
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

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];

static int32_t wd_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t wd_cls80(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x80);
}


/*
 * One step: read a word, look far enough past it to know it is whole, then
 * finish the one before and hand it on.
 *
 * A word is not released until the next has been read, which is what lets
 * the context rules see both.  When there is no more to look at the step
 * passes on any pause phonemes it is standing on and stops.
 */
/* @0x1001a680 */
uint8_t TV_THISCALL Stage1_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *n;

    self->s1_87b0 = 0;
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
        if (!(g_10048f08[wd_cls80(st->cur->value)] & 0x40))
            break;
        self->s1_330 = 0;
        st->cur = Engine_StageNext(self, st->cur);
    }
    return Engine_StageEnd(self);
}

int32_t TV_THISCALL Stage1_Trill(Engine *self, int32_t unused);

/*
 * Hand the finished word on: drop it when the rate class says to speak only
 * every so many, else take the '[' nodes out of it, soften its r's, and say
 * what its last phoneme was.
 */
/* @0x1001a760 */
Node *TV_THISCALL Stage1_Finish(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *w = self->s1_328;
    Node *end, *p;

    if ((w->flags & 7) != 3 || (g_10048f08[wd_cls80(w->value)] & 0x40))
        return Engine_StageNext(self, w);

    if (st->p_30 != 0 && w->b15 >= 1 && w->b15 <= 6) {
        self->s1_318 = (self->s1_318 + 1) % st->p_30;
        if (self->s1_318 != 0) {
            while (self->s1_32c != self->s1_328)
                self->s1_328 = Engine_NodeFree(self, self->s1_328, 1);
            return Engine_NodeFree(self, self->s1_328, 1);
        }
    }

    end = Engine_StageNext(self, self->s1_32c);
    if ((st->p_34 & 0x100) && st->p_1c == 0 && self->s1_87ac == 0) {
        p = self->s1_328;
        while (p != end && p != NULL) {
            if ((p->flags & 7) == 3 && (g_10048f08[wd_cls0(p->value)] & 0x80))
                p = Stage1_Allophone(self, p);
            p = Engine_StageNext(self, p);
        }
    }
    self->s1_330 = (int32_t)(int8_t)end->prev->value;
    return end;
}

/* The word just read becomes the word to finish. */
/* @0x1001a890 */
void TV_THISCALL Stage1_Shift(Engine *self)
{
    self->s1_344 = 0;
    self->s1_328 = self->s1_334;
    self->s1_87ac = self->s1_87b0;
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
/* @0x1001a8e0 */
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
 * The marks of stress among a word's phonemes go onto the vowels before them:
 * '"' the strongest, '1' and '2' after it.  A '4' goes too, unless a vowel is
 * before it.
 */
/* @0x1001aad0 */
void TV_THISCALL Stage1_Marks(Engine *self)
{
    Node *p = self->s1_334;

    for (;;) {
        Node *n = p;
        uint32_t lv = 0;
        int vowel, drop = 0;

        p = Engine_StageNext(self, n);
        if (self->s1_33c == n || p == NULL)
            return;
        vowel = (g_10048f08[wd_cls0(n->value)] & 1) != 0;
        switch (p->value) {
        case '"':
            lv = 3;
            break;
        case '1':
            lv = 2;
            break;
        case '2':
            lv = 1;
            break;
        case '4':
            drop = !vowel;
            break;
        default:
            break;
        }
        if (lv != 0) {
            if (vowel)
                n->flags = (n->flags & ~0x18u) | lv << 3;
            n->flags |= 0x20u;
            drop = 1;
        }
        if (drop) {
            if (self->s1_33c == p)
                self->s1_33c = n;
            p = Engine_NodeFree(self, p, 1);
        }
        if (self->s1_33c == n)
            return;
    }
}

/* ---- prefixes and foreign words that the dictionary would cut wrongly ------ */

/* Letters, and how many there are. */
typedef struct {
    uint8_t len, pad[3];
    tv_ref  text;
} CutWord;

/* "ang", "eing", "ung": the g is not the prefix's */
/* @0x10055250 */
extern const CutWord g_cut_ng[];
/* beginnings before -ti- and -pi-, and whole words from the back, by the vowel
 * they are followed by */
/* @0x100552a8 */
extern const CutWord g_cut_p[];
/* @0x10055560 */
extern const CutWord g_cut_t[];
/* @0x100559d8 */
extern const CutWord g_cut_a[];
/* @0x10055b98 */
extern const CutWord g_cut_o[];
/* @0x10055d18 */
extern const CutWord g_cut_i[];
/* @0x10055db8 */
extern const CutWord g_cut_u[];

/*
 * Walk a sorted list and a row of letters together.  `dir` is 1 for letters
 * going on and -1 for back.  Answers the node after the last letter of the
 * word that was found, or NULL; *ran says whether the letters ran out first.
 */
static Node *cut_match(Node *n, const Node *stop, const CutWord *e, int dir, int *ran)
{
    uint8_t had[0x40];
    int32_t k = 0, i;

    *ran = 0;
    while (n != NULL && n != stop) {
        const char *s;

        if (k > e->len)
            return NULL;
        s = TV_REF(char, e->text);
        if ((uint8_t)s[k] == n->value) {
            had[k++] = n->value;
            n = dir > 0 ? n->next : n->prev;
            if (k == e->len)
                return n;
            continue;
        }
        if ((int8_t)s[k] > (int8_t)n->value)
            return NULL;
        e++;
        if (e->len <= k)
            return NULL;
        s = TV_REF(char, e->text);
        for (i = 0; i < k; i++)
            if ((uint8_t)s[i] != had[i])
                return NULL;
    }
    *ran = 1;
    return NULL;
}

/* @0x1001c6e0 */
uint8_t TV_THISCALL Cut_Prefix(Engine *self, Node **pp, Node *end)
{
    int ran;
    Node *n = cut_match(*pp, end, g_cut_ng, 1, &ran);

    if (n == NULL)
        return 0;
    if (n->value == 'S' && n->next->value == 'T')
        return 0;
    Engine_NodeAlloc(self, n->prev, 0, 2, '@');
    return 1;
}

/* @0x1001c7f0 */
uint8_t TV_THISCALL Cut_Back(Engine *self, Node **pp, Node *start, uint8_t ch)
{
    Node *n = *pp;
    const CutWord *e;
    int ran;

    switch (ch) {
    case 'A':
        e = g_cut_a;
        break;
    case 'I':
        e = g_cut_i;
        break;
    case 'O':
        e = g_cut_o;
        break;
    case 'U':
        e = g_cut_u;
        break;
    default:
        return 0;
    }
    if (cut_match(n->prev, start, e, -1, &ran) != NULL) {
#if !defined(TV_HOOK_BUILD)
        if (tv_de_ext_words &&
            !tv_de_cut_here(n, start, self->stage_ctx[1].d18->next))
            return 0;
#endif
        Engine_NodeAlloc(self, n, 1, 2, '@');
        return 1;
    }
    return (uint8_t)ran;
}

/* @0x1001c930 */
uint8_t TV_THISCALL Cut_St(Engine *self, Node **pp, Node *end)
{
    Node *n = *pp, *m;
    const CutWord *e;
    uint8_t c = n->prev->value;
    int ran;

    if (tv_strchr("AIOU", (int32_t)(int8_t)c) != NULL)
        return 0;
    if (n->next->value == 'T')
        e = g_cut_t;
    else if (n->next->value == 'P')
        e = g_cut_p;
    else
        return 0;
    m = cut_match(n->next->next, end, e, 1, &ran);
    if (m == NULL)
        return 0;
    Engine_NodeAlloc(self, n, 0, 2, '@');
    *pp = m;
    return 1;
}

/* Put a '@' where one of the lists says a word is to be cut. */
/* @0x1001c610 */
void TV_THISCALL Stage1_Cuts(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *p = st->d14;
    Node *end = st->d18->next;

    Cut_Prefix(self, &p, end);
    while (p != NULL) {
        if (st->d18 == p || end == p)
            return;
        if (p != st->d14) {
            switch (p->value) {
            case 'A':
            case 'I':
            case 'O':
            case 'U':
                Cut_Back(self, &p, st->d14->prev, p->value);
                break;
            case 'S':
                Cut_St(self, &p, end);
                break;
            default:
                break;
            }
        }
        p = p->next;
    }
}

/*
 * Read a word.  One of letters, up to the '&' that begins the next, is looked
 * up in the exception lexicon or spelled; a run of phonemes is taken as it
 * stands.  A '~' in front is for the strongest stress.
 */
/* @0x1001a970 */
uint8_t TV_THISCALL Stage1_Word(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *n = st->scan;
    uint32_t t;

    if (n == NULL)
        return 0;
    self->s1_334 = n;
    self->s1_33c = n;
    t = n->flags & 7;
    if (t == 3) {
        for (;;) {
            n = Engine_StageNext(self, n);
            if (n == NULL || (n->flags & 7) != 3)
                break;
            if (!(g_10048f08[wd_cls0(n->value)] & 0x80) &&
                !(g_10048f08[wd_cls80(n->value)] & 2))
                break;
            self->s1_33c = n;
        }
        Stage1_Marks(self);
        return 1;
    }
    if (t != 2)
        return 1;

    n = Engine_StageNext(self, n);
    self->s1_322 = 0;
    if (n != NULL && n->value == '~') {
        self->s1_322 = 1;
        n = Engine_NodeFree(self, n, 1);
    }
    self->s1_334->flags = (self->s1_334->flags & ~4u) | 3u;
    self->s1_338 = n;
    do {
        self->s1_33c = n;
        n = n != NULL ? Engine_StageNext(self, n) : NULL;
    } while (n != NULL && (n->flags & 7) == 2 && n->value != '&');
    st->d18 = self->s1_33c;
    st->d14 = self->s1_338;
    self->s1_324 = 0;
    if (st->d14 == NULL) {
        /* nothing after the mark at all; the original would read it */
        self->s1_33c = self->s1_334;
        self->s1_87b0 = 0;
    } else if (!Stage1_Lexicon(self)) {
        Stage1_Cuts(self);
#if !defined(TV_HOOK_BUILD)
        if (tv_de_ext_words)
            tv_de_cuts(self);
#endif
#if !defined(TV_HOOK_BUILD)
        {
            char word[TV_DE_WORD + 1];
            int own = tv_de_ext_words && tv_de_word(self, word);

            Stage1_Spell(self);
            if (own)
                tv_de_own(self, word);
        }
#else
        Stage1_Spell(self);
#endif
        self->s1_87b0 = 0;
    } else {
        self->s1_87b0 = 1;
    }
    if (self->s1_324 != 0)
        self->s1_334->b15 = self->s1_324;
    Stage1_Marks(self);
    return 1;
}

/* the pause or the mark between words and phrases that can follow */
static int wd_edge(int32_t v)
{
    return (g_10048f08[v] & 8) || (g_10048f08[v | 0x80] & 0x40);
}

/*
 * One phoneme, as its neighbours make it: the glottal stop, an affricate's
 * second half, a syllabic l, m or n in place of a schwa.  Answers the last
 * phoneme there is now in its place.
 */
/* @0x1001a3a0 */
Node *TV_THISCALL Stage1_Allophone(Engine *self, Node *n)
{
    uint8_t c = n->value, with = 0;
    Node *nx = Node_NextWord(self, n);
    Node *pv = Node_PrevBoundary(self, n);
    Node *sound = NULL, *last = NULL, *p;
    int32_t before = 0, after = 0, was = 0;

    if (nx != NULL)
        after = (int32_t)(int8_t)nx->value;
    if (pv != NULL) {
        before = (int32_t)(int8_t)pv->value;
        do {
            if (g_10048f08[wd_cls80(pv->value)] & 0x40)
                break;
            if (g_10048f08[wd_cls0(pv->value)] & 0x80) {
                was = (int32_t)(int8_t)pv->value;
                break;
            }
            pv = Node_PrevBoundary(self, pv);
        } while (pv != NULL);
    }
    if (was != 0)
        self->s1_330 = 0;
    for (p = nx; p != NULL; p = Node_NextWord(self, p)) {
        if (g_10048f08[wd_cls80(p->value)] & 0x40)
            break;
        if ((p->flags & 7) == 3 && (g_10048f08[wd_cls0(p->value)] & 0x80)) {
            sound = p;
            break;
        }
    }

    if ((g_10048f08[(int32_t)(int8_t)c | 0x100] & 2) &&
        (before == '&' || before == '%') && n->n_18 > 6) {
        last = Engine_NodeAlloc(self, n, 0, 3, ' ');
        last->flags |= 0x40u;
    }
    if (c == '|') {
        n->value = ' ';
        n->flags |= 0x40u;
        if (sound != NULL)
            sound->flags |= 0x40u;
    }
    if (c == 'c' && after == 'c')
        last = Engine_NodeFree(self, nx, 0);
    if (g_10048f08[wd_cls80(c)] & 8) {
        if (c == 'c' && after != 'S')
            with = 'S';
        else if (c == 'j' && after != 'z')
            with = 'z';
        else if (c == 't' && after != 's')
            with = 's';
        else if (c == 'q' && after != 'F')
            with = 'F';
        else if (c == 'Q' && after != 'S')
            with = 'S';
        if (with != 0) {
            last = Engine_NodeAlloc(self, n, 1, 3, with);
            last->flags = (last->flags & ~0x20u) | (n->flags & 0x20u);
        }
    }

    p = nx;
    do {
        p = Node_NextWord(self, p);
    } while (p != NULL && p->value == ']');
    if (c == '@' &&
        ((g_10048f08[before] & 0x20) || tv_strchr("FSVZsz", before) != NULL) &&
        (self->stage_ctx[1].rate_index >= 0x13 ||
         (p != NULL && wd_edge((int32_t)(int8_t)p->value)))) {
        with = after == 'L' ? 'l' : after == 'M' ? 'm' : after == 'N' ? 'n' : 0;
        if (with != 0) {
            n->value = with;
            last = Engine_NodeFree(self, nx, 0);
        }
    }
    if (c == 'L' && (g_10048f08[before | 0x80] & 0x20) && wd_edge(after))
        n->value = 'l';
    return last != NULL ? last : n;
}
