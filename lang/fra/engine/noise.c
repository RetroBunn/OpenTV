/*
 * OpenTV: TVTTS_EXT_CONSONANTS, French consonants with as much noise as other engines give them.
 *
 * What makes an S or a T is noise, and most of that is over 4,000 Hz.  The noise goes through
 * six filters, and in the English, German, Italian and Spanish engines the one at the top has
 * the most of an S and a T.  The French tables have nothing there, and the last 1,500 Hz are
 * silent: an S is twenty decibels under the vowel beside it, where the others have it from level
 * to eight under.  They look like the levels of an engine for the telephone, which has
 * no sound up there to lose.  An F has less noise than theirs, and so has every stop.
 *
 * A P has none at all before a vowel or an L.  T and K are let go with a burst of noise and
 * a moment of breath, and stop.c has a case for every vowel that can come after a P that is,
 * but Stage2_Releases never asks for one.  It does with the flag on.
 *
 * The levels here are what gives each consonant the spectrum and the loudness that it has in
 * the other engines, by measurement; docs/FRENCH.md has them.  What the engine does with a
 * level for the sounds around it, which is in stop.c and fricative.c, is done to these too.
 */
#include "phone.h"

int tv_fr_ext_consonants = 0;

/* The level, and what goes through each filter from the second formant's to the top, and
 * past them all. */
typedef struct NoiseRow {
    char v;
    uint8_t level, band[6];
} NoiseRow;

static const NoiseRow NOISE[] = {
    { 'S', 60, {  0,  0,  0, 38, 82,  0 } },
    { 'Z', 56, {  0,  0,  0, 50, 82,  0 } },
    { 'F', 57, {  0,  0,  0,  0,  0, 70 } },
    { 'V', 50, { 40, 40, 40, 40, 40, 70 } },
    { 'C', 64, { 27, 71, 70, 68, 28,  0 } },
    { 'J', 56, { 27, 77, 76, 74, 64,  0 } },
    { 'T', 57, {  0, 63, 62, 70, 88,  0 } },
    { 'D', 55, {  0, 40, 50, 60, 78,  0 } },
    { 'K', 57, { 80, 24, 30, 90, 40, 31 } },
    { 'G', 55, { 55, 21, 30, 82, 37,  0 } },
    { 'P', 60, {  0,  0,  0, 34, 39, 71 } },
    { 'B', 50, {  0,  0,  0, 30, 30, 61 } },
};

static const NoiseRow *row_of(uint8_t v)
{
    int i;

    for (i = 0; i < (int)(sizeof NOISE / sizeof NOISE[0]); i++)
        if ((uint8_t)NOISE[i].v == v)
            return &NOISE[i];
    return NULL;
}

/* In place of what the table had, with whatever its neighbours have made of that.  A level
 * that they have turned off stays off. */
static void put(int32_t *tgt, int32_t had, int32_t ours)
{
    int32_t to = ours + *tgt - had;

    if (*tgt <= 0 && had > 0)
        return;
    *tgt = to < 0 ? 0 : to > 95 ? 95 : to;
}

void TV_THISCALL fr_noise(Engine *self)
{
    const NoiseRow *row;
    int i;

    if (!tv_fr_ext_consonants || (row = row_of(CUR)) == NULL || self->s3_target[1] <= 0)
        return;
    put(&self->s3_target[1], fr_noise_was(1, CUR), row->level);
    for (i = 0; i < 6; i++)
        put(&self->s3_target[3 + i], fr_noise_was(3 + i, CUR), row->band[i]);
}
