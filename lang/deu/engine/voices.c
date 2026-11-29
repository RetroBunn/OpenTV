/*
 * Voices of OpenTV's own, for the 1995 German engine.
 *
 * The mechanism is the English engine's, mirrored rather than shared, because
 * each engine keeps its per-voice data in differently named tables.  See
 * src/engine/voices.c, whose comments explain the shape, and
 * lang/spa/engine/voices.c, which this follows; what is here is what differs.
 *
 * A voice above the stock ten is a definition that says only what it changes.
 * Everything left DE_V_INHERIT is read from the stock voice it is based on.
 * For a voice below ten every accessor here returns the subscript it replaced,
 * which is what keeps the corpus byte-identical.
 *
 * The row the adjustment table is read with is track 21's high nibble, and
 * Stage3_Build ORs `st->voice << 4` into it, so the nibble *is* the voice
 * index: a language cannot have more than sixteen, and the stock ten leave
 * room for six.
 */
#include "de_engine.h"

/* TVTTS_EXT_VOICE: let the host choose Marga, which CGRM_DE.DLL has and does
 * not offer.  See params.c. */
int tv_de_ext_voice = 0;

/* @0x10054a50 */
extern const int32_t g_voice_pitch[10];
/* @0x10054a78 */
extern const int32_t g_voice_rate_index[10];
/* @0x10054aa0 */
extern const int32_t g_voice_speed[10];
/* @0x10054a10 */
extern const uint8_t g_10054a10[16];
/* @0x10054a20 */
extern const uint8_t g_10054a20[16];
/* @0x10054a30 */
extern const uint8_t g_10054a30[16];
/* @0x10054a40 */
extern const uint8_t g_10054a40[16];
/* the fifteen-wide adjustment rows, and the one scalar beside them */
/* @0x10054768 */
extern const int32_t g_voice_adj[150];
/* @0x10054b18 */
extern const int32_t g_voice_c[10];

/*
 * Frank, speaking German.
 *
 * Frank is the deep male voice of MindMaker's TextAssist, built above the
 * English engine -- see src/engine/voices.c and docs/VOICES.md for where his
 * numbers come from and how each was measured.  Every engine takes the same
 * fifteen-wide adjustment row and the same pitch units, so the definition
 * carries over unchanged; Dieter stands in for Peter as the voice it is based
 * on, being this engine's first and its plainest male.
 *
 * He keeps his name here.  Francisco, Bernard and Federico are named for where
 * they speak, and Frank is a German name already.
 */
#define FRANK_JITTER  0              /* Creakiness 0, as Frank.tav has it */
#define FRANK_SHIMMER 0
#define FRANK_ASPIR   76             /* Breathiness 10 of 100 */

static const DeVoiceDef g_extra_voices[] = {
    {
        "Frank", 0,                     /* based on Dieter */
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             DE_V_INHERIT,          /*  7  F1 resonator table offset */
             DE_V_INHERIT,          /*  8  frequency ceiling */
             DE_V_INHERIT,          /*  9  nasal resonator offset */
             FRANK_JITTER,       /* 10  jitter depth */
             FRANK_SHIMMER,      /* 11  shimmer depth */
             DE_V_INHERIT,          /* 12  added to track 2 */
             DE_V_INHERIT,          /* 13  track 18 */
             DE_V_INHERIT },        /* 14  track 19 */
        72,                             /* pitch, against Dieter's 85 */
        DE_V_INHERIT,                   /* speed */
        DE_V_INHERIT,                   /* rate_index */
        DE_V_INHERIT, DE_V_INHERIT,     /* p18, p19 */
        DE_V_INHERIT, DE_V_INHERIT,     /* p20, p21 */
        DE_V_INHERIT,                   /* voice_c */
        100,                            /* gain */
        70,                             /* inton */
        FRANK_ASPIR                  /* aspir */
    }
};

const int32_t de_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/* The definition for a voice above the stock ten, or NULL for one of them. */
static const DeVoiceDef *def_of(int32_t v)
{
    if (v < DE_STOCK_VOICES || v >= DE_STOCK_VOICES + de_extra_voice_count)
        return NULL;
    return &g_extra_voices[v - DE_STOCK_VOICES];
}

const char *de_extra_voice_name(int32_t v)
{
    const DeVoiceDef *d = def_of(v);

    return d ? d->name : NULL;
}

/*
 * The adjustment row: a copy of the base row with the columns the definition
 * overrides written over it.  The engine reads it every frame and never writes
 * to it.
 */
const int32_t *de_v_adjust(int32_t v)
{
    static int32_t row[15];
    const DeVoiceDef *d = def_of(v);
    int i;

    if (d == NULL)
        return &g_voice_adj[v * 15];
    for (i = 0; i < 15; i++)
        row[i] = d->adjust[i] == DE_V_INHERIT
                 ? g_voice_adj[d->base * 15 + i]
                 : d->adjust[i];
    return row;
}

/* A custom voice's source level.  The engine multiplies nothing by this for a
 * stock voice, so the path is exactly what it was. */
int32_t de_v_gain(int32_t voice, int32_t v)
{
    const DeVoiceDef *d = def_of(voice);

    if (d == NULL || d->gain == DE_V_INHERIT || d->gain == 100)
        return v;
    return v * d->gain / 100;
}

/* Breathiness: the level aspiration is held at while the voice sounds.  A
 * stock voice is 0 and the frame code does nothing at all. */
int32_t de_v_aspir(int32_t voice)
{
    const DeVoiceDef *d = def_of(voice);

    return (d == NULL || d->aspir == DE_V_INHERIT) ? 0 : d->aspir;
}

/* How far this voice's contour moves, as a percentage.  A stock voice is 100
 * and the engine multiplies by nothing. */
int32_t de_v_inton(int32_t voice)
{
    const DeVoiceDef *d = def_of(voice);

    return (d == NULL || d->inton == DE_V_INHERIT) ? 100 : d->inton;
}

/* One scalar table each, so a read site stays as readable as the subscript it
 * replaced. */
#define DE_V_SCALAR(fn, field, table, type)                     \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const DeVoiceDef *d = def_of(v);                        \
        if (d != NULL && d->field != DE_V_INHERIT)              \
            return d->field;                                    \
        return (int32_t)(type)table[d ? d->base : v];           \
    }

DE_V_SCALAR(de_v_pitch,      pitch,      g_voice_pitch,      int32_t)
DE_V_SCALAR(de_v_rate_index, rate_index, g_voice_rate_index, int32_t)
DE_V_SCALAR(de_v_speed,      speed,      g_voice_speed,      int32_t)
DE_V_SCALAR(de_v_p18,        p18,        g_10054a10,         uint8_t)
DE_V_SCALAR(de_v_p19,        p19,        g_10054a20,         uint8_t)
DE_V_SCALAR(de_v_p20,        p20,        g_10054a30,         uint8_t)
DE_V_SCALAR(de_v_p21,        p21,        g_10054a40,         uint8_t)
DE_V_SCALAR(de_v_voice_c,    voice_c,    g_voice_c,          int32_t)
