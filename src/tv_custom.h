/*
 * Voices that a caller makes: tvtts_define_voice, for all five engines.
 *
 * One is a voice the library has, with some of its settings changed.  The settings are
 * those below, in whole numbers that mean the same in every engine, and one that is left
 * at what the voice has for it changes nothing: a voice made with none of them moved is
 * that voice, sample for sample.  docs/VOICES.md says what each one does.
 *
 * They are numbered from TV_CUSTOM_FIRST, past the library's own, as far as track 21 can
 * carry a number (TV_V_TRACK).  The 1997 engine speaks for three languages, and each has
 * TVTTS_CUSTOM_VOICES of these to itself; which are whose is in src/port/api.c.
 *
 * Each engine's voices.c includes this at the top for what is just below, and again at its
 * end, with TV_CUSTOM_PART set, for the functions.
 */
#ifndef TV_CUSTOM_H
#define TV_CUSTOM_H

#include "tv_common.h"

#define TV_CUSTOM_FIRST 19
#define TV_CUSTOM_COUNT 12          /* 19 to 30, which is the last there is */

/* The settings, in the order tvtts_voice_param_info has them (src/port/custom.c). */
enum {
    TV_P_PITCH,                     /* hertz */
    TV_P_INTONATION,                /* per cent */
    TV_P_HEAD,                      /* per cent of the size the voice has */
    TV_P_BREATH,                    /* hundredths of the voice that are noise */
    TV_P_ASPIRATION,                /* added to track 2 */
    TV_P_BRIGHTNESS,                /* the output's tilt */
    TV_P_FRICTION,                  /* per cent */
    TV_P_LOUDNESS,                  /* per cent */
    TV_P_PULSE,                     /* track 18: which of 32 glottal pulses */
    TV_P_OPEN,                      /* track 19: sixteenths of a period that it takes */
    TV_P_JITTER, TV_P_SHIMMER,      /* steps in the engine's tables of 16 */
    TV_P_F1, TV_P_F2, TV_P_F3, TV_P_F4,     /* per cent away from voice 0's */
    TV_P_F5,                        /* hertz */
    TV_P_B1, TV_P_B2, TV_P_B3,      /* per cent away from voice 0's */
    TV_P_B4, TV_P_B5,               /* hertz */
    TV_P_COUNT
};

/* What is kept of one beside the engine's own definition of a voice. */
typedef struct {
    int32_t defined;
    int32_t like;                   /* the voice it was made from */
    int32_t changed;                /* and it is not that voice */
    int32_t moved;                  /* its formants are not where that one has them */
    int32_t raised;                 /* they are higher, the third or the fourth */
    int32_t pulsed;                 /* its pulse is its own, and not the tracks' */
    int32_t value[TV_P_COUNT];      /* as they were given */
    int32_t hiss[15];               /* the row its friction goes by: see TV_P_FRICTION */
} TvCustom;

/* The fifth formant of the engines of 1995, which is a constant of each sample rate's and
 * not a voice's.  These are 11,025 Hz's; at 8,000 it is at 3850, and 300 wide.  A voice
 * that is left with these has whichever is the engine's. */
#define TV_CUSTOM_FIFTH    4380
#define TV_CUSTOM_FIFTH_BW 220

/* A percentage in a smaller or a larger head, which moves everything by the same. */
static inline int32_t tv_custom_percent(int32_t pct, int32_t head)
{
    if (head == 100)
        return pct;
    return ((100 + pct) * 100 + head / 2) / head - 100;
}

/* A pitch, in the track's two hertz, brought nearer to the one that is set or further
 * from it: the intonation of a voice whose contour is the engine's own. */
static inline int32_t tv_custom_pitched(int32_t set, int32_t track, int32_t pct)
{
    int32_t hz;

    if (pct == 0 || pct == 100)
        return track;
    hz = set + (track * 2 - set) * (pct < 0 ? 0 : pct) / 100;
    hz = hz > 0x1f4 ? 0x1f4 : hz < 0x32 ? 0x32 : hz;
    return (hz + 1) >> 1;
}

#endif /* TV_CUSTOM_H */

/*
 * The functions.  Before this, voices.c defines
 *
 *     TV_CUSTOM_FN(name)       es_v_##name, and so on
 *     TV_CUSTOM_DEF            the engine's type for a voice's definition
 *     TV_CUSTOM_INHERIT        what it has for a value that is the stock voice's
 *     TV_CUSTOM_STOCK          how many of those there are
 *     TV_CUSTOM_TILT(d)        where a definition keeps each of these
 *     TV_CUSTOM_FRIC(d), TV_CUSTOM_NOISE(d), TV_CUSTOM_F0_MIN(d), TV_CUSTOM_F0_MAX(d)
 *     TV_CUSTOM_NONE           what those are when they are not used: 0, or INHERIT
 *     TV_CUSTOM_SILENT         what TV_CUSTOM_FRIC is for no friction at all
 *     TV_CUSTOM_BLANK(d)       to leave everything to the stock voice
 *     TV_CUSTOM_OWN_FIFTH      in the engines of 1995, whose fifth formant is not in the
 *                              row and is in `own`
 *
 * and it has g_custom, whose `def` def_of() returns.
 */
#if defined(TV_CUSTOM_PART) && !defined(TV_CUSTOM_PART_DONE)
#define TV_CUSTOM_PART_DONE

/* The settings that are the first seven columns of a voice's row, the percentages. */
static const uint8_t custom_column[7] = {
    TV_P_F1, TV_P_B1, TV_P_F2, TV_P_B2, TV_P_F3, TV_P_B3, TV_P_F4
};

static int is_custom(int32_t v)
{
    return v >= TV_CUSTOM_FIRST && v < TV_CUSTOM_FIRST + TV_CUSTOM_COUNT &&
           g_custom[v - TV_CUSTOM_FIRST].is.defined;
}

int32_t TV_CUSTOM_FN(defined)(int32_t v)
{
    return is_custom(v);
}

int32_t TV_CUSTOM_FN(like)(int32_t v)
{
    return is_custom(v) ? g_custom[v - TV_CUSTOM_FIRST].is.like : v;
}

/* Whether a voice is one that a caller has changed.  It is then held to what the tables
 * and 16 bits have room for, where the original has a moment of something else in a voice
 * or two, which one with nothing changed has as well. */
int32_t TV_CUSTOM_FN(changed)(int32_t v)
{
    return is_custom(v) && g_custom[v - TV_CUSTOM_FIRST].is.changed;
}

/* Whether a voice is one of OpenTV's own whose formants can be where no stock voice has
 * them, and so need holding inside the tables. */
int32_t TV_CUSTOM_FN(moved)(int32_t v)
{
    if (is_custom(v))
        return g_custom[v - TV_CUSTOM_FIRST].is.moved;
    return def_of(v) != NULL;
}

/* Whether its third or fourth are so high that the fourth may be past the top of the band,
 * and is to be left out if it is. */
int32_t TV_CUSTOM_FN(raised)(int32_t v)
{
    if (is_custom(v))
        return g_custom[v - TV_CUSTOM_FIRST].is.raised;
    return def_of(v) != NULL && TV_CUSTOM_FN(adjust)(v)[6] > 0;
}

/* Whether a voice's glottal pulse is its row's.  In the engines of 1995 voice 0's is not:
 * it has what the tracks say, and so does one that is made from it with the same pulse. */
int32_t TV_CUSTOM_FN(pulsed)(int32_t v)
{
    return is_custom(v) ? g_custom[v - TV_CUSTOM_FIRST].is.pulsed : v != 0;
}

/* The row that a voice's friction goes by, if it has filters of its own for it. */
const int32_t *TV_CUSTOM_FN(hiss)(int32_t v)
{
    if (is_custom(v))
        return g_custom[v - TV_CUSTOM_FIRST].is.hiss;
    return TV_CUSTOM_FN(adjust)(TV_CUSTOM_FN(base)(v));
}

/* What a voice has for one of the settings. */
int32_t TV_CUSTOM_FN(value)(int32_t v, int32_t param)
{
    const TV_CUSTOM_DEF *d = def_of(v);
    const int32_t *row = TV_CUSTOM_FN(adjust)(v);

    if (is_custom(v))
        return g_custom[v - TV_CUSTOM_FIRST].is.value[param];
    switch (param) {
    case TV_P_PITCH:
        return TV_CUSTOM_FN(pitch)(v);
    case TV_P_INTONATION:
        return d == NULL || d->inton == TV_CUSTOM_INHERIT ? 100 : d->inton;
    case TV_P_BREATH:
        return d == NULL || TV_CUSTOM_NOISE(d) == TV_CUSTOM_NONE ? 0 : TV_CUSTOM_NOISE(d);
    case TV_P_ASPIRATION:
        return row[12];
    case TV_P_BRIGHTNESS:
#ifdef TV_CUSTOM_OWN_FIFTH
        return d == NULL ? 0 : TV_CUSTOM_TILT(d);
#else
        return TV_CUSTOM_FN(breath)(v);
#endif
    case TV_P_FRICTION:
        return d == NULL || TV_CUSTOM_FRIC(d) == TV_CUSTOM_NONE ? 100 : TV_CUSTOM_FRIC(d);
    case TV_P_LOUDNESS:
        return d == NULL || d->gain == TV_CUSTOM_INHERIT ? 100 : d->gain;
    case TV_P_PULSE:
        return row[13];
    case TV_P_OPEN:
        return row[14];
    case TV_P_JITTER:
        return row[10];
    case TV_P_SHIMMER:
        return row[11];
    case TV_P_F1: return row[0];
    case TV_P_B1: return row[1];
    case TV_P_F2: return row[2];
    case TV_P_B2: return row[3];
    case TV_P_F3: return row[4];
    case TV_P_B3: return row[5];
    case TV_P_F4: return row[6];
    case TV_P_B4: return row[7];
#ifdef TV_CUSTOM_OWN_FIFTH
    case TV_P_F5: return d == NULL || d->own.fifth == 0 ? TV_CUSTOM_FIFTH : d->own.fifth;
    case TV_P_B5: return d == NULL || d->own.fifth_bw == 0 ? TV_CUSTOM_FIFTH_BW : d->own.fifth_bw;
#else
    case TV_P_F5: return row[8];
    case TV_P_B5: return row[9];
#endif
    default:
        return 100;                 /* TV_P_HEAD, of the size it has */
    }
}

/*
 * Make voice `v` out of voice `like`, one the library has, and `x`, a value for each of the
 * settings, which src/port/custom.c has held to their ranges.  The original's tables are
 * not touched, and nor is a voice that is not being made.
 */
void TV_CUSTOM_FN(define)(int32_t v, int32_t like, const int32_t *x)
{
    const TV_CUSTOM_DEF *of = def_of(like);
    const int32_t *row = TV_CUSTOM_FN(adjust)(like), *hiss = TV_CUSTOM_FN(hiss)(like);
    TV_CUSTOM_DEF d;
    TvCustom is;
    int32_t was[TV_P_COUNT], same = 1, fifth, i;

    for (i = 0; i < TV_P_COUNT; i++)
        was[i] = TV_CUSTOM_FN(value)(like, i);
    memset(&is, 0, sizeof is);
    is.like = like;
    for (i = 0; i < TV_P_COUNT; i++) {
        is.value[i] = x[i];
        if (x[i] != was[i])
            is.changed = 1;
    }

    if (of != NULL) {
        d = *of;
    } else {
        /* every field is an int32_t between the base and the last of them */
        memset(&d, 0, sizeof d);
        TV_CUSTOM_BLANK(d);
        d.base = like;
    }
    d.name = NULL;

    /* A limit to the pitch is for the pitch it was given with. */
    if (TV_CUSTOM_F0_MIN(&d) != TV_CUSTOM_NONE && x[TV_P_PITCH] != was[TV_P_PITCH])
        TV_CUSTOM_F0_MIN(&d) = TV_CUSTOM_F0_MIN(&d) * x[TV_P_PITCH] / was[TV_P_PITCH];
    if (TV_CUSTOM_F0_MAX(&d) != TV_CUSTOM_NONE && x[TV_P_PITCH] != was[TV_P_PITCH])
        TV_CUSTOM_F0_MAX(&d) = TV_CUSTOM_F0_MAX(&d) * x[TV_P_PITCH] / was[TV_P_PITCH];
    d.pitch = x[TV_P_PITCH];
    /* A voice from TextAssist has its contour made at voice 0's pitch and moved; a stock
     * voice's is made at its own, and that one is only widened or narrowed. */
    if (d.inton != TV_CUSTOM_INHERIT)
        d.inton = x[TV_P_INTONATION];
    else
        d.range = x[TV_P_INTONATION] == 0 ? -1 : x[TV_P_INTONATION];

    memcpy(d.adjust, row, sizeof d.adjust);
    for (i = 0; i < 7; i++) {
        d.adjust[i] = tv_custom_percent(x[custom_column[i]], x[TV_P_HEAD]);
        if (d.adjust[i] != row[i])
            same = 0;
    }
    is.moved = !same || of != NULL;
    is.raised = TV_CUSTOM_FN(raised)(like) || d.adjust[4] > row[4] || d.adjust[6] > row[6];
    fifth = x[TV_P_HEAD] == 100 ? x[TV_P_F5] : x[TV_P_F5] * 100 / x[TV_P_HEAD];
    if (fifth > 6000)
        fifth = 6000;               /* past the top of the band, so left out */
    d.adjust[7] = x[TV_P_B4];
#ifdef TV_CUSTOM_OWN_FIFTH
    if (fifth != was[TV_P_F5] || x[TV_P_B5] != was[TV_P_B5]) {
        d.own.fifth = fifth;
        d.own.fifth_bw = x[TV_P_B5];
    }
#else
    d.adjust[8] = fifth;
    d.adjust[9] = x[TV_P_B5];
#endif
    for (i = TV_P_F5; i <= TV_P_B5; i++)
        if (x[i] != was[i])
            same = 0;
    d.adjust[10] = x[TV_P_JITTER];
    d.adjust[11] = x[TV_P_SHIMMER];
    d.adjust[12] = x[TV_P_ASPIRATION];
    d.adjust[13] = x[TV_P_PULSE];
    d.adjust[14] = x[TV_P_OPEN];
    is.pulsed = TV_CUSTOM_FN(pulsed)(like) || x[TV_P_PULSE] != was[TV_P_PULSE] ||
                x[TV_P_OPEN] != was[TV_P_OPEN];

    TV_CUSTOM_TILT(&d) = x[TV_P_BRIGHTNESS];
    TV_CUSTOM_NOISE(&d) = x[TV_P_BREATH];
    d.gain = x[TV_P_LOUDNESS];
    /* Friction stays in the formants of the voice this is made from.  Through formants
     * that have been moved it would be many times as loud (TvVoiceDef, in src/engine.h),
     * so that a larger or a smaller head would be mostly a matter of its s. */
    if (TV_CUSTOM_FRIC(&d) != TV_CUSTOM_NONE || !same || x[TV_P_FRICTION] != was[TV_P_FRICTION])
        TV_CUSTOM_FRIC(&d) = x[TV_P_FRICTION] != 0 ? x[TV_P_FRICTION] : TV_CUSTOM_SILENT;
    memcpy(is.hiss, of != NULL && TV_CUSTOM_FRIC(of) == TV_CUSTOM_NONE ? row : hiss,
           sizeof is.hiss);

    is.defined = 1;
    g_custom[v - TV_CUSTOM_FIRST].def = d;
    g_custom[v - TV_CUSTOM_FIRST].is = is;
}
#endif
