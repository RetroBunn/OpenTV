/*
 * OpenTV: TVTTS_EXT_RHYTHM, the timing of Italian.
 *
 * The engine has a length and a least length for each sound, and takes percentages off for the
 * place that it is in (length.c).  Here a sound has the length that people who read aloud give
 * it, by what it is, by the two sounds on either side of it, by the stress of its word and by
 * where it is in the word and in the phrase.  The numbers are in it_lengths.txt and are added up.
 *
 * It works a sound at a time, as the rules do.  What has been said of the word and the phrase
 * is kept from one sound to the next (rhy_*), and what is to come is read from the nodes ahead.
 * Many sounds are two nodes or more.  A long consonant is its letter twice, "tts" is the one of
 * "faccia", an R is 'r' and 'R', and a long one is that twice with an 'r' after it.  They share
 * the length of the sound, in the proportions of PART.  The '@' that the engine puts beside an R
 * and after a last consonant is no sound of its own and keeps the length that it had.
 *
 * docs/ITALIAN.md has the measurements that all of it is from.
 */
#include <string.h>

#include "it_engine.h"

#if !defined(TV_HOOK_BUILD)

#include "../data/it_lengths.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];

#define WIDER 115                       /* averages differ less than what they are of: this has
                                         * the lengths differ as much as a reader's do */
#define AHEAD 12                        /* sounds ahead that are looked at */
#define KINDS 17                        /* and silence is the last of them */
#define K_VOWEL 2                       /* the last kind that is a vowel */
#define K_STOP 4                        /* the first and the last stop, */
#define K_HELD 7
#define K_FRICATIVE 8                   /* and of what has noise in it */
#define K_AFFRICATE 12
#define K_SILENCE (KINDS - 1)

static int32_t kind_of(uint8_t v)
{
    static const char *const LIST[KINDS - 1] = {
        "Aao", "EOe", "IU", "YW", "PTK", "ptk", "BDG", "bdh", "FS", "fcvs", "VZ", "12", "345678",
        "MNL", "mulygj", "r"
    };
    int32_t k;

    for (k = 0; k < K_SILENCE; k++)
        if (v != 0 && strchr(LIST[k], v) != NULL)
            return k;
    return K_SILENCE;
}

/* The nodes that a sound can be, the longer first; its letter in it_lengths.txt; and how much of
 * it is over at the end of each node, in hundredths. */
static const struct Part {
    const char *nodes;
    char code;
    uint8_t over[5];
} PART[] = {
    { "rRrRr", 'y', { 20, 40, 60, 80, 100 } }, { "rRrR", 'y', { 25, 50, 75, 100 } },
    { "tts", '3', { 30, 60, 100 } }, { "ttS", '6', { 30, 60, 100 } },
    { "JJz", '4', { 38, 75, 100 } }, { "qqZ", '8', { 32, 64, 100 } },
    { "ts", '1', { 43, 100 } }, { "tS", '5', { 43, 100 } }, { "Jz", '2', { 56, 100 } },
    { "qZ", '7', { 45, 100 } }, { "rR", 'r', { 50, 100 } }, { "gY", 'g', { 62, 100 } },
    { "jY", 'j', { 66, 100 } }, { "KK", 'k', { 50, 100 } }, { "TT", 't', { 50, 100 } },
    { "PP", 'p', { 50, 100 } }, { "BB", 'b', { 50, 100 } }, { "DD", 'd', { 50, 100 } },
    { "GG", 'h', { 50, 100 } }, { "FF", 'f', { 50, 100 } }, { "VV", 'v', { 50, 100 } },
    { "SS", 'c', { 50, 100 } }, { "MM", 'm', { 50, 100 } }, { "NN", 'u', { 50, 100 } },
    { "LL", 'l', { 50, 100 } }, { "n", 'N', { 100 } }
};

typedef struct {
    int32_t kind;
    int32_t part;                       /* where in PART, or -1 for a sound that is one node */
    uint8_t code;                       /* the letter it goes by in it_lengths.txt */
    uint8_t stressed, ends;             /* and whether it is the last of its word */
} Sound;

/* What ends a phrase: a full stop and the like, or the break that stage 2 puts in. */
static int is_pause(const Node *n)
{
    return (g_100546c8[(uint8_t)(n->value & 0x7f) | 0x80] & 0x40) != 0;
}

/* g, j, n, t, q and J begin sounds and are of no kind, or another, by themselves. */
static int is_sound(const Node *n)
{
    return (n->flags & 7) == 3 && n->value != 0 &&
           strchr("AaoEOeIUYWPTKBDGFSsVZMNLrRgjntqJz", n->value) != NULL;
}

/* The next node that is a sound or ends something. */
static Node *past_marks(Engine *self, Node *n)
{
    while ((n = Engine_StageNext(self, n)) != NULL)
        if (is_sound(n) || ((n->flags & 7) == 3 &&
                            (n->value == '%' || n->value == '&' || n->value == '$' ||
                             n->value == '=' || is_pause(n))))
            break;
    return n;
}

/* The sound that begins at this node.  Returns the first node after it, or NULL. */
static Node *sound_at(Engine *self, Node *n, Sound *s)
{
    Node *m = n;
    int32_t i, k;

    memset(s, 0, sizeof *s);
    s->part = -1;
    s->stressed = (n->flags & 0x20u) != 0;
    s->code = n->value;
    for (i = 0; i < (int32_t)(sizeof PART / sizeof PART[0]) && s->part < 0; i++) {
        const char *w = PART[i].nodes;

        for (m = n, k = 0; m != NULL && is_sound(m) && m->value == (uint8_t)w[k]; ) {
            m = past_marks(self, m);
            if (w[++k] == '\0') {
                s->part = i;
                s->code = (uint8_t)PART[i].code;
                break;
            }
        }
    }
    if (s->part < 0)
        m = past_marks(self, n);
    s->kind = kind_of(s->code);
    s->ends = m == NULL || !is_sound(m);
    while (m != NULL && !is_sound(m) && !is_pause(m))
        m = past_marks(self, m);
    return m == NULL || is_pause(m) ? NULL : m;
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
void TV_THISCALL it_rhythm_pause(Engine *self)
{
    self->rhy_word = 0;
    self->rhy_prev = self->rhy_prev2 = K_SILENCE;
    self->rhy_said = 0;
    self->rhy_vowels = 0;
    self->rhy_accent = -1;
    self->rhy_all = 0;
}

/* What the next node of a sound that has several is, to the nearest ten milliseconds of all of
 * it up to there. */
static int32_t part_of(Engine *self)
{
    const uint8_t *over = PART[self->rhy_part].over;
    int32_t i = self->rhy_node++;
    int32_t from = i == 0 ? 0 : (self->rhy_all * over[i - 1] / 100 + 5) / 10;
    int32_t to = (self->rhy_all * over[i] / 100 + 5) / 10;

    if (over[i] == 100)
        self->rhy_all = 0;
    return to > from + 2 ? (to - from) * 10 : 20;
}

/*
 * How long the sound of stage 2's control node is, in milliseconds, as people say it; or 0 if
 * it is none that is known.
 */
int32_t TV_THISCALL it_rhythm_length(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    Sound s, a[AHEAD];
    int32_t count = 0, i, q, of, ms, left = 0, to, own, accent, rel;
    int32_t begins = self->rhy_word == 0, coda, first, whole;
    const char *at;

    if ((n->flags & 7) != 3)
        return 0;
    if (is_pause(n)) {
        it_rhythm_pause(self);
        return 0;
    }
    if (!is_sound(n))
        return 0;
    if (self->rhy_all > 0)              /* another node of one that has been worked out */
        return part_of(self);
    n = sound_at(self, n, &s);
    at = strchr(length_sounds, s.code);
    if (s.code == 0 || at == NULL)
        return 0;
    q = s.kind;
    while (n != NULL && count < AHEAD)
        n = sound_at(self, n, &a[count++]);
    whole = n == NULL;

    /* the vowels of the word that are at it or after it, and which of them has the stress */
    accent = self->rhy_accent;
    own = self->rhy_vowels;
    if (q <= K_VOWEL) {
        if (s.stressed)
            accent = own;
        left = 1;
    }
    for (i = 0; i < count && !s.ends; i++) {
        if (a[i].kind <= K_VOWEL) {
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
    for (i = 0, to = coda || q <= K_VOWEL ? 0 : -1; i < count; i++)
        to += a[i].kind <= K_VOWEL;
    to = whole || count == AHEAD ? clamp(to, 0, 3) : 3;

    of = length_sound[at - length_sounds] +
         length_next[q * KINDS + (count > 0 ? a[0].kind : K_SILENCE)] +
         length_next2[q * KINDS + (count > 1 ? a[1].kind : K_SILENCE)] +
         length_prev[q * KINDS + self->rhy_prev] + length_prev2[q * KINDS + self->rhy_prev2] +
         length_stress[q * 8 + rel * 2 + coda] + length_edge[q * 4 + begins * 2 + s.ends] +
         length_left[q * 3 + clamp(left, 0, 2)] +
         length_phrase[q * 16 + (to * 2 + coda) * 2 + s.stressed] + length_first[q * 2 + first];
    ms = clamp(doubled(of), length_shortest[q], length_longest[q]);
    /* Sergio has 116 and 156 where the others have 100, which the engine's rules make about
     * half of: a long S is one of the things that he is known by */
    if (q >= K_STOP && q <= K_HELD)
        ms = ms * (100 + (it_v_len_a(self->stage_ctx[2].voice) - 100) / 2) / 100;
    else if (q >= K_FRICATIVE && q <= K_AFFRICATE)
        ms = ms * (100 + (it_v_len_b(self->stage_ctx[2].voice) - 100) / 2) / 100;

    self->rhy_prev2 = self->rhy_prev;
    self->rhy_prev = q;
    self->rhy_word++;
    if (q <= K_VOWEL) {
        if (s.stressed)
            self->rhy_accent = self->rhy_vowels;
        self->rhy_vowels++;
        self->rhy_said++;
    }
    if (s.ends) {
        self->rhy_word = self->rhy_vowels = 0;
        self->rhy_accent = -1;
    }
    if (s.part >= 0 && PART[s.part].over[0] < 100) {
        self->rhy_part = s.part;
        self->rhy_node = 0;
        self->rhy_all = ms;
        return part_of(self);
    }
    return ms;
}

#endif
