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
 * index.  Past fifteen it goes on in the low one (TV_V_TRACK, src/tv_common.h).
 *
 * Italian has three tables by voice that Spanish does not, the percentages
 * stage 2 lengthens stressed vowels and clusters by.  They have ten entries
 * each and only the first two are not zero, so the last eight voices of the
 * DLL get no more than the least length wherever one applies; a voice of ours
 * takes its base's.
 */
#include "it_engine.h"
#include "tv_custom.h"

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
 * Frank is a deep male voice of MindMaker's TextAssist, which spoke English; see
 * src/engine/voices.c and docs/VOICES.md for what he is there and how he was put on
 * the English engine.  This one takes the same fifteen columns, and Piero, its voice
 * 0, is the one he is based on, as there on Peter.  It has no tilt to its output
 * (there is no o_20e8), so the pulse does all of what can be done.
 *
 * He is called Federico rather than Frank so that he is an Italian name among
 * Italian names, and so that he does not collide with Franco, which is what
 * this engine calls its Alex.
 */
/*
 * And the rest of TextAssist's voices, with what they are in src/tv_own.h, one set for all
 * four of these engines.  Here they have their Italian names.
 */
#define X IT_V_INHERIT
#define TEXTASSIST(name, who) TEXTASSIST_(name, who)
#define TEXTASSIST_(name, formants, width, pulse, open, pitch, gain, inton, ...)          \
    { name, 0, TV_OWN_ROW(formants, width, pulse, open), pitch, X, X, X, X, X, X, X, X, X, X, \
      gain, inton, X, { __VA_ARGS__ } }

static const ItVoiceDef g_extra_voices[] = {
    {
        "Federico", 0,                  /* based on Piero */
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             IT_V_INHERIT,          /*  7  fourth formant's bandwidth */
             IT_V_INHERIT,          /*  8  not read here */
             IT_V_INHERIT,          /*  9  nor this */
             IT_V_INHERIT,          /* 10  jitter depth */
             IT_V_INHERIT,          /* 11  shimmer depth */
             IT_V_INHERIT,          /* 12  added to track 2 */
             13,                    /* 13  track 18: the kind of pulse */
             6 },                   /* 14  track 19: how long it is open */
        72,                             /* pitch, in hertz */
        IT_V_INHERIT,                   /* speed */
        IT_V_INHERIT,                   /* rate_index */
        IT_V_INHERIT, IT_V_INHERIT,     /* p18, p19 */
        IT_V_INHERIT, IT_V_INHERIT,     /* p20, p21 */
        IT_V_INHERIT,                   /* voice_c */
        IT_V_INHERIT, IT_V_INHERIT, IT_V_INHERIT, /* len_a, len_b, len_c */
        IT_V_INHERIT,                   /* gain */
        70,                             /* inton */
        IT_V_INHERIT                    /* aspir */
    },
    TEXTASSIST("Rico", TV_TA_KIT),
    TEXTASSIST("Umberto", TV_TA_HARRY),
    TEXTASSIST("Gianni", TV_TA_JOHNNY),
    TEXTASSIST("Rita", TV_TA_RITA),
    TEXTASSIST("Timoteo", TV_TA_TIMMY),
    TEXTASSIST("Wendy", TV_TA_WENDY)
};

const int32_t it_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/*
 * OpenTV: TVTTS_EXT_SPEAKERS, the ten of the DLL with the numbers of the American ones,
 * and Federico with Frank's.  The numbers are in src/tv_own.h.
 *
 * The Italian DLL has the American voices under other names, with three numbers of its own:
 * the pulse of Enzo is open longer than Melvin's, Grazia has more breath than Wanda, and the
 * third formant of Licia is lower than Julia's.
 *
 * What a table has the same for all ten, or the same in both engines, is left to the table.
 */
#define AMERICAN(v, who) AMERICAN_(v, who)
#define AMERICAN_(v, pitch, speed, rate, tilt, fifth, width, ...)                         \
    { NULL, v, { __VA_ARGS__ }, pitch, speed, rate, X, X, X, X, X, X, X, X, X, X, X,      \
      { fifth, width, tilt, 0, 0, 0, 0 }, 0 }

static const ItVoiceDef g_american[IT_STOCK_VOICES + 1] = {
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
      72, X, X, X, X, X, X, X, X, X, X, X, 70, X, { 3970, 350, -40, 0, 0, 0, 0 }, 0 }         /* Frank */
};

/* On from the start in the library, whose voices can be asked about before there is an
 * engine to set it, and off where the C is held against the DLL. */
#if defined(TV_HOOK_BUILD)
int tv_it_ext_speakers = 0;
#else
int tv_it_ext_speakers = 1;
#endif

/* The voices a caller makes. */
static struct {
    ItVoiceDef def;
    TvCustom   is;
} g_custom[TV_CUSTOM_COUNT];

/* The definition for a voice above the stock ten, or NULL for one of them that has what the
 * DLL has for it. */
static const ItVoiceDef *def_of(int32_t v)
{
    if (v >= TV_CUSTOM_FIRST && v < TV_CUSTOM_FIRST + TV_CUSTOM_COUNT &&
        g_custom[v - TV_CUSTOM_FIRST].is.defined)
        return &g_custom[v - TV_CUSTOM_FIRST].def;
    if (tv_it_ext_speakers && v >= 0 && v <= IT_STOCK_VOICES)
        return &g_american[v];
    if (v < IT_STOCK_VOICES)
        return NULL;
    /* There is no such voice, and only a frame of a caller's can say there is. */
    if (v >= IT_STOCK_VOICES + it_extra_voice_count)
        return &g_extra_voices[0];
    return &g_extra_voices[v - IT_STOCK_VOICES];
}

const char *it_extra_voice_name(int32_t v)
{
    if (v < IT_STOCK_VOICES || v >= IT_STOCK_VOICES + it_extra_voice_count)
        return NULL;
    return g_extra_voices[v - IT_STOCK_VOICES].name;
}

/*
 * The adjustment row: a copy of the base row with the columns the definition
 * overrides written over it.  The engine reads it every frame and never writes
 * to it.
 */
const int32_t *it_v_adjust(int32_t v)
{
    /* a row for each, since two of them can be speaking at once on two threads */
    static int32_t rows[sizeof g_extra_voices / sizeof g_extra_voices[0]][15];
    const ItVoiceDef *d = def_of(v);
    int32_t *row;
    int i;

    if (d == NULL)
        return &g_voice_adj[v * 15];
    if (d->name == NULL)
        return d->adjust;           /* which has the whole of its row */
    row = rows[d - g_extra_voices];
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

const TvOwn *it_v_own(int32_t v)
{
    const ItVoiceDef *d = def_of(v);

    return d == NULL ? NULL : &d->own;
}

int32_t it_v_base(int32_t v)
{
    const ItVoiceDef *d = def_of(v);

    return d == NULL ? v : d->base;
}

/* The pitch the contour is built on. */
int32_t it_v_contour(const StageCtx *st)
{
    const ItVoiceDef *d = def_of(st->voice);

    if (d == NULL || d->inton == IT_V_INHERIT || st->pitch == 0)
        return st->pitch;
    return it_v_pitch(d->base);
}

/* And where a pitch in it comes to be, in the track's two hertz, between the limits
 * the 1997 engine's stage 2 holds every voice to; which are TextAssist's, too.  Set to
 * 0 is for a track that is not a contour but the pitch itself.  What TextAssist has
 * for a hundred hertz is what voice 0 says when set to 85 and its contour is level. */
int32_t it_v_pitched(int32_t v, int32_t set, int32_t track)
{
    const ItVoiceDef *d = def_of(v);
    int32_t of, hz;

    if (d == NULL || track == 0 || set <= 0)
        return track;
    if (d->inton == IT_V_INHERIT)
        return tv_custom_pitched(set, track, d->range);
    of = track * 2 * 8500 / it_v_pitch(d->base);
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
int32_t it_v_american(int32_t v)
{
    v = it_v_like(v);
    return tv_it_ext_speakers && v >= 0 && v <= IT_STOCK_VOICES;
}

/* One scalar table each, so a read site stays as readable as the subscript it
 * replaced. */
#define IT_V_SCALAR(fn, field, table, type)                     \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const ItVoiceDef *d = def_of(v);                        \
        if (d != NULL && d->field != IT_V_INHERIT)              \
            return d->field;                                    \
        if (d != NULL && d->base != v)                          \
            return fn(d->base);                                 \
        return (int32_t)(type)table[v];                         \
    }

IT_V_SCALAR(it_v_pitch,      pitch,      g_voice_pitch,      int32_t)
IT_V_SCALAR(it_v_rate_index, rate_index, g_voice_rate_index, int32_t)
IT_V_SCALAR(it_v_speed,      speed,      g_voice_speed,      int32_t)
IT_V_SCALAR(it_v_p18,        p18,        g_1004c700,         uint8_t)
IT_V_SCALAR(it_v_p19,        p19,        g_1004c710,         uint8_t)
IT_V_SCALAR(it_v_p20,        p20,        g_1004c720,         uint8_t)
IT_V_SCALAR(it_v_p21,        p21,        g_1004c730,         uint8_t)
IT_V_SCALAR(it_v_voice_c,    voice_c,    g_voice_c,          int32_t)

/*
 * Stage 2's three percentages.  They were filled in for Piero and Sergio, and are 0 for the
 * eight voices after them, from Giorgio to Licia.  A length is a least one and a percentage of
 * what is above that, so those eight say most consonants as short as they can be said, and the
 * vowel with the strongest stress too: a K is 30 ms where Piero's is 90.
 *
 * OpenTV, TVTTS_EXT_RHYTHM: a voice that has 0 has Piero's.
 */
int tv_it_ext_rhythm = 0;

#define IT_V_LENGTH(fn, field, table)                           \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const ItVoiceDef *d = def_of(v);                        \
        int32_t of = table[d ? d->base : v];                    \
        if (d != NULL && d->field != IT_V_INHERIT)              \
            return d->field;                                    \
        return of == 0 && tv_it_ext_rhythm ? table[0] : of;     \
    }

IT_V_LENGTH(it_v_len_a, len_a, g_len_voice_a)
IT_V_LENGTH(it_v_len_b, len_b, g_len_voice_b)
IT_V_LENGTH(it_v_len_c, len_c, g_len_voice_c)

/* The row to speak at, of the rate's (src/tv_rate.h). */
int32_t it_v_rate_row(int32_t v, int32_t row, int32_t wpm)
{
    return tv_rate_spoken_retimed(row, wpm, it_v_rate_index(v), it_v_speed(v));
}

/* ---- the ones a caller makes ----------------------------------------------- */

/* A definition that changes nothing. */
static void blank(ItVoiceDef *d)
{
    int i;

    for (i = 0; i < 15; i++)
        d->adjust[i] = IT_V_INHERIT;
    d->pitch = d->speed = d->rate_index = d->p18 = d->p19 = d->p20 = d->p21 =
        d->voice_c = d->len_a = d->len_b = d->len_c = d->gain = d->inton =
        d->aspir = IT_V_INHERIT;
}

#define TV_CUSTOM_FN(name)  it_v_##name
#define TV_CUSTOM_DEF       ItVoiceDef
#define TV_CUSTOM_INHERIT   IT_V_INHERIT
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
