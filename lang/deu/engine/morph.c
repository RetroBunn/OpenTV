/*
 * Taking a word to pieces.
 *
 * German builds words out of words, and this is where they come apart again.
 * Stage1_Spell copies a word into an array of cells, a letter each, and there
 * are three things it can then do with it.
 *
 * Whole words are tried first: a list of them packed five bits to a letter, by
 * first letter and length, and where one is found its sounds and stresses come
 * with it, six bits each (Word_Find).  If the word is not there, its endings
 * are looked for, and then its prefixes, and what is left between is cut into
 * stems wherever a syllable can begin, each time trying the dictionary of
 * endings, suffixes or prefixes on what is there (Morph_Split).  What none of
 * them knows is left to the rules in letters.c.
 *
 * A dictionary of morphs (kinds 2 to 6) is a list of offsets sorted by the
 * letters from the front or, for endings, another sorted from the back.  An
 * entry is the letters, the sounds, and then a little program of conditions on
 * what stands before and after, which Cond_Step runs.
 *
 * The original keeps the cells in one array for the whole process.  Here the
 * array is the caller's of Stage1_Spell, so that two engines may be at it at
 * once; only the hook build uses the DLL's, which it shares with the functions
 * that are not hooked.
 */
#include "de_engine.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];

#if defined(TV_HOOK_BUILD)
/* @0x100432c8 */
extern Cell g_cells[50];
#define CELLS   g_cells
#else
#define CELLS   (self->s1_cells)
#endif
#define CELL_LIMIT  (CELLS + 48)

#define C_MORPH   0x07
#define C_FIRST   0x08
#define C_HALF    0x10
#define C_KNOWN   0x20
#define C_VOWEL   0x40
#define C_SYL     0x80

/* ---- whole words --------------------------------------------------------- */

/* the five-bit letters: which bits of a byte, how far up, what comes next */
typedef struct {
    uint32_t hi, lo;
    uint8_t  next, pad1[3];
    uint8_t  shift, pad2[3];
    uint8_t  sounds, pad3[3];   /* where the sounds start */
    uint8_t  mask, pad4[3];     /* what of the last byte is letters */
} LetterBits;

/* the six-bit sounds, likewise */
typedef struct {
    uint32_t hi, lo;
    uint8_t  next, pad1[3];
    uint8_t  shift, pad2[3];
} SoundBits;

/* @0x1004e8b0 */
extern const LetterBits g_letter_bits[3];
/* @0x1004e8f8 */
extern const SoundBits g_sound_bits[4];
/* how many bytes so many sounds take, after each number of letters */
/* @0x1004e938 */
extern const uint8_t g_sound_bytes[3 * 33];
/* for each letter, where its words of each length begin */
/* @0x1004e99c */
extern const tv_ref g_words;

/*
 * Look a whole word up.  Answers where the word ends -- it may have more
 * sounds than letters, and then grows by a cell -- or NULL.
 */
/* @0x1000ffc0 */
Cell *TV_THISCALL Word_Find(Engine *self, Cell *from, Cell *to)
{
    uint8_t buf[0x18 + 0x10];
    uint8_t *o = buf;
    const tv_ref *words, *by_len, *next, *last;
    const uint8_t *cur, *end, *p = NULL;
    const uint8_t *q;
    Cell *c = from;
    int32_t n = 0, li, m = 0;
    int32_t state = 1;
    uint8_t cat;

    buf[0] = 0;
    for (c = from + 1; c != to; c++) {
        const LetterBits *lb;

        if (n >= 0x20)
            return NULL;
        state = (int8_t)g_letter_bits[state].next;
        lb = &g_letter_bits[state];
        *o |= (uint8_t)((uint8_t)(lb->hi & c->ch) << lb->shift);
        if (state != 0) {
            o++;
            *o = (uint8_t)(lb->lo & c->ch);
        }
        n++;
    }
    if (state == 2)
        o--;

    li = (int8_t)(uint8_t)(from->ch - 'A');
    if (li < 0 || li > 25)      /* the original reads whatever is there */
        return NULL;
    words = TV_REF(tv_ref, g_words);
    if (words[li] + 4u * (uint32_t)n >= words[26])
        return NULL;
    by_len = TV_REF(tv_ref, words[li]) + n;
    next = TV_REF(tv_ref, words[li + 1]);
    last = TV_REF(tv_ref, words[26]);
    if (by_len[0] == by_len[1] || next[0] <= by_len[0] || last[0] <= by_len[0])
        return NULL;
    cur = TV_REF(uint8_t, by_len[0]);
    end = TV_REF(uint8_t, by_len[1]);

    for (; end > cur; ) {
        uint8_t mask = 0;
        int32_t k;
        int try_last = 1;

        m = *cur & 0x1f;
        if (n == 0) {
            o = buf;
            q = buf;
            p = cur + 1;
            state = 1;
        } else {
            p = cur + 1;
            q = buf;
            if (o > buf) {
                uint8_t first = (uint8_t)(*p & 0xfc);

                p++;
                q = buf + 1;
                if (first == buf[0]) {
                    while (o > q && *q == *p) {
                        p++;
                        q++;
                    }
                } else if (n == 2) {
                    try_last = 0;
                }
            } else if (n == 2) {
                try_last = 0;
            }
            mask = g_letter_bits[state].mask;
            if (n == 1)
                mask &= 0xfc;
        }
        if (try_last && o == q && (*q & mask) == (*p & mask))
            break;

        k = (int32_t)(o - buf);
        if (m != 0)
            cur += g_sound_bytes[state * 33 + m] + k;
        else
            cur += k + 3;
    }
    if (end <= cur)
        return NULL;

    cat = (uint8_t)(((cur[0] >> 3) & 0x1c) | (cur[1] & 3));
    if (m != 0) {
        int32_t s = (int8_t)g_letter_bits[state].sounds;
        uint8_t mark = 0, none = 0, given = 0;

        if (state == 2)
            p++;
        c = from;
        for (; m > 0; m--) {
            const SoundBits *sb;
            uint8_t ph;

            s = (int8_t)g_sound_bits[s].next;
            sb = &g_sound_bits[s];
            ph = (uint8_t)(((uint32_t)(int32_t)(int8_t)*p & sb->hi) >> sb->shift);
            if (s == 1 || s == 2) {
                p++;
                ph |= (uint8_t)(sb->lo & *p);
            } else if (s == 3) {
                p++;
            }
            ph |= 0x40;
            if (ph == 0x60 || (ph & 0x3c) == 0x1c)
                ph = (uint8_t)(ph - 0x2c);

            switch (ph) {
            case '0':
                none = 1;
                continue;
            case '1':
                given = 1;
                mark = 1;
                continue;
            case '2':
                mark = 2;
                continue;
            case '3':
                mark = 3;
                continue;
            case '[':
                c->fl |= C_FIRST;
                continue;
            default:
                break;
            }
            if (c == to) {
                Cell *x;

                self->s1_end++;
                for (x = self->s1_end; x != c; x--)
                    *x = x[-1];
                c->st = 0;
                c->fl = 0;
                c->ch = ' ';
                to = c + 1;
            }
            c->fl |= C_KNOWN;
            c->ph = ph;
            if (g_10048f08[(int32_t)(int8_t)ph | 0x100] & 2)
                c->fl |= C_VOWEL;
            else
                c->fl &= (uint8_t)~C_VOWEL;
            /* the original also notes the first vowel without a mark here, and
             * does nothing with it */
            if (mark)
                c->st = mark;
            none = 0;
            mark = 0;
            if (c < CELL_LIMIT)
                c++;
        }
        (void)none;
        (void)given;
        if (self->s1_324 == 0)
            self->s1_324 = cat;
        self->s1_whole = 1;
        return to;
    }
    if (self->s1_324 == 0)
        self->s1_324 = cat;
    return to;
}

/* ---- stress ---------------------------------------------------------------- */

/*
 * What stands in for a count that a morph of one letter has no room for.  The
 * original takes a byte off the stack that it never put there, and what is
 * there is the top of the register Stage1_Spell kept the last letter in: less
 * 0x40 as a number, which makes it nought, or the address of the letter's cell
 * for an umlaut or an eszett, which makes it the 0x10 the DLL is loaded at.
 * So a word like that that ends in an eszett can lose its stress.
 */
static uint8_t stress_default(Engine *self)
{
    const Cell *end = self->s1_end;

    if (end - CELLS >= 2 && (end[-2].fl & C_HALF))
        return 0x10;
    if (end > CELLS && end[-1].ch < '@')
        return 0xff;
    return 0;
}

/* Give a morph's stress to one of its vowels: the one its second cell names,
 * counting from nought, if it has a second cell. */
/* @0x10010a60 */
void TV_THISCALL Stress_Set(Engine *self, Cell *c, uint8_t level)
{
    uint8_t k;

    if ((c->fl & C_FIRST) && !(c[1].fl & C_FIRST))
        k = c[1].st;
    else
        k = stress_default(self);
    do {
        if (c->fl & C_VOWEL) {
            if (k == 0) {
                c->st = level;
                return;
            }
            k--;
        }
        c->st = 0;
        c++;
    } while (!(c->fl & C_FIRST));
}

/* A prefix, or the stem: the three high bits of the first cell say how it
 * behaves. */
/* @0x10010690 */
void TV_THISCALL Stress_Prefix(Engine *self)
{
    Cell *c = self->s1_c;
    uint8_t st = c->st, how = st & 0xe0;
    Cell *p;

    if (self->s1_87f5 != 2) {
        self->s1_87cc = c;
        return;
    }
    if ((c->fl & C_MORPH) != 2 || how == 0x60) {
        self->s1_87f5 = 0;
        self->s1_87d0 = c;
        c->fl &= (uint8_t)~C_MORPH;
        return;
    }
    switch (how) {
    case 0x00:
        p = self->s1_87d8;
        if (p != NULL) {
            uint8_t was = p->st & 0xe0;

            if (was != 0 && was != 0xa0 && was != 0x80)
                p->st = (uint8_t)((p->st & 0x1f) | 0x40);
        }
        break;
    case 0x40:
        p = self->s1_87d4;
        if (p != NULL && (p->st & 0xe0) == 0x40) {
            c->st = st & 0x1f;
            c[1].st = 0;
        }
        self->s1_87d8 = c;
        if (self->s1_87d4 == NULL)
            self->s1_87d4 = c;
        break;
    case 0x80:
        if (self->s1_87dc == NULL)
            self->s1_87dc = c;
        else
            c[1].st = 0;
        break;
    case 0xa0:
        if (self->s1_87e4 == NULL)
            self->s1_87e4 = c;
        else
            c[1].st = 0;
        self->s1_87d8 = c;
        if (self->s1_87d4 == NULL)
            self->s1_87d4 = c;
        break;
    case 0x20:
        self->s1_87d8 = c;
        if (self->s1_87d4 == NULL)
            self->s1_87d4 = c;
        break;
    default:
        break;
    }
}

/* A suffix, likewise. */
/* @0x10010810 */
void TV_THISCALL Stress_Suffix(Engine *self)
{
    Cell *c = self->s1_c;

    self->s1_87f0 = c;
    switch (c->st & 0xc0) {
    case 0x40:
        if (self->s1_87ec != NULL)
            self->s1_87ec[1].st = 0;
        self->s1_87ec = c;
        break;
    case 0xc0:
        if (self->s1_87e8 != NULL)
            c[1].st = 0;
        else
            self->s1_87e8 = c;
        break;
    case 0x80:
        if (self->s1_87e0 != NULL)
            c[1].st = 0;
        else
            self->s1_87e0 = c;
        break;
    default:
        break;
    }
}

/* Go over one part of a compound: prefixes, a stem, suffixes. */
/* @0x10010610 */
void TV_THISCALL Stress_Scan(Engine *self)
{
    self->s1_c = self->s1_87c8;
    self->s1_87f5 = 2;
    for (; self->s1_87cc > self->s1_c; self->s1_c++) {
        uint8_t f = self->s1_c->fl;

        if (!(f & C_FIRST))
            continue;
        if ((f & C_MORPH) == 2 || (f & C_MORPH) == 0) {
            if (self->s1_87f5 != 2)
                break;
            Stress_Prefix(self);
        } else if ((f & C_MORPH) == 3) {
            Stress_Suffix(self);
        }
    }
    self->s1_87cc = self->s1_c;
}

/* @0x10010890 */
void TV_THISCALL Stress_Check(Engine *self)
{
    Cell *p = self->s1_87e4;

    if (p == NULL)
        return;
    if (self->s1_87f0 != NULL && (self->s1_87f0->fl & 0xf) == 0xe) {
        p[1].st = (uint8_t)((p->st & 0x1f) | 0x40);
    } else {
        p[1].st = 0;
        self->s1_87e4 = NULL;
    }
}

/* Put the stresses of the part on its vowels. */
/* @0x100108d0 */
void TV_THISCALL Stress_Apply(Engine *self)
{
    uint8_t lv = self->s1_87f4;

    if (self->s1_87dc != NULL)
        Stress_Set(self, self->s1_87dc, 0xff);
    if (self->s1_87e0 != NULL)
        Stress_Set(self, self->s1_87e0, 0xff);
    if (self->s1_87e8 != NULL) {
        /* on the last vowel before this suffix */
        Cell *p = --self->s1_87e8;

        if (p < CELLS)
            return;
        while (p > CELLS && !(p->fl & C_FIRST) && !(p->fl & C_VOWEL))
            p--;
        self->s1_87e8 = p;
        if (!(p->fl & C_FIRST)) {
            if (p[-1].fl & C_VOWEL)
                p[-1].st = lv;
            else
                p->st = lv;
        } else if (p->fl & C_VOWEL) {
            p->st = lv;
        } else {
            p[1].st = 0;
        }
        return;
    }
    if (self->s1_87d4 != NULL && self->s1_87d0 != NULL && self->s1_87ec != NULL) {
        Stress_Set(self, self->s1_87d4, lv);
        Stress_Set(self, self->s1_87d0, (uint8_t)(lv + 2));
        Stress_Set(self, self->s1_87ec, (uint8_t)(lv + 1));
    } else if (self->s1_87d0 != NULL && self->s1_87ec != NULL) {
        Stress_Set(self, self->s1_87d0, (uint8_t)(lv + 1));
        Stress_Set(self, self->s1_87ec, lv);
    } else if (self->s1_87d4 != NULL) {
        if (self->s1_87d0 != NULL) {
            Stress_Set(self, self->s1_87d4, lv);
            Stress_Set(self, self->s1_87d0, (uint8_t)(lv + 1));
        }
    } else if (self->s1_87d0 != NULL) {
        Stress_Set(self, self->s1_87d0, lv);
    }
}

/* Stress a word: part by part, the first strongest. */
/* @0x10010450 */
void TV_THISCALL Stage1_Stress(Engine *self)
{
    Cell *c;

    if (self->s1_whole != 0) {
        if (self->s1_whole != 2)
            return;
        for (c = CELLS; c < self->s1_end; c++) {
            if ((c->fl & C_VOWEL) && c->ph != '@') {
                self->s1_c = c;
                c->st = 1;
                return;
            }
        }
        self->s1_c = c;
        return;
    }

    self->s1_87f4 = 0;
    self->s1_87cc = CELLS;
    while (self->s1_end > self->s1_87cc) {
        self->s1_87f5 = 0;
        self->s1_87f0 = NULL;
        self->s1_87e8 = NULL;
        self->s1_87e4 = NULL;
        self->s1_87e0 = NULL;
        self->s1_87dc = NULL;
        self->s1_87d8 = NULL;
        self->s1_87c8 = self->s1_87cc;
        self->s1_87cc = self->s1_end;
        self->s1_87f4++;
        self->s1_87d4 = NULL;
        self->s1_87d0 = NULL;
        self->s1_87ec = NULL;
        Stress_Scan(self);
        Stress_Check(self);
        self->s1_c = self->s1_87c8;
        while (self->s1_87cc > self->s1_c) {
            self->s1_c->st = 0;
            if (self->s1_c->fl & C_FIRST)
                self->s1_c++;
            self->s1_c++;
        }
        Stress_Apply(self);
        if (self->s1_87cc <= self->s1_87c8)
            break;              /* the original would not come back from this */
    }

    if (self->s1_87f4 >= 0xa)
        return;
    for (c = CELLS; self->s1_end > c; c++)
        if (c->st == 2)
            c->st = 0;
    self->s1_87cc = c;
}

/* ---- the dictionaries of morphs -------------------------------------------- */

/* A search.  The first 0x44 bytes are the original's. */
typedef struct {
    const uint8_t *table;
    uint8_t  kind;              /* 2 to 6, and 0x80 for "all of it or nothing" */
    uint8_t  back;              /* from the end backwards */
    int32_t  n;
    uint8_t  longest, shortest;
    const int16_t *list;
    const int16_t *progs;       /* conditions that entries share */
    uint8_t  one, last;
    uint8_t  len;               /* letters there are to match */
    const uint8_t *key;
    Cell    *from, *to;
    const uint8_t *entry;
    const int16_t *best;        /* the longest entry seen that fits inside */
    const uint8_t *at, *end;
    const uint8_t *sounds;      /* the entry's sounds */
    const uint8_t *rest;        /* ... and its stress and conditions */
    const int16_t *pos;
} Match;

typedef int32_t (TV_THISCALL *MatchFn)(Engine *self, Match *m);

/* @0x1004e9b8 */
extern const tv_ref g_dicts[8];
/* which kind of morph each kind of dictionary makes a letter part of */
/* @0x1004e9a0 */
extern const uint8_t g_dict_morph[8];
/* the neighbours Cond_Step can ask about: mask and value */
/* @0x1004e9a8 */
extern const int8_t g_cond_flags[16];
/* the six-bit sounds' letters */
/* @0x1004e9d8 */
extern const uint8_t g_sound_letter[0x30];

/* @0x10011c00 */
const uint8_t *TV_STDCALL Dict_Table(uint8_t kind)
{
    if (kind >= 8 || !TV_REF_OK(g_dicts[kind]))
        return NULL;
    return TV_REF(uint8_t, g_dicts[kind]);
}

/* An entry against the letters, from the front or from the back.  Once they
 * agree as far as both go, the longer is the greater, and an entry that is
 * inside the letters is remembered. */
/* @0x100137a0 */
int32_t TV_THISCALL Match_Compare(Engine *self, Match *m)
{
    const uint8_t *e = m->entry;
    int32_t n = e[1], len = m->len, k = len < n ? len : n, r;

    (void)self;
    if (m->back == 0) {
        const Cell *c = m->from;
        const uint8_t *p = e + 2;

        for (; k > 0; k--, c++, p++)
            if ((int32_t)(int8_t)c->ch != (int32_t)*p)
                return (int32_t)(int8_t)c->ch - (int32_t)*p;
    } else {
        const Cell *c = m->to;
        const uint8_t *p = e + 2 + n;

        for (; k > 0; k--) {
            c--;
            p--;
            if ((int32_t)(int8_t)c->ch != (int32_t)*p)
                return (int32_t)(int8_t)c->ch - (int32_t)*p;
        }
    }
    r = len - n;
    if (r > 0 && (m->best == NULL || m->pos > m->best))
        m->best = m->pos;
    return r;
}

/* Halve the list until one is left.  The original goes on to walk a group of
 * entries under one offset, for lists whose entries come several to an offset;
 * none of German's do. */
/* @0x10010ac0 */
uint8_t TV_THISCALL Match_Search(Engine *self, Match *m, MatchFn cmp)
{
    const int16_t *lo = m->list;
    int32_t n = m->n, half = n / 2;

    m->best = NULL;
    while (half > 0) {
        int32_t r;

        m->pos = lo + half;
        m->entry = m->table + *m->pos;
        r = cmp(self, m);
        if (r == 0)
            return 1;
        if (r > 0) {
            lo = m->pos;
            n -= half;
        } else {
            n = half;
        }
        half = n / 2;
    }
    if (lo != m->list)
        return 0;
    m->pos = lo;
    m->entry = m->table + *lo;
    return cmp(self, m) == 0;
}

/* The next entry down that fits. */
/* @0x100136e0 */
uint8_t TV_THISCALL Match_Next(Engine *self, Match *m)
{
    if (m->len < m->shortest)
        return 0;
    m->pos--;
    for (;;) {
        /* the original counts this in bytes */
        const int16_t *lo = m->pos - ((((m->n & ~0x10) >> 4) + 10) >> 1);
        uint8_t keep;

        if (lo < m->list) {
            if (m->list > m->pos)
                return 0;
            lo = m->list;
        }
        while (lo <= m->pos) {
            m->entry = m->table + *m->pos;
            if (m->len >= m->entry[1]) {
                m->len = m->entry[1];
                if (Match_Compare(self, m) == 0)
                    return 1;
                m->len--;
                if (m->shortest > m->len)
                    return 0;
            }
            m->pos--;
        }
        keep = m->len;
        m->len = m->shortest;
        if (Match_Compare(self, m) < 0)
            return 0;
        m->len = keep;
    }
}

/* @0x10013630 */
uint8_t TV_THISCALL Match_First(Engine *self, Match *m)
{
    const uint8_t *t = Dict_Table(m->kind & 0x7f);
    const int16_t *h = (const int16_t *)(const void *)t;

    m->table = t;
    if (t == NULL)
        return 0;
    m->longest = t[2];
    if (m->len > m->longest && (m->kind & 0x80))
        return 0;
    m->shortest = t[3];
    if (m->len < m->shortest)
        return 0;
    m->n = h[0];
    m->list = (const int16_t *)(const void *)(t + (m->back ? h[3] : h[2]));
    m->one = 1;
    m->progs = (const int16_t *)(const void *)(t + h[4]);
    if (Match_Search(self, m, Match_Compare) == 1)
        return 1;
    if (m->kind & 0x80)
        return 0;
    if (m->best != NULL && m->pos <= m->best) {
        m->pos = m->best;
        m->entry = m->table + *m->pos;
        return 1;
    }
    return Match_Next(self, m);
}

/* Where an entry's stress is, after its sounds.  Sounds are four to three
 * bytes, and the first byte is their number unless its high bit is set: then
 * there are as many as letters, and it holds the first of them. */
/* @0x10010eb0 */
int32_t TV_THISCALL Entry_Skip(Engine *self, const uint8_t *p)
{
    const Match *m = (const Match *)self->s1_m;

    if ((m->kind & 0x7f) == 4)
        return 0;
    if (*p & 0x80)
        return self->s1_8800 - ((self->s1_8800 - 1) >> 2);
    return 1;
}

/* Can a syllable be seen to begin here, going back over letters of the same
 * sort as this one? */
/* @0x10011640 */
uint8_t TV_THISCALL Cond_Open(Engine *self, Cell *c)
{
    uint8_t v = c->fl & C_VOWEL;

    (void)self;
    for (;;) {
        c--;
        if ((c->fl & C_VOWEL) != v || (c->fl & C_FIRST))
            return 0;
        if (c->fl & C_SYL)
            return 1;
    }
}

/* Do the consonants before here make an ending of a syllable (dictionary 3)? */
/* @0x10011680 */
uint8_t TV_THISCALL Cond_Coda(Engine *self, Cell *c)
{
    const Match *was = (const Match *)self->s1_m;
    Cell *d = c - 1;
    Match m;
    int seen = 0;

    if (c->fl & (C_FIRST | C_SYL))
        return 1;
    if (d->ch == 's' && was->kind == 5) {
        if (d->fl & (C_FIRST | C_SYL))
            return 1;
        d--;
        if (d->ch == 's')
            d++;
    }
    m.to = d + 1;
    while (!(d->fl & C_VOWEL)) {
        if (d->fl & C_FIRST)
            return 0;
        if (d->fl & C_SYL)
            seen = 1;
        d--;
    }
    m.from = d + 1;
    m.len = (uint8_t)(m.to - m.from);
    if (m.len <= 1 || !seen)
        return 1;
    m.back = 0;
    m.kind = 0x83;
    return Match_First(self, &m);
}

/* ... and the ones after, a beginning of one (dictionary 2)? */
/* @0x10011740 */
uint8_t TV_THISCALL Cond_Onset(Engine *self, Cell *c)
{
    const Match *was = (const Match *)self->s1_m;
    Match m;
    uint8_t f = c->fl;

    if (f & (C_FIRST | C_SYL)) {
        if (!(f & C_SYL) && was->kind == 5)
            return (f & C_MORPH) != 0;
        return 1;
    }
    if (c->ch == 's' && (was->kind != 5 || (*was->rest & 0xe0) == 0x60)) {
        c++;
        if (c->fl & (C_FIRST | C_SYL))
            return 1;
    }
    m.from = c;
    while (!(c->fl & C_VOWEL)) {
        if (c->fl & (C_FIRST | C_SYL))
            return 0;
        c++;
    }
    m.to = c;
    m.len = (uint8_t)(m.to - m.from);
    if (m.len <= 1)
        return 1;
    m.back = 1;
    m.kind = 0x82;
    return Match_First(self, &m);
}

/* A row of letters that may stand after the entry, or before it: letters, and
 * signs for sorts of letter. */
/* @0x10011250 */
uint8_t TV_THISCALL Cond_Letters(Engine *self, uint8_t how, const uint8_t *p,
                                 const uint8_t *end)
{
    int32_t n = (how & 7) + 1;
    int before = (how & 8) != 0;

    if (!before) {
        self->s1_c = self->s1_to;
        if (self->s1_c + n - 1 > self->s1_end)
            return 0;
    } else {
        self->s1_c = self->s1_from - n;
        if (self->s1_c + 1 < CELLS)
            return 0;
    }

    while (end > p) {
        Cell *c = self->s1_c;
        const uint8_t *lim = p + n;

        for (; lim > p; p++) {
            uint8_t d = *p;
            int ok = 1;

            if (d >= 'A') {
                ok = (int32_t)(int8_t)c->ch == (int32_t)d;
            } else if (d == '&') {              /* a vowel */
                ok = (c->fl & C_VOWEL) != 0;
            } else if (d == '$') {              /* a consonant */
                ok = !(c->fl & C_VOWEL);
            } else if (d == '-' || d == '#' || d == '+') {
                /* an edge: of either sort, of a morph, of a syllable */
                uint8_t mask = d == '-' ? C_SYL | C_FIRST : d == '#' ? C_FIRST : C_SYL;
                const Cell *at = before ? c + 1 : c;

                ok = (at->fl & mask) != 0;
            } else if (d == '"') {              /* can have an umlaut */
                ok = c->ch == 'A' || c->ch == 'O' || c->ch == 'U';
            } else if (d == '?') {              /* a vowel by itself */
                if (!(c->fl & C_VOWEL)) {
                    ok = 0;
                } else if (before) {
                    if (c->ch == 'I' || c->ch == 'U')
                        ok = c[-1].ch != 'E' && c[-1].ch != 'A';
                } else if (c->ch == 'A' || c->ch == 'E') {
                    if (c[1].ch == 'I' || c[1].ch == 'U')
                        ok = 0;
                    else if (c[1].ch == 'E')
                        ok = c[2].ch != 'U';
                }
            } else if (d == '%') {              /* a stop */
                ok = c->ch == 'B' || c->ch == 'D' || c->ch == 'G' ||
                     c->ch == 'T' || c->ch == 'K' || c->ch == 'P';
            }
            if (!ok)
                break;
            c++;
        }
        if (p == lim)
            return 1;
        p = lim;
    }
    return 0;
}

/* Conditions on the shape of what is around: one bit each. */
static int shape(Engine *self, uint8_t how)
{
    const Match *m = (const Match *)self->s1_m;
    Cell *c, *first = CELLS;
    /* a prefix that is not one of the sort marked 0x60 */
    int plain5 = m->kind == 5 && (*m->rest & 0xe0) != 0x60;

    if (how & 1) {
        c = self->s1_to;
        if (!(c->fl & C_SYL)) {
            if (c->fl & C_FIRST) {
                if (self->s1_end == c && plain5)
                    return 0;
            } else if (!Cond_Open(self, c)) {
                return 0;
            }
        }
    }
    if (how & 2) {
        c = self->s1_from;
        if (!(c->fl & C_SYL)) {
            if (c->fl & C_FIRST) {
                if (c == first && m->kind != 5)
                    return 0;
            } else if (!Cond_Open(self, c)) {
                return 0;
            }
        }
    }
    if (how & 4) {
        int32_t run = 1, before = 0;

        c = self->s1_to;
        if (m->to != c && c + 2 >= m->to)
            return 0;
        if (c->fl & (C_FIRST | C_SYL)) {
            if (self->s1_end == c && plain5)
                return 0;
            before = 4;
        } else {
            uint8_t v = c->fl & C_VOWEL;
            uint8_t fl;

            c++;
            do {
                fl = c->fl;
                if ((fl & C_VOWEL) != v && before == 0) {
                    v = c[-1].fl & C_VOWEL;
                    before = run;
                    run = 0;
                }
                run++;
                c++;
            } while (!(fl & (C_FIRST | C_SYL)));
        }
        if (before == 0 || run + before < 3)
            return 0;
    }
    if (how & 8) {
        int32_t run = 0, before = 0;

        c = self->s1_from;
        if (c->fl & (C_FIRST | C_SYL)) {
            if (c == first && m->kind != 5)
                return 0;
            before = 4;
        } else {
            uint8_t v = c[-1].fl & C_VOWEL;
            uint8_t fl;

            c--;
            do {
                run++;
                fl = c->fl;
                if ((fl & C_VOWEL) != v && before == 0) {
                    v = c[1].fl & C_VOWEL;
                    before = run;
                    run = 0;
                }
                c--;
            } while (!(fl & (C_FIRST | C_SYL)));
        }
        if (before == 0 || run + before < 3)
            return 0;
    }
    if ((how & 0x10) && !Cond_Onset(self, self->s1_to))
        return 0;
    if ((how & 0x20) && !Cond_Coda(self, self->s1_from))
        return 0;
    return 1;
}

/* @0x10011450 */
void TV_THISCALL Cond_Shape(Engine *self, uint8_t how)
{
    self->s1_res = shape(self, how) ? 1 : 0x40;
}

/*
 * One instruction of an entry's conditions.  The result is in s1_res: bit 0
 * whether the conditions hold so far, bit 0x40 that they are settled and the
 * rest need not be looked at.  Answers where the next instruction is.
 */
/* @0x10010ef0 */
const uint8_t *TV_THISCALL Cond_Step(Engine *self, const uint8_t *p)
{
    Match *m = (Match *)self->s1_m;
    uint8_t b = *p;
    const uint8_t *next = p + 1, *q, *end;
    Cell *c;

    self->s1_res = 1;
    switch (b >> 5) {
    case 0:
    case 1:
        if (b & 0x3f)
            Cond_Shape(self, b);
        return p + 1;
    case 2: {
        int32_t n;

        q = p + 1;
        if (*q & 0x80) {
            n = *q & 0x7f;
            q++;
        } else {
            n = (b & 7) + 1;
        }
        next = q + n;
        self->s1_res = Cond_Letters(self, b, q, next);
        break;
    }
    case 3: {
        int32_t v = b & 7;

        if (v == 7) {
            c = (b & 8) ? self->s1_from : self->s1_to;
            if (!(c->fl & (C_FIRST | C_SYL)))
                self->s1_res = 0;
        } else {
            c = (b & 8) ? self->s1_from - 1 : self->s1_to;
            if (((int32_t)g_cond_flags[v * 2] & (int32_t)c->fl) !=
                (int32_t)g_cond_flags[v * 2 + 1])
                self->s1_res = 0;
        }
        break;
    }
    case 4:
    case 5:
        q = m->table + m->progs[b & 0x3f];
        Cond_All(self, q + 1, q + *q);
        return p + 1;
    case 6:
        self->s1_res = 0;
        c = self->s1_to;
        if (self->s1_end != c &&
            ((c->fl & C_MORPH) == 1 || (c->fl & C_MORPH) == 3)) {
            self->s1_c = c;
            do {
                if (self->s1_c->fl & C_VOWEL) {
                    self->s1_res = 1;
                    break;
                }
                self->s1_c++;
            } while (!(self->s1_c->fl & C_FIRST));
        }
        break;
    default:
        if (b <= 0xe7) {
            c = self->s1_from;
            if (self->s1_to - 1 > c && self->s1_whole == 0)
                c[1].st = b & 7;
            return p + 1;
        }
        if (b <= 0xeb) {
            const uint8_t *rest = m->rest, *sounds = m->sounds;

            p++;
            if (b & 2) {
                m->rest = p;
                p++;
            }
            if (b & 1) {
                m->sounds = p;
                p += Entry_Skip(self, p);
            }
            if (Cond_All(self, p + 1, p + *p) == 1) {
                self->s1_res |= 0x40;
            } else {
                self->s1_res = 1;
                m->sounds = sounds;
                m->rest = rest;
            }
            return p + *p;
        }
        if (b == 0xec) {
            next = Cond_Step(self, p + 1);
            self->s1_res ^= 0x40;
            return next;
        }
        if (b == 0xed) {
            next = Cond_Step(self, p + 1);
            self->s1_res ^= 1;
            return next;
        }
        if (b == 0xee || b == 0xef) {
            end = p + 1 + p[1];
            q = p + 2;
            while (end > q) {
                q = Cond_Step(self, q);
                if (self->s1_res & 0x40) {
                    if (b == 0xef)
                        break;
                } else if (b == 0xee) {
                    break;
                }
            }
            return end;
        }
        return p + 1;
    }

    /* the three that test: bit 0x10 turns the answer round */
    if (b & 0x10)
        self->s1_res = self->s1_res == 1 ? 0x40 : 1;
    else if (self->s1_res == 1)
        self->s1_res = 0x41;
    return next;
}

/* @0x10010e70 */
uint8_t TV_THISCALL Cond_All(Engine *self, const uint8_t *p, const uint8_t *end)
{
    self->s1_res = 1;
    while (end > p) {
        p = Cond_Step(self, p);
        if (self->s1_res & 0x40)
            return (uint8_t)(self->s1_res - 0x40);
    }
    return self->s1_res;
}

/* Mark a stretch as one morph of a kind. */
/* @0x10011fb0 */
void TV_THISCALL Morph_Mark(Engine *self, Cell *from, Cell *to, uint8_t kind)
{
    (void)self;
    from->fl |= C_FIRST;
    for (; to > from; from++)
        from->fl = (uint8_t)((from->fl & 0x78) | kind);
    to->fl |= C_FIRST;
}

/* Put an entry's sounds on its letters, unless they have some.  Answers where
 * in the entry they end. */
/* @0x10011e40 */
const uint8_t *TV_THISCALL Morph_Sounds(Engine *self, Match *m, Cell *c)
{
    const uint8_t *p = m->sounds;
    int32_t n = *p, k;

    (void)self;
    if (c->fl & C_KNOWN) {
        if (n & 0x80)
            n = m->entry[1];
        return p - (n >> 2) + n + 1;
    }
    k = 0;
    if (n & 0x80) {
        n = m->len;
        k = 3;
    }
    for (; n > 0; n--, c++) {
        uint32_t v;

        switch (k) {
        case 0:
            p++;
            v = *p >> 2;
            break;
        case 1:
            v = (uint32_t)(*p & 3) << 4 | p[1] >> 4;
            p++;
            break;
        case 2:
            v = (uint32_t)(*p & 0xf) << 2 | p[1] >> 6;
            p++;
            break;
        default:
            v = *p & 0x3f;
            break;
        }
        c->fl |= C_KNOWN;
        c->ph = v < 0x30 ? g_sound_letter[v] : 0;
        k = (k + 1) & 3;
    }
    return p + 1;
}

/*
 * An entry's letters are there: do its conditions hold?  If they do, the
 * letters become a morph, and what had been cut short by it on the other side
 * is undone.  Answers where the next morph begins, or NULL.
 */
/* @0x10010c10 */
Cell *TV_THISCALL Morph_Try(Engine *self, Match *m)
{
    const uint8_t *e = m->entry;
    uint8_t kind = m->kind & 0x7f, v;
    Cell *c, *to;

    self->s1_m = m;
    self->s1_8800 = e[1];
    if (m->back == 0) {
        self->s1_from = m->from;
        self->s1_to = m->from + e[1];
    } else {
        self->s1_to = m->to;
        self->s1_from = m->to - e[1];
    }
    m->sounds = e + e[1] + 2;
    m->rest = m->sounds + Entry_Skip(self, m->sounds);
    c = self->s1_from;
    to = self->s1_to;

#if !defined(TV_HOOK_BUILD)
    if (tv_de_ext_words && !tv_de_ending(self, c, e[1], kind))
        return NULL;
#endif
    if (c == CELLS && (kind == 6 || kind == 4))
        return NULL;
    if (kind == 5 && (*m->rest & 0xe0) != 0x60 &&
        (self->s1_end == to || (to->fl & C_MORPH) == 1 || (to->fl & C_MORPH) == 3))
        return NULL;
    if ((m->back != 0 || !(to->fl & C_FIRST)) &&
        !(m->back == 1 && (c->fl & C_FIRST))) {
        if (!Cond_All(self, m->rest + 1, e + e[0]))
            return NULL;
#if !defined(TV_HOOK_BUILD)
    } else if (tv_de_ext_words && self->s1_whole == 0) {
        /* the conditions are not asked at a cut, and one that is no question
         * goes with them: which vowel has the stress */
        const uint8_t *q = m->rest + 1;

        if (e + e[0] > q && *q < 0x40)
            q++;
        if (e + e[0] > q && (*q & 0xf8) == 0xe0 && self->s1_to - 1 > c)
            c[1].st = *q & 7;
#endif
    }
    c = self->s1_from;
    if (c->ch == 'I' && c[-1].ch == 'E')
        return NULL;
    if (self->s1_whole == 0)
        c->st = *m->rest;
#if !defined(TV_HOOK_BUILD)
    if (tv_de_ext_words && self->s1_whole == 0)
        c->st = tv_de_prefix(self, c, e[1], kind, c->st);
#endif
    v = g_dict_morph[m->kind & 7];
    if (v == 2 && (*m->rest & 0xe0) == 0x60)
        v = 0;
    Morph_Mark(self, self->s1_from, self->s1_to, v);
    if (kind != 4)
        Morph_Sounds(self, m, self->s1_from);

    if (m->back == 0) {
        uint8_t was;

        if (m->to <= self->s1_to)
            return m->to;
        c = self->s1_to;
        was = c->fl & C_VOWEL;
        do {
            if ((c->fl & C_VOWEL) != was)
                break;
            c->fl &= 0x78;
            c++;
        } while (!(c->fl & C_FIRST));
        self->s1_from = c;
        return self->s1_to;
    }
    c = self->s1_from;
    if (m->from >= c)
        return m->from;
    self->s1_to = c;
    c--;
    {
        uint8_t was = c->fl & C_VOWEL;

        do {
            c->fl &= 0x78;
            if (c->fl & C_FIRST)
                break;
            c--;
        } while ((c->fl & C_VOWEL) == was);
    }
    self->s1_from = c;
    return self->s1_to;
}

/* Find the longest morph of a kind at one end of a stretch. */
/* @0x100135a0 */
Cell *TV_THISCALL Morph_Find(Engine *self, uint8_t kind, uint8_t back,
                             Cell *from, Cell *to)
{
    Match m;
    Cell *r;

    m.from = from;
    m.to = to;
    m.kind = kind;
    m.back = back;
    m.len = (uint8_t)(to - from);
    if (!Match_First(self, &m))
        return NULL;
    for (;;) {
        m.len = m.entry[1];
        r = Morph_Try(self, &m);
        if (r != NULL)
            return r;
        m.len--;
        if (!Match_Next(self, &m))
            return NULL;
    }
}

/* Kinds 0 and 1 are the whole words; the original can look in packed lists for
 * others, and has none. */
/* @0x10013300 */
Cell *TV_THISCALL Morph_Lookup(Engine *self, uint8_t kind, Cell *from, Cell *to)
{
    Cell *r;

    (void)kind;
    r = Word_Find(self, from, to);
    if (r != NULL)
        Morph_Mark(self, from, r, 0);
    return r;
}

/* ---- cutting a word up ----------------------------------------------------- */

/* The next place, one way or the other, where a morph begins. */
/* @0x10011bd0 */
Cell *TV_THISCALL Morph_Next(Engine *self, Cell *from, Cell *to, int32_t step)
{
    (void)self;
    if (to == from)
        return from;
    for (from += step; from != to; from += step)
        if (from->fl & C_FIRST)
            break;
    return from;
}

/* Take endings off: from `hi` backwards, leaving at least `least` letters. */
/* @0x10011ae0 */
Cell *TV_THISCALL Morph_Back(Engine *self, Cell *lo, Cell *hi, int32_t least,
                             int32_t kind, int32_t many)
{
    Cell *s = hi;

    if (hi < lo + least)
        return hi;
    do {
        Cell *r;

        if (s == hi) {
            s = Morph_Next(self, hi, lo, -1);
            if (s->fl & C_KNOWN) {
                hi = s;
                self->s1_87b4--;
                continue;
            }
            if (s == lo) {
                s = lo + least;
                if (s >= hi)
                    return hi;
            }
        }
        r = Morph_Find(self, (uint8_t)kind, 1, s, hi);
        if (r == NULL)
            return hi;
        hi = r;
    } while (many != 0 && hi > lo + least);
    return hi;
}

/* Take beginnings off: from `lo` on. */
/* @0x10011b70 */
Cell *TV_THISCALL Morph_Fore(Engine *self, Cell *lo, Cell *hi, int32_t kind)
{
    Cell *s = lo;

    while (hi > lo) {
        Cell *r;

        if (s == lo) {
            s = Morph_Next(self, lo, hi, 1);
            if (lo->fl & C_KNOWN) {
                lo = s;
                continue;
            }
        }
        r = Morph_Find(self, (uint8_t)kind, 0, lo, s);
        if (r == NULL)
            return lo;
        lo = r;
    }
    return lo;
}

/* Can the word be cut at `at`?  Endings off what is before it, and beginnings
 * off what is after. */
/* @0x10011a40 */
uint8_t TV_THISCALL Morph_Cut(Engine *self, Cell *lo, Cell *hi, Cell *at)
{
    self->s1_87b8 = Morph_Back(self, lo, at, 2, 5, 1);
    self->s1_87b8 = Morph_Back(self, lo, self->s1_87b8, 2, 6, 1);
    self->s1_c = at;
    if ((at[-1].fl & C_MORPH) != 2)
        self->s1_c = Morph_Fore(self, at, hi, 6);
    self->s1_c = Morph_Fore(self, self->s1_c, hi, 5);
    return !(self->s1_c == at && self->s1_87b8 == at);
}

/* How many letters there are from the cursor on of the same sort; 0, and the
 * cursor at the end, if they go on to the end. */
/* @0x10011c80 */
int32_t TV_THISCALL Syl_Run(Engine *self, Cell *to)
{
    Cell *c = self->s1_880c, *p = c;
    uint8_t v = c->fl & C_VOWEL;

    do {
        p++;
        if (p >= to) {
            self->s1_880c = to;
            return 0;
        }
    } while ((p->fl & C_VOWEL) == v);
    return (int32_t)(p - c);
}

/* Two vowels or more: a syllable begins after the first that can be one. */
/* @0x10011ce0 */
void TV_THISCALL Syl_Vowels(Engine *self)
{
    Cell *c = self->s1_880c;
    uint8_t a = c->ch, b;
    int more;

    c++;
    b = c->ch;
    if (a == 'A') {
        if (b == 'E' && c[1].ch == 'U') {
            c += 2;
            more = 0;
        } else {
            more = b != 'O';
        }
    } else if (a == 'E') {
        more = !(b == 'O' || b == 'A' || (b == 'E' && c[1].ch == 'I'));
    } else if (a == 'O') {
        more = b == 'E' || b == 'O';
    } else if (a == 'I' || a == 'U') {
        more = b == 'E';
    } else {
        more = 0;
    }
    if (more)
        c++;
    if (c->fl & C_VOWEL)
        c->fl |= C_SYL;
}

/* Two consonants or more: a syllable begins at the longest row of them that
 * can begin one, unless they are all one that ends one. */
/* @0x10011d50 */
void TV_THISCALL Syl_Consonants(Engine *self, uint8_t n)
{
    Match m;
    Cell *c;

    m.from = self->s1_880c;
    m.len = n;
    m.kind = 0x83;
    m.back = 0;
    if (Match_First(self, &m) == 1)
        return;
    m.to = self->s1_880c + n;
    m.kind = 2;
    m.back = 1;
    if (!Match_First(self, &m)) {
        m.to--;
    } else {
        m.to -= m.entry[1];
        c = m.to;
        if (c[-1].ch == 'C' && (c->ch == 'H' || c->ch == 'K'))
            m.to++;
    }
    c = m.to;
    c->fl |= C_SYL;
    if (c[-1].ch == 'S') {
        if (c[-2].ch != 'S' && !(c[-2].fl & C_VOWEL))
            c[-1].fl |= C_SYL | 4;
    } else if (c->ch == 'S' && (c[1].ch == 'T' || c[1].ch == 'P')) {
        c->fl |= C_SYL | 4;
        c[1].fl |= C_SYL;
    }
}

/* @0x10011c10 */
void TV_THISCALL Syl_Mark(Engine *self, Cell *from, Cell *to)
{
    int32_t n;

    self->s1_880c = from;
    n = Syl_Run(self, to);
    while (n != 0) {
        self->s1_880c += n;
        n = Syl_Run(self, to);
        if (n <= 1)
            continue;
        if (self->s1_880c->fl & C_VOWEL)
            Syl_Vowels(self);
        else
            Syl_Consonants(self, (uint8_t)n);
    }
}

/* @0x10012160 */
uint8_t TV_CDECL Is_Vowel(uint8_t c)
{
    return c == 'E' || c == 'A' || c == 'I' || c == 'O' || c == 'U' || c == 'Y';
}

/* Find the vowels; answers how many morphs are settled already. */
/* @0x10012100 */
int32_t TV_THISCALL Morph_Vowels(Engine *self)
{
    Cell *c;
    int32_t n = 0;

    for (c = CELLS; self->s1_end > c; c++) {
        if (c->fl & C_KNOWN) {
            if (c->fl & C_FIRST)
                n++;
        } else if (Is_Vowel(c->ch) == 1) {
            c->fl |= C_VOWEL;
        } else if (c->ch == 'Q' && c[1].ch == 'U') {
            c++;
        }
    }
    return n;
}

/*
 * Cut the word up.  1 says that it is in the dictionary whole and there is
 * nothing left to do.
 */
/* @0x10011810 */
int32_t TV_THISCALL Morph_Split(Engine *self)
{
    Cell *c, *start, *stem_end, *here;

    self->s1_87b4 = Morph_Vowels(self);
    if (self->s1_87b4 == 0 && Morph_Lookup(self, 0, CELLS, self->s1_end) != NULL)
        return 1;
    for (c = CELLS; self->s1_end > c; c = self->s1_87b8) {
        self->s1_87b8 = Morph_Next(self, c, self->s1_end, 1);
        if (!(c->fl & C_KNOWN))
            Syl_Mark(self, c, self->s1_87b8);
    }

    /* without its ending it may be in the dictionary */
    start = Morph_Back(self, CELLS, self->s1_end, 2, 4, 0);
    if (self->s1_87b4 == 0) {
        Cell *r = Morph_Lookup(self, 1, CELLS, start);

        if (r != NULL) {
            r->st = 0;
            return 0;
        }
    }
    stem_end = Morph_Back(self, CELLS, start, 2, 6, 1);
    here = Morph_Fore(self, CELLS, stem_end, 5);
    start = here;
    do {
        Cell *p, *to;

        here = Morph_Next(self, here, stem_end, 1);
        to = here;
        if (stem_end != here && Morph_Cut(self, start, stem_end, here) == 1) {
            to = self->s1_87b8;
            here = self->s1_c;
        }

        for (p = start + 1; to > p; p++) {
            if (!(p->fl & C_SYL))
                continue;
            if (Morph_Cut(self, start, to, p) == 1) {
                Cell *q = self->s1_c;

                if ((q->fl & C_MORPH) == 4) {
                    q[1].fl |= C_FIRST;
                    q++;
                }
                start = Morph_Fore(self, q, to, 5);
                continue;
            }
            if (start + 5 >= to)
                continue;
            self->s1_c = p;
            if (!(p->fl & C_VOWEL)) {
                if ((p->fl & C_MORPH) == 4) {
                    p->fl |= C_FIRST;
                    p++;
                } else {
                    if ((p[-1].fl & C_VOWEL) && p->ch != 'Q')
                        p++;
                    if (p[-1].ch == 'N' && p->ch == 'G')
                        p++;
                    if (p->ch == 'C')
                        p++;
                    if (p[-1].ch == 'C' && (p->ch == 'H' || p->ch == 'K'))
                        p++;
                }
            }
            p->fl |= C_FIRST;
            if (self->s1_c == p)
                start = p;
            else if (Morph_Cut(self, start, to, p) == 1)
                start = self->s1_c;
        }
        start = here;
    } while (stem_end != here);
    return 0;
}

/* ---- the word -------------------------------------------------------------- */

/*
 * Spell a word: its letters into the cells, the cells into phonemes, and those
 * into the list in the letters' place.  A '@' among the letters is a place
 * where a morph is known to begin; the three umlauts and the eszett become the
 * two letters they stand for.
 */
/* @0x10013850 */
void TV_THISCALL Stage1_Spell(Engine *self)
{
    Node *stop, *n, *at;
    Cell *c;
#if !defined(TV_HOOK_BUILD)
    /* Two in front, for what looks behind the first letter.  The original has
     * fifty, stops adding letters at forty-eight, and lets a word out of the
     * dictionary grow past that. */
    Cell space[2 + 96];

    memset(space, 0, sizeof space);
    self->s1_cells = space + 2;
#endif

    stop = Engine_StageNext(self, self->s1_33c);
    self->s1_end = CELLS;
    CELLS[0].ph = 0;
    CELLS[0].fl = C_FIRST;
    CELLS[0].st = 0;
    for (n = self->s1_338; n != stop && n != NULL; n = Engine_NodeFree(self, n, 1)) {
        uint8_t v = n->value, first = 0;

        if (self->s1_end >= CELL_LIMIT)
            continue;
        switch (v) {
        case '@':
            self->s1_end->fl |= C_FIRST;
            continue;
        case '[':
            first = 'A';
            v = 'E';
            break;
        case '\\':
            first = 'O';
            v = 'E';
            break;
        case ']':
            first = 'U';
            v = 'E';
            break;
        case '^':
            first = 'S';
            v = 'S';
            break;
        default:
            break;
        }
        if (first != 0) {
            c = self->s1_end;
            c->ch = first;
            c->fl |= C_HALF;
            c++;
            c->ph = 0;
            c->st = 0;
            c->fl = 0;
            self->s1_end = c;
        }
        c = self->s1_end;
        c->ch = v;
        c++;
        c->ph = 0;
        c->st = 0;
        c->fl = 0;
        self->s1_end = c;
    }
    self->s1_end->fl = C_FIRST;
    self->s1_end->ch = ' ';
    self->s1_whole = 0;
    if (Morph_Split(self) == 0) {
        Letters_Word(self);
        Letters_Final(self);
#if !defined(TV_HOOK_BUILD)
        if (tv_de_ext_words)
            tv_de_sounds(self);
#endif
        Stage1_Stress(self);
#if !defined(TV_HOOK_BUILD)
        if (tv_de_ext_words)
            tv_de_stress(self);
    } else if (tv_de_ext_words) {
        tv_de_sounds(self);
#endif
    }
#if !defined(TV_HOOK_BUILD)
    if (tv_de_ext_words)
        tv_de_parts(self);
#endif

    at = self->s1_334;
    for (self->s1_c = CELLS; self->s1_end > self->s1_c; self->s1_c++) {
        c = self->s1_c;
        if (c->ph == 0)
            continue;
        if (c != CELLS && (c->fl & C_FIRST)) {
            uint8_t f = c->fl;

            at = Engine_NodeAlloc(self, at, 1, 3, '[');
            if ((f & C_VOWEL) && ((f & C_MORPH) == 0 || (f & C_MORPH) == 2))
                at = Engine_NodeAlloc(self, at, 1, 3, '|');
        }
        at = Engine_NodeAlloc(self, at, 1, 3, c->ph);
        if (c->st != 0) {
            if (c->st > 2) {
                at = Engine_NodeAlloc(self, at, 1, 3, '3');
            } else {
                uint32_t lv = c->st == 2 ? 1u : self->s1_322 == 1 ? 3u : 2u;

                at->flags = (at->flags & ~0x18u) | lv << 3 | 0x20u;
            }
        }
    }
    self->s1_338 = Engine_StageNext(self, self->s1_334);
    self->s1_33c = at;
#if !defined(TV_HOOK_BUILD)
    self->s1_cells = NULL;
#endif
}
