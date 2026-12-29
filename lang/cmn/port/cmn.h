/*
 * Mandarin, inside: text to syllables (cmn_text.c), syllables to the synthesizer's
 * frames (cmn_front.c), and the tables both read.
 *
 * There is no Mandarin TruVoice to decompile, so this is built from the literature, from
 * measurements of recorded speakers, and from Centigram's own engines where those are
 * silent.  Every number's source is in lang/cmn/research/sources.md.  tools/cmn_ref.py and
 * tools/cmn_proto.py are the same thing in Python, and tests/cmn_check.py holds the two to
 * each other.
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
    uint8_t n, kind, voiced, glide;
    struct { uint8_t el, alone; int8_t lou; } part[3];
} cmn_initial;

typedef struct {
    uint8_t n, coda, medial;
    struct { uint8_t el; double share; int8_t lou; int16_t at[3]; } part[6];
} cmn_final;

/* How long sounds are in a sentence, and where the pitch goes: what each thing adds.
 * lang/cmn/data/speech.txt says on whom it was measured, and in what units.  A place in the
 * word is from its start, then from its end, up to 2; tone 5 is no syllable. */
#define CMN_POINTS 7            /* of a final, at 5, 20 and so on to 95 in 100 */
typedef struct {
    int16_t i_mean, i_base[CMN_NINI], i_before[8][3], i_medial[8][5], i_place[4], i_word[3][3][2],
            i_tone[5][2], i_next[6], i_last[6];
    int16_t f_mean, f_base[CMN_NFIN], f_er, f_initial[8][3], f_after[9][3], f_place[2][4],
            f_word[3][3][2], f_tone[5][2], f_next[6], f_last[6];
    int16_t p_mean[CMN_POINTS], p_before[5][6][CMN_POINTS], p_after[5][6][CMN_POINTS],
            p_end[5][4][CMN_POINTS], p_start[16][CMN_POINTS], p_word[3][3][CMN_POINTS],
            p_voiced[2][5][CMN_POINTS], p_question[6];
} cmn_measured;

extern const cmn_measured cmn_m;
extern const cmn_element cmn_elements[CMN_NEL];
extern const cmn_initial cmn_initials[CMN_NINI];
extern const cmn_final   cmn_finals[CMN_NFIN], cmn_finals_r[CMN_NFIN], cmn_finals_spoken[CMN_NFIN];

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

/* Words in Latin letters: lang/cmn/data/latin.txt.  Phonemes are the English engine's.  A
 * vowel is a column of the cells, and a consonant a row; what is said after a vowel is a
 * syllable, or the suffix, or 0.  Lists end with a 0, and what is said with 0xffff. */
typedef struct { char ph; uint8_t col; uint16_t after; } cmn_vowel;
typedef struct { char ph, n; uint8_t col; } cmn_nasal;
typedef struct { char ph; uint8_t row; uint16_t alone; } cmn_consonant;
typedef struct { char ch, ph[8]; uint16_t says[4]; } cmn_letter;
typedef struct { char name[12]; uint16_t says[3]; } cmn_name;

extern const cmn_vowel     cmn_vowels[];
extern const cmn_nasal     cmn_nasals[];
extern const cmn_consonant cmn_consonants[];
extern const cmn_letter    cmn_letters[];
extern const cmn_name      cmn_names[];
extern const uint16_t      cmn_cells[][CMN_NCOL];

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

/* A syllable: initial * 512 + final * 8 + tone; the -r suffix; none.  In the place of a
 * final, CMN_BARE: an initial that is said without one. */
#define CMN_BARE   63u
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
void cmn_put(cmn_list *l, uint32_t item, uint32_t at);

/* What a character of punctuation is in the list, or 0. */
uint32_t cmn_punct(uint32_t c);

/* The English engine's phonemes for a word, ended by a 0; not 0 if there are none. */
typedef int (*cmn_say)(void *ctx, const uint32_t *word, size_t n, char *out, size_t room);

/* Letters and what is between them, with no Chinese in it: words and punctuation. */
void cmn_latin(const uint32_t *text, const uint32_t *at, size_t n, cmn_say say, void *ctx, cmn_list *out);

/* Characters in (code points, each with where it was), syllables out.  Without a `say` there
 * is nothing said of what is Latin. */
void cmn_analyse(const uint32_t *text, const uint32_t *at, size_t n, cmn_say say, void *ctx, cmn_list *out);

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
