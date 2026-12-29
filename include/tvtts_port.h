/*
 * The inside of the library: what each language's port layer provides, and
 * what src/port/api.c calls.
 *
 * tvtts.h is the interface callers see, and it has one set of functions
 * whatever language a synth speaks.  Underneath, each language has its own
 * engine -- its own object layout, its own constant tables, its own
 * decompilation -- and so its own copy of the layer that owns one.  They are
 * not variants: CGRM_EN is the 1997 engine, CGRM_ES, CGRM_IT, CGRM_DE and CGRM_FR
 * are the 1995 ones, and they share no code here.
 *
 * So each language exports the same dozen entry points under its own prefix,
 * `en_`, `es_`, `it_`, `de_` and `fr_`, and api.c holds the public names and picks
 * by language.  A synth is an opaque `void *` across this boundary because the
 * structures have nothing in common but their purpose; the language that made one
 * is the only thing that may look inside it.
 *
 * Adding a language is adding a file like lang/spa/port/tvtts_es.c, a row in
 * api.c's table, and nothing else.
 */
#ifndef TVTTS_PORT_H
#define TVTTS_PORT_H

#include <stdint.h>

#include "tvtts.h"
#include "tv_top.h"

/*
 * OpenTV: `CamelCase` split into `Camel Case`, gated on TVTTS_EXT_CAMEL.
 * Returns the spaces wanted; with buf non-NULL it writes the result, which
 * needs len plus that many bytes.  See src/port/camel.c.
 */
size_t tv_camel_split(const char *t, size_t len, char *buf);

/*
 * TVTTS_EXT_WORDS: the spaces that do not break made plain ones, in place; and with commas, a
 * comma where one keeps the thousands of a number together.  See src/port/spaces.c.
 */
void tv_plain_spaces(char *t, size_t len, int commas);

/* One language's engine, as the dispatcher sees it.  Every function takes the
 * synth its own create returned. */
typedef struct {
    const char *code;                   /* "en", "es", "it", "de", "fr" */
    const char *name;                   /* "American English" */

    void       *(*create)(uint32_t sample_rate);
    void        (*destroy)(void *s);

    void        (*set_voice)(void *s, int voice);
    void        (*set_rate)(void *s, int wpm);
    void        (*set_pitch)(void *s, int pitch);
    void        (*set_volume)(void *s, uint32_t volume);
    int         (*get_voice)(const void *s);
    int         (*get_rate)(const void *s);
    int         (*get_pitch)(const void *s);

    /* The sample rate in hertz rather than as an index, because which indices
     * exist is the dispatcher's business and which rates an engine can be built
     * for is the engine's.  All of them have both, as it happens, but that is
     * the engine's answer to give and not the dispatcher's to assume. */
    uint32_t    (*get_rate_hz)(const void *s);
    int         (*set_rate_hz)(void *s, uint32_t hz);
    /* Where it makes the top of the wide-band rates, or NULL for nowhere. */
    void        (*set_top)(void *s, TvTop *w);

    void        (*set_compat)(void *s, int preformat, int textin,
                              int terminators);
    /* Before the first utterance only: the engine makes its tokenizer when the
     * synth is made, so this rebuilds it. */
    void        (*set_textin_mode)(void *s, int mode);

    int         (*voice_count)(void);
    const char *(*voice_name)(int voice);
    int         (*voice_rate)(int voice);
    int         (*voice_pitch)(int voice);
    /* How long the engine takes at a rate, against ten thousand at 150 words a
     * minute; see src/tv_rate.h. */
    int32_t     (*rate_time)(int wpm);

    int         (*speak_bytes)(void *s, const void *text, uint32_t len,
                               tvtts_callback cb, void *user);

    /* Which OpenTV extensions are on.  Process-wide rather than per-synth,
     * because the engines keep their stage 2 working state in globals, so one
     * synth was never independent of another here.  Each language takes the
     * whole mask and picks out what means anything to it. */
    void        (*set_extensions)(uint32_t mask);

    /* The voices a caller makes, src/tv_custom.h: whether there is one of this number,
     * what any voice has for a setting, and making one.  They take the engine's own
     * numbers, of which this language's are the ones from `custom` on. */
    int32_t     (*voice_defined)(int32_t voice);
    int32_t     (*voice_value)(int32_t voice, int32_t param);
    void        (*voice_define)(int32_t voice, int32_t like, const int32_t *values);
    int         custom;

    /* How speak_bytes wants its text: 0 for cp1252, which is what the decompiled
     * engines read, and 1 for UTF-8, which a language of another script has to. */
    int         utf8_text;
} tvtts_lang;

/* A value held to its setting's range, src/port/custom.c. */
int32_t tv_custom_within(int param, int32_t v);

/* Whether this synth's language reads UTF-8; src/port/api.c has the synth's structure. */
int tv_lang_utf8(const tvtts_synth *s);

/* A character in cp1252, or what is like it there, or '?'; src/port/tvtts.c. */
int tv_cp1252(uint32_t u);

/* English, src/port/tvtts.c. */
void       *en_create(uint32_t sample_rate);
void        en_destroy(void *s);
void        en_set_voice(void *s, int voice);
void        en_set_rate(void *s, int wpm);
void        en_set_pitch(void *s, int pitch);
void        en_set_volume(void *s, uint32_t volume);
int         en_get_voice(const void *s);
int         en_get_rate(const void *s);
int         en_get_pitch(const void *s);
uint32_t    en_get_rate_hz(const void *s);
int         en_set_rate_hz(void *s, uint32_t hz);
void        en_set_top(void *s, TvTop *w);
void        en_set_compat(void *s, int preformat, int textin, int terminators);
void        en_set_textin_mode(void *s, int mode);
void        en_set_extensions(uint32_t mask);
int         en_voice_count(void);
const char *en_voice_name(int voice);
int         en_voice_rate(int voice);
int         en_voice_pitch(int voice);
int32_t     en_rate_time(int wpm);
int         en_speak_bytes(void *s, const void *text, uint32_t len,
                           tvtts_callback cb, void *user);

int32_t     tv_v_defined(int32_t voice);
int32_t     tv_v_value(int32_t voice, int32_t param);
void        tv_v_define(int32_t voice, int32_t like, const int32_t *values);
/* How wide the tones of a voice are in Mandarin, per cent of what they are.  Only one that
 * a caller made with another intonation has them any different. */
int         en_voice_tones(int voice);
/* And the voice one of those was made from. */
int32_t     tv_v_like(int32_t voice);

/* Whether stage 3 aims at GB vowel targets (src/engine/gb.c). */
void        en_set_british(void *s, int on);

/*
 * General British: the same engine with stage 3's vowel targets re-aimed.
 * lang/eng/port/tvtts_engb.c, and src/engine/gb.c for the targets themselves.  All
 * but what makes one and what its voices are called is English's.
 */
void       *engb_create(uint32_t sample_rate);
int         engb_voice_count(void);
const char *engb_voice_name(int voice);

/*
 * What the engine would SAY for this text, in its own one-character phoneme
 * alphabet, behind tvtts_text_to_phonemes.  snprintf-style: the return is the
 * bytes wanted including the terminator, and `buf` may be NULL with cap 0 to
 * ask the size.  It gets the trace by synthesizing and discarding the audio,
 * so it ADVANCES the synthesizer it is given.
 */
int         en_text_to_phonemes(void *s, const char *text,
                                char *buf, uint32_t cap);

/*
 * English's frame entry point, behind tvtts_speak_frames: the layer below
 * stage 3, 22 parameter tracks per 10 ms frame, straight into the synthesizer.
 */
int         en_speak_frames(void *s, const uint8_t *frames, uint32_t n_frames,
                            tvtts_callback cb, void *user);

/*
 * The same at the synth's rate, for a language that makes frames: as much shorter or
 * longer than a hundredth of a second as the rate is faster or slower than 150 words a
 * minute (TVTTS_EXT_FINE; without it a frame is what it is).  The clock says how many
 * samples each is to have, from the first of the lead.  And what the volume comes to in
 * decibels, which frames are said without.
 */
#define TVTTS_FRAME_STATE 4
int         en_speak_frames_rate(void *s, const uint8_t *frames, const uint16_t *periods,
                                 uint32_t n_frames, tvtts_callback cb, void *user);
void        en_frame_clock_start(const void *s, int32_t *state);
int32_t     en_frame_clock(const void *s, int32_t *state);
int         en_volume_atten(const void *s);
uint32_t    en_get_volume(const void *s);

/* English's frames for a string of phonemes, behind tvtts_phonemes_to_frames. */
int         en_phonemes_to_frames(void *s, const char *phonemes,
                                  tvtts_frame_callback cb, void *user);

/*
 * Mandarin, lang/cmn/port/tvtts_cmn.c: an English synth with another way of speaking.
 */
int         zh_speak_bytes(void *s, const void *text, uint32_t len,
                           tvtts_callback cb, void *user);
int         zh_voice_count(void);
const char *zh_voice_name(int voice);

/* Spanish, lang/spa/port/tvtts_es.c. */
void       *es_create(uint32_t sample_rate);
void        es_destroy(void *s);
void        es_set_voice(void *s, int voice);
void        es_set_rate(void *s, int wpm);
void        es_set_pitch(void *s, int pitch);
void        es_set_volume(void *s, uint32_t volume);
int         es_get_voice(const void *s);
int         es_get_rate(const void *s);
int         es_get_pitch(const void *s);
uint32_t    es_get_rate_hz(const void *s);
int         es_set_rate_hz(void *s, uint32_t hz);
void        es_set_top(void *s, TvTop *w);
void        es_set_compat(void *s, int preformat, int textin, int terminators);
void        es_set_textin_mode(void *s, int mode);
void        es_set_extensions(uint32_t mask);
int         es_voice_count(void);
const char *es_voice_name(int voice);
int         es_voice_rate(int voice);
int         es_voice_pitch(int voice);
int32_t     es_rate_time(int wpm);
int         es_speak_bytes(void *s, const void *text, uint32_t len,
                           tvtts_callback cb, void *user);
int32_t     es_v_defined(int32_t voice);
int32_t     es_v_value(int32_t voice, int32_t param);
void        es_v_define(int32_t voice, int32_t like, const int32_t *values);

/* Italian, lang/ita/port/tvtts_it.c. */
void       *it_create(uint32_t sample_rate);
void        it_destroy(void *s);
void        it_set_voice(void *s, int voice);
void        it_set_rate(void *s, int wpm);
void        it_set_pitch(void *s, int pitch);
void        it_set_volume(void *s, uint32_t volume);
int         it_get_voice(const void *s);
int         it_get_rate(const void *s);
int         it_get_pitch(const void *s);
uint32_t    it_get_rate_hz(const void *s);
int         it_set_rate_hz(void *s, uint32_t hz);
void        it_set_top(void *s, TvTop *w);
void        it_set_compat(void *s, int preformat, int textin, int terminators);
void        it_set_textin_mode(void *s, int mode);
void        it_set_extensions(uint32_t mask);
int         it_voice_count(void);
const char *it_voice_name(int voice);
int         it_voice_rate(int voice);
int         it_voice_pitch(int voice);
int32_t     it_rate_time(int wpm);
int         it_speak_bytes(void *s, const void *text, uint32_t len,
                           tvtts_callback cb, void *user);
int32_t     it_v_defined(int32_t voice);
int32_t     it_v_value(int32_t voice, int32_t param);
void        it_v_define(int32_t voice, int32_t like, const int32_t *values);

/* German, lang/deu/port/tvtts_de.c. */
void       *de_create(uint32_t sample_rate);
void        de_destroy(void *s);
void        de_set_voice(void *s, int voice);
void        de_set_rate(void *s, int wpm);
void        de_set_pitch(void *s, int pitch);
void        de_set_volume(void *s, uint32_t volume);
int         de_get_voice(const void *s);
int         de_get_rate(const void *s);
int         de_get_pitch(const void *s);
uint32_t    de_get_rate_hz(const void *s);
int         de_set_rate_hz(void *s, uint32_t hz);
void        de_set_top(void *s, TvTop *w);
void        de_set_compat(void *s, int preformat, int textin, int terminators);
void        de_set_textin_mode(void *s, int mode);
void        de_set_extensions(uint32_t mask);
int         de_voice_count(void);
const char *de_voice_name(int voice);
int         de_voice_rate(int voice);
int         de_voice_pitch(int voice);
int32_t     de_rate_time(int wpm);
int         de_speak_bytes(void *s, const void *text, uint32_t len,
                           tvtts_callback cb, void *user);
int32_t     de_v_defined(int32_t voice);
int32_t     de_v_value(int32_t voice, int32_t param);
void        de_v_define(int32_t voice, int32_t like, const int32_t *values);

/* French, lang/fra/port/tvtts_fr.c. */
void       *fr_create(uint32_t sample_rate);
void        fr_destroy(void *s);
void        fr_set_voice(void *s, int voice);
void        fr_set_rate(void *s, int wpm);
void        fr_set_pitch(void *s, int pitch);
void        fr_set_volume(void *s, uint32_t volume);
int         fr_get_voice(const void *s);
int         fr_get_rate(const void *s);
int         fr_get_pitch(const void *s);
uint32_t    fr_get_rate_hz(const void *s);
int         fr_set_rate_hz(void *s, uint32_t hz);
void        fr_set_top(void *s, TvTop *w);
void        fr_set_compat(void *s, int preformat, int textin, int terminators);
void        fr_set_textin_mode(void *s, int mode);
void        fr_set_extensions(uint32_t mask);
int         fr_voice_count(void);
const char *fr_voice_name(int voice);
int         fr_voice_rate(int voice);
int         fr_voice_pitch(int voice);
int32_t     fr_rate_time(int wpm);
int         fr_speak_bytes(void *s, const void *text, uint32_t len,
                           tvtts_callback cb, void *user);
int32_t     fr_v_defined(int32_t voice);
int32_t     fr_v_value(int32_t voice, int32_t param);
void        fr_v_define(int32_t voice, int32_t like, const int32_t *values);

#endif
