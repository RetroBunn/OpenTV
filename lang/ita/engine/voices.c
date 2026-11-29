/*
 * Voices of OpenTV's own, for the 1995 Italian engine.
 *
 * The mechanism is the English engine's, mirrored rather than shared, because
 * each engine keeps its per-voice data in differently named tables.  See
 * src/engine/voices.c, whose comments explain the shape, and
 * lang/spa/engine/voices.c, which this follows; what is here is what differs.
 *
 * A voice above the stock ten is a definition that says only what it changes.
 * Everything left IT_V_INHERIT is read from the stock voice it is based on.
 * For a voice below ten every accessor here returns the subscript it replaced,
 * which is what keeps the corpus byte-identical.
 *
 * The row the adjustment table is read with is track 21's high nibble, and
 * Stage3_Build ORs `st->voice << 4` into it, so the nibble *is* the voice
 * index: a language cannot have more than sixteen, and the stock ten leave
 * room for six.
 *
 * Italian has three tables by voice that Spanish does not, the percentages
 * stage 2 lengthens stressed vowels and clusters by.  They have ten entries
 * each and only the first two are not zero, so the last eight voices of the
 * DLL get no more than the least length wherever one applies; a voice of ours
 * takes its base's.
 */
#include "it_engine.h"

extern const int32_t g_voice_pitch[10];
extern const int32_t g_voice_rate_index[10];
extern const int32_t g_voice_speed[10];
extern const uint8_t g_1004c700[16];
extern const uint8_t g_1004c710[16];
extern const uint8_t g_1004c720[16];
extern const uint8_t g_1004c730[16];
/* the fifteen-wide adjustment rows, and the one scalar beside them */
extern const int32_t g_voice_adj[150];
extern const int32_t g_voice_c[10];
/* stage 2's three */
extern const int32_t g_len_voice_a[10];
extern const int32_t g_len_voice_b[10];
extern const int32_t g_len_voice_c[10];

/*
 * Federico: Frank's voice, speaking Italian.
 *
 * Frank is the deep male voice of MindMaker's TextAssist, built above the
 * English engine -- see src/engine/voices.c and docs/VOICES.md for where his
 * numbers come from and how each was measured.  All three engines take the
 * same fifteen-wide adjustment row and the same pitch units, so the definition
 * carries over unchanged; Piero stands in for Peter as the voice it is based
 * on, being this engine's first and its plainest male.
 *
 * He is called Federico rather than Frank so that he is an Italian name among
 * Italian names, and so that he does not collide with Franco, which is what
 * this engine calls its Alex.
 */
#define FEDERICO_JITTER  0              /* Creakiness 0, as Frank.tav has it */
#define FEDERICO_SHIMMER 0
#define FEDERICO_ASPIR   76             /* Breathiness 10 of 100 */

static const ItVoiceDef g_extra_voices[] = {
    {
        "Federico", 0,                  /* based on Piero */
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             IT_V_INHERIT,          /*  7  F1 resonator table offset */
             IT_V_INHERIT,          /*  8  frequency ceiling */
             IT_V_INHERIT,          /*  9  nasal resonator offset */
             FEDERICO_JITTER,       /* 10  jitter depth */
             FEDERICO_SHIMMER,      /* 11  shimmer depth */
             IT_V_INHERIT,          /* 12  added to track 2 */
             IT_V_INHERIT,          /* 13  track 18 */
             IT_V_INHERIT },        /* 14  track 19 */
        72,                             /* pitch, against Piero's 85 */
        IT_V_INHERIT,                   /* speed */
        IT_V_INHERIT,                   /* rate_index */
        IT_V_INHERIT, IT_V_INHERIT,     /* p18, p19 */
        IT_V_INHERIT, IT_V_INHERIT,     /* p20, p21 */
        IT_V_INHERIT,                   /* voice_c */
        IT_V_INHERIT, IT_V_INHERIT, IT_V_INHERIT, /* len_a, len_b, len_c */
        100,                            /* gain */
        70,                             /* inton */
        FEDERICO_ASPIR                  /* aspir */
    }
};

const int32_t it_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/* The definition for a voice above the stock ten, or NULL for one of them. */
static const ItVoiceDef *def_of(int32_t v)
{
    if (v < IT_STOCK_VOICES || v >= IT_STOCK_VOICES + it_extra_voice_count)
        return NULL;
    return &g_extra_voices[v - IT_STOCK_VOICES];
}

const char *it_extra_voice_name(int32_t v)
{
    const ItVoiceDef *d = def_of(v);

    return d ? d->name : NULL;
}

/*
 * The adjustment row: a copy of the base row with the columns the definition
 * overrides written over it.  The engine reads it every frame and never writes
 * to it.
 */
const int32_t *it_v_adjust(int32_t v)
{
    static int32_t row[15];
    const ItVoiceDef *d = def_of(v);
    int i;

    if (d == NULL)
        return &g_voice_adj[v * 15];
    for (i = 0; i < 15; i++)
        row[i] = d->adjust[i] == IT_V_INHERIT
                 ? g_voice_adj[d->base * 15 + i]
                 : d->adjust[i];
    return row;
}

/* A custom voice's source level.  The engine multiplies nothing by this for a
 * stock voice, so the path is exactly what it was. */
int32_t it_v_gain(int32_t voice, int32_t v)
{
    const ItVoiceDef *d = def_of(voice);

    if (d == NULL || d->gain == IT_V_INHERIT || d->gain == 100)
        return v;
    return v * d->gain / 100;
}

/* Breathiness: the level aspiration is held at while the voice sounds.  A
 * stock voice is 0 and the frame code does nothing at all. */
int32_t it_v_aspir(int32_t voice)
{
    const ItVoiceDef *d = def_of(voice);

    return (d == NULL || d->aspir == IT_V_INHERIT) ? 0 : d->aspir;
}

/* How far this voice's contour moves, as a percentage.  A stock voice is 100
 * and the engine multiplies by nothing. */
int32_t it_v_inton(int32_t voice)
{
    const ItVoiceDef *d = def_of(voice);

    return (d == NULL || d->inton == IT_V_INHERIT) ? 100 : d->inton;
}

/* One scalar table each, so a read site stays as readable as the subscript it
 * replaced. */
#define IT_V_SCALAR(fn, field, table, type)                     \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const ItVoiceDef *d = def_of(v);                        \
        if (d != NULL && d->field != IT_V_INHERIT)              \
            return d->field;                                    \
        return (int32_t)(type)table[d ? d->base : v];           \
    }

IT_V_SCALAR(it_v_pitch,      pitch,      g_voice_pitch,      int32_t)
IT_V_SCALAR(it_v_rate_index, rate_index, g_voice_rate_index, int32_t)
IT_V_SCALAR(it_v_speed,      speed,      g_voice_speed,      int32_t)
IT_V_SCALAR(it_v_p18,        p18,        g_1004c700,         uint8_t)
IT_V_SCALAR(it_v_p19,        p19,        g_1004c710,         uint8_t)
IT_V_SCALAR(it_v_p20,        p20,        g_1004c720,         uint8_t)
IT_V_SCALAR(it_v_p21,        p21,        g_1004c730,         uint8_t)
IT_V_SCALAR(it_v_voice_c,    voice_c,    g_voice_c,          int32_t)
IT_V_SCALAR(it_v_len_a,      len_a,      g_len_voice_a,      int32_t)
IT_V_SCALAR(it_v_len_b,      len_b,      g_len_voice_b,      int32_t)
IT_V_SCALAR(it_v_len_c,      len_c,      g_len_voice_c,      int32_t)
