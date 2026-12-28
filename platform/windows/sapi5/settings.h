/*
 * What a person has chosen for the SAPI voices: the sample rate, the voices they have
 * made and the words they have corrected.  OpenTV Settings (config.c) writes it and the
 * server (tvsapi.c) reads it, both through this file.
 *
 * It is kept in the registry under HKEY_CURRENT_USER\SOFTWARE\OpenTV, which the 32-bit
 * and the 64-bit server see alike, and which nobody needs to be an administrator to
 * change:
 *
 *   Changed          REG_DWORD, one more after every change, so that a program that is
 *                    already speaking can tell at a glance that there has been one
 *   SampleRate       REG_DWORD, in hertz
 *   NextVoice        REG_DWORD, the number the next voice gets.  No number is used
 *                    twice: a program may have kept one to choose the voice by
 *   Voices\<number>  Name and Base, "en:0", as the NVDA add-on keeps them, and a key
 *                    Settings with a REG_DWORD for each setting that is not the base's
 *   Dictionary       REG_MULTI_SZ, a line for each word: the language's code or "*",
 *                    the flags, the word and what to say, with tabs between them
 */
#ifndef TV_SETTINGS_H
#define TV_SETTINGS_H

#include <windows.h>
#include <stdint.h>

#include "tvtts.h"

#define TV_USER_KEY     L"SOFTWARE\\OpenTV"

#define TV_NAME_MAX     80      /* a voice's name, as in the NVDA add-on */
#define TV_WORD_MAX     80
#define TV_SAY_MAX      240
#define TV_VALUES_MAX   64      /* settings a voice can have; there are 22 */
#define TV_VOICES_MAX   1000
#define TV_WORDS_MAX    20000

#define TV_RATE_DEFAULT 1       /* 11025 Hz, as tvtts_set_sample_rate counts them */
#define TV_RATES        7

/* ---- the sample rate and the counter ------------------------------------- */

uint32_t tv_settings_changed(void);
int      tv_settings_rate(void);              /* 0 to TV_RATES - 1 */
LONG     tv_settings_put_rate(int which);     /* a Win32 error code, as below */

/* ---- voices -------------------------------------------------------------- */

typedef struct {
    int     number;                     /* its own, from 1; 0 for one not kept yet */
    int     like;                       /* the library's number for the base */
    WCHAR   name[TV_NAME_MAX + 1];
    int32_t values[TV_VALUES_MAX];      /* every setting, changed or not */
} TvCustom;

/* "en:0", which is how a voice of the library is kept anywhere, and back; -1 for one
 * this version does not have. */
void tv_base_of(int voice, char *out, int cap);
int  tv_voice_of_base(const char *base);
void tv_voice_defaults(int like, int32_t *values);

/* A name as it may be kept: nothing unprintable in it, and no more than one space at a
 * time.  0 if that leaves nothing. */
int  tv_clean_name(const WCHAR *in, WCHAR *out);

/* The numbers of the voices there are, in the order they were made.  A voice made from
 * one this version does not have is not among them, and is left where it is. */
int  tv_voices(int *numbers, int max);
int  tv_voice_read(int number, TvCustom *v);
LONG tv_voice_write(TvCustom *v);             /* gives v->number to a new one */
LONG tv_voice_delete(int number);

/* ---- the dictionary ------------------------------------------------------ */

#define TV_W_PHONEMES 1u        /* what to say is in the engine's phonemes */
#define TV_W_CASE     2u        /* only with these capitals */

typedef struct {
    char     lang[12];          /* "en"; "*" for every language */
    unsigned flags;
    WCHAR   *word;
    WCHAR   *say;
    WCHAR   *fold;              /* the word in small letters, to look for */
    int      len;
} TvWord;

typedef struct {
    TvWord *w;
    int     n;
    int     cap;
} TvDict;

int  tv_dict_load(TvDict *d);                 /* 0 if there was no memory for it */
LONG tv_dict_save(const TvDict *d);
void tv_dict_free(TvDict *d);
/* Put a word in at `at`, or at the end for -1.  Where it went, or -1, which is also the
 * answer to phonemes that are not. */
int  tv_dict_put(TvDict *d, int at, const char *lang, unsigned flags,
                 const WCHAR *word, const WCHAR *say);
void tv_dict_remove(TvDict *d, int at);

/* Whether a language's words can be given in phonemes: only the two Englishes'. */
int  tv_phonemes_in(const char *lang);
/* Whether these are phonemes, with their stress marks and punctuation, and nothing else.
 * The engine is not to be given anything else for them: a [ or a ) has stopped it, and
 * the program it was speaking for with it. */
int  tv_phonemes_ok(const WCHAR *say);
/* The one for this word in this language, or -1.  One that is only for the word in
 * certain capitals is not the same as one for any. */
int  tv_dict_find(const TvDict *d, const char *lang, unsigned flags, const WCHAR *word);

/*
 * The text as the dictionary has it, for the caller to free(), or NULL if there is
 * nothing in it to change.  A word is one on its own and not a part of another, and the
 * longest that fits is taken.  *phonemes is set if any of it is phonemes, which are
 * between ESC[1I and ESC[0I.
 */
WCHAR *tv_dict_apply(const TvDict *d, const char *lang, const WCHAR *text, ULONG n,
                     ULONG *out_n, int *phonemes);

/* ---- the languages that were installed ----------------------------------- */

/* The codes the installer wrote, "en de fr", from under `root`\`key`.  0 if it wrote
 * none, which is every language. */
int tv_languages_chosen(HKEY root, const WCHAR *key, WCHAR *list, DWORD cap);
int tv_language_listed(const WCHAR *list, const char *code);

#endif
