/*
 * OpenTV: TVTTS_EXT_RHYTHM, the timing of French.
 *
 * The engine times French as English is timed (length.c): what makes a sound long is the
 * accent of the word it is in, and one consonant is much like the next.  Here every sound has
 * the length that a French reader gives it, by what it is, by the two sounds on either side
 * of it, and by where its syllable is in the word, in the group of words and in the phrase.
 * The groups are the melody's (melody.c).  The numbers are in fr_lengths.txt, and a sound's
 * are added up, so a phrase is looked at whole before any of it is said (fr_rhythm_plan).
 *
 * A reader also stops in a long phrase that has no comma, before a verb or an "et", and so
 * does this.
 *
 * The other half of it is the silent e.  The engine says every one inside a word, so that
 * "samedi" and "maintenant" have three syllables.  Those have two, and an e goes wherever
 * one consonant is before it, but not from the first syllable, "petit", nor after two
 * consonants, "vendredi".
 *
 * The lengths are as slow as the engine's own French was, and the tracks are read RHY_PACE
 * hundredths as fast (tv_fr_rate_curve_paced), which has a voice speak as fast as people do.
 * Without TVTTS_EXT_FINE they are made that much shorter instead (fr_length_at_speed).
 *
 * docs/FRENCH.md has the measurements that all of it is from.
 */
#include "fr_engine.h"

int tv_fr_ext_rhythm = 0;

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F80(v)   g_100506f0[(int32_t)(int8_t)(v) | 0x80]
#define F100(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x100]

/* What a mark has in its flags: a hyphen after the word. */
#define HYPHEN 0x80u

static int one_of(uint8_t v, const char *list)
{
    return v != 0 && strchr(list, v) != NULL;
}

static int vowel(uint8_t v)
{
    return one_of(v, "@AEIOQUabcdeioqu");
}

static int consonant(uint8_t v)
{
    return one_of(v, "BCDFGJKLMNPRSTVWYZhnr~");
}

/* ---- the silent e ----------------------------------------------------------- */

static Node *sound_after(Engine *self, Node *n, const Node *last)
{
    return n == last ? NULL : Engine_StageNext(self, n);
}

/* May the e go from between a consonant and what comes next?  `gone` is whether an e has
 * gone from between the next two already. */
static int can_go(uint8_t a, uint8_t b, uint8_t c, int gone)
{
    if (!consonant(b) || a == 'n')
        return 0;
    if (b == 'R' && (a == 'R' || a == '~'))
        return 0;                       /* il adorera, il gagnera */
    if (a == 'F' && b == 'Z')
        return 0;                       /* bienfaisant */
    if ((one_of(b, "LRN") && c == 'Y') || (b == 'V' && c == 'W') || (b == 'N' && c == 'h'))
        return 0;                       /* atelier, recevoir */
    return !(gone && consonant(c));     /* redevenir */
}

/* Two that end a word: "parce que", and the "ce" and "je" of "est-ce que" and "puis-je". */
static int loses_last(Engine *self, const Node *first, const Node *last)
{
    const Node *before = self->s1_328, *n = first->next;
    static const char parce[] = "PARS";
    int i;

    if (n->next == last)
        return (n->value == 'S' || n->value == 'J') && before != NULL &&
               (before->value == '&' || before->value == '%') && (before->flags & HYPHEN);
    for (i = 0; parce[i] != '\0'; i++, n = n->next)
        if (n == last || n->value != (uint8_t)parce[i])
            return 0;
    return n == last;
}

/* Take them out of the word that has just been read, from its end to its beginning. */
void TV_THISCALL fr_rhythm_elide(Engine *self)
{
    Node *first = self->s1_334, *last = self->s1_33c, *n, *a, *b, *c, *v, *went = NULL;

    if (!tv_fr_ext_rhythm || first == NULL || last == NULL || first == last)
        return;
    if (last->value == '@' && loses_last(self, first, last)) {
        self->s1_33c = Engine_NodeFree(self, last, 0);
        return;
    }
    for (n = Engine_StagePrev(self, last); n != NULL && n != first; n = a) {
        a = Engine_StagePrev(self, n);
        if (n->value != '@' || a == NULL || a == first || !consonant(a->value))
            continue;
        v = Engine_StagePrev(self, a);
        if (v == NULL || v == first || !vowel(v->value))
            continue;
        b = Engine_StageNext(self, n);
        c = sound_after(self, b, last);
        if (!can_go(a->value, b->value, c != NULL ? c->value : 0, went == b))
            continue;
        a = Engine_NodeFree(self, n, 0);
        went = a;
    }
}

/* ---- lengths ---------------------------------------------------------------- */

#include "../data/fr_lengths.h"

#define RELEASE 30                      /* the moment of silence after a T, a K or an S */
#define PACE 132                        /* how much slower than the reader, in hundredths */
#define WIDER 120                       /* averages differ less than what they are of: this has
                                         * the lengths differ as much as the reader's do */
#define SCHWA 52                        /* what an e has of it and the consonant before it */
#define SCHWA_ALONE 70                  /* one that comes after no consonant */
#define STOP 190                        /* the silence of a stop in a phrase */
#define SOUNDS 618                      /* there are no more nodes than that */

/* What a length goes by, for a sound or for the silence at either end. */
enum { AT_STOP = 6, AT_COMMA, AT_FULL };

typedef struct {
    Node *n;
    uint8_t v;                          /* where it is in length_sounds */
    uint8_t e;                          /* it is a vowel */
    uint8_t stop;                       /* there is a stop after it */
    int16_t word, k;                    /* its word, and how many vowels are before it */
} Sound;

typedef struct {
    Sound s[SOUNDS + 4];                /* with two more on either side, for the neighbours */
    uint8_t place[256];
    int32_t count, vowels, words;
    uint8_t mark;                       /* what the phrase ends at, or nought */
    uint8_t more;                       /* it goes on in the next window */
} Phrase;

/* Which kind each is, in the order of length_sounds: vowels, the schwa, nasal vowels, stops
 * without voice and with it, fricatives without and with, nasals, L, R, glides, silence. */
static const uint8_t kind[LENGTH_SOUNDS + 1] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6,
    7, 7, 7, 7, 8, 9, 9, 10, 10, 10, 11
};
#define SILENCE (LENGTH_SOUNDS - 1)

/* The longest that the reader makes each kind, but for one in twenty: the table adds up to
 * more than that for a letter by itself, which no sentence has. */
static const uint8_t longest[LENGTH_KINDS] = {
    215, 100, 200, 130, 130, 165, 150, 140, 160, 140, 130, 0
};

static uint8_t which(uint8_t v)
{
    const char *at = v != 0 ? strchr(length_sounds, v) : NULL;

    return (uint8_t)(at != NULL ? at - length_sounds : SILENCE);
}

/* The base length, changed by so many 64ths of a doubling, and up to the most it can be. */
static int32_t doubled(int32_t of, int32_t most, int32_t percent)
{
    int32_t whole = 0, part;

    of = of * WIDER / 100;
    of = of > 192 ? 192 : of < -192 ? -192 : of;
    for (; of < 0; of += 64)
        whole--;
    for (; of >= 64; of -= 64)
        whole++;
    part = 1024 + (of * 10754 + of * of * 88) / 1024;       /* 1024 times 2 to the of/64 */
    part *= LENGTH_BASE;
    part = whole < 0 ? part >> (10 - whole) : (part << whole) >> 10;
    return (part > most ? most : part) * percent / 100;
}

/* The sounds from this node to the mark that ends the phrase. */
static void listen(Engine *self, Node *n, Phrase *p)
{
    Node *end = self->stage_ctx[2].scan, *back = n;
    Sound *s = &p->s[2];
    int32_t i, beyond = 0;

    p->count = p->vowels = p->mark = p->more = 0;
    p->words = -1;
    for (i = 0; i < SOUNDS + 4; i++) {
        p->s[i].n = NULL;
        p->s[i].v = SILENCE;
        p->s[i].e = p->s[i].stop = 0;
        p->s[i].word = p->s[i].k = -1;
    }
    /* what was said last, if the phrase was begun in another window */
    for (i = 1; i >= 0 && (back = Node_PrevBoundary(self, back)) != NULL;) {
        if (back->value == '%' || back->value == '&' || one_of(back->value, "xw|"))
            continue;
        if (which(back->value) == SILENCE)
            break;
        p->s[i--].v = which(back->value);
    }
    for (i = 0; n != NULL && i < SOUNDS; n = Engine_StageNext(self, n)) {
        uint8_t c = n->value;

        if ((n->flags & 7) == 3) {
            if (F80(c) & 0x40) {
                if (!beyond)
                    p->mark = c;
                break;
            }
            if (c == '%' || c == '&') {
                p->words++;
            } else if (which(c) != SILENCE && p->words >= 0) {
                s[i].v = which(c);
                if (beyond) {
                    if (beyond++ == 2)
                        break;
                    i++;
                    continue;
                }
                s[i].n = n;
                s[i].e = (F0(c) & 1) != 0;
                s[i].word = (int16_t)p->words;
                s[i].k = (int16_t)p->vowels;
                p->vowels += s[i].e;
                p->count = ++i;
            }
        }
        if (n == end)
            beyond = 1;
    }
    p->more = p->mark == 0 && !fr_melody_ending(self);
}

/* The last sound of the word that this one is in. */
static int32_t word_end(const Phrase *p, int32_t i)
{
    const Sound *s = &p->s[2];

    while (i + 1 < p->count && s[i + 1].word == s[i].word)
        i++;
    return i;
}

/*
 * Where the reader would stop with no comma there: before a verb, "et", "que" and the like,
 * with seven syllables gone by since the last stop and four or more to come.  The reader stops
 * at more than half of those, and at no other place that can be told from here at half.
 */
static void stops(Engine *self, Phrase *p)
{
    Sound *s = &p->s[2];
    int32_t i, j;

    if (self->stage_ctx[2].rate_index >= 0x13)
        return;                         /* where a comma has none to speak of */
    for (i = 0; i < p->count; i++) {
        if (!s[i].e)
            continue;
        self->rhy_since++;
        if (s[i].k > 255 || p->place[s[i].k] != 100 || self->rhy_since < 7 ||
            (!p->more && p->vowels - 1 - s[i].k < 4))
            continue;
        j = word_end(p, i);
        if (j + 1 >= p->count || (s[j + 1].n->flags & RHY_LENT) || self->free_nodes < 40)
            continue;
        self->rhy_ms[Engine_NodeAlloc(self, s[j].n, 1, 4, ' ') - self->node_pool] = STOP;
        s[j].stop = 1;
        p->place[s[i].k] = AT_STOP;
        self->rhy_since = 0;
    }
}

/* What the table has for a vowel's place in its group. */
static int32_t place_of(const Phrase *p, int32_t k)
{
    int32_t at = p->place[k];

    return at < RHY_ENDS || at == AT_STOP ? at
         : at <= 65 ? 3 : at <= 85 ? 4 : at <= 100 ? 5 : at <= 120 ? AT_COMMA : AT_FULL;
}

/* A letter or a menu's word does not take the time that a sentence does. */
static int32_t pace(const Phrase *p)
{
    return p->vowels > 3 || p->more || p->mark == ',' || p->mark == ')' ? PACE : 82 + 13 * p->vowels;
}

static int32_t length_of(const Phrase *p, int32_t i)
{
    const Sound *s = &p->s[2], *x = &s[i];
    int32_t a = x[-1].v, b = x[1].v, aa = x[-2].v, bb = x[2].v, of, k = x->k, to, left = 0;
    int32_t begins = i == 0 || s[i - 1].word != x->word;
    int32_t ends = i + 1 == p->count || s[i + 1].word != x->word, coda = 0, j, q = kind[x->v];

    /* a stop is a silence to what is beside it */
    if (i > 0 && s[i - 1].word != x->word && s[i - 1].stop)
        a = aa = SILENCE;
    else if (i > 1 && s[i - 2].word != s[i - 1].word && s[i - 2].stop)
        aa = SILENCE;
    if (x->stop)
        b = bb = SILENCE;
    else if (x[1].stop)
        bb = SILENCE;

    /* the vowel it goes with: the next of the word, or else the last before it */
    for (j = i; j < p->count && s[j].word == x->word; j++)
        left += s[j].e;
    if (left > 0) {
        left--;
    } else {
        for (j = i; j >= 0 && s[j].word == x->word; j--)
            if (s[j].e) {
                coda = 1;
                k--;
                break;
            }
    }
    if (k >= p->vowels)
        k = p->vowels - 1;
    if (k > 255)
        k = 255;
    left = left > 2 ? 2 : left;
    to = p->more ? 2 : p->vowels - 1 - k > 2 ? 2 : p->vowels - 1 - k;

    of = length_sound[x->v] + length_next[x->v * LENGTH_SOUNDS + b] +
         length_prev[x->v * LENGTH_SOUNDS + a] +
         length_after[(q * LENGTH_KINDS + kind[b]) * LENGTH_KINDS + kind[bb]] +
         length_before[(q * LENGTH_KINDS + kind[a]) * LENGTH_KINDS + kind[aa]] +
         length_place[(q * 9 + place_of(p, k)) * 2 + coda] +
         length_edge[(q * 2 + begins) * 2 + ends] + length_left[q * 3 + left] +
         length_phrase[((q * 3 + to) * 2 + (k > 0)) * 2 + (p->mark != ',' && p->mark != ')')];
    return doubled(of, longest[q], pace(p));
}

/*
 * Every sound's length in the phrase from this node to the next mark of punctuation, and the
 * silences that are to be in it.
 */
void TV_THISCALL fr_rhythm_plan(Engine *self, Node *n)
{
    const uint8_t schwa = which('@');
    Phrase p;
    Sound *s = &p.s[2];
    int32_t i, ms;

    self->rhy_rest = 0;
    if (n == NULL)
        return;
    listen(self, n, &p);
    memset(p.place, RHY_MIDDLE, sizeof p.place);
    if (p.vowels == 0 || fr_melody_groups(self, n, p.place) <= 0)
        return;
    stops(self, &p);
    if (p.mark != 0)
        self->rhy_since = 0;
    for (i = 0; i < p.count; i++) {
        if (s[i].v == schwa && i > 0 && !s[i - 1].e)
            continue;                   /* it was given its own with the one before it */
        ms = s[i].v == schwa ? SCHWA_ALONE : length_of(&p, i);
        if (!s[i].e && i + 1 < p.count && s[i + 1].v == schwa) {
            self->rhy_ms[s[i + 1].n - self->node_pool] = (uint16_t)(ms * SCHWA / 100);
            ms -= ms * SCHWA / 100;
        }
        self->rhy_ms[s[i].n - self->node_pool] = (uint16_t)ms;
    }
}

/* Is there a stop after a node? */
int TV_THISCALL fr_rhythm_stops(const Engine *self, const Node *n)
{
    n = tv_fr_ext_rhythm && n != NULL ? n->next : NULL;
    return n != NULL && (n->flags & 7) == 4 && n->value == ' ' &&
           self->rhy_ms[n - self->node_pool] != 0;
}

/* How long the phoneme is to be, in place of what length.c has made it. */
void TV_THISCALL fr_rhythm_length(Engine *self)
{
    Node *n = self->d2_cur;
    uint8_t v = n->value;
    int32_t ms = self->rhy_ms[n - self->node_pool];

    if (v == 'x' && self->d2_n1v != 'w')
        ms = RELEASE;
    if (ms == 0)
        return;
    if (v == 'x') {
        n->arg = (uint32_t)fr_length_at_speed(self, ms, 0);
        return;
    }
    if (self->d2_n1v == 'x')
        ms -= RELEASE;
    n->arg = (uint32_t)fr_length_at_speed(self, ms, F0(v) & 1 ? 45 : 36);
}
