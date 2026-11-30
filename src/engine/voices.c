/*
 * Voices OpenTV adds, past the ten the DLL carries.
 *
 * Every per-voice table in the engine is read as TABLE[voice], and the voice
 * itself travels in the high nibble of track 21 (stage3.c ORs it in there), so
 * the encoding has always had room for sixteen voices while the tables have
 * held ten.  This file is what fills the gap: the accessors below answer from
 * the DLL's tables below TV_STOCK_VOICES and from the definitions here above
 * it, and every read site in the engine goes through them.
 *
 * For voices 0..9 an accessor is exactly the array subscript it replaced, so
 * the corpus is unaffected -- which is the point of doing it this way rather
 * than rewriting the tables.
 *
 * A definition gives only what it changes.  Everything left as TV_V_INHERIT
 * comes from the stock voice it is based on, so no table from the original
 * binary is copied into this file: a voice here is a description of how it
 * differs from one of Centigram's, which is also how the voices it is ported
 * from were described.
 */
#include "engine.h"

/* @0x100b5068 */ extern const int32_t  g_voice_adjust[];
/* @0x100b52c0 */ extern const int32_t  g_synth_breath[];
/* @0x100b52e8 */ extern const int32_t  g_voice_nasal_rate[];
/* @0x100b5310 */ extern const uint8_t  g_voice_p18[];
/* @0x100b5320 */ extern const uint8_t  g_voice_p19[];
/* @0x100b5330 */ extern const uint8_t  g_voice_p20[];
/* @0x100b5340 */ extern const uint8_t  g_voice_p21[];
/* @0x100b5350 */ extern const uint32_t g_voice_pitch[];
/* @0x100b5378 */ extern const uint32_t g_voice_rate_index[];
/* @0x100b53a0 */ extern const uint32_t g_voice_speed[];
/* @0x100b53c8 */ extern const int32_t  g_voice_f4[];
/* @0x100b5418 */ extern const int32_t  g_tab_5418[];
/* @0x100b53f0 */ extern const int32_t  g_voice_f4max[];
/* @0x100b5440 */ extern const int32_t  g_voice_pitch_scale[];

/*
 * Frank, a deep male voice, from MindMaker's TextAssist, put on this engine.
 *
 * TextAssist is a Centigram engine for its front end, which is this one's, and for its
 * sound a synthesiser of MindMaker's own: it takes the frames of voice 0, at that
 * voice's own pitch, and changes them to suit a voice, which is a text file of two
 * dozen parameters.  So what is here is Frank.tav in the terms this engine has for a
 * voice, against Bill.tav, which is Peter's; docs/VOICES.md has what each one does
 * there, how it was found, and how near this comes.
 *
 *     F0Def       100 ->  72     `pitch`, and it is in hertz
 *     IntonLevel  1.0 ->  0.7    `inton`: the contour is Peter's, at his pitch, and
 *                                moved, tv_v_contour and tv_v_pitched below
 *     HeadSize    1.0 ->  1.1    a longer tract: every formant and its bandwidth over
 *                                1.1, which is -9 in the seven columns
 *     Rich        0.5 ->  0.65   the glottal pulse, with a shape of Frank's own,
 *     Wave        ->  225 points Wave: here tracks 18 and 19, the kind of pulse and
 *                                how much of the period it is
 *     LBoost, HBoost             a shelf at 100 Hz and one at 3506: here the tilt of
 *                                the output, and two bandwidths
 *     Breath      0.0 ->  0.1    nothing: see below
 *     FricRate, Larynx, Smooth   nothing to do
 *
 * The first three are what they are.  The sources and the tilt were chosen by
 * measurement, as what brings the spectrum, frame by frame, nearest to TextAssist's
 * over some sentences, and then tried on others.
 *
 * Breath is how much of the voice is noise, and a tenth of it is little.  This engine
 * can hold its aspiration up under the voice (`aspir`), but from where it begins to be
 * heard it is already too much, and every bit of it took him further away.
 *
 * What cannot be had is his bass: the shelf is 20 dB at 100 Hz, where his pitch is,
 * and nothing in this engine reaches under the first formant.
 */
static const TvVoiceDef g_extra_voices[] = {
    {
        "Frank", 0,
        /*  F1%  B1%  F2%  B2%  F3%  B3%  F4% */
        {    -9,  -9,  -9,  -9,  -9,  -9,  -9,
             500,                   /*  7  fourth formant's bandwidth */
             TV_V_INHERIT,          /*  8  fifth formant, or where it stops */
             350,                   /*  9  and its bandwidth */
             TV_V_INHERIT,          /* 10  jitter depth */
             TV_V_INHERIT,          /* 11  shimmer depth */
             TV_V_INHERIT,          /* 12  added to track 2 */
             13,                    /* 13  track 18: the kind of pulse */
             6 },                   /* 14  track 19: how long it is open */
        72,                                     /* pitch: F0Def */
        TV_V_INHERIT,                           /* speed */
        TV_V_INHERIT,                           /* rate_index */
        -40,                                    /* breath: the output's tilt */
        TV_V_INHERIT,                           /* nasal_rate */
        TV_V_INHERIT,                           /* f4 */
        TV_V_INHERIT,                           /* f4max */
        TV_V_INHERIT,                           /* pitch_scale */
        TV_V_INHERIT, TV_V_INHERIT,             /* p18, p19 */
        TV_V_INHERIT, TV_V_INHERIT,             /* p20, p21 */
        TV_V_INHERIT,                           /* gain */
        70,                                     /* inton: IntonLevel */
        TV_V_INHERIT                            /* aspir */
    }
};

const int32_t tv_extra_voice_count =
    (int32_t)(sizeof g_extra_voices / sizeof g_extra_voices[0]);

/* The definition for a voice above the stock ten, or NULL for one of them. */
static const TvVoiceDef *def_of(int32_t v)
{
    if (v < TV_STOCK_VOICES || v >= TV_STOCK_VOICES + tv_extra_voice_count)
        return NULL;
    return &g_extra_voices[v - TV_STOCK_VOICES];
}

const char *tv_extra_voice_name(int32_t v)
{
    const TvVoiceDef *d = def_of(v);
    return d ? d->name : NULL;
}

/*
 * The adjustment row.  A voice of our own is a copy of its base row with the
 * columns it overrides written over it, built once here and handed back; the
 * engine reads it every frame and never writes to it.
 */
const int32_t *tv_v_adjust(int32_t v)
{
    static int32_t row[15];
    const TvVoiceDef *d = def_of(v);
    int i;

    if (d == NULL)
        return &g_voice_adjust[v * 15];
    for (i = 0; i < 15; i++)
        row[i] = d->adjust[i] == TV_V_INHERIT
                 ? g_voice_adjust[d->base * 15 + i]
                 : d->adjust[i];
    return row;
}

/*
 * A custom voice's source level.  The engine multiplies nothing by this for a
 * stock voice, so the path is exactly what it was.
 */
int32_t tv_v_gain(int32_t voice, int32_t v)
{
    const TvVoiceDef *d = def_of(voice);

    if (d == NULL || d->gain == TV_V_INHERIT || d->gain == 100)
        return v;
    return v * d->gain / 100;
}

/* Breathiness: the level aspiration is held at while the voice sounds.  A
 * stock voice is 0 and frame.c does nothing at all. */
int32_t tv_v_aspir(int32_t voice)
{
    const TvVoiceDef *d = def_of(voice);

    return (d == NULL || d->aspir == TV_V_INHERIT) ? 0 : d->aspir;
}

/* The pitch the contour is built on. */
int32_t tv_v_contour(const StageCtx *st)
{
    const TvVoiceDef *d = def_of(st->voice);

    if (d == NULL || d->inton == TV_V_INHERIT || st->pitch == 0)
        return st->pitch;
    return (int32_t)g_voice_pitch[d->base];
}

/* And where a pitch in it comes to be, in the track's two hertz, between the limits
 * stage 2 holds every voice to; which are TextAssist's, too.  Set to
 * 0 is for a track that is not a contour but the pitch itself.  What TextAssist has
 * for a hundred hertz is what voice 0 says when set to 85 and its contour is level. */
int32_t tv_v_pitched(int32_t v, int32_t set, int32_t track)
{
    const TvVoiceDef *d = def_of(v);
    int32_t of, hz;

    if (d == NULL || d->inton == TV_V_INHERIT || track == 0 || set <= 0)
        return track;
    of = track * 2 * 8500 / (int32_t)g_voice_pitch[d->base];
    hz = (int32_t)((int64_t)set * (1000000 + d->inton * (of - 10000)) / 1000000);
    if (hz > 0x1f4)
        hz = 0x1f4;
    else if (hz < 0x32)
        hz = 0x32;
    return (hz + 1) >> 1;
}

/* The row to speak at, of the rate's (src/tv_rate.h). */
int32_t tv_v_rate_row(int32_t v, int32_t row, int32_t wpm)
{
    return tv_rate_spoken(row, wpm, tv_v_rate_index(v), tv_v_speed(v));
}

/* What the voiced source is multiplied by. */
int32_t tv_v_level(int32_t v)
{
    const TvVoiceDef *d = def_of(v);

    return g_tab_5418[d != NULL ? d->base : v];
}

/* One scalar table each, so a read site stays as readable as the subscript
 * it replaced. */
#define TV_V_SCALAR(fn, field, table, type)                     \
    int32_t fn(int32_t v)                                       \
    {                                                           \
        const TvVoiceDef *d = def_of(v);                        \
        if (d != NULL && d->field != TV_V_INHERIT)              \
            return d->field;                                    \
        return (int32_t)(type)table[d ? d->base : v];           \
    }

TV_V_SCALAR(tv_v_pitch,       pitch,       g_voice_pitch,       uint32_t)
TV_V_SCALAR(tv_v_rate_index,  rate_index,  g_voice_rate_index,  uint32_t)
TV_V_SCALAR(tv_v_speed,       speed,       g_voice_speed,       uint32_t)
TV_V_SCALAR(tv_v_breath,      breath,      g_synth_breath,      int32_t)
TV_V_SCALAR(tv_v_nasal_rate,  nasal_rate,  g_voice_nasal_rate,  int32_t)
TV_V_SCALAR(tv_v_f4,          f4,          g_voice_f4,          int32_t)
TV_V_SCALAR(tv_v_f4max,       f4max,       g_voice_f4max,       int32_t)
TV_V_SCALAR(tv_v_pitch_scale, pitch_scale, g_voice_pitch_scale, int32_t)
TV_V_SCALAR(tv_v_p18,         p18,         g_voice_p18,         uint8_t)
TV_V_SCALAR(tv_v_p19,         p19,         g_voice_p19,         uint8_t)
TV_V_SCALAR(tv_v_p20,         p20,         g_voice_p20,         uint8_t)
TV_V_SCALAR(tv_v_p21,         p21,         g_voice_p21,         uint8_t)
