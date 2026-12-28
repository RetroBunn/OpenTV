/*
 * OpenTV: TVTTS_EXT_RHYTHM, the timing of German.
 *
 * The engine has a length and a least length for each sound, and takes percentages off for the
 * place that it is in (length.c): so much for the middle of a word, so much for no stress.  Here
 * a sound has the length that people who read aloud give it, by what it is, by the two sounds on
 * either side of it, by the stress of its word and by where it is in the word and in the phrase.
 * The numbers are in de_lengths.txt and are added up.
 *
 * It works a sound at a time, as the rules do.  What has been said of the word and the phrase
 * is kept from one sound to the next (rhy_*), and what is to come is read from the nodes ahead.
 * A sound can be two nodes: an affricate, the vowel that "er" ends in, and a vowel with the
 * strongest stress, which the engine says as two.  They share its length.
 *
 * The engine's German is as fast as the people who were measured, so the rates are what they
 * were, unlike those of French and Spanish.
 *
 * docs/GERMAN.md has the measurements that all of it is from.
 */
#include <string.h>

#include "de_engine.h"

int tv_de_ext_rhythm = 0;

#include "../data/de_lengths.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];

#define WIDER 115                       /* averages differ less than what they are of: this has
                                         * the lengths differ as much as a reader's do */
#define AHEAD 12                        /* sounds ahead that are looked at */
#define KINDS 17                        /* and silence is the last of them */

enum { K_LONG, K_SHORT, K_DIPHTHONG, K_SCHWA, K_ER, K_STOP, K_SOFT, K_FRIC, K_VOICED, K_H,
       K_AFFRICATE, K_NASAL, K_L, K_R, K_CODA_R, K_SYLLABIC, K_SILENCE };

static int is_vowel(int32_t kind)
{
    return kind <= K_ER || kind == K_SYLLABIC;
}

static int32_t kind_of(uint8_t v)
{
    static const char *const LIST[KINDS - 1] = {
        "aehiouyp", "AEIOUWYC", "dfgbkvw", "@", "1", "PTKQ", "BDG", "FSsxX", "VZJz", "H", "2345",
        "MN~", "L", "R", "r", "lmn"
    };
    int32_t k;

    for (k = 0; k < K_SILENCE; k++)
        if (v != 0 && strchr(LIST[k], v) != NULL)
            return k;
    return K_SILENCE;
}

typedef struct {
    int32_t kind;
    uint8_t code;                       /* the letter it goes by in de_lengths.txt */
    uint8_t two;                        /* two nodes */
    uint8_t stressed, ends;             /* and whether it is the last of its word */
    uint8_t last;                       /* or of its phrase */
} Sound;

/* What ends a phrase: a full stop and the like, or the break that stage 2 puts in. */
static int is_pause(const Node *n)
{
    return (g_10048f08[(uint8_t)(n->value & 0x7f) | 0x80] & 0x40) != 0;
}

/* c, t, q and j are the first half of an affricate, and of no kind by themselves. */
static int is_sound(const Node *n)
{
    return (n->flags & 7) == 3 && n->value != 0 &&
           (kind_of(n->value) != K_SILENCE || strchr("ctqj", n->value) != NULL);
}

/* The next node that is a sound or ends something; the marks between the parts of a word are
 * looked past. */
static Node *past_marks(Engine *self, Node *n)
{
    while ((n = Engine_StageNext(self, n)) != NULL)
        if (is_sound(n) || ((n->flags & 7) == 3 &&
                            (n->value == '%' || n->value == '&' || is_pause(n))))
            break;
    return n;
}

/* The sound that begins at this node.  Returns the first node after it, or NULL. */
static Node *sound_at(Engine *self, Node *n, Sound *s)
{
    Node *m = past_marks(self, n);
    uint8_t c = n->value, d = m != NULL && is_sound(m) ? m->value : 0;

    memset(s, 0, sizeof *s);
    s->stressed = (n->flags & 0x20u) != 0;
    if (c == '@' && d == 'r')
        s->code = '1';
    else if (c == 'c' && d == 'S')
        s->code = '2';
    else if (c == 't' && d == 's')
        s->code = '3';
    else if (c == 'q' && d == 'F')
        s->code = '4';
    else if (c == 'j' && d == 'z')
        s->code = '5';
    else if ((n->flags & 0x18u) == 0x18u && d != 0 && (m->flags & 0x18u) == 0x18u)
        s->code = c == 'A' && d == 'I' ? 'd' : c == 'A' && d == 'U' ? 'f' :
                  c == 'O' && d == 'I' ? 'g' : c;
    if (s->code != 0) {
        s->two = 1;
        m = past_marks(self, m);
    } else {
        s->code = c == 'c' ? '2' : c == 't' ? '3' : c == 'q' ? '4' : c == 'j' ? '5' : c;
    }
    s->kind = kind_of(s->code);
    s->ends = m == NULL || !is_sound(m);
    while (m != NULL && !is_sound(m) && !is_pause(m))
        m = past_marks(self, m);
    s->last = m == NULL || is_pause(m);
    return s->last ? NULL : m;
}

/* The base length in milliseconds, changed by so many 64ths of a doubling. */
static int32_t doubled(int32_t of)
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
    return whole < 0 ? part >> (10 - whole) : (part << whole) >> 10;
}

static int32_t clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* Nothing has been said: the start of a text, or a pause. */
void TV_THISCALL de_rhythm_pause(Engine *self)
{
    self->rhy_word = 0;
    self->rhy_prev = self->rhy_prev2 = K_SILENCE;
    self->rhy_said = 0;
    self->rhy_vowels = 0;
    self->rhy_accent = -1;
    self->rhy_rest = 0;
}

/*
 * How long the sound of stage 2's control node is, in milliseconds, as people say it; or 0 if
 * it is none that is known.
 */
int32_t TV_THISCALL de_rhythm_length(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    Sound s, a[AHEAD];
    int32_t count = 0, i, q, of, ms, left = 0, to, own, accent, rel;
    int32_t begins = self->rhy_word == 0, coda, first, whole;
    const char *at;

    if ((n->flags & 7) != 3)
        return 0;
    if (self->rhy_rest > 0) {           /* the second node of one that has been worked out */
        ms = self->rhy_rest;
        self->rhy_rest = 0;
        return ms;
    }
    if (is_pause(n)) {
        de_rhythm_pause(self);
        return 0;
    }
    if (!is_sound(n))
        return 0;
    n = sound_at(self, n, &s);
    at = strchr(length_sounds, s.code);
    if (at == NULL)
        return 0;
    q = s.kind;
    while (n != NULL && count < AHEAD)
        n = sound_at(self, n, &a[count++]);
    whole = n == NULL;

    /* the vowels of the word that are at it or after it, and which of them has the stress */
    accent = self->rhy_accent;
    own = self->rhy_vowels;
    if (is_vowel(q)) {
        if (s.stressed)
            accent = own;
        left = 1;
    }
    for (i = 0; i < count && !s.ends; i++) {
        if (is_vowel(a[i].kind)) {
            if (a[i].stressed && accent < 0)
                accent = own + left;
            left++;
        }
        if (a[i].ends)
            break;
    }
    coda = left == 0;
    if (coda)
        own--;
    else
        left--;
    rel = s.stressed ? 3 : accent < 0 || own < 0 || accent == own ? 0 : own > accent ? 2 : 1;
    first = coda ? self->rhy_said <= 1 : self->rhy_said == 0;
    for (i = 0, to = coda || is_vowel(q) ? 0 : -1; i < count; i++)
        to += is_vowel(a[i].kind);
    to = whole || count == AHEAD ? clamp(to, 0, 3) : 3;

    of = length_sound[at - length_sounds] +
         length_next[q * KINDS + (count > 0 ? a[0].kind : K_SILENCE)] +
         length_next2[q * KINDS + (count > 1 ? a[1].kind : K_SILENCE)] +
         length_prev[q * KINDS + self->rhy_prev] + length_prev2[q * KINDS + self->rhy_prev2] +
         length_stress[q * 8 + rel * 2 + coda] + length_edge[q * 4 + begins * 2 + s.ends] +
         length_left[q * 3 + clamp(left, 0, 2)] +
         length_phrase[q * 16 + (to * 2 + coda) * 2 + s.stressed] + length_first[q * 2 + first];
    ms = clamp(doubled(of), length_shortest[q], length_longest[q]);

    self->rhy_prev2 = self->rhy_prev;
    self->rhy_prev = q;
    self->rhy_word++;
    if (is_vowel(q)) {
        if (s.stressed)
            self->rhy_accent = self->rhy_vowels;
        self->rhy_vowels++;
        self->rhy_said++;
    }
    if (s.ends) {
        self->rhy_word = self->rhy_vowels = 0;
        self->rhy_accent = -1;
    }
    if (s.two) {                        /* the r of "er" is most of it */
        i = q == K_ER ? ms * 3 / 10 : ms / 2;
        self->rhy_rest = ms - i;
        return i;
    }
    return ms;
}
