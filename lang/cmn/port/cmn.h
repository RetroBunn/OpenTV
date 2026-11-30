/*
 * Mandarin, inside: text to syllables (cmn_text.c), syllables to the synthesiser's
 * frames (cmn_front.c), and the tables both read.
 *
 * There is no Mandarin TruVoice to decompile, so this is built from the literature, and
 * from Centigram's own engines where the literature is silent.  Every number's source is
 * in lang/cmn/research/sources.md.  tools/cmn_ref.py and tools/cmn_proto.py are the same
 * thing in Python, and tests/cmn_check.py holds the two to each other.
 */
#ifndef CMN_H
#define CMN_H

#include <stddef.h>
#include <stdint.h>

#include "cmn_tab.h"

/* ---- tables ---------------------------------------------------------------- */

enum { CMN_ALF, CMN_F1, CMN_F2, CMN_A2, CMN_F3, CMN_A3, CMN_AHF, CMN_V, CMN_NROW };
enum { CMN_H_NONE, CMN_H_S, CMN_H_SH, CMN_H_X, CMN_H_ASP, CMN_H_OTHER };   /* of noise */
enum { CMN_VOWEL, CMN_NASAL, CMN_S, CMN_SH, CMN_RETRO, CMN_ASP, CMN_SHUT };

typedef struct {
    int16_t tgt;
    int8_t  prop8;              /* in eighths */
    int16_t fc;
    uint8_t in, out;            /* frames inside the element, and into its neighbour */
} cmn_row;

typedef struct {
    uint8_t rank, kind, noisy;
    uint8_t noise[7];           /* tracks 1, 2, 3, 4, 5, 6 and 8 */
    cmn_row row[CMN_NROW];
} cmn_element;

typedef struct {
    uint8_t n;
    struct { uint8_t el, alone, running; int8_t lou; } part[3];
} cmn_initial;

typedef struct {
    uint8_t n;
    struct { uint8_t el; double share; int8_t lou; } part[6];
} cmn_final;

extern const cmn_element cmn_elements[CMN_NEL];
extern const cmn_initial cmn_initials[CMN_NINI];
extern const cmn_final   cmn_finals[CMN_NFIN], cmn_finals_r[CMN_NFIN];

/* Characters that numbers are said with, each list ended by 0. */
extern const uint16_t
    cmn_w_yao[], cmn_w_liang[], cmn_w_dig[], cmn_w_unit[], cmn_w_dian[], cmn_w_nian[], cmn_w_yue[],
    cmn_w_ri[], cmn_w_fen[], cmn_w_miao[], cmn_w_dao[], cmn_w_bi[], cmn_w_negative[], cmn_w_di[],
    cmn_w_pm[], cmn_w_am[], cmn_w_percent[], cmn_w_permille[], cmn_w_of[], cmn_w_celsius[],
    cmn_w_fahrenheit[], cmn_w_degree[], cmn_w_minus[], cmn_w_dollar[], cmn_w_yuan[], cmn_w_euro[],
    cmn_w_pound[], cmn_w_plus[], cmn_w_times[], cmn_w_over[], cmn_w_equals[], cmn_w_less[],
    cmn_w_more[], cmn_w_measure[];

typedef struct {
    const char name[5];
    uint16_t   says[5];
} cmn_unit;

typedef struct {
    char     name[7];
    uint16_t code;
} cmn_syllable;

extern const cmn_unit     cmn_units[];
extern const cmn_syllable cmn_pinyin[CMN_NPIN];

/* ---- text to syllables ------------------------------------------------------- */

/* A syllable said outright, as a character: this and its number. */
#define CMN_PUA 0xf0000u

/* Characters, each with where it was in the text. */
typedef struct {
    uint32_t *c, *at;
    size_t    n, cap;
    int       oom;
} cmn_run;

void cmn_run_add(cmn_run *r, uint32_t c, uint32_t at);
void cmn_run_free(cmn_run *r);
int  cmn_is_letter(uint32_t c);

/* Numbers into characters, and Pinyin with its tones into syllables.  Done twice it is
 * done once: there are no digits after it. */
void cmn_normalise(const uint32_t *text, const uint32_t *at, size_t n, cmn_run *out);

/* A syllable: initial * 512 + final * 8 + tone; the -r suffix; none. */
#define CMN_SUFFIX 0xfffeu
#define CMN_NONE   0xffffu
/* What else there can be in a list of them.  A tone is never above 4, so 5 and 6 are
 * free, and an initial never 127. */
#define CMN_WORD   0xfff0u      /* the end of a word */
#define CMN_PUNCT  0xff00u      /* | the character: the end of a phrase */
#define CMN_IS_PUNCT(c) (((c) & 0xff80u) == CMN_PUNCT)

/* Where something came from in the text, for marks: an offset for every item. */
typedef struct {
    uint16_t *item;
    uint32_t *at;
    size_t    n, cap;
    int       oom;
} cmn_list;

void cmn_list_free(cmn_list *l);

/* Characters in (code points, each with where it was), syllables out. */
void cmn_analyse(const uint32_t *text, const uint32_t *at, size_t n, cmn_list *out);

/* ---- syllables to frames ------------------------------------------------------- */

#define CMN_TRACKS 22

typedef struct {
    uint8_t  *frame;            /* n * CMN_TRACKS */
    double   *hz;               /* the pitch of each, before it is rounded */
    uint32_t *at;               /* where in the text it is from */
    uint8_t  *hiss;             /* CMN_H_, of the noise in it */
    size_t    n, cap;
    int       oom;
} cmn_frames;

void cmn_frames_free(cmn_frames *f);

/*
 * `pitch` is what the thesis's speaker's pitch is multiplied by.  Phrases follow one
 * another with the pauses between them.  By itself it begins with a little silence and ends
 * with some; `how` is for what is part of something: joined to what is before it, joined to
 * what is after it, or with a pause after it as between any two phrases.
 */
enum { CMN_JOIN_BEFORE = 1, CMN_JOIN_AFTER = 2, CMN_PAUSE_AFTER = 4 };
#define CMN_COMMA 24            /* frames of silence */
#define CMN_STOP  36
#define CMN_LAST  8             /* after the last, when nothing is to come */
#define CMN_TAIL  8             /* and then, for what rings */
void cmn_build(const cmn_list *l, double pitch, int how, cmn_frames *out);

#endif
