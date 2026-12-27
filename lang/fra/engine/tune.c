/*
 * OpenTV: the tunes of the groups that melody.c makes, which are a reader's.
 *
 * Rules give every group of a kind the same tune, and give a vowel one pitch that it stays
 * on.  A person does neither: the pitch is hardly ever still, and no two groups go quite the
 * same way.  So there is a table of groups as one reader said them (fr_tunes.txt), with
 * three pitches for each vowel, near its beginning, in its middle and near its end.  For
 * each group of a phrase some that were in a place like its own are looked out of it, and
 * of those the ones are taken that go on from one another best over the whole phrase.
 *
 * Nothing here is by chance: what has been said once is said the same way again.
 */
#include "fr_engine.h"
#include "../data/fr_tunes.h"

#define UNITS   ((int32_t)(sizeof tune_groups / sizeof tune_groups[0]))
#define TOP     16                      /* how many are kept for each group */
#define LONGEST 8                       /* syllables a group of the table can have */
#define MIDDLE  23                      /* the middle of the reader's voice is so many
                                         * eighths of a semitone above the engine's own */
#define WIDER   130                     /* hundredths of how far the reader went from it, for
                                         * what is lost in picking what fits; */
#define FAR     56                      /* and past this only half of it counts */

enum { SYLLABLES, END, BEFORE, FIRST, LEFT, OPENS, FOLLOWS, FROM, TO };

typedef struct {
    int32_t unit, vowels, cost, back;
} Choice;

/* How unlike two ends of a group are. */
static const uint8_t END_COST[5][5] = {
    {0, 8, 17, 33, 66}, {8, 0, 10, 27, 66}, {17, 10, 0, 17, 66}, {33, 27, 17, 0, 66},
    {66, 66, 66, 66, 0}
};

/* 2^(n/96) and 2^(n/8), in 16384ths: eighths of a semitone, and twelves of them */
static const uint16_t STEP[12] = {
    16384, 16503, 16622, 16743, 16864, 16986, 17109, 17233, 17358, 17484, 17611, 17738
};
static const uint16_t TWELVE[8] = {
    16384, 17867, 19484, 21247, 23170, 25268, 27554, 30048
};

/* Eighths of a semitone from the middle of the reader's voice, as sixteenths of the 85ths
 * that melody.c counts in. */
int32_t fr_tune_tone(int32_t t)
{
    int32_t k = t + MIDDLE + 4 * 96, r;

    if (k < 0)
        k = 0;
    r = (int32_t)(((int64_t)TWELVE[k % 96 / 12] * STEP[k % 12]) >> 14);
    r = k / 96 >= 4 ? r << (k / 96 - 4) : r >> (4 - k / 96);
    return ((r - 16384) * 85 + 512) >> 10;
}

/* The same of what is in the table.  A word by itself is said with less. */
static int32_t read_tone(int32_t t, int alone)
{
    t = t * (alone ? 100 : WIDER) / 100;
    if (t > FAR)
        t = FAR + (t - FAR) / 2;
    else if (t < -FAR)
        t = -FAR + (t + FAR) / 2;
    return fr_tune_tone(t);
}

/* The vowel of a group of the table that one of a group is like: a longer one has the
 * middle of it more than once. */
static int32_t like(int32_t i, int32_t n)
{
    if (n <= LONGEST || i < LONGEST / 2)
        return i;
    return i >= n - (LONGEST / 2 - 1) ? i - (n - LONGEST) : LONGEST / 2;
}

static int32_t apart(int32_t a, int32_t b)
{
    return a > b ? a - b : b - a;
}

/* The group is all there is to say. */
static int is_alone(const FrTuneGroup *g)
{
    return g->first && g->end == 4;
}

/* How unlike a group is to one of the table, in 128ths of a semitone or so. */
static int32_t unlike(const FrTuneGroup *g, const uint8_t *kind, const int8_t *u,
                      const int8_t (*v)[4])
{
    int32_t n = g->last - g->from + 1, i, c;

    c = 10 * END_COST[g->end][u[END]] + 51 * apart(g->before, u[BEFORE]) +
        64 * apart(g->left, u[LEFT]);
    if (g->first != u[FIRST])
        c += 448;
    if (is_alone(g))                    /* a word by itself does not begin low */
        c += 8 * apart(v[0][1], 8) + 16 * apart(v[0][2], 16);
    if (g->opens != u[OPENS])
        c += 45;
    for (i = 0; i < n; i++) {
        int32_t d = kind[g->from + i] ^ v[like(i, n)][0];

        c += (d & 1 ? 38 : 0) + (d & 6 ? 166 : 0) + (d & 0x18 ? 38 : 0) + (d & 0x20 ? 77 : 0);
    }
    return c;
}

/* How badly one of the table goes on from another. */
static int32_t join(const Choice *a, const Choice *b)
{
    const int8_t *u = tune_groups[a->unit], *w = tune_groups[b->unit];
    int32_t end = tune_vowels[a->vowels + u[SYLLABLES] - 1][3], from = tune_vowels[b->vowels][1];
    int32_t c = 0, n = 0;

    if (b->unit == a->unit + 1 && w[FOLLOWS])
        return 0;
    if (!w[FIRST]) {
        c += apart(w[FROM], end);
        n++;
    }
    if (u[LEFT] > 0) {
        c += apart(u[TO], from);
        n++;
    }
    if (n == 0)
        return 102 + 32 * apart(from, end) / 10;
    return 64 * c / (10 * n);
}

/* The few that are most like a group. */
static int32_t look_out(const FrTuneGroup *g, const uint8_t *kind, Choice *c)
{
    int32_t n = g->last - g->from + 1, i, k, at = 0, found = 0;

    if (n > LONGEST)
        n = LONGEST;
    for (i = 0; i < UNITS; at += tune_groups[i][SYLLABLES], i++) {
        int32_t cost;

        if (tune_groups[i][SYLLABLES] != n)
            continue;
        cost = unlike(g, kind, tune_groups[i], &tune_vowels[at]);
        if (found == TOP && cost >= c[TOP - 1].cost)
            continue;
        for (k = found < TOP ? found++ : TOP - 1; k > 0 && c[k - 1].cost > cost; k--)
            c[k] = c[k - 1];
        c[k].unit = i;
        c[k].vowels = at;
        c[k].cost = cost;
        c[k].back = 0;
    }
    return found;
}

/*
 * Tunes for the groups of a phrase.  What each vowel is, is in `kind`, as fr_tunes.txt has
 * it, and its three pitches go in `tune`.  `was` is the group of the table that was taken
 * last if the phrase goes on from one that is being said, or -1; and the answer is the last
 * that has been taken now.
 */
int32_t fr_tune_pick(const FrTuneGroup *g, int32_t groups, const uint8_t *kind,
                     int32_t was, int16_t *tune)
{
    Choice c[FR_TUNE_GROUPS][TOP];
    int32_t found[FR_TUNE_GROUPS];
    int32_t i, j, k, best;

    if (groups > FR_TUNE_GROUPS)
        groups = FR_TUNE_GROUPS;
    if (groups <= 0)
        return was;
    for (i = 0; i < groups; i++) {
        found[i] = look_out(&g[i], kind, c[i]);
        for (j = 0; j < found[i]; j++) {
            int32_t least = 0;

            if (i > 0) {
                least = INT32_MAX;
                for (k = 0; k < found[i - 1]; k++) {
                    int32_t cost = c[i - 1][k].cost + join(&c[i - 1][k], &c[i][j]);

                    if (cost < least) {
                        least = cost;
                        c[i][j].back = k;
                    }
                }
            } else if (was >= 0 && was < UNITS) {
                Choice a;

                a.unit = was;
                for (a.vowels = 0, k = 0; k < was; k++)
                    a.vowels += tune_groups[k][SYLLABLES];
                least = join(&a, &c[i][j]);
            }
            c[i][j].cost += least;
        }
    }
    for (best = 0, j = 1; j < found[groups - 1]; j++)
        if (c[groups - 1][j].cost < c[groups - 1][best].cost)
            best = j;
    was = c[groups - 1][best].unit;
    for (i = groups - 1; i >= 0; i--) {
        const int8_t (*v)[4] = &tune_vowels[c[i][best].vowels];
        int32_t n = g[i].last - g[i].from + 1;

        for (j = 0; j < n; j++)
            for (k = 0; k < 3; k++)
                tune[3 * (g[i].from + j) + k] = (int16_t)read_tone(
                    v[like(j, n)][n > LONGEST && like(j, n) == LONGEST / 2 ? 2 : k + 1],
                    is_alone(&g[i]));
        best = c[i][best].back;
    }
    return was;
}
