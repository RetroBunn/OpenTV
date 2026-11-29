/*
 * Load a phoneme's voice parameters into the track set.
 *
 * Everything here is a table read.  The variable at 0x1005c218 points at a
 * selector that turns a phoneme letter into a small id, and that id indexes
 * eight byte tables laid out 0x40 apart from 0x1005c220, one per track group,
 * each scaled the way that track wants it: x4 for track 9, x8 + 500 for 10,
 * x16 for 11 and 12, x2 for 13 to 15, and raw for track 0.
 *
 * Italian has fifty-eight phonemes where Spanish has forty-four: every letter
 * in both cases, and 3 @ | ~ and the space.  The selector gives them ids 0 to
 * 57 in four runs, and three thresholds between the runs gate the rest:
 *
 *    0..17   A E I O U and the lower-case letters that are the diphthongs
 *   18..28   3 @ o v | j l L W Y R
 *   29..51   the stops and fricatives
 *   52..57   M m N n ~ and the space
 *
 * Below 18 it fills s3_468 and trk_540.  At or above 29 it fills tracks 1 to
 * 8 from eight more tables reached through pointer variables, and below that
 * uses fixed values instead.  At or above 52 it derives track 16's level
 * rather than using 250.  Spanish's thresholds are 14, 23 and 39.
 *
 * Tracks 18 to 21 come from the voice rather than the phoneme, indexed by
 * stage_ctx[3].voice.
 *
 * This is Spanish's Stage3_LoadPhone with those numbers changed and four
 * things taken away.  Track 12 has no per-voice term added to it.  The loop
 * over the tracks does not clear trk_param[i][1].  Only track 21 is put into
 * mode 4 afterwards, not track 20 as well.  And the eight tables are not read
 * a second time for the phoneme that follows, so nothing here writes trk_55c.
 * One thing is added: the carry-over into s3_450 is also taken when the
 * current phoneme is 'u' or the control one is 'j'.
 *
 * No letter has 255 in Italian's selector, so the reach in front of every
 * table that five of Spanish's letters cause does not happen here.
 */
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];
/* the phoneme letter -> id selector, reached through a pointer variable */
/* @0x1005c218 */
extern const tv_ref g_1005c218p;

/* the eight per-track-group tables, 0x40 apart */
/* @0x1005c220 */
extern const uint8_t g_1005c220[64];
/* @0x1005c260 */
extern const uint8_t g_1005c260[64];
/* @0x1005c2a0 */
extern const uint8_t g_1005c2a0[64];
/* @0x1005c2e0 */
extern const uint8_t g_1005c2e0[64];
/* @0x1005c320 */
extern const uint8_t g_1005c320[64];
/* @0x1005c360 */
extern const uint8_t g_1005c360[64];
/* @0x1005c3a0 */
extern const uint8_t g_1005c3a0[64];
/* @0x1005c3e0 */
extern const uint8_t g_1005c3e0[64];

/* tracks 1 to 8, eight tables reached through pointer variables 0x28 apart */
/* @0x1005c618 */
extern const tv_ref g_1005c618;
/* @0x1005c640 */
extern const tv_ref g_1005c640;
/* @0x1005c668 */
extern const tv_ref g_1005c668;
/* @0x1005c690 */
extern const tv_ref g_1005c690;
/* @0x1005c6b8 */
extern const tv_ref g_1005c6b8;
/* @0x1005c6e0 */
extern const tv_ref g_1005c6e0;
/* @0x1005c708 */
extern const tv_ref g_1005c708;
/* @0x1005c730 */
extern const tv_ref g_1005c730;
/* track 16's, likewise */
/* @0x1005c7a8 */
extern const tv_ref g_1005c7a8;

/* the low-id extras: one entry for each id below 18, and the byte tables are
 * 0x18 apart */
/* @0x1005c5e0 */
extern const uint8_t g_1005c5e0[18];
/* @0x1005c508 */
extern const uint8_t g_1005c508[24];
/* @0x1005c520 */
extern const uint8_t g_1005c520[24];
/* @0x1005c538 */
extern const uint8_t g_1005c538[24];

/* two int32 tables indexed by the id, and one by the pair of s3_448/s3_44c */
/* @0x1005c550 */
extern const int32_t g_1005c550[18];
/* @0x1005c420 */
extern const int32_t g_1005c420[58];
/* @0x1005c748 */
extern const int32_t g_1005c748[16];
/* the shape every track starts from */
/* @0x1005c788 */
extern const uint8_t g_1005c788[22];

/* the four per-voice bytes, ten voices in sixteen bytes each */
/* @0x1004c700 */
extern const uint8_t g_1004c700[16];
/* @0x1004c710 */
extern const uint8_t g_1004c710[16];
/* @0x1004c720 */
extern const uint8_t g_1004c720[16];
/* @0x1004c730 */
extern const uint8_t g_1004c730[16];

static int32_t ph_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t ph_cls100(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x100);
}

/* @0x10018780 */
void TV_THISCALL Stage3_LoadPhone(Engine *self)
{
    const uint8_t *sel = TV_REF(uint8_t, g_1005c218p);
    Node *ctl = self->stage_ctx[3].ctl;
    Node *cur = self->stage_ctx[3].cur;
    int32_t voice;
    /* the current phoneme's id is taken unsigned, the control one signed */
    int32_t id_cur = sel[ph_cls0(cur->value)];
    int32_t id = (int8_t)sel[ph_cls0(ctl->value)];
    uint8_t f;
    int32_t i;

    if (id_cur >= 0x12 || cur->value == 'u' || ctl->value == 'j')
        self->s3_450 = self->s3_454;
    else
        self->s3_450 = g_1005c550[id_cur];
    self->s3_448 = self->s3_44c;
    self->s3_478 = 0x33;
    self->s3_454 = g_1005c420[id];
    self->s3_480 = 0x39;

    f = g_100546c8[ph_cls100(ctl->value)];
    if (f & 2)
        self->s3_44c = 0;
    else if (f & 1)
        self->s3_44c = 3;
    else
        self->s3_44c = (g_100546c8[ph_cls0(ctl->value)] & 2) ? 1 : 2;

    self->trk_param[9][6] = (int32_t)g_1005c220[id] << 2;
    self->trk_param[10][6] = ((int32_t)g_1005c260[id] << 3) + 0x1f4;
    self->trk_param[11][6] = (int32_t)g_1005c2a0[id] << 4;
    self->trk_param[12][6] = (int32_t)g_1005c2e0[id] << 4;
    self->trk_param[13][6] = (int32_t)g_1005c320[id] * 2;
    self->trk_param[14][6] = (int32_t)g_1005c360[id] * 2;
    self->trk_param[15][6] = (int32_t)g_1005c3a0[id] * 2;
    self->trk_param[0][6] = g_1005c3e0[id];
    self->trk_param[17][6] = (int32_t)self->stage_ctx[3].ctl->b15 * 2;
    voice = self->stage_ctx[3].voice;
    self->trk_param[18][6] = it_v_p18(voice);
    self->trk_param[19][6] = it_v_p19(voice);
    self->trk_param[20][6] = it_v_p20(voice);
    self->trk_param[21][6] = it_v_p21(voice);

    if (id >= 0x1d) {
        self->trk_param[1][6] = TV_REF(uint8_t, g_1005c618)[id];
        self->trk_param[2][6] = TV_REF(uint8_t, g_1005c640)[id];
        self->trk_param[3][6] = TV_REF(uint8_t, g_1005c668)[id];
        self->trk_param[4][6] = TV_REF(uint8_t, g_1005c690)[id];
        self->trk_param[5][6] = TV_REF(uint8_t, g_1005c6b8)[id];
        self->trk_param[6][6] = TV_REF(uint8_t, g_1005c6e0)[id];
        self->trk_param[7][6] = TV_REF(uint8_t, g_1005c708)[id];
        self->trk_param[8][6] = TV_REF(uint8_t, g_1005c730)[id];
    } else {
        self->trk_param[1][6] = 0;
        self->trk_param[2][6] = 0;
        self->trk_param[3][6] = 0x3c;
        self->trk_param[4][6] = 0x3c;
        self->trk_param[5][6] = 0x3c;
        self->trk_param[6][6] = 0x3c;
        self->trk_param[7][6] = 0x3c;
        self->trk_param[8][6] = 0;
    }

    if (id < 0x12) {
        self->s3_468 = g_1005c5e0[id];
        self->trk_540[0] = (int32_t)g_1005c508[id] << 2;
        self->trk_540[1] = ((int32_t)g_1005c520[id] << 3) + 0x1f4;
        self->trk_540[2] = (int32_t)g_1005c538[id] << 4;
    }

    if (id >= 0x34)
        self->trk_param[16][6] = (int32_t)TV_REF(uint8_t, g_1005c7a8)[id] * 4 + 0xc0;
    else
        self->trk_param[16][6] = 0xfa;

    for (i = 0; i < 22; i++) {
        self->trk_param[i][2] = g_1005c788[i];
        self->trk_param[i][0] = 7;
        self->trk_param[i][3] = (int32_t)self->stage_ctx[3].ctl->arg;
        self->trk_4e8[i] = g_1005c748[self->s3_448 * 4 + self->s3_44c];
    }

    self->trk_param[21][0] = 4;
}
