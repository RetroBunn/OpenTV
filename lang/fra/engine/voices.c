/*
 * Voices of OpenTV's own, for the 1995 French engine.
 *
 * The mechanism is the English engine's, mirrored rather than shared, because
 * each engine keeps its per-voice data in differently named tables.  See
 * src/engine/voices.c, whose comments explain the shape, and
 * lang/spa/engine/voices.c, which this follows; what is here is what differs.
 *
 * A voice above the stock ten is a definition that says only what it changes.
 * Everything left FR_V_INHERIT is read from the stock voice it is based on.
 * For a voice below ten every accessor here returns the subscript it replaced,
 * which is what keeps the corpus byte-identical.
 *
 * The row the adjustment table is read with is track 21's high nibble, and
 * Phone_Draw ORs `st->voice << 4` into it, so the nibble *is* the voice
 * index: a language cannot have more than sixteen, and the stock ten leave
 * room for six.
 */
#include "fr_engine.h"

/* @0x10058b38 */
extern const int32_t g_voice_pitch[10];
/* @0x10058b60 */
extern const int32_t g_voice_rate_index[10];
/* @0x10058b88 */
extern const int32_t g_voice_speed[10];
/* @0x10058af8 */
extern const uint8_t g_10058af8[16];
/* @0x10058b08 */
extern const uint8_t g_10058b08[16];
/* @0x10058b18 */
extern const uint8_t g_10058b18[16];
/* @0x10058b28 */
extern const uint8_t g_10058b28[16];
/* the fifteen-wide adjustment rows, and the one scalar beside them */
/* @0x10058850 */
extern const int32_t g_voice_adj[150];
/* @0x10058c00 */
extern const int32_t g_voice_c[10];

/*
 * Frank, speaking French, under the name of Fabrice.
 *
 * Frank is the deep male voice of MindMaker's TextAssist, built above the
 * English engine -- see src/engine/voices.c and docs/VOICES.md for where his
 * numbers come from and how each was measured.  Every engine takes the same
 * fifteen-wide adjustment row and the same pitch units, so the definition
 * carries over unchanged; Didier stands in for Peter as the voice it is based
 * on, being this engine's first and its plainest male.
 *
 * Francois, the French for Francis and the nearest thing to Frank, is one of
 * the DLL's own.
 */
#define FRANK_JITTER  0              /* Creakiness 0, as Frank.tav has it */
#define FRANK_SHIMMER 0
#define FRANK_ASPIR   76             /* Breathiness 10 of 100 */

static const FrVoiceDef g_extra_voices[] = {
    {
        "Fabrice", 0,                   /* based on Didier */
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             FR_V_INHERIT,          /*  7  F1 resonator table offset */
             FR_V_INHERIT,          /*  8  frequency ceiling */
             FR_V_INHERIT,          /*  9  nasal resonator offset */
             FRANK_JITTER,       /* 10  jitter depth */
             FRANK_SHIMMER,      /* 11  shimmer depth */
             FR_V_INHERIT,          /* 12  added to track 2 */
             FR_V_INHERIT,          /* 13  track 18 */
             FR_V_INHERIT },        /* 14  track 19 */
        72,                             /* pitch, against Didier's 75 */
        FR_V_INHERIT,                   /* speed */
        FR_V_INHERIT,                   /* rate_index */
        FR_V_INHERIT, FR_V_INHERIT,     /* p18, p19 */
        FR_V_INHERIT, FR_V_INHERIT,     /* p20, p21 */
        FR_V_INHERIT,                   /* voice_c */
        100,                            /* gain */
        70,                             /* inton */
        FRANK_ASPIR                  /* aspir */
    }
};

const int32_t fr_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/* The definition for a voice above the stock ten, or NULL for one of them. */
static const FrVoiceDef *def_of(int32_t v)
{
    if (v < FR_STOCK_VOICES || v >= FR_STOCK_VOICES + fr_extra_voice_count)
        return NULL;
    return &g_extra_voices[v - FR_STOCK_VOICES];
}

const char *fr_extra_voice_name(int32_t v)
{
    const FrVoiceDef *d = def_of(v);

    return d ? d->name : NULL;
}

/*
 * The adjustment row: a copy of the base row with the columns the definition
 * overrides written over it.  The engine reads it every frame and never writes
 * to it.
 */
const int32_t *fr_v_adjust(int32_t v)
{
    static int32_t row[15];
    const FrVoiceDef *d = def_of(v);
    int i;

    if (d == NULL)
        return &g_voice_adj[v * 15];
    for (i = 0; i < 15; i++)
        row[i] = d->adjust[i] == FR_V_INHERIT
                 ? g_voice_adj[d->base * 15 + i]
                 : d->adjust[i];
    return row;
}

/* A custom voice's source level.  The engine multiplies nothing by this for a
 * stock voice, so the path is exactly what it was. */
int32_t fr_v_gain(int32_t voice, int32_t v)
{
    const FrVoiceDef *d = def_of(voice);

    if (d == NULL || d->gain == FR_V_INHERIT || d->gain == 100)
        return v;
    return v * d->gain / 100;
}

/* Breathiness: the level aspiration is held at while the voice sounds.  A
 * stock voice is 0 and the frame code does nothing at all. */
int32_t fr_v_aspir(int32_t voice)
{
    const FrVoiceDef *d = def_of(voice);

    return (d == NULL || d->aspir == FR_V_INHERIT) ? 0 : d->aspir;
}

/* How far this voice's contour moves, as a percentage.  A stock voice is 100
 * and the engine multiplies by nothing. */
int32_t fr_v_inton(int32_t voice)
{
    const FrVoiceDef *d = def_of(voice);

    return (d == NULL || d->inton == FR_V_INHERIT) ? 100 : d->inton;
}

/* One scalar table each, so a read site stays as readable as the subscript it
 * replaced. */
#define FR_V_SCALAR(fn, field, table, type)                     \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const FrVoiceDef *d = def_of(v);                        \
        if (d != NULL && d->field != FR_V_INHERIT)              \
            return d->field;                                    \
        return (int32_t)(type)table[d ? d->base : v];           \
    }

FR_V_SCALAR(fr_v_pitch,      pitch,      g_voice_pitch,      int32_t)
FR_V_SCALAR(fr_v_rate_index, rate_index, g_voice_rate_index, int32_t)
FR_V_SCALAR(fr_v_speed,      speed,      g_voice_speed,      int32_t)
FR_V_SCALAR(fr_v_p18,        p18,        g_10058af8,         uint8_t)
FR_V_SCALAR(fr_v_p19,        p19,        g_10058b08,         uint8_t)
FR_V_SCALAR(fr_v_p20,        p20,        g_10058b18,         uint8_t)
FR_V_SCALAR(fr_v_p21,        p21,        g_10058b28,         uint8_t)
FR_V_SCALAR(fr_v_voice_c,    voice_c,    g_voice_c,          int32_t)
