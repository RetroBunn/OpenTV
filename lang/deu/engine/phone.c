/*
 * Load a phoneme's levels into the track set.
 *
 * German has two selectors that turn a phoneme letter into a small number, and
 * two sets of tables behind them: one for the vowels, and one, by place of
 * articulation, for everything else.  Both are reached through pointer
 * variables.  Tracks 9 to 11 are the formants, scaled by 4, by 8 with 500
 * added, and by 16; 13 to 15 are their bandwidths, halved; the levels of 0 to
 * 8 start from one row for every phoneme and are set by the adjusters.
 */
#include "de_engine.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];
/* the vowels' selector, and the places' */
/* @0x100519fc */
extern const tv_ref g_100519fcp;
/* @0x10051840 */
extern const tv_ref g_1005efd0p;

/* what tracks 0 to 8 start at; the shape every track starts from */
/* @0x10051cb0 */
extern const uint8_t g_10051cb0[16];
/* @0x10051cc0 */
extern const uint8_t g_10051cc0[22];
/* how far the transition is this phoneme's, by the pair of s3_448 and s3_44c */
/* @0x10051b20 */
extern const int32_t g_10051b20[16];

/* by vowel: two transition lengths, then tracks 9, 10, 11, 13, 14 and 15 */
/* @0x10051a00 */
extern const int32_t g_10051a00[30];
/* @0x10051a78 */
extern const int32_t g_10051a78[30];
/* @0x10051b90 */
extern const uint8_t g_10051b90[32];
/* @0x10051bb0 */
extern const uint8_t g_10051bb0[32];
/* @0x10051bd0 */
extern const uint8_t g_10051bd0[32];
/* @0x10051bf0 */
extern const uint8_t g_10051bf0[32];
/* @0x10051c10 */
extern const uint8_t g_10051c10[32];
/* @0x10051c30 */
extern const uint8_t g_10051c30[32];
/* where a diphthong ends up, and how long it takes */
/* @0x10051c50 */
extern const uint8_t g_10051c50[32];
/* @0x10051c70 */
extern const uint8_t g_10051c70[32];
/* @0x10051c90 */
extern const uint8_t g_10051c90[32];
/* @0x10051cf8 */
extern const uint8_t g_10051cf8[32];

/* the same by place */
/* @0x10051af0 */
extern const int32_t g_10051af0[8];
/* @0x10051b60 */
extern const uint8_t g_10051b60[8];
/* @0x10051b68 */
extern const uint8_t g_10051b68[8];
/* @0x10051b70 */
extern const uint8_t g_10051b70[8];
/* @0x10051b78 */
extern const uint8_t g_10051b78[8];
/* @0x10051b80 */
extern const uint8_t g_10051b80[8];
/* @0x10051b88 */
extern const uint8_t g_10051b88[8];

/* a vowel, and not a nasal one */
static int by_vowel(int32_t c)
{
    return (g_10048f08[c] & 2) && !(g_10048f08[c] & 0x10);
}

/*
 * Where a vowel has its first three formants, tracks 9 to 11, in hertz for a man's voice.
 *
 * OpenTV, TVTTS_EXT_VOWELS: the vowel of "schoen" has the second at 1300, which is most of the
 * way back to that of "schon".  Forty men who read aloud have it at 1500, and the third at
 * 2220.  Their other vowels are where the engine has them.  docs/GERMAN.md has the numbers.
 */
int tv_de_ext_vowels = 0;

int32_t tv_de_formant(int32_t track, int32_t c)
{
    int32_t id = (int8_t)TV_REF(uint8_t, g_100519fcp)[c];

    if (tv_de_ext_vowels && c == 'p' && track > 9)
        return track == 10 ? 1500 : 2224;
    return track == 9    ? (int32_t)g_10051b90[id] << 2
           : track == 10 ? ((int32_t)g_10051bb0[id] << 3) + 0x1f4
                         : (int32_t)g_10051bd0[id] << 4;
}

/* @0x10016b10 */
void TV_THISCALL Stage3_LoadPhone(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    const uint8_t *vowel = TV_REF(uint8_t, g_100519fcp);
    const uint8_t *place = TV_REF(uint8_t, g_1005efd0p);
    int32_t cc = (int32_t)(int8_t)st->ctl->value;
    int32_t cu = (int32_t)(int8_t)st->cur->value;
    int32_t sc = (int32_t)(int8_t)st->scan->value;
    int32_t t, id;
    uint8_t f = g_10048f08[cc | 0x100];

    self->s3_450 = self->s3_454;
    self->s3_478 = 0x33;
    self->s3_448 = self->s3_44c;
    self->s3_480 = 0x39;
    if (f & 2)
        self->s3_44c = 0;
    else if (f & 1)
        self->s3_44c = 3;
    else
        self->s3_44c = (g_10048f08[cc] & 2) ? 1 : 2;

    for (t = 0; t <= 8; t++)
        self->trk_param[t][6] = g_10051cb0[t];
    self->trk_param[12][6] = 0xe10;
    self->trk_param[16][6] = 0xdc;
    self->trk_param[17][6] = (int32_t)st->ctl->b15 * 2;
    self->trk_param[18][6] = de_v_p18(st->voice);
    self->trk_param[19][6] = de_v_p19(st->voice);
    self->trk_param[20][6] = de_v_p20(st->voice);
    self->trk_param[21][6] = de_v_p21(st->voice);
    for (t = 0; t < 22; t++) {
        int32_t *p = self->trk_param[t];

        p[2] = g_10051cc0[t];
        p[1] = g_10051cc0[t];
        p[5] = p[6];
        p[4] = p[6];
        p[0] = 7;
        p[3] = (int32_t)st->ctl->arg;
        self->trk_4e8[t] = g_10051b20[self->s3_448 * 4 + self->s3_44c];
    }
    self->trk_param[20][0] = 4;
    self->trk_param[21][0] = 4;

    if (g_10048f08[cu | 0x180] & 0x10)
        self->s3_450 = g_10051a78[vowel[cu]];
    if (by_vowel(cc)) {
        id = (int8_t)vowel[cc];
        self->s3_454 = g_10051a00[id];
        for (t = 9; t < 12; t++)
            self->trk_param[t][6] = tv_de_formant(t, cc);
        self->trk_param[13][6] = (int32_t)g_10051bf0[id] * 2;
        self->trk_param[14][6] = (int32_t)g_10051c10[id] * 2;
        self->trk_param[15][6] = (int32_t)g_10051c30[id] * 2;
    } else {
        id = (int8_t)place[cc];
        self->s3_454 = g_10051af0[id];
        self->trk_param[9][6] = (int32_t)g_10051b60[id] << 2;
        self->trk_param[10][6] = ((int32_t)g_10051b68[id] << 3) + 0x1f4;
        self->trk_param[11][6] = (int32_t)g_10051b70[id] << 4;
        self->trk_param[13][6] = (int32_t)g_10051b78[id] * 2;
        self->trk_param[14][6] = (int32_t)g_10051b80[id] * 2;
        self->trk_param[15][6] = (int32_t)g_10051b88[id] * 2;
    }
    if (by_vowel(sc)) {
        for (t = 9; t < 12; t++)
            self->trk_55c[t] = tv_de_formant(t, sc);
    } else {
        id = (int8_t)place[sc];
        self->trk_55c[9] = (int32_t)g_10051b60[id] << 2;
        self->trk_55c[10] = ((int32_t)g_10051b68[id] << 3) + 0x1f4;
        self->trk_55c[11] = (int32_t)g_10051b70[id] << 4;
        self->trk_55c[13] = (int32_t)g_10051b78[id] * 2;
        self->trk_55c[14] = (int32_t)g_10051b80[id] * 2;
        self->trk_55c[15] = (int32_t)g_10051b88[id] * 2;
    }
    if (g_10048f08[cc | 0x180] & 0x10) {
        id = (int8_t)vowel[cc];
        self->s3_468 = g_10051cf8[id];
        self->trk_540[0] = (int32_t)g_10051c50[id] << 2;
        self->trk_540[1] = ((int32_t)g_10051c70[id] << 3) + 0x1f4;
        self->trk_540[2] = (int32_t)g_10051c90[id] << 4;
    }
}
