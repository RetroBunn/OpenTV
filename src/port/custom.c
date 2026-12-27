/*
 * What can be set of a voice, for tvtts_define_voice: each setting's name and range, in the
 * order of the enumeration in src/tv_custom.h, where what they do in an engine is.
 *
 * The ranges take in every voice the library has, and end where an engine's tables do.  The
 * keys are for a file or a program to know a setting by, so they do not change, and a new
 * setting goes on the end.
 */
#include <stddef.h>

#include "tvtts.h"
#include "tvtts_port.h"
#include "tv_custom.h"

static const tvtts_voice_param_info g_params[TV_P_COUNT] = {
    { "pitch",       "Pitch",                   "Pitch",    "Hz",  50,  500 },
    { "intonation",  "Intonation",              "Pitch",    "%",    0,  200 },

    { "head",        "Head size",               "Voice",    "%",   60,  150 },
    { "breathiness", "Breathiness",             "Voice",    "%",    0,  100 },
    { "aspiration",  "Aspiration",              "Voice",    "",     0,   30 },
    { "brightness",  "Brightness",              "Voice",    "",   -90,   90 },
    { "friction",    "Consonant noise",         "Voice",    "%",    0,  200 },
    { "loudness",    "Loudness",                "Voice",    "%",   25,  200 },

    { "pulse",       "Pulse shape",             "Vocal cords", "",  1,   24 },
    { "open",        "Pulse length",            "Vocal cords", "",  1,   16 },
    { "jitter",      "Pitch roughness",         "Vocal cords", "",  0,   15 },
    { "shimmer",     "Loudness roughness",      "Vocal cords", "",  0,   15 },

    { "f1",          "Formant 1 shift",         "Formants", "%",  -50,   50 },
    { "f2",          "Formant 2 shift",         "Formants", "%",  -50,   50 },
    { "f3",          "Formant 3 shift",         "Formants", "%",  -50,   50 },
    { "f4",          "Formant 4 shift",         "Formants", "%",  -50,   50 },
    { "f5",          "Formant 5 frequency",     "Formants", "Hz", 2500, 6000 },
    { "b1",          "Formant 1 width change",  "Formants", "%",  -50,  100 },
    { "b2",          "Formant 2 width change",  "Formants", "%",  -50,  100 },
    { "b3",          "Formant 3 width change",  "Formants", "%",  -50,  100 },
    { "b4",          "Formant 4 width",         "Formants", "Hz", 150,  716 },
    { "b5",          "Formant 5 width",         "Formants", "Hz", 100,  716 }
};

int TVTTS_CALL tvtts_voice_param_count(void)
{
    return TV_P_COUNT;
}

const tvtts_voice_param_info *TVTTS_CALL tvtts_voice_param(int param)
{
    return param >= 0 && param < TV_P_COUNT ? &g_params[param] : NULL;
}

int32_t tv_custom_within(int param, int32_t v)
{
    const tvtts_voice_param_info *p = &g_params[param];

    return v < p->min ? p->min : v > p->max ? p->max : v;
}
