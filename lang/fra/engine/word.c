/*
 * Stage 1, the driver: one word at a time.
 *
 * Stage 0 leaves each word as a mark node -- a '&', type 2 -- followed by its
 * letters, still type 2 and still capitals, with '1' to '5' after a letter for its
 * accent, '@' for an apostrophe, and a '~' or '`' straight after the mark for a
 * word the text asked to have emphasised.  Stage 1 turns the letters into phonemes.
 * For each word it tries, in order:
 *
 *   the exception lexicon         Stage1_Lexicon, in stage1.c
 *   the dictionary                Stage1_Dict
 *   the same two, with what may be put on the front of a word taken off it, and
 *   the dictionary with what may be put on its end taken off
 *
 * and then, unless one of those gave the phonemes outright, runs the spelling
 * rules over the letters (Stage1_Letters, in lts.c).
 *
 * This is the 1997 English engine's stage 1, and not that of the other engines of
 * 1995: the rules are the same records, matched by the same functions, with
 * features left by each for the next.
 *
 * A word is not handed on until the one after it has been read, since it is the
 * one after that says whether its last consonant is spoken (liaison.c).
 */
#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F80(v)   g_100506f0[(int32_t)(int8_t)(v) | 0x80]
#define F100(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x100]
#define F200(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x200]

/* The dictionary: twenty-six stored addresses, one a letter, and the end of the
 * last.  Each letter's is a table by length of where the words of that length
 * begin. */
/* @0x100509f0 */
extern const tv_ref g_s1_dict[28];

/* Packing a word: three states, and for each the mask and shift that put the next
 * letter into the byte being filled, the mask for what spills into the byte after,
 * the state that follows, the state the unpacking starts in when the word ended
 * here, and the mask over the last byte's used bits. */
/* @0x10053d00 */
extern const int32_t g_s1_pack[3][6];
/* Unpacking the phonemes: four states, six bits each out of three bytes. */
/* @0x10053d48 */
extern const int32_t g_s1_unpack[4][4];
/* How many bytes that many phonemes take, by the state the word ended in. */
/* @0x10053d88 */
extern const uint8_t g_s1_replen[3 * 33];

/* What may come off the front of a word and off its end, by its first letter and
 * by its last, from '1' to 'Z': lists of rules. */
/* @0x10059a20 */
extern const tv_ref g_lts_prefix[42];
/* @0x100596a0 */
extern const tv_ref g_lts_suffix[42];
/* S, and E. */
/* @0x100595b0 */
extern const LtsRule g_lts_rule_s;
/* @0x10059520 */
extern const LtsRule g_lts_rule_e;

static int is_letter(uint8_t v)
{
    return (v >= '@' && v <= 'Z') || (v >= '1' && v <= '5');
}

/* @0x10017240 */
void TV_THISCALL Stage1_Reset(Engine *self)
{
    self->stage_ctx[1].type_mask = 6;
    self->s1_334 = NULL;
    self->s1_338 = NULL;
    self->s1_33c = NULL;
    self->s1_328 = NULL;
    self->s1_32c = NULL;
    self->s1_318 = 0;
    self->s1_after_vowel = 0;
}

/*
 * One step: read a word, look far enough past it to know it is whole, then
 * finish the one before and hand it on.
 *
 * When there is no more to look at the step passes on any pause phonemes it is
 * standing on and stops.
 */
/* @0x10017970 */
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
        if (!(F80(st->cur->value) & 0x40))
            break;
        self->s1_330 = 0;
        st->cur = Engine_StageNext(self, st->cur);
    }
    return Engine_StageEnd(self);
}

/* The word just read becomes the word to finish. */
/* @0x10017d20 */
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
/* @0x10017d60 */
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
 * Read the word at the scan pointer: phonemes if it was written in them, or its
 * letters.
 */
/* @0x10017df0 */
uint8_t TV_THISCALL Stage1_Word(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *n, *nx;
    uint8_t v;
    int silent;

    if (st->scan == NULL)
        return 0;
    self->s1_334 = st->scan;
    self->s1_33c = self->s1_334;

    if ((self->s1_33c->flags & 7) == 3) {
        v = self->s1_33c->value;
        if (!(F0(v) & 8) && !(F80(v) & 1) &&
            ((F0(v) & 0x80) || (F80(v) & 2)) && v != ' ') {
            /* no mark in front of them: make the first one, and put it after */
            n = Engine_NodeAlloc(self, self->s1_33c, 1, 3, v);
            (void)n;
            self->s1_334->next->b15 = self->s1_334->b15;
            self->s1_334->next->arg = self->s1_334->arg;
            self->s1_334->value = '&';
        }
        for (;;) {
            nx = Engine_StageNext(self, self->s1_33c);
            if (nx == NULL || (nx->flags & 7) != 3)
                break;
            if (!(F0(nx->value) & 0x80) && !(F80(nx->value) & 2) &&
                nx->value != '_')
                break;
            self->s1_33c = nx;
        }
        for (n = st->scan; n != NULL; n = n->next) {
            if (st->last->next == n)
                break;
            v = n->value;
            if (v == '1' || v == '2') {
                /* a stress, for the one before it */
                if (st->last == n)
                    st->last = st->last->prev;
                n = Engine_NodeFree(self, n, 0);
                if (n == NULL)          /* the original falls over */
                    break;
                n->flags = (n->flags & ~0x18u) | ((uint32_t)('3' - v) << 3 & 0x18u);
            }
        }
        Stage1_Marks(self);
        return 1;
    }
    if ((self->s1_33c->flags & 7) != 2)
        return 1;
    if (st->last == self->s1_33c)
        return 1;

    n = Engine_StageNext(self, self->s1_33c);
    self->s1_322 = 0;
    self->s1_323 = 0;
    if (n != NULL && n->value == '~') {
        self->s1_322 = 1;
        n = Engine_NodeFree(self, n, 1);
    }
    if (n != NULL && n->value == '`') {
        self->s1_323 = 1;
        n = Engine_NodeFree(self, n, 1);
    }
    if (n != NULL)
        Stage0_IsStray(self, n->value, 1);      /* and nothing done about it */
    if (self->s1_334->value != '&' || n == NULL || (n->flags & 7) != 2 ||
        !is_letter(n->value)) {
        Engine_Error(self, 0x1b);
        return 0;
    }
    self->s1_334->flags = (self->s1_334->flags & ~4u) | 3u;
    self->s1_338 = n;
    for (;;) {
        self->s1_33c = n;
        if (!is_letter(n->value)) {
            Engine_Error(self, 0x1c);
            return 0;
        }
        nx = Engine_StageNext(self, n);
        if (nx == NULL || (nx->flags & 7) != 2 || nx->value == '&')
            break;
        n = nx;
    }
    self->s1_321 = 0;
    self->s1_324 = 0;
    silent = tv_fr_silent_ent(self);    /* OpenTV */
    if (!Stage1_Lookup(self) || self->s1_321 != 0) {
        Node *was = self->s1_328;

        self->s1_334->b15 = self->s1_324;
        if (was != NULL &&
            (was->b15 == 3 || was->b15 == 6 || was->b15 == 0x10 ||
             (was->b15 == 0xf && was->next->value == 'N')))
            self->s1_334->b15 = 0xd;
        if (silent)
            self->s1_334->b15 = 0xd;
        Stage1_Letters(self);
    }
    if ((self->s1_33c->flags & 7) != 6)
        Stage1_Stress(self);
    if (self->s1_334->b15 == 0)
        self->s1_334->b15 = self->s1_324;
    Stage1_Marks(self);
    fr_rhythm_elide(self);              /* OpenTV */
    return 1;
}

/*
 * Go over a word's phonemes: what is neither one nor a mark goes, and a stress
 * written after a vowel goes on to it.
 */
/* @0x10018110 */
void TV_THISCALL Stage1_Marks(Engine *self)
{
    Node *n = self->s1_334, *cur, *nx;

    do {
        cur = n;
        nx = Engine_StageNext(self, n);
        n = nx;
        if (!(F0(cur->value) & 0x88) && !(F80(cur->value) & 0x40)) {
            cur = Engine_NodeFree(self, cur, 0);
            if (nx == NULL)
                self->s1_33c = cur;
            if (cur == NULL)            /* the original falls over */
                return;
            continue;
        }
        if (self->s1_33c != cur) {
            if (nx == NULL) {
                self->s1_33c = cur;
                continue;
            }
            if (nx->value == ':' || nx->value == '"') {
                if (F0(cur->value) & 1)
                    cur->flags = (cur->flags & ~0x18u) |
                                 (nx->value == ':' ? 0x10u : 0x18u);
                if (self->s1_33c == nx)
                    self->s1_33c = cur;
                n = Engine_NodeFree(self, nx, 1);
            }
        }
        if (self->s1_334->value != '%' && (cur->flags & 0x18))
            Stage1_Mark(self, cur);
    } while (self->s1_33c != cur && n != NULL);
}

/* A stressed vowel marks the consonants before it that are its own. */
/* @0x10018610 */
void TV_THISCALL Stage1_Mark(Engine *self, Node *n)
{
    n->flags |= 0x20;
    n = Node_PrevBoundary(self, n);
    if (n == NULL)
        return;
    if (!(F100(n->value) & 1) && n->value != 'Y')
        return;
    if (n->value == '~')
        return;
    n->flags |= 0x20;
    n = Node_PrevBoundary(self, n);
    if (n == NULL)
        return;
    if (!(F100(n->value) & 1) || (F0(n->value) & 2))
        return;
    if ((F200(n->value) & 2) && (F200(n->next->value) & 2))
        return;
    n->flags |= 0x20;
    n = Node_PrevBoundary(self, n);
    if (n == NULL || n->value != 'S')
        return;
    n->flags |= 0x20;
}

static const tv_ref *affixes(const tv_ref *table, uint8_t v)
{
    if (v < '1' || v > 'Z' || !TV_REF_OK(table[v - '1']))
        return NULL;
    return TV_REF(tv_ref, table[v - '1']);
}

/* The letters between the cursors, in the lexicon or the dictionary, or in OpenTV's own list
 * (words.c), which has the last word. */
static int known(Engine *self)
{
    const char *own = tv_fr_own(self);
    int got = Stage1_Lexicon(self) == 1;

    if (got)
        return 1;
    got = Stage1_Dict(self) == 1;
    if (own != NULL)
        tv_fr_put(self, own);
    return got || own != NULL;
}

/*
 * Look the word up, and if it is not there whole, without what may be put on the
 * front of it -- an elided word, mostly -- and then without what may be put on its
 * end, so long as two letters and a vowel are left.  1 if nothing needs reading
 * but what was left in letters.
 */
/* @0x100181f0 */
uint8_t TV_THISCALL Stage1_Lookup(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    const tv_ref *set;
    tv_ref ref;
    Node *n;
    int32_t i, vowel;

    if (!is_letter(self->s1_338->value))
        return 0;
    st->d14 = self->s1_338;
    st->d18 = self->s1_33c;
    if (known(self))
        return 1;

    n = st->d18;
    for (i = 0, vowel = 0; i < 2 || !vowel; i++) {
        if (self->s1_338 == n)
            return 0;
        vowel |= !(F100(n->value) & 1);
        if (vowel && i > 1)
            break;
        if (n->prev->value == '@')
            break;
        n = n->prev;
    }
    if (self->s1_338 == n)
        return 0;

    set = affixes(g_lts_prefix, st->d14->value);
    while (set != NULL) {
        const LtsRule *r;

        ref = Lts_MatchAffix(self, st->d14, n, set, 1);
        if (!TV_REF_OK(ref))
            break;
        r = TV_REF(LtsRule, ref);
        switch (r->b09) {
        case 3: case 5: case 9: case 10: case 15: case 16:
            self->s1_324 = r->b09;
            break;
        default:
            break;
        }
        if (r->b08 == 1 && known(self))
            return 0;
        set = TV_REF_OK(r->next) ? TV_REF(tv_ref, r->next) : NULL;
    }

    n = self->s1_338;
    for (i = 0, vowel = 0; i <= 2 || !vowel; i++) {
        if (self->s1_33c == n)
            break;
        vowel |= !(F100(n->value) & 1);
        if (vowel && i > 1)
            break;
        n = n->next;
    }
    if (self->s1_33c == n && n->prev->value != '@')
        return 0;
    set = affixes(g_lts_suffix, st->d18->value);
    while (set != NULL) {
        const LtsRule *r;
        int is_s, is_e, ente;

        ref = Lts_MatchAffix(self, n, st->d18, set, 0);
        self->s1_rule = ref;
        if (!TV_REF_OK(ref))
            return 0;
        r = TV_REF(LtsRule, ref);
        is_s = ref == TV_REF_OF(&g_lts_rule_s);
        is_e = ref == TV_REF_OF(&g_lts_rule_e);
        if (r->b09 == 0xd)
            self->s1_324 = 0xd;
        if (is_s)
            self->s1_334->flags |= 0x20u;
        if (st->d18->value == 'U' && st->d18->next->value == '[' &&
            st->d18->next->next->value == 'X' && st->d18->prev->value == 'A')
            self->s1_334->flags |= 0x20u;
        ente = tv_fr_ente(self);
        if (r->b08 == 1 && Stage1_Dict(self) == 1) {
            if (ente && st->d18->value == 'b')      /* OpenTV: vente, lentement */
                st->d18 = Engine_NodeAlloc(self, st->d18, 1, 3, 'T');
            if (is_s && st->d18->value == '_') {
                st->d18 = Engine_NodeFree(self, st->d18, 0);
                st->d18 = Engine_NodeFree(self, st->d18, 0);
                return 0;
            }
            if (is_e && st->d18->value == '_')
                st->d18 = Engine_NodeFree(self, st->d18, 0);
            return 0;
        }
        set = TV_REF_OK(r->next) ? TV_REF(tv_ref, r->next) : NULL;
    }
    return 0;
}

/*
 * The dictionary.  A letter is five bits -- the accents are the five codes after
 * Z's -- and a phoneme six; an entry is a byte of how many phonemes it has and
 * what category the word is, the word less its first letter, and the phonemes, or,
 * if it has none, where the word's stress is.  1 if it is there.
 */
/* @0x100101a0 */
uint8_t TV_THISCALL Stage1_Dict(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    uint8_t key[0x18], *out = key, *k;
    const uint8_t *e;
    int32_t moved_end = 0, moved_start = 0;
    int32_t mode = 1, n = 0, cnt, state, i, first;
    uint8_t mask, c, cat;
    tv_ref lt, p, end;
    Node *at;

    if (self->s1_33c != st->d18)
        moved_end = 1;
    if (self->s1_338 != st->d14)
        moved_start = 1;

    key[0] = 0;
    for (at = st->d14->next; st->d18->next != at; at = at->next) {
        if (n >= 0x20)
            return 0;
        c = at->value;
        if ((int8_t)c <= '5')
            c += 0x2a;
        mode = (int8_t)g_s1_pack[mode][2];
        *out |= (uint8_t)(((uint8_t)g_s1_pack[mode][0] & c)
                          << (g_s1_pack[mode][3] & 0x1f));
        if (mode != 0) {
            out[1] = (uint8_t)g_s1_pack[mode][1] & c;
            out++;
        }
        n++;
    }
    if (mode == 2)
        out--;

    first = (int8_t)(st->d14->value - 0x41);
    if (first < 0 || first > 26)
        return 0;
    lt = g_s1_dict[first] + (tv_ref)n * 4;
    if (lt >= g_s1_dict[26])
        return 0;
    p = TV_REF(tv_ref, lt)[0];
    end = TV_REF(tv_ref, lt)[1];
    if (end == p)
        return 0;
    if (TV_REF(tv_ref, g_s1_dict[first + 1])[0] <= p)
        return 0;
    if (TV_REF(tv_ref, g_s1_dict[26])[0] <= p)
        return 0;

    for (;;) {
        int differ = 0;

        e = TV_REF(uint8_t, p);
        cnt = e[0] & 0x1f;
        e++;
        k = key;
        if (n != 0) {
            if (out > key) {
                k++;
                if ((*e++ & 0xfc) == key[0]) {
                    while (out > k && *k == *e) {
                        e++;
                        k++;
                    }
                } else {
                    differ = n == 2;
                }
            } else {
                differ = n == 2;
            }
            mask = (uint8_t)g_s1_pack[mode][5];
            if (n == 1)
                mask &= 0xfc;
        } else {
            mode = 1;
            mask = 0;
            out = key;
        }
        if (!differ && k == out && (*k & mask) == (*e & mask))
            break;
        if (cnt != 0)
            p += (tv_ref)(g_s1_replen[mode * 33 + cnt] + (out - key));
        else
            p += (tv_ref)(out - key) + 3;
        if (end <= p)
            return 0;
    }

    if (cnt == 0) {
        self->s1_321 = e[1];
    } else {
        at = st->d14;
        while (st->d18 != at)
            at = Engine_NodeFree(self, at, 1);
        at = Engine_NodeFree(self, at, 0);
        st->d14 = at;
        if (mode == 2)
            e++;
        state = (int8_t)g_s1_pack[mode][4];
        for (i = cnt; i > 0; i--) {
            uint32_t v;

            state = (int8_t)g_s1_unpack[state][2];
            v = (uint32_t)((int32_t)(int8_t)*e & g_s1_unpack[state][0])
                >> (g_s1_unpack[state][3] & 0x1f);
            if (state == 1 || state == 2) {
                e++;
                v |= (uint8_t)g_s1_unpack[state][1] & *e;
            } else if (state == 3) {
                e++;
            }
            at = Engine_NodeAlloc(self, at, 1, 3, (uint8_t)v | 0x40);
        }
        st->d18 = at;
        st->d14 = st->d14->next;
        if (!moved_start)
            self->s1_338 = st->d14;
        if (!moved_end)
            self->s1_33c = at;
    }

    e = TV_REF(uint8_t, p);
    cat = (uint8_t)((e[1] & 3) | ((e[0] >> 3) & 0x1c));
    if (cat != 0 && self->s1_322 == 0) {
        if ((!moved_start || self->s1_elided == 1) &&
            cat != 0xd && cat != 1 && cat != 0x11 && cat != 0xe)
            self->s1_334->value = '%';
        if (self->s1_324 == 0)
            self->s1_324 = cat;
    }
    return 1;
}
