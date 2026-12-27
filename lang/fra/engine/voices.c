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
 * which is what keeps the corpus byte-identical, unless TVTTS_EXT_SPEAKERS is on
 * and the voice is the American one of its number (g_american, below).
 *
 * The row the adjustment table is read with is track 21's high nibble, and
 * Phone_Draw ORs `st->voice << 4` into it, so the nibble *is* the voice
 * index.  Past fifteen it goes on in the low one (TV_V_TRACK, src/tv_common.h).
 */
#include "fr_engine.h"
#include "tv_custom.h"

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
 * Frank is a deep male voice of MindMaker's TextAssist, which spoke English; see
 * src/engine/voices.c and docs/VOICES.md for what he is there and how he was put on
 * the English engine.  This one takes the same fifteen columns, and Didier, its voice
 * 0, is the one he is based on, as there on Peter.  The engine has no tilt to its output
 * (there is no o_20e8), so here the pulse does all of what can be done.  With
 * TVTTS_EXT_SPEAKERS he has Frank's tilt as well, and all of Frank's other numbers: he is
 * the last of g_american, below.
 *
 * Francois, the French for Francis and the nearest thing to Frank, is one of
 * the DLL's own.
 */
/*
 * And the rest of TextAssist's voices, with what they are in src/tv_own.h, one set for all
 * four of these engines.  Here they have their French names.
 */
#define X FR_V_INHERIT
#define TEXTASSIST(name, who) TEXTASSIST_(name, who)
#define TEXTASSIST_(name, formants, width, pulse, open, pitch, gain, inton, ...)          \
    { name, 0, TV_OWN_ROW(formants, width, pulse, open), pitch, X, X, X, X, X, X, X, \
      gain, inton, X, { __VA_ARGS__ } }

static const FrVoiceDef g_extra_voices[] = {
    {
        "Fabrice", 0,                   /* based on Didier */
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             FR_V_INHERIT,          /*  7  fourth formant's bandwidth */
             FR_V_INHERIT,          /*  8  not read here */
             FR_V_INHERIT,          /*  9  nor this */
             FR_V_INHERIT,          /* 10  jitter depth */
             FR_V_INHERIT,          /* 11  shimmer depth */
             FR_V_INHERIT,          /* 12  added to track 2 */
             13,                    /* 13  track 18: the kind of pulse */
             6 },                   /* 14  track 19: how long it is open */
        72,                             /* pitch, in hertz */
        FR_V_INHERIT,                   /* speed */
        FR_V_INHERIT,                   /* rate_index */
        FR_V_INHERIT, FR_V_INHERIT,     /* p18, p19 */
        FR_V_INHERIT, FR_V_INHERIT,     /* p20, p21 */
        FR_V_INHERIT,                   /* voice_c */
        FR_V_INHERIT,                   /* gain */
        70,                             /* inton */
        FR_V_INHERIT                    /* aspir */
    },
    TEXTASSIST("S\xc3\xa9" "bastien", TV_TA_KIT),
    TEXTASSIST("Michel", TV_TA_HARRY),
    TEXTASSIST("Jeannot", TV_TA_JOHNNY),
    TEXTASSIST("Margot", TV_TA_RITA),
    TEXTASSIST("Timoth\xc3\xa9" "e", TV_TA_TIMMY),
    TEXTASSIST("Nadia", TV_TA_WENDY)
};

const int32_t fr_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/*
 * OpenTV: TVTTS_EXT_SPEAKERS, the ten of the DLL with the numbers of the American ones,
 * and Fabrice with Frank's, which are in src/engine/voices.c.
 *
 * The 1995 engines all have the block of voice tables that the 1997 engine has, in the same
 * order, and in German, Italian and Spanish what is in it is the American voices but for a
 * column or two.  French has its own numbers in it: eight of the ten rows differ, and all
 * ten pitches.  These are the rows of CGRM_EN.DLL (0x100b5068), with its pitches, speeds and
 * tilts.  The tilt, the output's `breath`, and the columns that say where the fifth formant
 * is and how wide are American in the French DLL too, but nothing in its engine reads them;
 * here they go the way of a voice of our own.
 *
 * What a table has the same for all ten, or the same in both engines, is left to the table.
 */
#define AMERICAN(v, pitch, speed, rate, tilt, fifth, width, ...)                          \
    { NULL, v, { __VA_ARGS__ }, pitch, speed, rate, X, X, X, X, X, X, X, X,               \
      { fifth, width, tilt, 0, 0, 0, 0 }, 0 }

static const FrVoiceDef g_american[FR_STOCK_VOICES + 1] = {
    /*      pitch  wpm row tilt  fifth formant    F1%  B1%  F2%  B2%  F3%  B3%  F4%  and the rest */
    AMERICAN(0,  85, 150, 13,   0, 3970, 200,    0,   0,   0,   0,   0,   0,   0, 300, 3970, 200,   0,   0,   0,  17,   8), /* Peter */
    AMERICAN(1,  50, 150, 13,   2, 5970, 200,   20,   9,   7,  10,  -4,  -4,   0, 400, 5970, 200,   1,   2,  15,  17,  10), /* Sidney */
    AMERICAN(2, 125, 150, 13, -80, 4100, 280,   24,  12,  25,  13,  15,  14,   7, 290, 4100, 280,   1,   1,   7,  10,   9), /* Eager Eddie */
    AMERICAN(3,  73, 150, 13, -22, 3500, 230,  -18, -19, -25, -25, -22, -22, -18, 280, 3500, 230,   1,   1,   5,  11,  10), /* Deep Douglas */
    AMERICAN(4, 129, 150, 13,  11, 3770, 200,  -30, -30, -24, -25, -29, -29, -25, 300, 3770, 200,   1,   1,   5,  16,  10), /* Biff */
    AMERICAN(5,  89, 120,  9, -42, 3800, 200,   -8,  -8,  -8,  -7,  -7,  -8,  -5, 300, 3800, 200,   5,   3,   6,  10,   9), /* Grandpa Amos */
    AMERICAN(6, 117, 150, 13,  26, 5970, 200,   24, -14,  12,   0,  10,   0,   0, 437, 5970, 200,   2,   2,   0,   4,   8), /* Melvin */
    AMERICAN(7, 203, 150, 13, -85, 3970, 200,   -8,   8,  -9,  10,  -8,  12,   0, 300, 3970, 200,   2,   2,  12,   5,  11), /* Alex */
    AMERICAN(8, 208, 150, 13, -85, 6000, 400,   32,  37,  36,  37,  25,  38,   8, 600, 6000, 400,   1,   1,  15,   4,  15), /* Wanda */
    AMERICAN(9, 152, 150, 13, -36, 4900, 500,   19,  19,  27,  14,  21,  18,   8, 586, 4900, 500,   1,   2,  13,   1,  14), /* Julia */
    { NULL, 0, { -9, -9, -9, -9, -9, -9, -9, 500, 3970, 350, 0, 0, 0, 13, 6 },
      72, X, X, X, X, X, X, X, X, 70, X, { 3970, 350, -40, 0, 0, 0, 0 }, 0 }         /* Frank */
};

/* On from the start in the library, whose voices can be asked about before there is an
 * engine to set it, and off where the C is held against the DLL. */
#if defined(TV_HOOK_BUILD)
int tv_fr_ext_speakers = 0;
#else
int tv_fr_ext_speakers = 1;
#endif

/* The voices a caller makes. */
static struct {
    FrVoiceDef def;
    TvCustom   is;
} g_custom[TV_CUSTOM_COUNT];

/* The definition for a voice above the stock ten, or NULL for one of them that has what the
 * DLL has for it. */
static const FrVoiceDef *def_of(int32_t v)
{
    if (v >= TV_CUSTOM_FIRST && v < TV_CUSTOM_FIRST + TV_CUSTOM_COUNT &&
        g_custom[v - TV_CUSTOM_FIRST].is.defined)
        return &g_custom[v - TV_CUSTOM_FIRST].def;
    if (tv_fr_ext_speakers && v >= 0 && v <= FR_STOCK_VOICES)
        return &g_american[v];
    if (v < FR_STOCK_VOICES)
        return NULL;
    /* There is no such voice, and only a frame of a caller's can say there is. */
    if (v >= FR_STOCK_VOICES + fr_extra_voice_count)
        return &g_extra_voices[0];
    return &g_extra_voices[v - FR_STOCK_VOICES];
}

const char *fr_extra_voice_name(int32_t v)
{
    if (v < FR_STOCK_VOICES || v >= FR_STOCK_VOICES + fr_extra_voice_count)
        return NULL;
    return g_extra_voices[v - FR_STOCK_VOICES].name;
}

/*
 * The adjustment row: a copy of the base row with the columns the definition
 * overrides written over it.  The engine reads it every frame and never writes
 * to it.
 */
const int32_t *fr_v_adjust(int32_t v)
{
    /* a row for each, since two of them can be speaking at once on two threads */
    static int32_t rows[sizeof g_extra_voices / sizeof g_extra_voices[0]][15];
    const FrVoiceDef *d = def_of(v);
    int32_t *row;
    int i;

    if (d == NULL)
        return &g_voice_adj[v * 15];
    if (d->name == NULL)
        return d->adjust;           /* which has the whole of its row */
    row = rows[d - g_extra_voices];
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

const TvOwn *fr_v_own(int32_t v)
{
    const FrVoiceDef *d = def_of(v);

    return d == NULL ? NULL : &d->own;
}

int32_t fr_v_base(int32_t v)
{
    const FrVoiceDef *d = def_of(v);

    return d == NULL ? v : d->base;
}

/* The pitch the contour is built on. */
int32_t fr_v_contour(const StageCtx *st)
{
    const FrVoiceDef *d = def_of(st->voice);

    if (d == NULL || d->inton == FR_V_INHERIT || st->pitch == 0)
        return st->pitch;
    return fr_v_pitch(d->base);
}

/* And where a pitch in it comes to be, in the track's two hertz, between the limits
 * the 1997 engine's stage 2 holds every voice to; which are TextAssist's, too.  Set to
 * 0 is for a track that is not a contour but the pitch itself.  What TextAssist has
 * for a hundred hertz is what voice 0 says when set to 85 and its contour is level. */
int32_t fr_v_pitched(int32_t v, int32_t set, int32_t track)
{
    const FrVoiceDef *d = def_of(v);
    int32_t of, hz;

    if (d == NULL || track == 0 || set <= 0)
        return track;
    if (d->inton == FR_V_INHERIT)
        return tv_custom_pitched(set, track, d->range);
    of = track * 2 * 8500 / fr_v_pitch(d->base);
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
int32_t fr_v_american(int32_t v)
{
    v = fr_v_like(v);
    return tv_fr_ext_speakers && v >= 0 && v <= FR_STOCK_VOICES;
}

/* One scalar table each, so a read site stays as readable as the subscript it
 * replaced.  What a voice does not say is what the one it is based on has. */
#define FR_V_SCALAR(fn, field, table, type)                     \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const FrVoiceDef *d = def_of(v);                        \
        if (d != NULL && d->field != FR_V_INHERIT)              \
            return d->field;                                    \
        if (d != NULL && d->base != v)                          \
            return fn(d->base);                                 \
        return (int32_t)(type)table[v];                         \
    }

FR_V_SCALAR(fr_v_pitch,      pitch,      g_voice_pitch,      int32_t)
FR_V_SCALAR(fr_v_rate_index, rate_index, g_voice_rate_index, int32_t)
FR_V_SCALAR(fr_v_speed,      speed,      g_voice_speed,      int32_t)
FR_V_SCALAR(fr_v_p18,        p18,        g_10058af8,         uint8_t)
FR_V_SCALAR(fr_v_p19,        p19,        g_10058b08,         uint8_t)
FR_V_SCALAR(fr_v_p20,        p20,        g_10058b18,         uint8_t)
FR_V_SCALAR(fr_v_p21,        p21,        g_10058b28,         uint8_t)
FR_V_SCALAR(fr_v_voice_c,    voice_c,    g_voice_c,          int32_t)

/* The row to speak at, of the rate's (src/tv_rate.h). */
int32_t fr_v_rate_row(int32_t v, int32_t row, int32_t wpm)
{
    return tv_rate_spoken_retimed(row, wpm, fr_v_rate_index(v), fr_v_speed(v));
}

/* ---- the ones a caller makes ----------------------------------------------- */

/* A definition that changes nothing. */
static void blank(FrVoiceDef *d)
{
    int i;

    for (i = 0; i < 15; i++)
        d->adjust[i] = FR_V_INHERIT;
    d->pitch = d->speed = d->rate_index = d->p18 = d->p19 = d->p20 = d->p21 =
        d->voice_c = d->gain = d->inton = d->aspir = FR_V_INHERIT;
}

#define TV_CUSTOM_FN(name)  fr_v_##name
#define TV_CUSTOM_DEF       FrVoiceDef
#define TV_CUSTOM_INHERIT   FR_V_INHERIT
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
