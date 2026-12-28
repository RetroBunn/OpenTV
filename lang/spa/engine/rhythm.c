/*
 * OpenTV: TVTTS_EXT_RHYTHM, the timing of Spanish.
 *
 * The engine works out how long a vowel is by two dozen rules and throws the answer away
 * (Stage2_Duration): a vowel is a tenth of a second, or a little more with the stress or at
 * the end of a word, and one consonant is much like the next.  Here a sound has the length
 * that people who read aloud give it, by what it is, by the two sounds on either side of it,
 * by the stress of its word and by where it is in the word and in the phrase.  The numbers
 * are in es_lengths.txt and are added up.
 *
 * It works a sound at a time, as the rules do.  What has been said of the word and the phrase
 * is kept from one sound to the next (rhy_*), and what is to come is read from the nodes
 * ahead, of which stage 2 has twenty.
 *
 * The engine's Spanish is slow, and people speak at some six syllables a second.  The tracks
 * are read RHY_PACE hundredths as fast (tv_es_rate_curve_paced) and the lengths are set for
 * that.  Without TVTTS_EXT_FINE they are made that much shorter instead.
 *
 * docs/SPANISH.md has the measurements that all of it is from.
 */
#include <string.h>

#include "es_engine.h"

int tv_es_ext_rhythm = 0;

#include "../data/es_lengths.h"

#define WIDER 120                       /* averages differ less than what they are of: this has
                                         * the lengths differ as much as a reader's do */
#define LAST_R 110                      /* an R that ends a syllable has two taps in it, which
                                         * come apart if it is much longer */
#define AHEAD 12                        /* sounds ahead that are looked at */

enum { K_VOWEL, K_HIGH, K_GLIDE, K_STOP, K_HARD, K_SOFT, K_FRIC, K_CH, K_Z, K_NASAL, K_L, K_Y,
       K_TAP, K_CLUSTER, K_CODA, K_ROLL, K_SILENCE };

static int one_of(uint8_t v, const char *list)
{
    return v != 0 && strchr(list, v) != NULL;
}

/* The kind of a sound that is no R. */
static int kind_of(uint8_t v)
{
    static const char *const KINDS[] = {
        "AEO", "IU", "hijkmpqtaeovwu", "PTK", "BDG", "bdg", "FSX", "C", "Z", "MNn~", "L", "yY"
    };
    int k;

    for (k = 0; k < (int)(sizeof KINDS / sizeof KINDS[0]); k++)
        if (one_of(v, KINDS[k]))
            return k;
    return K_SILENCE;
}

/* An R is several nodes: "rRRr" at the end of a syllable, "rRr" after a consonant, "rRrRr"
 * rolled, and one by itself is a tap. */
static int kind_of_r(int32_t taps, int after)
{
    if (taps >= 3)
        return K_ROLL;
    if (after == K_STOP || after == K_HARD || after == K_SOFT)
        return K_CLUSTER;
    return taps == 2 ? K_CODA : K_TAP;
}

typedef struct {
    int8_t kind;
    uint8_t vowel, stressed, ends;      /* and whether it is the last of its word */
} Ahead;

/*
 * The sounds after this node, to the end of the phrase.  They are as stage 1 left them, so a
 * diphthong is still two vowels, and a B, D or G is hard or soft by what is before it.
 * *whole is whether the end of the phrase is among them.
 */
static int32_t look_ahead(Engine *self, Node *n, Ahead *a, int before, int *whole)
{
    int32_t count = 0;

    *whole = 0;
    while ((n = Engine_StageNext(self, n)) != NULL && count < AHEAD) {
        uint8_t c = n->value;
        int k;

        if ((n->flags & 7) != 3)
            continue;
        if (one_of(c, ",.?)")) {
            *whole = 1;
            break;
        }
        if (c == '&' || c == '%') {
            if (count > 0)
                a[count - 1].ends = 1;
            continue;
        }
        if (one_of(c, "12\"")) {        /* a stress that has not been folded in yet */
            if (count > 0)
                a[count - 1].stressed = 1;
            continue;
        }
        if (c == 'r' || c == 'R') {
            int32_t taps = c == 'r';
            Node *m;

            for (m = Engine_StageNext(self, n); m != NULL && (m->value == 'r' || m->value == 'R');
                 m = Engine_StageNext(self, m)) {
                taps += m->value == 'r';
                n = m;
            }
            k = kind_of_r(taps, before);
        } else {
            k = kind_of(c);
            if (k == K_SILENCE)
                continue;
            if (k == K_HARD && before != K_NASAL && before != K_SILENCE &&
                !(c == 'D' && before == K_L))
                k = K_SOFT;
            /* a weak vowel beside another is one syllable with it */
            if ((k == K_VOWEL || k == K_HIGH) && count > 0 && !a[count - 1].ends &&
                (a[count - 1].kind == K_HIGH ? !a[count - 1].stressed
                                             : a[count - 1].kind == K_VOWEL && k == K_HIGH &&
                                               !(n->flags & 0x18u))) {
                a[count - 1].kind = K_GLIDE;
                a[count - 1].stressed |= (n->flags & 0x18u) != 0;
                before = K_GLIDE;
                continue;
            }
        }
        a[count].kind = (int8_t)k;
        a[count].vowel = k <= K_GLIDE;
        a[count].stressed = k <= K_GLIDE && (n->flags & 0x18u) != 0;
        a[count].ends = 0;
        before = k;
        count++;
    }
    return count;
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
void TV_THISCALL es_rhythm_pause(Engine *self)
{
    self->rhy_word = 0;
    self->rhy_prev = self->rhy_prev2 = K_SILENCE;
    self->rhy_said = 0;
    self->rhy_vowels = 0;
    self->rhy_accent = -1;
    self->rhy_left = 0;
}

/*
 * How long the sound of stage 2's control node is, in milliseconds, as people say it; or 0 if
 * it is none that is known.
 */
int32_t TV_THISCALL es_rhythm_length(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    uint8_t c = n->value;
    Ahead a[AHEAD];
    int32_t count, i, q, of, ms, left = 0, to, own, accent, rel, pieces = 1;
    int32_t begins = self->rhy_word == 0, ends, coda, first, stressed = (n->flags & 0x20u) != 0;
    const char *at;
    int whole;

    if (c == 'r' || c == 'R') {
        int32_t taps = c == 'r';
        Node *m;

        if (self->rhy_left > 0) {       /* the rest of one that has been worked out */
            self->rhy_left--;
            return self->rhy_piece;
        }
        for (m = Engine_StageNext(self, n); m != NULL && (m->value == 'r' || m->value == 'R');
             m = Engine_StageNext(self, m)) {
            taps += m->value == 'r';
            pieces++;
            n = m;
        }
        q = kind_of_r(taps, self->rhy_prev);
        c = (uint8_t)(q == K_TAP ? 'r' : '1' + (q - K_CLUSTER));
    } else {
        q = kind_of(c);
    }
    self->rhy_left = 0;
    at = strchr(length_sounds, c);
    if (q == K_SILENCE || at == NULL)
        return 0;

    memset(a, 0, sizeof a);
    count = look_ahead(self, n, a, q, &whole);
    {
        Node *m = Engine_StageNext(self, n);

        while (m != NULL && ((m->flags & 7) != 3 || one_of(m->value, "12\"")))
            m = Engine_StageNext(self, m);
        ends = m == NULL || one_of(m->value, "&%,.?)");
    }

    /* the vowels of the word that are at it or after it, and which of them has the stress */
    accent = self->rhy_accent;
    own = self->rhy_vowels;
    if (q <= K_GLIDE) {
        if (stressed)
            accent = own;
        left = 1;
    }
    for (i = 0; i < count && !ends; i++) {
        if (a[i].vowel) {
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
    rel = stressed ? 3 : accent < 0 || own < 0 || accent == own ? 0 : own > accent ? 2 : 1;
    first = coda ? self->rhy_said <= 1 : self->rhy_said == 0;
    for (i = 0, to = coda || q <= K_GLIDE ? 0 : -1; i < count; i++)
        to += a[i].vowel;
    to = whole || count == AHEAD ? clamp(to, 0, 3) : 3;

    of = length_sound[at - length_sounds] +
         length_next[q * 17 + (count > 0 ? a[0].kind : K_SILENCE)] +
         length_next2[q * 17 + (count > 1 ? a[1].kind : K_SILENCE)] +
         length_prev[q * 17 + self->rhy_prev] + length_prev2[q * 17 + self->rhy_prev2] +
         length_stress[q * 8 + rel * 2 + coda] + length_edge[q * 4 + begins * 2 + ends] +
         length_left[q * 3 + clamp(left, 0, 2)] +
         length_phrase[q * 16 + (to * 2 + coda) * 2 + stressed] + length_first[q * 2 + first];
    ms = clamp(doubled(of), length_shortest[q], q == K_CODA ? LAST_R : length_longest[q]);

    self->rhy_prev2 = self->rhy_prev;
    self->rhy_prev = q;
    self->rhy_word++;
    if (q <= K_GLIDE) {
        if (stressed)
            self->rhy_accent = self->rhy_vowels;
        self->rhy_vowels++;
        self->rhy_said++;
    }
    if (ends) {
        self->rhy_word = self->rhy_vowels = 0;
        self->rhy_accent = -1;
    }
    if (pieces > 1) {
        self->rhy_left = pieces - 1;
        self->rhy_piece = ms / pieces;
        return self->rhy_piece;
    }
    return ms;
}
