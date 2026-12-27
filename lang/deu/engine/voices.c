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
 * index.  Past fifteen it goes on in the low one (TV_V_TRACK, src/tv_common.h).
 */
#include "de_engine.h"
#include "tv_custom.h"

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
 * Frank is a deep male voice of MindMaker's TextAssist, which spoke English; see
 * src/engine/voices.c and docs/VOICES.md for what he is there and how he was put on
 * the English engine.  This one takes the same fifteen columns, and Dieter, its voice
 * 0, is the one he is based on, as there on Peter.  It has no tilt to its output
 * (there is no o_20e8), so the pulse does all of what can be done.
 *
 * He keeps his name here.  Francisco, Bernard and Federico are named for where
 * they speak, and Frank is a German name already.
 */
/*
 * And the rest of TextAssist's voices, with what they are in src/tv_own.h, one set for all
 * four of these engines.  Here they have their German names.
 */
#define X DE_V_INHERIT
#define TEXTASSIST(name, who) TEXTASSIST_(name, who)
#define TEXTASSIST_(name, formants, width, pulse, open, pitch, gain, inton, ...)          \
    { name, 0, TV_OWN_ROW(formants, width, pulse, open), pitch, X, X, X, X, X, X, X, \
      gain, inton, X, { __VA_ARGS__ } }

static const DeVoiceDef g_extra_voices[] = {
    {
        "Frank", 0,                     /* based on Dieter */
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             DE_V_INHERIT,          /*  7  fourth formant's bandwidth */
             DE_V_INHERIT,          /*  8  not read here */
             DE_V_INHERIT,          /*  9  nor this */
             DE_V_INHERIT,          /* 10  jitter depth */
             DE_V_INHERIT,          /* 11  shimmer depth */
             DE_V_INHERIT,          /* 12  added to track 2 */
             13,                    /* 13  track 18: the kind of pulse */
             6 },                   /* 14  track 19: how long it is open */
        72,                             /* pitch, in hertz */
        DE_V_INHERIT,                   /* speed */
        DE_V_INHERIT,                   /* rate_index */
        DE_V_INHERIT, DE_V_INHERIT,     /* p18, p19 */
        DE_V_INHERIT, DE_V_INHERIT,     /* p20, p21 */
        DE_V_INHERIT,                   /* voice_c */
        DE_V_INHERIT,                   /* gain */
        70,                             /* inton */
        DE_V_INHERIT                    /* aspir */
    },
    TEXTASSIST("Karsten", TV_TA_KIT),
    TEXTASSIST("Hans", TV_TA_HARRY),
    TEXTASSIST("Jonas", TV_TA_JOHNNY),
    TEXTASSIST("Rita", TV_TA_RITA),
    TEXTASSIST("Timo", TV_TA_TIMMY),
    TEXTASSIST("Wendy", TV_TA_WENDY)
};

const int32_t de_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/* The voices a caller makes. */
static struct {
    DeVoiceDef def;
    TvCustom   is;
} g_custom[TV_CUSTOM_COUNT];

/* The definition for a voice above the stock ten, or NULL for one of them. */
static const DeVoiceDef *def_of(int32_t v)
{
    if (v >= TV_CUSTOM_FIRST && v < TV_CUSTOM_FIRST + TV_CUSTOM_COUNT &&
        g_custom[v - TV_CUSTOM_FIRST].is.defined)
        return &g_custom[v - TV_CUSTOM_FIRST].def;
    if (v < DE_STOCK_VOICES)
        return NULL;
    /* There is no such voice, and only a frame of a caller's can say there is. */
    if (v >= DE_STOCK_VOICES + de_extra_voice_count)
        return &g_extra_voices[0];
    return &g_extra_voices[v - DE_STOCK_VOICES];
}

const char *de_extra_voice_name(int32_t v)
{
    const DeVoiceDef *d = def_of(v);

    if (v >= DE_STOCK_VOICES + de_extra_voice_count)
        return NULL;
    return d ? d->name : NULL;
}

/*
 * The adjustment row: a copy of the base row with the columns the definition
 * overrides written over it.  The engine reads it every frame and never writes
 * to it.
 */
const int32_t *de_v_adjust(int32_t v)
{
    /* a row for each, since two of them can be speaking at once on two threads */
    static int32_t rows[sizeof g_extra_voices / sizeof g_extra_voices[0]][15];
    const DeVoiceDef *d = def_of(v);
    int32_t *row;
    int i;

    if (d == NULL)
        return &g_voice_adj[v * 15];
    if (d->name == NULL)
        return d->adjust;           /* which has the whole of its row */
    row = rows[d - g_extra_voices];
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

const TvOwn *de_v_own(int32_t v)
{
    const DeVoiceDef *d = def_of(v);

    return d == NULL ? NULL : &d->own;
}

int32_t de_v_base(int32_t v)
{
    const DeVoiceDef *d = def_of(v);

    return d == NULL ? v : d->base;
}

/* The pitch the contour is built on. */
int32_t de_v_contour(const StageCtx *st)
{
    const DeVoiceDef *d = def_of(st->voice);

    if (d == NULL || d->inton == DE_V_INHERIT || st->pitch == 0)
        return st->pitch;
    return (int32_t)g_voice_pitch[d->base];
}

/* And where a pitch in it comes to be, in the track's two hertz, between the limits
 * the 1997 engine's stage 2 holds every voice to; which are TextAssist's, too.  Set to
 * 0 is for a track that is not a contour but the pitch itself.  What TextAssist has
 * for a hundred hertz is what voice 0 says when set to 85 and its contour is level. */
int32_t de_v_pitched(int32_t v, int32_t set, int32_t track)
{
    const DeVoiceDef *d = def_of(v);
    int32_t of, hz;

    if (d == NULL || track == 0 || set <= 0)
        return track;
    if (d->inton == DE_V_INHERIT)
        return tv_custom_pitched(set, track, d->range);
    of = track * 2 * 8500 / (int32_t)g_voice_pitch[d->base];
    hz = (int32_t)((int64_t)set * (1000000 + d->inton * (of - 10000)) / 1000000);
    hz = tv_own_held(&d->own, d->pitch, set, hz);
    if (hz > 0x1f4)
        hz = 0x1f4;
    else if (hz < 0x32)
        hz = 0x32;
    return (hz + 1) >> 1;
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

/* The row to speak at, of the rate's (src/tv_rate.h). */
int32_t de_v_rate_row(int32_t v, int32_t row, int32_t wpm)
{
    return tv_rate_spoken_retimed(row, wpm, de_v_rate_index(v), de_v_speed(v));
}

/* ---- the ones a caller makes ----------------------------------------------- */

/* A definition that changes nothing. */
static void blank(DeVoiceDef *d)
{
    int i;

    for (i = 0; i < 15; i++)
        d->adjust[i] = DE_V_INHERIT;
    d->pitch = d->speed = d->rate_index = d->p18 = d->p19 = d->p20 = d->p21 =
        d->voice_c = d->gain = d->inton = d->aspir = DE_V_INHERIT;
}

#define TV_CUSTOM_FN(name)  de_v_##name
#define TV_CUSTOM_DEF       DeVoiceDef
#define TV_CUSTOM_INHERIT   DE_V_INHERIT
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
