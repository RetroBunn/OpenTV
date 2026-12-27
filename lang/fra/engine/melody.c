/*
 * OpenTV: TVTTS_EXT_MELODY, the melody of French.
 *
 * The engine's own (contour.c) is English's idea of one.  A line falls across the phrase
 * and each accented word is a little above it, highest at its beginning.  French is not
 * accented by the word but by the group: a few words that belong together, "la maison",
 * "il a mangé", with a rise on the last syllable of the last of them and that syllable
 * longer.  What the engine lacks is that rise, and four more things.  A comma ends as low
 * as a full stop does, where French is at its highest.  After a full stop the pitch goes
 * up again as the voice dies away.  A question climbs over the whole of its last word, and
 * not on the last syllable.  And every question climbs, "Où habitez-vous ?" too, which has
 * its high on the "où" and comes down.
 *
 * So each stretch between two marks of punctuation is looked at whole before any of it is
 * said (fr_melody_plan).  Its words are put into groups, by the categories the dictionary has
 * for the small ones: an article, a preposition or a pronoun begins a group, and a word
 * with something to say ends one if there is enough in it already.  Then every vowel is
 * given a tone, and how much longer it is to be, and what is between two vowels goes from
 * the one to the other.  docs/FRENCH.md has the papers the shapes are out of.
 *
 * Tones are above the voice's own pitch, in 85ths of it, as the numbers in contour.c are;
 * 10 is about two semitones, 40 about seven.
 *
 * An exclamation has a melody of its own (src/tv_exclaim.h), which is made for the
 * engine's, and such a sentence keeps that.
 */
#include "fr_engine.h"

int tv_fr_ext_melody = 0;

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F80(v)   g_100506f0[(int32_t)(int8_t)(v) | 0x80]

#define MEL_WORDS  140
#define MEL_VOWELS 256                  /* what mel_tone and mel_len hold */
#define MEL_SOUNDS 7                    /* of a word, as many as are looked at */

/* What a mark has in its flags: a hyphen after the word. */
#define HYPHEN 0x80u

/* the line a phrase is on, and the one its accents reach: where they begin and end */
#define BASE_FROM 18
#define BASE_TO    7
#define TOP_FROM  50
#define TOP_TO    38
#define MAJOR     14                    /* a comma, over that */
#define END      (-7)                   /* a full stop */

enum { SMALL, AHEAD, WORD, BEHIND };    /* where a word belongs: to the next, to the next
                                         * but it can do without, nowhere, to the last */

typedef struct {
    uint8_t kind, cat, hyphen;
    uint8_t sounds[MEL_SOUNDS + 1];     /* its first, and a nought */
    int32_t n;                          /* how many it has */
    int32_t first, vowels;
    Node *mark;
} MelWord;

typedef struct {
    MelWord w[MEL_WORDS];
    int32_t words, vowels;
    uint8_t mute[MEL_VOWELS];           /* the vowel is a schwa */
    uint8_t mark;                       /* what it ends at, or nought */
} MelPhrase;

static int says(const MelWord *w, const char *s)
{
    return strcmp((const char *)w->sounds, s) == 0;
}

/* Prepositions that the dictionary has not marked as such.  Some are nouns as well, so
 * that it depends on what is before and after. */
static const char *const PREPOSITIONS[] = {
    "VeR", "bTR", "bTR@", "PbDb", "PbDbT", "KcTR", "KcTR@", "S@Lc", "AVb", "AVbT", "D@Vb",
    "D@VbT", "DeRYeR", "PARMI", NULL
};

/* ... and numbers, which go with what they count, and "non". */
static const char *const NUMBERS[] = {
    "KATR", "KATR@", "SiK", "Si", "SeT", "hIT", "hI", "NqF", "NqV", "cZ", "DuZ", "TreZ",
    "KAToRZ", "KiZ", "SeZ", "Vi", "ViT", "TrbT", "KARbT", "SiKbT", "SWASbT", "MIL", "Nc", NULL
};

/* What "que" makes one word with: pendant que, alors que, bien que. */
static const char *const BEFORE_QUE[] = {
    "PbDb", "AVb", "TbDI", "ALoR", "AFi", "BYi", "PARS", "PARS@", "PuR", "SelLc", "S@Lc",
    "D@PhI", "APRe", "Sb", "De", "PLU", "PLUTO", "VU", "MALGRE", NULL
};

static int among(const MelWord *w, const char *const *list)
{
    for (; *list != NULL; list++)
        if (says(w, *list))
            return 1;
    return 0;
}

static int article(uint8_t cat)
{
    return cat == 5 || cat == 8 || cat == 14;
}

/* What a word is, by its category and by the mark it has, a % for one that is not
 * accented. */
static uint8_t kind_of(const MelWord *w, uint8_t mark, int last)
{
    switch (w->cat) {
    case 2: case 4: case 5: case 6: case 7: case 9: case 10: case 11: case 12:
        /* the last word of a stretch has been made an & */
        return mark == '%' || (last && w->n <= 3) ? SMALL : WORD;
    case 3: case 8: case 16:
        return SMALL;
    case 15:                            /* ne, and pas */
        return w->sounds[0] == 'P' ? BEHIND : SMALL;
    case 1: case 14:
        return AHEAD;
    default:
        return mark == '%' ? SMALL : WORD;
    }
}

static void kinds(MelPhrase *p)
{
    int32_t i;

    for (i = 0; i < p->words; i++) {
        MelWord *w = &p->w[i], *next = i + 1 < p->words ? w + 1 : NULL;

        w->kind = kind_of(w, w->kind, next == NULL);
        if (i > 0 && (w->cat == 3 || w->cat == 16) &&
            (w[-1].cat == 7 || (w[-1].cat == 11 && w[-1].sounds[0] == 'A')))
            w->kind = WORD;             /* chez lui, à elle */
        if (w->kind != WORD || next == NULL)
            continue;
        if (says(w, "LqR"))
            w->kind = AHEAD;
        else if ((article(next->cat) || next->cat == 16 || next->cat == 10 || next->cat == 9) &&
                 among(w, PREPOSITIONS) && !(i > 0 && article(w[-1].cat)))
            w->kind = SMALL;
        else if (next->cat != 5 && next->cat != 10 && among(w, NUMBERS))
            w->kind = AHEAD;
    }
    for (i = 1; i < p->words; i++)
        if (p->w[i].kind == SMALL && p->w[i - 1].hyphen && p->w[i - 1].kind == WORD)
            p->w[i].kind = BEHIND;      /* habitez-vous */
}

/* An exclamation keeps the melody it has. */
static int exclaimed(Engine *self, Node *n)
{
    return tv_fr_ext_exclaim && tv_fr_ends_in(self, n) == '!';
}

/* The engine puts a comma of its own in a long sentence, in front of a "que" for one.  If
 * that would cut "pendant que" in two, it goes in front of both. */
int32_t TV_THISCALL fr_melody_comma(Engine *self, Node *const *marks, int32_t i)
{
    MelWord w;
    Node *n;

    if (!tv_fr_ext_melody || marks[i]->b15 != 9 || i < 2 || marks[i - 1] == NULL ||
        exclaimed(self, marks[i]))
        return i;
    memset(&w, 0, sizeof w);
    for (n = Engine_StageNext(self, marks[i - 1]); n != NULL && n != marks[i];
         n = Engine_StageNext(self, n)) {
        if (w.n < MEL_SOUNDS)
            w.sounds[w.n] = n->value;
        w.n++;
    }
    return among(&w, BEFORE_QUE) ? i - 1 : i;
}

/* The words from one node to a mark of punctuation, or to the end of the window. */
static Node *gather(Engine *self, Node *n, const Node *end, MelPhrase *p)
{
    MelWord *w = NULL;

    p->words = p->vowels = 0;
    p->mark = 0;
    for (; n != NULL; n = Engine_StageNext(self, n)) {
        uint8_t c = n->value;

        if ((n->flags & 7) == 3) {
            if (F80(c) & 0x40) {
                p->mark = c;
                return n;
            }
            if (c == '%' || c == '&') {
                if (p->words == MEL_WORDS)
                    break;
                w = &p->w[p->words++];
                memset(w, 0, sizeof *w);
                w->kind = c;
                w->mark = n;
                w->cat = n->b15;
                w->hyphen = (n->flags & HYPHEN) != 0;
                w->first = p->vowels;
            } else if (w != NULL && (F0(c) & 0x80) && c != ' ') {
                if (w->n < MEL_SOUNDS)
                    w->sounds[w->n] = c;
                w->n++;
                if ((F0(c) & 1) && p->vowels < MEL_VOWELS) {
                    p->mute[p->vowels++] = c == '@';
                    w->vowels++;
                }
            }
        }
        if (n == end)
            break;
    }
    return NULL;
}

/* The word a question is asked with, if it is at the beginning of a phrase: "où", "à
 * quelle", "et comment".  "Lorsque" has the same category and asks nothing. */
static int32_t asked_with(const MelPhrase *p)
{
    int32_t i;

    for (i = 0; i < p->words; i++) {
        const MelWord *w = &p->w[i];

        if (w->cat == 9)
            return w->sounds[0] == 'L' ? -1 : i;
        if (w->cat != 2 && w->cat != 7 && w->cat != 10 && w->cat != 11)
            break;
    }
    return -1;
}

/* Is the sentence a question, and if a word asks it which of the phrases in the window has
 * it?  "Quand Pierre viendra, ..." does not ask anything. */
enum { TELLS, RISES, ASKS, ASKED };

static void question(Engine *self, Node *n)
{
    Node *end = self->stage_ctx[2].scan;
    MelPhrase p;
    int32_t k = 0, first = -1, last;

    if (self->mel_said > 0) {           /* the sentence has been begun */
        if (self->mel_ask == ASKS)
            self->mel_ask = ASKED;
        if (self->mel_ask != TELLS)
            return;
    }
    self->mel_ask = TELLS;
    if (tv_fr_ends_in(self, n) != '?')
        return;
    self->mel_ask = RISES;
    do {
        n = gather(self, n, end, &p);
        last = asked_with(&p) >= 0 ? k : -1;
        if (k == 0 && last == 0 &&
            (p.mark != ',' || p.w[asked_with(&p)].sounds[1] != 'b'))
            first = 0;
        k++;
        if (n != NULL)
            n = Engine_StageNext(self, n);
    } while (n != NULL && (p.mark == ',' || p.mark == ')'));
    self->mel_wh = last >= 0 ? last : first;
    if (self->mel_wh >= 0)
        self->mel_ask = ASKS;
}

static int32_t along(int32_t from, int32_t to, int32_t at, int32_t of)
{
    return of > 0 ? from + (to - from) * at / of : from;
}

static int32_t base_at(const Engine *self, const MelPhrase *p, int32_t i)
{
    return along(BASE_FROM, BASE_TO, i, p->vowels - 1) * self->mel_depth / 100;
}

static int32_t top_at(const Engine *self, const MelPhrase *p, int32_t i)
{
    return along(TOP_FROM, TOP_TO, i, p->vowels - 1) * self->mel_depth / 100;
}

/* The last vowel of a stretch that can carry an accent. */
static int32_t accent_of(const MelPhrase *p, int32_t a, int32_t b)
{
    int32_t e = b;

    while (e > a && p->mute[e])
        e--;
    return p->mute[e] ? b : e;
}

/* How much is made of the end of a group, in hundredths, by what the next begins with. */
static int32_t strength(uint8_t kind, uint8_t cat)
{
    if (kind == WORD || kind == AHEAD)
        return 60;
    switch (cat) {
    case 10:                            /* de */
        return 65;
    case 2: case 9:                     /* et, mais; qui, que */
    case 3: case 4: case 15: case 16:   /* a verb, or what is before one */
        return 100;
    default:
        return 85;
    }
}

/* ... when the next is in the next window. */
static int32_t after(Engine *self, Node *end)
{
    Node *n = end != NULL ? Engine_StageNext(self, end) : NULL;
    MelWord w;

    if (n == NULL || (n->value != '%' && n->value != '&'))
        return 60;
    memset(&w, 0, sizeof w);
    w.cat = n->b15;
    if (n->next != NULL)
        w.sounds[0] = n->next->value;
    return strength(kind_of(&w, n->value, 0), w.cat);
}

/* Is the window the last of what there is to say, though it has no full stop? */
static int ending(const Engine *self)
{
    return (self->d2_1ec4 == 2 ? self->d2_8a34 : self->d2_1ec4) == 1;
}

/* Does a group end after this word, which is not the last? */
static int ends_after(const MelPhrase *p, int32_t i, int32_t syl, int has_word)
{
    const MelWord *w = &p->w[i], *next = w + 1;
    int32_t k, more;

    if (w->hyphen || next->kind == BEHIND || syl == 0)
        return 0;
    for (k = i + 1, more = 0; k < p->words; k++) {
        more += p->w[k].vowels;
        if (p->w[k].kind == WORD)
            break;
    }
    if (w->kind == SMALL)               /* il y a, une petite table */
        return w->cat == 4 && next->cat == 5 && syl >= 3 && more >= 3;
    if (!has_word)
        return 0;
    if (next->kind == SMALL) {
        if (i + 2 == p->words && next->vowels <= 1)
            return 0;                   /* one small word that is left */
        if (w->kind == AHEAD && (next->cat == 5 || next->cat == 10 || next->cat == 8))
            return 0;                   /* tout le monde, trop de bruit */
        if ((next->cat == 10 || says(next, "DU")) && syl + more <= 5)
            return 0;                   /* chef de gare, fin du mois */
        return syl >= 2;
    }
    if (w->kind == AHEAD)
        return syl >= 4 && syl + more > 9;
    if (next->vowels <= 1)
        return syl >= 10;
    return syl >= 3 || syl + next->vowels > 7;
}

/* The first word that is not in the group of the word it is given. */
static int32_t group_end(const MelPhrase *p, int32_t i)
{
    int32_t syl = 0;
    int has_word = 0;

    for (; i < p->words; i++) {
        syl += p->w[i].vowels;
        if (p->w[i].kind == WORD || p->w[i].kind == AHEAD)
            has_word = 1;
        if (i + 1 == p->words || ends_after(p, i, syl, has_word))
            break;
    }
    return i + 1;
}

/* A sentence that is too long for the window is cut at a word, and the first one of all is
 * cut early, to have something to say.  Have it cut between groups. */
Node *TV_THISCALL fr_melody_cut(Engine *self, Node *n, Node *end)
{
    MelPhrase p;
    Node *next = n, *cut = NULL, *back;
    int32_t i, k, vowels = 0;

    if (exclaimed(self, n))
        return end;
    do {
        n = next;
        next = gather(self, n, end, &p);
        if (next != NULL)
            next = next == end ? NULL : Engine_StageNext(self, next);
    } while (next != NULL);
    kinds(&p);
    for (i = 0; (k = group_end(&p, i)) < p.words; i = k)
        cut = p.w[k].mark;
    if (cut == NULL || (back = Engine_StagePrev(self, cut)) == NULL)
        return end;
    for (; i < p.words; i++)
        vowels += p.w[i].vowels;
    self->d2_8afc -= vowels;
    return back;
}

/* One group, from vowel a to vowel b: its accent is on e, and its first word begins on s.
 * `prev` is the tone it comes from. */
static void group(Engine *self, const MelPhrase *p, int32_t a, int32_t b, int32_t s,
                  int32_t peak, int32_t len, int32_t hi)
{
    int16_t *tone = self->mel_tone;
    int32_t e = accent_of(p, a, b), i;
    int32_t prev = a > 0 ? tone[a - 1] : 0;

    if (s < a || s > e)
        s = a;
    for (i = a; i < e; i++)
        tone[i] = (int16_t)base_at(self, p, i);
    if (p->mute[s] && s < e)
        s++;
    if (e - s >= 3 && hi > 0 && (s > a || a == 0)) {
        /* the first syllable of its first word is up too, half way, and it comes down to
         * the one before the accent */
        int32_t h = base_at(self, p, s);

        h += (top_at(self, p, s) - h) * hi / 100;
        for (i = s; i < e; i++)
            tone[i] = (int16_t)along(h, base_at(self, p, e), i - s, e - 1 - s);
        self->mel_len[s] = 108;
    }
    if (a > 0 && a < s && prev > tone[a])
        tone[a] = (int16_t)(tone[a] + (prev - tone[a]) / 4);
    tone[e] = (int16_t)peak;
    self->mel_len[e] = (uint8_t)len;
    for (i = e + 1; i <= b; i++)
        tone[i] = (int16_t)(peak - 6);
}

/* The last group of a statement, which comes down. */
static void falling(Engine *self, const MelPhrase *p, int32_t a, int32_t b, int32_t s)
{
    int16_t *tone = self->mel_tone;
    int32_t e = accent_of(p, a, b), i, h;

    if (s < a || s > e)
        s = a;
    for (i = a; i < s; i++)
        tone[i] = (int16_t)base_at(self, p, i);
    h = base_at(self, p, s);
    h += (top_at(self, p, s) - h) * 45 / 100;
    for (i = s; i < e; i++)
        tone[i] = (int16_t)along(h, 3, i - s, e - s);
    tone[e] = END;
    self->mel_len[e] = 110;
    if (p->vowels == 1) {               /* "Non." has the whole of its fall to itself */
        self->mel_start = 30;
        tone[e] = 2;
    }
    for (i = e + 1; i <= b; i++)
        tone[i] = END - 2;
    self->mel_edge = END - 4;
}

/* ... of a question that a rise asks. */
static void rising(Engine *self, const MelPhrase *p, int32_t a, int32_t b, int32_t s)
{
    int32_t e = accent_of(p, a, b), i;

    group(self, p, a, b, s, p->vowels == 1 ? 50 : 62, 112, 30);
    if (e > a)
        self->mel_tone[e - 1] = (int16_t)(base_at(self, p, e) - 4);
    for (i = e + 1; i <= b; i++)
        self->mel_tone[i] = 66;
    self->mel_edge = 74;
}

/* A question that a word asks: high there, down, and low from then on. */
static void asking(Engine *self, const MelPhrase *p, int32_t at)
{
    int16_t *tone = self->mel_tone;
    const MelWord *w = &p->w[at];
    int32_t h, e = accent_of(p, 0, p->vowels - 1), i;

    if (w->vowels > 0)
        h = accent_of(p, w->first, w->first + w->vowels - 1);
    else
        h = w->first < p->vowels ? w->first : p->vowels - 1;
    for (i = 0; i < h; i++)
        tone[i] = BASE_FROM + 6;
    tone[h] = TOP_FROM + 10;
    self->mel_len[h] = 112;
    for (i = h + 1; i < p->vowels; i++) {
        int32_t k = i - h;

        tone[i] = (int16_t)(k < 4 ? 32 - 8 * k : 6);
    }
    for (i = e; i < p->vowels; i++)
        if (i > h)
            tone[i] = END + 3;
    if (e <= h)
        tone[h] = 36;
    if (h == 0)
        self->mel_start = tone[0] - 6;
    self->mel_edge = p->mark == '?' ? END - 2 : 0;
    if (p->mark == 0 && e > h)
        tone[e] = 6;                    /* there is more of it to come */
}

/*
 * Look a phrase over, from this node to the next mark of punctuation.  At the beginning
 * of a window, `line` is 1, and 0 at a comma in it.
 */
void TV_THISCALL fr_melody_plan(Engine *self, Node *n, int32_t line)
{
    MelPhrase p;
    Node *end = self->stage_ctx[2].scan;
    int32_t i, j, k, a, at, comma = self->mel_comma;

    self->mel_on = 0;
    self->mel_comma = 0;
    if (n == NULL || exclaimed(self, n))
        return;
    if (line) {
        question(self, n);
        self->mel_nth = 0;
    } else {
        self->mel_nth++;
    }
    gather(self, n, end, &p);
    self->mel_comma = p.mark == ',' || p.mark == ')';
    if (p.words == 0 || p.vowels == 0)
        return;
    self->mel_on = 1;
    self->mel_at = 0;
    self->mel_vowels = p.vowels;
    self->mel_edge = 0;
    /* the later phrases of a sentence are a little flatter */
    self->mel_depth = self->mel_said >= 3 ? 86 : 100 - 5 * self->mel_said;
    self->mel_said++;
    kinds(&p);
    for (i = 0; i < p.vowels; i++) {
        self->mel_tone[i] = (int16_t)base_at(self, &p, i);
        self->mel_len[i] = 95;
    }
    self->mel_start = BASE_FROM - 3;

    if (self->mel_ask == ASKS && self->mel_wh == self->mel_nth) {
        asking(self, &p, asked_with(&p));
        return;
    }
    for (i = a = 0; i < p.words; i = k, a = j) {
        int32_t s = -1, e, base, peak;

        k = group_end(&p, i);
        j = k < p.words ? p.w[k].first : p.vowels;      /* the next one's first vowel */
        if (j == a)
            continue;
        for (at = i; at < k && s < 0; at++)
            if ((p.w[at].kind == WORD || p.w[at].kind == AHEAD) && p.w[at].vowels > 0)
                s = p.w[at].first;
        e = accent_of(&p, a, j - 1);
        base = base_at(self, &p, e);
        peak = top_at(self, &p, e) - base;
        if (k == p.words && self->mel_comma) {
            peak += base + MAJOR;
            group(self, &p, a, j - 1, s, peak, 98, 50);
            self->mel_edge = peak + 6;
        } else if (k == p.words && p.mark == '?' && self->mel_ask == RISES) {
            rising(self, &p, a, j - 1, s);
        } else if (k == p.words && p.mark == '?' && comma) {
            /* "Où habitez-vous, Marie ?" */
            group(self, &p, a, j - 1, s, 12, 110, 0);
            self->mel_edge = 16;
        } else if (k == p.words && (p.mark != 0 || ending(self))) {
            falling(self, &p, a, j - 1, s);
        } else {
            at = k < p.words ? strength(p.w[k].kind, p.w[k].cat) : after(self, end);
            if (self->mel_ask != TELLS)
                at = at * 7 / 10;
            peak = base + peak * at / 100;
            group(self, &p, a, j - 1, s, peak, 116 + at / 5, 50);
            self->mel_edge = peak;
        }
    }
}

/*
 * The same groups for the timing (rhythm.c), and how much is made of the end of each, for
 * every vowel from this node to the next mark of punctuation.  How many there are.
 */
int32_t TV_THISCALL fr_melody_groups(Engine *self, Node *n, uint8_t *place)
{
    MelPhrase p;
    Node *end = self->stage_ctx[2].scan;
    int32_t i, j, k, a, at, e, s;

    if (n == NULL)
        return 0;
    gather(self, n, end, &p);
    kinds(&p);
    memset(place, RHY_MIDDLE, (size_t)p.vowels);
    for (i = 0; i < p.words; i++)
        if (p.w[i].kind == SMALL)
            for (k = p.w[i].first; k < p.w[i].first + p.w[i].vowels && k < p.vowels; k++)
                place[k] = RHY_SMALL;
    for (i = a = 0; i < p.words; i = k, a = j) {
        k = group_end(&p, i);
        j = k < p.words ? p.w[k].first : p.vowels;
        if (j == a)
            continue;
        e = accent_of(&p, a, j - 1);
        for (at = i, s = -1; at < k && s < 0; at++)
            if ((p.w[at].kind == WORD || p.w[at].kind == AHEAD) && p.w[at].vowels > 0)
                s = p.w[at].first;
        if (s >= a && s < e && p.mute[s])
            s++;
        if (s >= a && e - s >= 3)
            place[s] = RHY_FIRST;
        if (k < p.words)
            at = strength(p.w[k].kind, p.w[k].cat);
        else if (p.mark == ',' || p.mark == ')')
            at = 120;
        else if (p.mark != 0 || ending(self))
            at = 140;
        else
            at = after(self, end);
        place[e] = (uint8_t)at;
    }
    return p.vowels;
}

/* Something new is to be said, whatever was being said. */
void TV_THISCALL fr_melody_reset(Engine *self)
{
    self->mel_on = self->mel_said = self->mel_comma = self->mel_ask = 0;
    self->mel_pause = MEL_NONE;
}

/* A mark of punctuation has been got to: the pause at it is where the phrase before it
 * was going, whatever is planned for the next. */
void TV_THISCALL fr_melody_mark(Engine *self)
{
    uint8_t c = self->d2_val;

    self->mel_pause = self->mel_on ? self->mel_edge : MEL_NONE;
    if (c == '.' || c == '?' || c == '!' || c == ']')
        self->mel_said = self->mel_comma = 0;
}

/* The pitch of the phoneme that has been got to. */
int32_t TV_THISCALL fr_melody_pitch(Engine *self, int32_t pitch)
{
    int32_t k = self->mel_at, last = self->mel_vowels - 1, v, from;
    const int16_t *tone = self->mel_tone;
    uint8_t c = self->d2_val;

    if (k > last)
        k = last + 1;
    if (F0(c) & 1) {
        v = tone[k > last ? last : k];
        self->mel_at++;
        return pitch + v;
    }
    from = k > 0 ? tone[k - 1] : self->mel_start;
    if (k > last) {
        v = from + (self->mel_edge - from) / 3;
    } else if (self->d2_left == 0) {
        v = from;                       /* after the last vowel of its word */
    } else if (k == 0) {
        v = from;
    } else if (tone[k] > from) {
        v = from + (tone[k] - from) / 4;
    } else {
        v = from + (tone[k] - from) / 2;
    }
    if (c != 0 && strchr("BDGJVZ", c) != NULL)
        v -= 5;
    else if (c != 0 && strchr("LMNRWYhn~", c) != NULL)
        v -= 2;
    return pitch + v;
}

/* How long the phoneme is to be.  This is after its pitch, so that a vowel has been
 * counted. */
void TV_THISCALL fr_melody_length(Engine *self)
{
    int32_t k = self->mel_at, last = self->mel_vowels - 1, of;
    Node *n = self->d2_cur;
    uint32_t least = n->arg < 3 ? n->arg : 3;

    if (n->arg == 0 || last < 0)
        return;
    if (F0(self->d2_val) & 1) {
        of = self->mel_len[k > 0 && k <= last + 1 ? k - 1 : last];
    } else {
        int32_t v = self->d2_left == 0 ? k - 1 : k;

        of = 100;
        if (v >= 0 && v <= last && self->mel_len[v] > 100)
            of += (self->mel_len[v] - 100) / 3;
    }
    n->arg = (n->arg * (uint32_t)of + 50) / 100;
    if (n->arg < least)
        n->arg = least;
}
