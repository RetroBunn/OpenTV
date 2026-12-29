/*
 * The public surface: tvtts.h over however many engines the library carries.
 *
 * TruVoice was five language DLLs, and the 1995 four are a different generation
 * from the 1997 English one -- different object layout, a third the code, their
 * own tables.  So each language OpenTV has decompiled is its own engine with its
 * own layer that owns one, and this file is the only place that knows there is
 * more than one of them.  Everything below the table is a switch on which
 * language a synth speaks.
 *
 * Voices are numbered across the languages -- English's first, then Spanish's,
 * and so on down the table -- so a caller that does not care about languages
 * can ask for a voice list and get all of them, with tvtts_voice_language to
 * say what each one speaks.  That also means a voice number keeps its meaning
 * when a language is added: a new one goes on the end.
 *
 * Adding a language is a row in the table below, a file like
 * lang/spa/port/tvtts_es.c, and nothing else.
 */
#include <stdlib.h>
#include <string.h>

#include "tvtts.h"
#include "tvtts_port.h"
#include "tv_custom.h"
#include "wide.h"

/*
 * What each language calls itself, for a person to read.  Centigram's own strings
 * say only "English TruVoice" and "Spanish TruVoice", which does not distinguish a
 * variety.  The LANGID in each DLL's version resource does -- 0x0409 is English
 * (United States), 0x040a Spanish (Spain), 0x0410 Italian (Italy), 0x0407 German
 * (Germany) and 0x040c French (France) -- but Spanish's is not what it speaks:
 * z, and c before e and i, are s, and ll is y, as in Latin America, and it says
 * casa and caza, and halla and haya, byte for byte alike.  Italian, German and
 * French are called that and no more, because there is no other one here to tell
 * any of them from.
 */
/* Where a language's own part of an engine's numbers for the voices a caller makes begins:
 * three languages have the engine of 1997 between them. */
#define CUSTOM_AT(n) (TV_CUSTOM_FIRST + (n) * TVTTS_CUSTOM_VOICES)

#define EN_LANG                                                               \
    { "en", "American English", en_create, en_destroy,                    \
      en_set_voice, en_set_rate, en_set_pitch, en_set_volume,                 \
      en_get_voice, en_get_rate, en_get_pitch,                                \
      en_get_rate_hz, en_set_rate_hz, en_set_top, en_set_compat, en_set_textin_mode,      \
      en_voice_count, en_voice_name, en_voice_rate, en_voice_pitch,           \
      en_rate_time, en_speak_bytes, en_set_extensions,                        \
      tv_v_defined, tv_v_value, tv_v_define, CUSTOM_AT(0) }

#define DE_LANG                                                               \
    { "de", "German", de_create, de_destroy,                             \
      de_set_voice, de_set_rate, de_set_pitch, de_set_volume,                 \
      de_get_voice, de_get_rate, de_get_pitch,                                \
      de_get_rate_hz, de_set_rate_hz, de_set_top, de_set_compat, de_set_textin_mode,      \
      de_voice_count, de_voice_name, de_voice_rate, de_voice_pitch,           \
      de_rate_time, de_speak_bytes, de_set_extensions,                        \
      de_v_defined, de_v_value, de_v_define, CUSTOM_AT(0) }

#define FR_LANG                                                               \
    { "fr", "French", fr_create, fr_destroy,                             \
      fr_set_voice, fr_set_rate, fr_set_pitch, fr_set_volume,                 \
      fr_get_voice, fr_get_rate, fr_get_pitch,                                \
      fr_get_rate_hz, fr_set_rate_hz, fr_set_top, fr_set_compat, fr_set_textin_mode,      \
      fr_voice_count, fr_voice_name, fr_voice_rate, fr_voice_pitch,           \
      fr_rate_time, fr_speak_bytes, fr_set_extensions,                        \
      fr_v_defined, fr_v_value, fr_v_define, CUSTOM_AT(0) }

#define ES_LANG                                                               \
    { "es", "Latin American Spanish", es_create, es_destroy,              \
      es_set_voice, es_set_rate, es_set_pitch, es_set_volume,                 \
      es_get_voice, es_get_rate, es_get_pitch,                                \
      es_get_rate_hz, es_set_rate_hz, es_set_top, es_set_compat, es_set_textin_mode,      \
      es_voice_count, es_voice_name, es_voice_rate, es_voice_pitch,           \
      es_rate_time, es_speak_bytes, es_set_extensions,                        \
      es_v_defined, es_v_value, es_v_define, CUSTOM_AT(0) }

#define IT_LANG                                                               \
    { "it", "Italian", it_create, it_destroy,                             \
      it_set_voice, it_set_rate, it_set_pitch, it_set_volume,                 \
      it_get_voice, it_get_rate, it_get_pitch,                                \
      it_get_rate_hz, it_set_rate_hz, it_set_top, it_set_compat, it_set_textin_mode,      \
      it_voice_count, it_voice_name, it_voice_rate, it_voice_pitch,           \
      it_rate_time, it_speak_bytes, it_set_extensions,                        \
      it_v_defined, it_v_value, it_v_define, CUSTOM_AT(0) }

/*
 * General British.  Not a front end of its own: the American one, with stage
 * 3 aiming at Cruttenden's GB vowel targets instead of Centigram's American
 * ones.  See lang/eng/port/tvtts_engb.c.
 */
#define ENGB_LANG                                                             \
    { "en-GB", "British English", engb_create, en_destroy,                  \
      en_set_voice, en_set_rate, en_set_pitch, en_set_volume,         \
      en_get_voice, en_get_rate, en_get_pitch,                          \
      en_get_rate_hz, en_set_rate_hz, en_set_top, en_set_compat,                    \
      en_set_textin_mode,                                                   \
      engb_voice_count, engb_voice_name, en_voice_rate, en_voice_pitch,   \
      en_rate_time, en_speak_bytes, en_set_extensions,                        \
      tv_v_defined, tv_v_value, tv_v_define, CUSTOM_AT(1) }

/*
 * Mandarin.  OpenTV's own, over the English engine's synthesizer, and an English synth
 * in everything but what it does with text.  See lang/cmn/port/tvtts_cmn.c.
 */
#define ZH_LANG                                                               \
    { "zh", "Mandarin Chinese", en_create, en_destroy,                      \
      en_set_voice, en_set_rate, en_set_pitch, en_set_volume,         \
      en_get_voice, en_get_rate, en_get_pitch,                          \
      en_get_rate_hz, en_set_rate_hz, en_set_top, en_set_compat,                    \
      en_set_textin_mode,                                                   \
      zh_voice_count, zh_voice_name, en_voice_rate, en_voice_pitch,     \
      en_rate_time, zh_speak_bytes, en_set_extensions,                        \
      tv_v_defined, tv_v_value, tv_v_define, CUSTOM_AT(2), 1 }

/* In voice order, which is the order SAPI 4 lists Centigram's own in -- American
 * English, German, French, Spanish, Italian -- and then what is not Centigram's.  Of
 * 119 voices, en is 0..16 (Peter..Wendy), de 17..33 (Dieter..Wendy), fr 34..50
 * (Didier..Nadia), es 51..67 (Pedro..Wendy), it 68..84 (Piero..Wendy) and en-GB
 * 85..101 (Nigel..Gwen), and zh 102..118 (Wei..Wen).  Note that tvtts_set_voice(s, 0) on a synth of
 * another language hands back Peter and switches the language to suit.
 *
 * Names are unique within a language and not between them: there is a Frank in
 * English and a Frank in German, who are the same voice, and a Rita in four.
 *
 * The numbers have moved before.  Japanese sat between Spanish and British until it
 * was shelved; until every Centigram language was in, each new one went on the end;
 * and a voice added to a language moves the languages after it.  No saved choice
 * depends on them -- the NVDA driver keys a voice by its language and its index within
 * it, and a SAPI token is named by voice and LCID, with the number inside it rewritten
 * whenever the server registers -- so nobody's voice moved with them.  A language of
 * OpenTV's own still goes on the end. */
static const tvtts_lang g_langs[] = {
    EN_LANG,
/*
 * A program that wants only the American engine can leave the others out of
 * its build -- -DTVTTS_NO_DE, -DTVTTS_NO_FR, -DTVTTS_NO_ES, -DTVTTS_NO_IT,
 * -DTVTTS_NO_ENGB -- and then has none of those engines to compile, nor their data
 * to lay out.  English cannot be left out: it is first, every other language is
 * numbered after it, and the phoneme and frame entry points are its own.  Leaving
 * one out moves those after it down, so the numbers above are this full library's,
 * not every build's.
 */
#ifndef TVTTS_NO_DE
    DE_LANG,
#endif
#ifndef TVTTS_NO_FR
    FR_LANG,
#endif
#ifndef TVTTS_NO_ES
    ES_LANG,
#endif
#ifndef TVTTS_NO_IT
    IT_LANG,
#endif
#ifndef TVTTS_NO_ENGB
    ENGB_LANG,
#endif
#ifndef TVTTS_NO_ZH
    ZH_LANG,
#endif
};

#define NLANGS ((int)(sizeof g_langs / sizeof g_langs[0]))

/*
 * The public synth: which language, and that language's own object.  The two
 * engines' synths have nothing in common but their purpose, so this holds one
 * as a void * and only its own language ever looks inside it.
 */
/* The silence before the first sound, and who the rest is for; see TVTTS_EXT_PROMPT. */
typedef struct {
    tvtts_callback cb;
    void          *user;
    int            waiting;     /* nothing has sounded yet */
    uint32_t       quiet;       /* how much silence there was, which nobody is given */
} tv_start;

struct tvtts_synth {
    const tvtts_lang *lang;
    void             *impl;
    /* kept here so a language change can carry them over */
    uint32_t          rate_hz, volume;
    int               preformat, textin, nuls, compat_set;
    int               textin_mode;
    tv_wide          *wide;     /* for a rate that no engine has: src/port/wide.c */
    tv_start          start;
    int               saying;
};

/* The rate an engine goes at for one of the synth's. */
static uint32_t engine_hz(uint32_t hz)
{
    return tv_wide_has(hz) ? 11025u : hz;
}

/* ---- extensions ---------------------------------------------------------- */

/*
 * Which OpenTV extensions are on, for every engine in the library.  Process-wide
 * rather than per-synth, like tvtts_add_lexicon: the engines keep their stage 2
 * working state in globals, so one synth was never independent of another here.
 *
 * Each language is handed the whole mask and picks out what means anything to
 * it.  A flag can be one language's alone -- TVTTS_EXT_PITCH does nothing to
 * English, which already clamps where it moves Spanish to -- and which is which
 * is the language's business rather than this file's.
 */
static uint32_t g_ext = TVTTS_EXT_DEFAULT;

void TVTTS_CALL tvtts_set_extensions(uint32_t mask)
{
    int i;

    g_ext = mask & TVTTS_EXT_ALL;
    for (i = 0; i < NLANGS; i++)
        g_langs[i].set_extensions(g_ext);
}

uint32_t TVTTS_CALL tvtts_get_extensions(void)
{
    return g_ext;
}

/* ---- languages and voices ------------------------------------------------ */

int TVTTS_CALL tvtts_language_count(void)
{
    return NLANGS;
}

const char *TVTTS_CALL tvtts_language(int index)
{
    return (index >= 0 && index < NLANGS) ? g_langs[index].code : NULL;
}

/*
 * The voices a caller makes are numbered from here, a language's after another's, well
 * past any that the library has.
 */
#define CUSTOM_VOICE 1000

/* The language a voice belongs to, and its index within that language. */
static const tvtts_lang *lang_of_voice(int voice, int *local)
{
    int i;

    if (voice < 0)
        return NULL;
    if (voice >= CUSTOM_VOICE) {
        voice -= CUSTOM_VOICE;
        i = voice / TVTTS_CUSTOM_VOICES;
        voice = voice % TVTTS_CUSTOM_VOICES;
        if (i >= NLANGS || !g_langs[i].voice_defined(g_langs[i].custom + voice))
            return NULL;
        if (local != NULL)
            *local = g_langs[i].custom + voice;
        return &g_langs[i];
    }
    for (i = 0; i < NLANGS; i++) {
        if (voice < g_langs[i].voice_count()) {
            if (local != NULL)
                *local = voice;
            return &g_langs[i];
        }
        voice -= g_langs[i].voice_count();
    }
    return NULL;
}

/* Where a language's voices start in the numbering. */
static int lang_base(const tvtts_lang *l)
{
    int i, base = 0;

    for (i = 0; i < NLANGS; i++) {
        if (&g_langs[i] == l)
            return base;
        base += g_langs[i].voice_count();
    }
    return 0;
}

static const tvtts_lang *lang_by_code(const char *code)
{
    int i;

    if (code == NULL)
        return NULL;
    for (i = 0; i < NLANGS; i++)
        if (strcmp(g_langs[i].code, code) == 0)
            return &g_langs[i];
    return NULL;
}

const char *TVTTS_CALL tvtts_language_name(const char *code)
{
    const tvtts_lang *l = lang_by_code(code);

    return l != NULL ? l->name : NULL;
}

const char *TVTTS_CALL tvtts_voice_language(int voice)
{
    const tvtts_lang *l = lang_of_voice(voice, NULL);

    return l != NULL ? l->code : NULL;
}

int TVTTS_CALL tvtts_voice_count(void)
{
    int i, n = 0;

    for (i = 0; i < NLANGS; i++)
        n += g_langs[i].voice_count();
    return n;
}

const char *TVTTS_CALL tvtts_voice_name(int voice)
{
    int local = 0;
    const tvtts_lang *l = lang_of_voice(voice, &local);

    return l != NULL && voice < CUSTOM_VOICE ? l->voice_name(local) : NULL;
}

int TVTTS_CALL tvtts_voice_rate(int voice)
{
    int local = 0;
    const tvtts_lang *l = lang_of_voice(voice, &local);

    return l != NULL ? l->voice_rate(local) : -1;
}

/*
 * Rates as speeds.  Words a minute are each engine's own idea of them: a third more
 * of them is anything from a fifth faster to a half, and what is a tenth faster in
 * one part of the range is nothing in another.  So a host with a slider asks for a
 * speed, in thousandths of the voice's own, and is told the rate that comes to.
 */
static int rate_limit(int high)
{
    uint32_t ext = tvtts_get_extensions();

    if (!(ext & TVTTS_EXT_RATE))
        return high ? TVTTS_RATE_MAX : TVTTS_RATE_MIN;
    if (!(ext & TVTTS_EXT_FINE))
        return high ? TVTTS_RATE_MAX_EXT : TVTTS_RATE_MIN;
    return high ? TVTTS_RATE_MAX_FINE : TVTTS_RATE_MIN_FINE;
}

int TVTTS_CALL tvtts_speed_of_rate(int voice, int wpm)
{
    int local;
    const tvtts_lang *l = lang_of_voice(voice, &local);
    int own;

    if (l == NULL)
        return -1;
    own = l->voice_rate(local);
    if (wpm < rate_limit(0))
        wpm = rate_limit(0);
    if (wpm > rate_limit(1))
        wpm = rate_limit(1);
    return (int)(((uint32_t)l->rate_time(own) * 1000u +
                  (uint32_t)l->rate_time(wpm) / 2u) / (uint32_t)l->rate_time(wpm));
}

int TVTTS_CALL tvtts_rate_of_speed(int voice, int permille)
{
    int local;
    const tvtts_lang *l = lang_of_voice(voice, &local);
    int own, lo = rate_limit(0), hi = rate_limit(1), w, best, off = -1;

    if (l == NULL)
        return -1;
    own = best = l->voice_rate(local);
    if (permille < 1)
        permille = 1;
    /* its own rate, and not another as fast, if that is what is asked for */
    if (permille == 1000)
        return own;
    for (w = lo; w <= hi; w++) {
        int s = tvtts_speed_of_rate(voice, w);
        int d = s > permille ? s - permille : permille - s;

        if (off < 0 || d < off) {
            off = d;
            best = w;
        }
    }
    return best;
}

int TVTTS_CALL tvtts_voice_pitch(int voice)
{
    int local = 0;
    const tvtts_lang *l = lang_of_voice(voice, &local);

    return l != NULL ? l->voice_pitch(local) : -1;
}

/* ---- voices a caller makes ------------------------------------------------ */

int TVTTS_CALL tvtts_get_voice_params(int voice, int32_t *values, int n)
{
    int local = 0, i;
    const tvtts_lang *l = lang_of_voice(voice, &local);

    if (l == NULL)
        return -1;
    for (i = 0; values != NULL && i < n && i < TV_P_COUNT; i++)
        values[i] = l->voice_value(local, i);
    return TV_P_COUNT;
}

int TVTTS_CALL tvtts_define_voice(int slot, int like, const int32_t *values, int n)
{
    int local = 0, i;
    const tvtts_lang *l = lang_of_voice(like, &local);
    int32_t x[TV_P_COUNT];

    if (l == NULL || like >= CUSTOM_VOICE || slot < 0 || slot >= TVTTS_CUSTOM_VOICES)
        return -1;
    for (i = 0; i < TV_P_COUNT; i++)
        x[i] = values != NULL && i < n ? tv_custom_within(i, values[i])
                                       : l->voice_value(local, i);
    l->voice_define(l->custom + slot, local, x);
    return CUSTOM_VOICE + (int)(l - g_langs) * TVTTS_CUSTOM_VOICES + slot;
}

/* ---- lifetime ------------------------------------------------------------ */

tvtts_synth *TVTTS_CALL tvtts_create_lang(uint32_t sample_rate, const char *lang)
{
    const tvtts_lang *l = lang_by_code(lang);
    tvtts_synth *s;

    if (l == NULL)
        return NULL;
    s = (tvtts_synth *)calloc(1, sizeof *s);
    if (s == NULL)
        return NULL;
    if (tv_wide_has(sample_rate)) {
        s->wide = tv_wide_new(sample_rate);
        if (s->wide == NULL) {
            free(s);
            return NULL;
        }
    }
    s->impl = l->create(engine_hz(sample_rate));
    if (s->impl == NULL) {
        tv_wide_free(s->wide);
        free(s);
        return NULL;
    }
    s->lang = l;
    l->set_top(s->impl, tv_wide_top(s->wide));
    s->rate_hz = sample_rate;
    s->volume = 0xffffu;
    s->preformat = 1;
    s->textin = 1;
    s->nuls = 2;
    return s;
}

tvtts_synth *TVTTS_CALL tvtts_create(uint32_t sample_rate)
{
    return tvtts_create_lang(sample_rate, g_langs[0].code);
}

void TVTTS_CALL tvtts_destroy(tvtts_synth *s)
{
    if (s == NULL)
        return;
    s->lang->destroy(s->impl);
    tv_wide_free(s->wide);
    free(s);
}

const char *TVTTS_CALL tvtts_get_language(const tvtts_synth *s)
{
    return s != NULL ? s->lang->code : NULL;
}

/*
 * Change language, which means building a new engine and throwing the old one
 * away: the two have nothing in common to carry over.  What does carry over is
 * what belongs to the caller rather than to the engine -- the sample rate, the
 * compatibility switches, and rate, pitch and volume where the new language can
 * take them.  The voice becomes that language's first, because a voice number
 * means nothing outside its own language.
 */
int TVTTS_CALL tvtts_set_language(tvtts_synth *s, const char *lang)
{
    const tvtts_lang *l = lang_by_code(lang);
    void *impl;
    int rate, pitch;

    if (s == NULL || l == NULL)
        return -1;
    if (l == s->lang)
        return 0;
    rate = s->lang->get_rate(s->impl);
    pitch = s->lang->get_pitch(s->impl);
    impl = l->create(engine_hz(s->rate_hz));
    if (impl == NULL) {
        /* the new language may not have this output rate; 11025 always works */
        impl = l->create(11025u);
        if (impl == NULL)
            return -1;
        s->rate_hz = 11025u;
    }
    s->lang->destroy(s->impl);
    s->lang = l;
    s->impl = impl;
    l->set_top(impl, tv_wide_top(s->wide));
    if (s->compat_set)
        l->set_compat(impl, s->preformat, s->textin, s->nuls);
    if (s->textin_mode != 0)
        l->set_textin_mode(impl, s->textin_mode);
    /* Rate, pitch and volume are the caller's numbers, so they are kept; the
     * engine's own default for the new voice would be a surprise to a caller that
     * had set them. */
    l->set_rate(impl, rate);
    l->set_pitch(impl, pitch);
    l->set_volume(impl, s->volume);
    return 0;
}

/* ---- settings ------------------------------------------------------------ */

/*
 * Setting a voice that belongs to another language switches to it.  That is the
 * whole of how a caller changes language if it would rather think in voices:
 * ask for voice 12 and the synth speaks Spanish.
 */
void TVTTS_CALL tvtts_set_voice(tvtts_synth *s, int voice)
{
    int local = 0;
    const tvtts_lang *l;

    if (s == NULL)
        return;
    l = lang_of_voice(voice, &local);
    if (l == NULL)
        return;
    if (l != s->lang && tvtts_set_language(s, l->code) != 0)
        return;
    s->lang->set_voice(s->impl, local);
}

void TVTTS_CALL tvtts_set_rate(tvtts_synth *s, int wpm)
{
    if (s != NULL)
        s->lang->set_rate(s->impl, wpm);
}

void TVTTS_CALL tvtts_set_pitch(tvtts_synth *s, int pitch)
{
    if (s != NULL)
        s->lang->set_pitch(s->impl, pitch);
}

void TVTTS_CALL tvtts_set_volume(tvtts_synth *s, uint32_t volume)
{
    if (s != NULL) {
        s->volume = volume;
        s->lang->set_volume(s->impl, volume);
    }
}

int TVTTS_CALL tvtts_get_voice(const tvtts_synth *s)
{
    int local;

    if (s == NULL)
        return -1;
    local = s->lang->get_voice(s->impl);
    if (local >= s->lang->custom)
        return CUSTOM_VOICE + (int)(s->lang - g_langs) * TVTTS_CUSTOM_VOICES + local - s->lang->custom;
    return lang_base(s->lang) + local;
}

int TVTTS_CALL tvtts_get_rate(const tvtts_synth *s)
{
    return s != NULL ? s->lang->get_rate(s->impl) : -1;
}

int TVTTS_CALL tvtts_get_pitch(const tvtts_synth *s)
{
    return s != NULL ? s->lang->get_pitch(s->impl) : -1;
}

void TVTTS_CALL tvtts_set_compat(tvtts_synth *s, int preformat, int textin,
                                 int terminators)
{
    if (s == NULL)
        return;
    s->preformat = preformat ? 1 : 0;
    s->textin = textin ? 1 : 0;
    s->nuls = terminators < 0 ? 0 : terminators;
    s->compat_set = 1;
    s->lang->set_compat(s->impl, preformat, textin, terminators);
}

void TVTTS_CALL tvtts_set_textin_mode(tvtts_synth *s, int mode)
{
    if (s == NULL)
        return;
    s->textin_mode = mode;
    s->lang->set_textin_mode(s->impl, mode);
}

/* ---- the output rate ----------------------------------------------------- */

/*
 * The original's two rates, 8 kHz and 11.025, each with the resonator tables it
 * shipped for them, and five that the wide-band filter makes of the second
 * (src/port/wide.c).  An engine still gets to refuse a rate, and the answer is
 * passed through rather than assumed here.
 */
#define NRATES 7
static const uint32_t g_sr_hz[NRATES] = {
    8000u, 11025u, 16000u, 22050u, 32000u, 44100u, 48000u
};

uint32_t TVTTS_CALL tvtts_sample_rate_hz(int which)
{
    return (which >= 0 && which < NRATES) ? g_sr_hz[which] : 0u;
}

int TVTTS_CALL tvtts_get_sample_rate(const tvtts_synth *s)
{
    uint32_t hz;
    int i;

    if (s == NULL)
        return -1;
    hz = s->wide != NULL ? s->rate_hz : s->lang->get_rate_hz(s->impl);
    for (i = 0; i < NRATES; i++)
        if (g_sr_hz[i] == hz)
            return i;
    return -1;
}

int TVTTS_CALL tvtts_set_sample_rate(tvtts_synth *s, int which)
{
    tv_wide *wide = NULL;
    uint32_t hz;
    int r;

    if (s == NULL || s->saying || which < 0 || which >= NRATES)
        return -1;
    hz = g_sr_hz[which];
    if (tv_wide_has(hz)) {
        wide = tv_wide_new(hz);
        if (wide == NULL)
            return -1;
    }
    r = s->lang->set_rate_hz(s->impl, engine_hz(hz));
    if (r != 0) {
        tv_wide_free(wide);
        return r;
    }
    s->lang->set_top(s->impl, tv_wide_top(wide));
    tv_wide_free(s->wide);
    s->wide = wide;
    s->rate_hz = hz;
    return 0;
}

/* Before anything is said: the filter hears it first, where there is one.  And after. */
static int heard(tvtts_synth *s, int r)
{
    s->saying = 0;
    return r;
}

static void listen(tvtts_synth *s, tvtts_callback *cb, void **user)
{
    s->saying = 1;
    if (s->wide == NULL)
        return;
    tv_wide_begin(s->wide, *cb, *user);
    *cb = tv_wide_event;
    *user = s->wide;
}

/* ---- the silence before the first sound ---------------------------------- */

/*
 * OpenTV: TVTTS_EXT_PROMPT.  Every engine begins with its synthesizer at rest, twelve
 * frames of it, and then with whatever silence comes before the first sound: that of a P or
 * a T, or the pause of a comma or a new line that the text begins with.  A caller that has
 * just been told to say something would play all of that first.  So nothing is handed over
 * until there is a sample that is not 0.
 *
 * It is the last stage, after the wide-band filter, so what the caller has is what it would
 * have had without its beginning, to the sample, at every rate.
 */
static int TVTTS_CALL start_event(const tvtts_event *e, void *user)
{
    tv_start *p = (tv_start *)user;
    tvtts_event x = *e;
    uint32_t i = 0;

    if (p->waiting && e->type == TVTTS_AUDIO) {
        while (i < e->count && e->samples[i] == 0)
            i++;
        p->quiet += i;
        if (i == e->count)
            return 0;
        p->waiting = 0;
        x.samples = e->samples + i;
        x.count = e->count - i;
    }
    /* a mark in the silence is where the sound will begin */
    x.sample_pos = p->waiting || e->sample_pos < p->quiet ? 0 : e->sample_pos - p->quiet;
    return p->cb(&x, p->user);
}

/* Whether a text has a pause before anything there is to say, which its writer put there. */
static int begins_with_pause(const uint8_t *t, uint32_t len)
{
    uint32_t i;

    for (i = 0; i < len; i++) {
        if (t[i] == 0x1b && i + 1 < len && t[i + 1] == '[') {
            uint32_t n = 0;

            for (i += 2; i < len && t[i] >= '0' && t[i] <= '9'; i++)
                n = n < 1000 ? n * 10 + (t[i] - '0') : n;
            if (i < len && t[i] == 's' && n > 49)       /* see tvtts_break_sequence */
                return 1;
        } else if (t[i] >= 0x80 || (t[i] >= '0' && t[i] <= '9') ||
                   (t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= 'a' && t[i] <= 'z')) {
            return 0;
        }
    }
    return 0;
}

static void start(tvtts_synth *s, const void *text, uint32_t len, tvtts_callback *cb,
                  void **user)
{
    tv_start *p = &s->start;

    /* (turned down all the way, it is all silence and takes its time as ever) */
    if (!(g_ext & TVTTS_EXT_PROMPT) || *cb == NULL || text == NULL || s->volume == 0
        || begins_with_pause((const uint8_t *)text, len))
        return;
    memset(p, 0, sizeof *p);
    p->cb = *cb;
    p->user = *user;
    p->waiting = 1;
    *cb = start_event;
    *user = p;
}

/* ---- synthesis ----------------------------------------------------------- */

int tv_lang_utf8(const tvtts_synth *s)
{
    return s != NULL && s->lang->utf8_text;
}

int TVTTS_CALL tvtts_speak_bytes(tvtts_synth *s, const void *text, uint32_t len,
                                 tvtts_callback cb, void *user)
{
    if (s == NULL)
        return -1;
    start(s, text, len, &cb, &user);
    listen(s, &cb, &user);
    return heard(s, s->lang->speak_bytes(s->impl, text, len, cb, user));
}

/*
 * The phoneme entry points are English's only.  They read the engine's own
 * phoneme alphabet, and the two engines do not share one -- the 1995 set has a
 * lowercase half for the diphthongs that English has no use for -- so a Spanish
 * one would be a separate piece of work rather than a dispatch.
 */
/*
 * The phoneme and frame entry points read this engine's own alphabet,
 * so they belong to the two rows that ARE this engine: American English and
 * General British, whose engine knows which of the two it is.
 */
static int en_row(const tvtts_synth *s)
{
    return s != NULL && (s->lang == &g_langs[0] || strcmp(s->lang->code, "en-GB") == 0);
}

int en_speak_phonemes(void *vs, const char *phonemes, tvtts_callback cb,
                      void *user);
int en_text_to_phonemes(void *vs, const char *text, char *buf, uint32_t cap);

int TVTTS_CALL tvtts_speak_phonemes(tvtts_synth *s, const char *phonemes,
                                    tvtts_callback cb, void *user)
{
    if (!en_row(s))
        return -1;
    listen(s, &cb, &user);
    return heard(s, en_speak_phonemes(s->impl, phonemes, cb, user));
}

int en_speak_frames(void *vs, const uint8_t *frames, uint32_t n_frames,
                    tvtts_callback cb, void *user);

int TVTTS_CALL tvtts_speak_frames(tvtts_synth *s, const uint8_t *frames,
                                  uint32_t n_frames,
                                  tvtts_callback cb, void *user)
{
    if (!en_row(s))
        return -1;
    listen(s, &cb, &user);
    return heard(s, en_speak_frames(s->impl, frames, n_frames, cb, user));
}

int en_speak_frames_periods(void *vs, const uint8_t *frames,
                            const uint16_t *periods, uint32_t n_frames,
                            tvtts_callback cb, void *user);

int TVTTS_CALL tvtts_speak_frames_periods(tvtts_synth *s, const uint8_t *frames,
                                          const uint16_t *periods,
                                          uint32_t n_frames,
                                          tvtts_callback cb, void *user)
{
    if (!en_row(s))
        return -1;
    listen(s, &cb, &user);
    return heard(s, en_speak_frames_periods(s->impl, frames, periods, n_frames, cb, user));
}

int TVTTS_CALL tvtts_phonemes_to_frames(tvtts_synth *s, const char *phonemes,
                                        tvtts_frame_callback cb, void *user)
{
    if (!en_row(s))
        return -1;
    return en_phonemes_to_frames(s->impl, phonemes, cb, user);
}

int TVTTS_CALL tvtts_text_to_phonemes(tvtts_synth *s, const char *text,
                                      char *buf, uint32_t cap)
{
    if (!en_row(s))
        return -1;
    return en_text_to_phonemes(s->impl, text, buf, cap);
}
