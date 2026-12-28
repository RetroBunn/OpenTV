/*
 * Voices of OpenTV's own, for the 1995 Spanish engine.
 *
 * The mechanism is the English engine's, mirrored rather than shared, because
 * the two generations keep their per-voice data in differently named tables.
 * See src/engine/voices.c, whose comments explain the shape; what follows is
 * what differs.
 *
 * A voice above the stock ten is a definition that says only what it changes.
 * Everything left ES_V_INHERIT is read from the stock voice it is based on, so
 * a definition stays short and says what it means.  For a voice below ten every
 * accessor here returns the subscript it replaced, which is what keeps the
 * corpus byte-identical.
 *
 * The row the adjustment table is read with is track 21's high nibble, and
 * lang/spa/engine/stage3.c ORs `st->voice << 4` into it, so the nibble *is* the voice index.
 * Past fifteen it goes on in the low one (TV_V_TRACK, src/tv_common.h).
 */
#include "es_engine.h"
#include "tv_custom.h"

extern const int32_t g_voice_pitch[];
extern const int32_t g_voice_rate_index[];
extern const int32_t g_voice_speed[];
extern const int32_t g_1004c8a0[];
extern const uint8_t g_1004c7e8[16];
extern const uint8_t g_1004c7f8[16];
extern const uint8_t g_1004c808[16];
extern const uint8_t g_1004c818[16];
extern const int32_t g_1004c7c0[];
/* the fifteen-wide adjustment rows, and the one scalar beside them */
extern const int32_t g_voice_adj[];
extern const int32_t g_voice_c[];

/*
 * Francisco: Frank's voice, speaking Spanish.
 *
 * Frank is a deep male voice of MindMaker's TextAssist, which spoke English; see
 * src/engine/voices.c and docs/VOICES.md for what he is there and how he was put on
 * the English engine.  This one takes the same fifteen columns, and Pedro, its voice
 * 0, is the one he is based on, as there on Peter.  It has no tilt to its output
 * (there is no o_20e8), so the pulse does all of what can be done.
 *
 * He is called Francisco rather than Frank so that he is a Spanish name among
 * Spanish names, and so that he does not collide with Franco, which is what the
 * Italian engine calls its Alex.
 */
/*
 * And the rest of TextAssist's voices, with what they are in src/tv_own.h, one set for all
 * four of these engines.  Here they have their Spanish names.
 */
#define X ES_V_INHERIT
#define TEXTASSIST(name, who) TEXTASSIST_(name, who)
#define TEXTASSIST_(name, formants, width, pulse, open, pitch, gain, inton, ...)          \
    { name, 0, TV_OWN_ROW(formants, width, pulse, open), pitch, X, X, X, X, X, X, X, X, X, \
      gain, inton, X, { __VA_ARGS__ } }

static const EsVoiceDef g_extra_voices[] = {
    {
        "Francisco", 0,                 /* based on Pedro */
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             ES_V_INHERIT,          /*  7  fourth formant's bandwidth */
             ES_V_INHERIT,          /*  8  not read here */
             ES_V_INHERIT,          /*  9  nor this */
             ES_V_INHERIT,          /* 10  jitter depth */
             ES_V_INHERIT,          /* 11  shimmer depth */
             ES_V_INHERIT,          /* 12  added to track 2 */
             13,                    /* 13  track 18: the kind of pulse */
             6 },                   /* 14  track 19: how long it is open */
        72,                             /* pitch, in hertz */
        ES_V_INHERIT,                   /* speed */
        ES_V_INHERIT,                   /* rate_index */
        ES_V_INHERIT,                   /* c8a0 */
        ES_V_INHERIT, ES_V_INHERIT,     /* p18, p19 */
        ES_V_INHERIT, ES_V_INHERIT,     /* p20, p21 */
        ES_V_INHERIT,                   /* c7c0 */
        ES_V_INHERIT,                   /* voice_c */
        ES_V_INHERIT,                   /* gain */
        70,                             /* inton */
        ES_V_INHERIT                    /* aspir */
    },
    TEXTASSIST("Juanito", TV_TA_KIT),
    TEXTASSIST("Humberto", TV_TA_HARRY),
    TEXTASSIST("Pepito", TV_TA_JOHNNY),
    TEXTASSIST("Rita", TV_TA_RITA),
    TEXTASSIST("Timoteo", TV_TA_TIMMY),
    TEXTASSIST("Wendy", TV_TA_WENDY)
};

const int32_t es_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/*
 * OpenTV: TVTTS_EXT_SPEAKERS, the ten of the DLL with the numbers of the American ones,
 * and Francisco with Frank's.  The numbers are in src/tv_own.h.
 *
 * The Spanish DLL has the American voices under other names, with three numbers of its own:
 * the pulse of Rogelio is open longer than Melvin's, Josefa has more breath than Wanda, and
 * the third formant of Isabel is lower than Julia's.
 *
 * What a table has the same for all ten, or the same in both engines, is left to the table.
 */
#define AMERICAN(v, who) AMERICAN_(v, who)
#define AMERICAN_(v, pitch, speed, rate, tilt, fifth, width, ...)                         \
    { NULL, v, { __VA_ARGS__ }, pitch, speed, rate, X, X, X, X, X, X, X, X, X, X,         \
      { fifth, width, tilt, 0, 0, 0, 0 }, 0 }

static const EsVoiceDef g_american[ES_STOCK_VOICES + 1] = {
    AMERICAN(0, TV_US_PETER),
    AMERICAN(1, TV_US_SIDNEY),
    AMERICAN(2, TV_US_EDDIE),
    AMERICAN(3, TV_US_DOUGLAS),
    AMERICAN(4, TV_US_BIFF),
    AMERICAN(5, TV_US_AMOS),
    AMERICAN(6, TV_US_MELVIN),
    AMERICAN(7, TV_US_ALEX),
    AMERICAN(8, TV_US_WANDA),
    AMERICAN(9, TV_US_JULIA),
    { NULL, 0, { -9, -9, -9, -9, -9, -9, -9, 500, 3970, 350, 0, 0, 0, 13, 6 },
      72, X, X, X, X, X, X, X, X, X, X, 70, X, { 3970, 350, -40, 0, 0, 0, 0 }, 0 }         /* Frank */
};

/* On from the start in the library, whose voices can be asked about before there is an
 * engine to set it, and off where the C is held against the DLL. */
#if defined(TV_HOOK_BUILD)
int tv_es_ext_speakers = 0;
#else
int tv_es_ext_speakers = 1;
#endif

/* The voices a caller makes. */
static struct {
    EsVoiceDef def;
    TvCustom   is;
} g_custom[TV_CUSTOM_COUNT];

/* The definition for a voice above the stock ten, or NULL for one of them that has what the
 * DLL has for it. */
static const EsVoiceDef *def_of(int32_t v)
{
    if (v >= TV_CUSTOM_FIRST && v < TV_CUSTOM_FIRST + TV_CUSTOM_COUNT &&
        g_custom[v - TV_CUSTOM_FIRST].is.defined)
        return &g_custom[v - TV_CUSTOM_FIRST].def;
    if (tv_es_ext_speakers && v >= 0 && v <= ES_STOCK_VOICES)
        return &g_american[v];
    if (v < ES_STOCK_VOICES)
        return NULL;
    /* There is no such voice, and only a frame of a caller's can say there is. */
    if (v >= ES_STOCK_VOICES + es_extra_voice_count)
        return &g_extra_voices[0];
    return &g_extra_voices[v - ES_STOCK_VOICES];
}

const char *es_extra_voice_name(int32_t v)
{
    if (v < ES_STOCK_VOICES || v >= ES_STOCK_VOICES + es_extra_voice_count)
        return NULL;
    return g_extra_voices[v - ES_STOCK_VOICES].name;
}

/*
 * The adjustment row: a copy of the base row with the columns the definition
 * overrides written over it, built once and handed back.  The engine reads it
 * every frame and never writes to it.
 */
const int32_t *es_v_adjust(int32_t v)
{
    /* a row for each, since two of them can be speaking at once on two threads */
    static int32_t rows[sizeof g_extra_voices / sizeof g_extra_voices[0]][15];
    const EsVoiceDef *d = def_of(v);
    int32_t *row;
    int i;

    if (d == NULL)
        return &g_voice_adj[v * 15];
    if (d->name == NULL)
        return d->adjust;           /* which has the whole of its row */
    row = rows[d - g_extra_voices];
    for (i = 0; i < 15; i++)
        row[i] = d->adjust[i] == ES_V_INHERIT
                 ? g_voice_adj[d->base * 15 + i]
                 : d->adjust[i];
    return row;
}

/*
 * A custom voice's source level.  The engine multiplies nothing by this for a
 * stock voice, so the path is exactly what it was.
 */
int32_t es_v_gain(int32_t voice, int32_t v)
{
    const EsVoiceDef *d = def_of(voice);

    if (d == NULL || d->gain == ES_V_INHERIT || d->gain == 100)
        return v;
    return v * d->gain / 100;
}

/* Breathiness: the level aspiration is held at while the voice sounds.  A
 * stock voice is 0 and the frame code does nothing at all. */
int32_t es_v_aspir(int32_t voice)
{
    const EsVoiceDef *d = def_of(voice);

    return (d == NULL || d->aspir == ES_V_INHERIT) ? 0 : d->aspir;
}

const TvOwn *es_v_own(int32_t v)
{
    const EsVoiceDef *d = def_of(v);

    return d == NULL ? NULL : &d->own;
}

int32_t es_v_base(int32_t v)
{
    const EsVoiceDef *d = def_of(v);

    return d == NULL ? v : d->base;
}

/* The pitch the contour is built on. */
int32_t es_v_contour(const StageCtx *st)
{
    const EsVoiceDef *d = def_of(st->voice);

    if (d == NULL || d->inton == ES_V_INHERIT || st->pitch == 0)
        return st->pitch;
    return es_v_pitch(d->base);
}

/* And where a pitch in it comes to be, in the track's two hertz, between the limits
 * the 1997 engine's stage 2 holds every voice to; which are TextAssist's, too.  Set to
 * 0 is for a track that is not a contour but the pitch itself.  What TextAssist has
 * for a hundred hertz is what voice 0 says when set to 85 and its contour is level. */
int32_t es_v_pitched(int32_t v, int32_t set, int32_t track)
{
    const EsVoiceDef *d = def_of(v);
    int32_t of, hz;

    if (d == NULL || track == 0 || set <= 0)
        return track;
    if (d->inton == ES_V_INHERIT)
        return tv_custom_pitched(set, track, d->range);
    of = track * 2 * 8500 / es_v_pitch(d->base);
    hz = (int32_t)((int64_t)set * (1000000 + d->inton * (of - 10000)) / 1000000);
    hz = tv_own_held(&d->own, d->pitch, set, hz);
    if (hz > 0x1f4)
        hz = 0x1f4;
    else if (hz < 0x32)
        hz = 0x32;
    return (hz + 1) >> 1;
}

/* Is it one of those with American numbers, or made from one of them?  Its fifth formant
 * then keeps ahead of its fourth as it does in the engine of 1997, whatever its size. */
int32_t es_v_american(int32_t v)
{
    v = es_v_like(v);
    return tv_es_ext_speakers && v >= 0 && v <= ES_STOCK_VOICES;
}

/* One scalar table each, so a read site stays as readable as the subscript it
 * replaced. */
#define ES_V_SCALAR(fn, field, table, type)                     \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const EsVoiceDef *d = def_of(v);                        \
        if (d != NULL && d->field != ES_V_INHERIT)              \
            return d->field;                                    \
        if (d != NULL && d->base != v)                          \
            return fn(d->base);                                 \
        return (int32_t)(type)table[v];                         \
    }

ES_V_SCALAR(es_v_pitch,      pitch,      g_voice_pitch,      int32_t)
ES_V_SCALAR(es_v_rate_index, rate_index, g_voice_rate_index, int32_t)
ES_V_SCALAR(es_v_speed,      speed,      g_voice_speed,      int32_t)
ES_V_SCALAR(es_v_c8a0,       c8a0,       g_1004c8a0,         int32_t)
ES_V_SCALAR(es_v_p18,        p18,        g_1004c7e8,         uint8_t)
ES_V_SCALAR(es_v_p19,        p19,        g_1004c7f8,         uint8_t)
ES_V_SCALAR(es_v_p20,        p20,        g_1004c808,         uint8_t)
ES_V_SCALAR(es_v_p21,        p21,        g_1004c818,         uint8_t)
ES_V_SCALAR(es_v_c7c0,       c7c0,       g_1004c7c0,         int32_t)
ES_V_SCALAR(es_v_voice_c,    voice_c,    g_voice_c,          int32_t)

/* The row to speak at, of the rate's (src/tv_rate.h). */
int32_t es_v_rate_row(int32_t v, int32_t row, int32_t wpm)
{
    return tv_rate_spoken_retimed(row, wpm, es_v_rate_index(v), es_v_speed(v));
}

/* ---- the ones a caller makes ----------------------------------------------- */

/* A definition that changes nothing. */
static void blank(EsVoiceDef *d)
{
    int i;

    for (i = 0; i < 15; i++)
        d->adjust[i] = ES_V_INHERIT;
    d->pitch = d->speed = d->rate_index = d->c8a0 = d->p18 = d->p19 = d->p20 =
        d->p21 = d->c7c0 = d->voice_c = d->gain = d->inton = d->aspir = ES_V_INHERIT;
}

#define TV_CUSTOM_FN(name)  es_v_##name
#define TV_CUSTOM_DEF       EsVoiceDef
#define TV_CUSTOM_INHERIT   ES_V_INHERIT
#define TV_CUSTOM_NONE      0
#define TV_CUSTOM_SILENT    -1
#define TV_CUSTOM_BLANK(d)  blank(&(d))
#define TV_CUSTOM_TILT(d)   ((d)->own.tilt)
#define TV_CUSTOM_FRIC(d)   ((d)->own.fric)
#define TV_CUSTOM_NOISE(d)  ((d)->own.noise)
#define TV_CUSTOM_F0_MIN(d) ((d)->own.f0_min)
#define TV_CUSTOM_F0_MAX(d) ((d)->own.f0_max)
#define TV_CUSTOM_OWN_FIFTH
#define TV_CUSTOM_PART
#include "tv_custom.h"
