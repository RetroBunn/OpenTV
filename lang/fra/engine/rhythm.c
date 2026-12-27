/*
 * OpenTV: TVTTS_EXT_RHYTHM, the timing of French.
 *
 * The engine times French as English is timed (length.c).  A consonant that begins an
 * accented syllable is a third longer than the same one elsewhere, S and F are half as long
 * again as the vowels beside them, and what makes a vowel long is the word it is in.  In
 * French the syllables of a group are much alike, whatever words they are in.  The last one
 * is longer, by three quarters where the group ends strongly, and it is the vowel that has
 * most of that, and a consonant after it, while the one it begins with hardly changes.
 *
 * So every sound has a length here, and it is changed by where it is in its group, which
 * is the melody's group (melody.c), and by its neighbours.  Two more things are French.  A
 * consonant that is lent to the next word, as in "les enfants", is short, and a vowel is
 * long before a last R, Z, J or V.
 *
 * The other half of it is the silent e.  The engine says every one inside a word, so that
 * "samedi" and "maintenant" have three syllables.  Those have two, and an e goes wherever
 * one consonant is before it, but not from the first syllable, "petit", nor after two
 * consonants, "vendredi".
 *
 * docs/FRENCH.md has the measurements the lengths are from.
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

#define RELEASE 30                      /* the moment of silence after a T, a K or an S */

/* Each sound's, in milliseconds, in the middle of a group.  That of a stop has its release
 * in it, and so has that of an S. */
static int32_t own_length(uint8_t v)
{
    static const struct { char v; uint8_t ms; } OWN[] = {
        { '@',  84 }, { 'A', 104 }, { 'a', 112 }, { 'E', 100 }, { 'e', 104 }, { 'I',  92 },
        { 'O', 104 }, { 'o', 104 }, { 'U',  92 }, { 'u',  94 }, { 'Q', 106 }, { 'q', 112 },
        { 'b', 122 }, { 'c', 120 }, { 'd', 118 }, { 'i', 120 },
        { 'P', 100 }, { 'T', 108 }, { 'K', 112 }, { 'B',  86 }, { 'D',  80 }, { 'G',  84 },
        { 'F', 124 }, { 'S', 128 }, { 'C', 128 }, { 'V',  90 }, { 'Z',  92 }, { 'J',  96 },
        { 'M',  90 }, { 'N',  86 }, { 'n',  96 }, { '~', 104 }, { 'L',  76 }, { 'R',  86 },
        { 'r',  92 }, { 'Y',  74 }, { 'W',  74 }, { 'h',  74 },
    };
    int i;

    for (i = 0; i < (int)(sizeof OWN / sizeof OWN[0]); i++)
        if ((uint8_t)OWN[i].v == v)
            return OWN[i].ms;
    return 0;
}

/* What a last vowel gains from the consonants after it that end the word, in hundredths. */
static int32_t closed(uint8_t v, uint8_t b, uint8_t c)
{
    int lengthens = one_of(b, "RrZJV") && (!consonant(c) || (b == 'V' && one_of(c, "Rr")));

    if (one_of(v, "OQabcdi"))
        return lengthens ? 125 : 115;
    if (one_of(v, "IUu"))
        return lengthens ? 120 : 95;
    return lengthens ? 125 : 105;
}

/* How long the vowel with the accent is, in hundredths of one in the middle of a group, by
 * how much is made of the group's end.  They are a reader's (docs/FRENCH.md): most groups
 * end a little longer and only a real break ends much longer, so that they do not all land
 * alike. */
static int32_t end_length(int32_t place)
{
    return place <= 65 ? 122 : place <= 85 ? 137 : place <= 100 ? 161 : place <= 120 ? 200 : 176;
}

void TV_THISCALL fr_rhythm_plan(Engine *self, Node *n)
{
    self->rhy_at = self->rhy_rest = 0;
    self->rhy_vowels = fr_melody_groups(self, n, self->rhy_place);
}

/* How long the phoneme is to be, in place of what length.c has made it.  This is before
 * the count of the word's vowels has gone past one, and it counts them itself. */
void TV_THISCALL fr_rhythm_length(Engine *self)
{
    Node *n = self->d2_cur;
    uint8_t v = n->value, a = self->d2_p1v, b = self->d2_n1v, c = self->d2_n2v;
    int32_t d = own_length(v), at = self->rhy_at, place;
    int coda, last;

    if (vowel(v))
        self->rhy_at++;
    if (v == 'x' && b != 'w')
        d = RELEASE;
    if (d == 0 || self->rhy_vowels <= 0)
        return;
    if (v == 'x') {
        n->arg = (uint32_t)fr_length_at_speed(self, d, 0);
        return;
    }
    if (a == 'x')
        a = self->d2_p2v;
    if (b == 'x') {
        b = c;
        c = self->d2_n3v;
    } else if (c == 'x') {
        c = self->d2_n3v;
    }
    /* the consonants after the last vowel of a word are that one's, the others the next's */
    coda = !vowel(v) && self->d2_left == 0;
    if (coda)
        at--;
    if (at < 0)
        at = 0;
    if (at >= self->rhy_vowels)
        at = self->rhy_vowels - 1;
    place = self->rhy_place[at];
    last = place >= RHY_ENDS;

    if (vowel(v)) {
        if (last) {
            d = d * end_length(place) / 100;
            if (self->d2_left == 1 && consonant(b))
                d = d * closed(v, b, c) / 100;
        } else if (place == RHY_SMALL) {
            d = d * 98 / 100;
        } else if (place == RHY_FIRST) {
            d = d * 108 / 100;
        }
    } else {
        if (consonant(a) || consonant(b))
            d = d * (one_of(v, "LRrYWh") && consonant(a) ? 80 : 85) / 100;
        if (last && coda)
            d = d * (place > 100 ? 140 : 115) / 100;
        else if (last)
            d = d * 110 / 100;
        else if (place == RHY_SMALL)
            d = d * 92 / 100;
        if (n->flags & RHY_LENT)
            d = d * 70 / 100;
        if (self->d2_n1v == 'x')
            d -= RELEASE;
    }
    n->arg = (uint32_t)fr_length_at_speed(self, d, !vowel(v) ? 36 : last ? 60 : 45);
}
