/*
 * A phoneme's targets: what it wants of each track, and where that meets what the
 * one before left.
 *
 * Phone_Targets takes the targets and the transitions out of tables; the phoneme's
 * own function then says what its neighbours change (sonorant.c, vowel.c,
 * fricative.c, stop.c); and Phone_Join or Phone_JoinVoiced works out where the two
 * meet.  Then it is drawn.
 */
#include "phone.h"

/* @0x10055740 */
extern const uint8_t g_param_init[22];
/* @0x10055758 */
extern const uint8_t g_tone[16 * 22];
/* @0x10055850 */
extern const uint8_t g_tone_level[16];
/* Seventeen tables, one a track, of what each phoneme wants. */
/* @0x10055c58 */
extern const tv_ref g_phone_target[17];
/* A phoneme's place of articulation. */
/* @0x100558c8 */
extern const uint8_t g_phone_place[48];
/* What kind it is, of four. */
/* @0x100558f8 */
extern const uint8_t g_phone_class[48];
/* How long each track takes. */
/* @0x10055cb8 */
extern const uint8_t g_track_fwd[24];
/* Where two kinds meet, as a part of the way from the first. */
/* @0x10055ce0 */
extern const int32_t g_meet_frac[4][4];

static int32_t phone_target(Engine *self, int track, uint8_t v)
{
    int32_t hz = Synth_ScaleParam(track,
                            TV_REF(uint8_t, g_phone_target[track])[phone_index(v)]);

    return track >= 9 && track <= 12 ? fr_vowel_formant(track, v, hz) : hz;
}

/* OpenTV: what the table has for a phoneme's noise, for noise.c */
int32_t fr_noise_was(int track, uint8_t v)
{
    return Synth_ScaleParam(track, TV_REF(uint8_t, g_phone_target[track])[phone_index(v)]);
}

/*
 * What the phoneme wants, and how it is to be drawn if nothing about its neighbours
 * says otherwise.  For x, the formants are a quarter of the way on to the next
 * phoneme's.
 */
/* @0x100167a0 */
void TV_THISCALL Phone_Targets(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    Track *t = self->track;
    int32_t *tgt = self->s3_target;
    uint8_t v = CUR, k;
    int32_t frac, i;

    if (F80(v) & 4)
        return;
    for (i = 0; i <= 16; i++)
        tgt[i] = phone_target(self, i, v);
    tgt[20] = 0;
    tgt[17] = 2 * (int32_t)st->ctl->b15;
    tgt[21] = 0;
    tgt[18] = 17;
    tgt[19] = 8;
    if (v == 'x')
        for (i = 9; i <= 16; i++)
            tgt[i] = (phone_target(self, i, NEXT) + 3 * self->s3_level[i]) / 4;
    /* OpenTV: it begins on its own pitch, and not on that of every pause */
    if (st->ctl->tv_shout && PREV == ' ')
        self->s3_level[17] = tgt[17];
    self->s3_want[0] = tgt[9];
    self->s3_want[1] = tgt[10];
    self->s3_want[2] = tgt[11];
    self->s3_class0 = self->s3_class;
    self->s3_class = g_phone_class[phone_index(v)];
    frac = g_meet_frac[self->s3_class0 & 3][self->s3_class & 3];

    for (i = 0; i <= 8; i++) {
        t[i].shape = 0;
        t[i].fwd = g_track_fwd[i];
        t[i].frac = frac;
        t[i].mode = 0;
    }
    t[2].shape = 3;
    t[0].shape = 3;
    t[18].shape = 3;
    t[19].shape = 3;
    t[20].shape = 3;
    t[21].shape = 0;
    t[18].frac = 0x4010;
    t[19].frac = 0x4010;
    t[20].frac = 0x4010;
    t[21].frac = 0;
    for (i = 9; i <= 16; i++) {
        t[i].shape = 3;
        t[i].frac = frac;
        t[i].mode = 0;
    }
    switch (v) {
    case 'B': case 'D': case 'G': case 'K': case 'M': case 'N': case 'P':
    case 'T': case 'n': case '~':
        k = g_place_fwd[g_phone_place[phone_index(v)] & 7];
        fwds(t, 9, 8, k);
        t[9].fwd = (uint8_t)((k >> 1) + 1);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        fwds(t, 9, 8, 7);
        break;
    case 'x':
        fwds(t, 9, 8, 2);
        break;
    default:
        for (i = 9; i <= 16; i++)
            t[i].fwd = g_track_fwd[i];
        break;
    }
    t[17].frac = frac;
    t[17].shape = 3;
    t[17].mode = 0;
    if ((uint32_t)g_track_fwd[17] * 2 <= st->ctl->arg)
        t[17].fwd = (uint8_t)(st->ctl->arg >> 1);
    else
        t[17].fwd = g_track_fwd[17];
    if (g_track_fwd[17] >= st->d18->arg)
        t[17].back = g_track_fwd[17];
    else
        t[17].back = (uint8_t)st->d18->arg;
}

/* @0x1001b550 */
void TV_THISCALL Phone_Pause(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    for (i = 0; i < 22; i++)
        tgt[i] = Synth_ScaleParam(i, g_param_init[i]);
    /* OpenTV: stage 2 has said where the voice is going as it dies away, and here the
     * engine has it go to a hundred hertz, whoever's voice it is */
    if (self->stage_ctx[3].ctl->tv_shout)
        tgt[17] = 2 * self->stage_ctx[3].ctl->b15;
    self->s3_want[0] = tgt[9];
    self->s3_want[1] = tgt[10];
    t[17].mode = 1;
    t[17].frac = 0x67c8;
    self->s3_want[2] = tgt[11];
    switch (PREV) {
    case ' ':
        t[17].shape = 0;
        t[0].shape = 0;
        break;
    case '@': case 'A': case 'E': case 'I': case 'O': case 'Q': case 'U':
    case 'a': case 'b': case 'c': case 'd': case 'e': case 'i': case 'o':
    case 'q': case 'u': case 'w':
        fracs(t, 9, 4, 0x1338);
        /* fall through */
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        t[17].shape = 1;
        t[0].shape = 1;
        Pause_Breathe(self);
        t[13].delta = 100;
        t[13].mode = 6;
        t[13].early = 6;
        break;
    case 'B': case 'D':
        Locus_Stop(self);
        t[0].shape = 2;
        t[2].shape = 2;
        t[17].shape = 1;
        break;
    case 'C':
        t[17].shape = 0;
        t[0].shape = 0;
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'F': case 'S': case 'r':
        t[17].shape = 0;
        t[0].shape = 0;
        Locus_Fricative(self);
        break;
    case 'G':
        Locus_Stop(self);
        t[0].shape = 2;
        t[2].shape = 2;
        t[17].shape = 1;
        Pause_VelarLocus(self);
        break;
    case 'J':
        t[17].shape = 1;
        t[0].shape = 1;
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'K':
        Locus_Stop(self);
        t[2].shape = 2;
        Pause_VelarLocus(self);
        break;
    case 'M':
        Pause_AfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Pause_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'P': case 'T':
        Locus_Stop(self);
        t[2].shape = 2;
        break;
    case 'V': case 'Z':
        t[17].shape = 1;
        t[0].shape = 1;
        Locus_Fricative(self);
        break;
    case 'n':
        Pause_AfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = (lvl[10] + self->s3_want[1]) / 2;
        lvl[11] = (lvl[11] + self->s3_want[2]) / 2;
        break;
    case 'x':
        t[17].shape = 0;
        t[0].shape = 0;
        Pause_Breathe(self);
        t[9].frac = 0;
        t[10].frac = 0;
        t[11].frac = 0;
        break;
    case '~':
        Pause_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/*
 * What is not a phoneme: a tone, 0 to 9, or #, every track at rest.
 */
/* @0x1001b900 */
void TV_THISCALL Phone_Tone(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    Track *t = self->track;
    int32_t *tgt = self->s3_target;
    int i;

    self->s3_class0 = self->s3_class;
    self->s3_class = 0;
    for (i = 0; i < 22; i++) {
        t[i].mode = 0;
        t[i].shape = 4;
        t[i].fwd = 0;
        t[i].back = 0;
    }
    fracs(t, 9, 13, 0);
    if (CUR == '#') {
        for (i = 0; i < 22; i++)
            tgt[i] = Synth_ScaleParam(i, g_param_init[i]);
    } else {
        const uint8_t *row = &g_tone[(CUR - '0') * 22];
        uint8_t pitch = (uint8_t)(2 * st->ctl->b15), level = 0;
        int over = 0;

        if (row[9] == 0xff) {
            level = pitch;
            shapes(t, 0, 22, 5);
            over = level > 0xb4;
        }
        for (i = 0; i < 22; i++) {
            int32_t v = row[i];

            if (v == 0xff) {
                switch (i) {
                case 0: case 1:
                    v = 0x3c - st->volume_atten;
                    if (level != 0)
                        v -= g_tone_level[level >> 4];
                    break;
                case 9: case 10: case 11:
                    v = level;
                    over = level > 0xb4;
                    break;
                case 13: case 14: case 15:
                    if (over)
                        v = 0x2d;
                    break;
                case 17:
                    v = pitch;
                    break;
                default:
                    break;
                }
            }
            tgt[i] = Synth_ScaleParam(i, v);
        }
    }
    self->s3_want[0] = tgt[9];
    self->s3_want[1] = tgt[10];
    self->s3_want[2] = tgt[11];
}

/* ---- where two phonemes meet ------------------------------------------------ */

/* Not far below the louder of two, and not below half way. */
/* @0x1001a110 */
int32_t TV_CDECL Phone_Between(int32_t a, int32_t b, int32_t less)
{
    return larger(larger(a, b) - less, (a + b) / 2);
}

static void meet(Engine *self, int track)
{
    Track *t = &self->track[track];
    int32_t was = self->s3_level[track];

    t->from = was + Synth_MulQ15(self->s3_target[track] - was, t->frac);
    t->to = t->from;
}

/* @0x1001a140 */
void TV_THISCALL Phone_Meet(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    uint8_t v = CUR;
    int32_t i, less, breath;

    fr_noise(self);                     /* OpenTV */
    for (i = 9; i <= 11; i++) {
        meet(self, i);
        t[i].back = t[i].fwd;
    }
    if (!(F80(v) & 4)) {
        tgt[9] = self->s3_want[0];
        tgt[10] = larger(tgt[9] + 200, self->s3_want[1]);
        tgt[11] = larger(self->s3_want[2], self->s3_want[1] + 200);
        tgt[12] = larger(tgt[12], tgt[11] + 200);
    }
    for (i = 12; i <= 16; i++) {
        meet(self, i);
        t[i].back = t[i].fwd;
    }
    for (i = 18; i <= 21; i++) {
        meet(self, i);
        t[i].fwd = 2;
        t[i].back = 2;
    }
    meet(self, 17);
    if (!(F0(PREV) & 4)) {
        less = 6;
        breath = 6;
    } else {
        less = v == ' ' ? 15 : 9;
        breath = 0;
    }
    t[1].from = Phone_Between(tgt[1], lvl[1], less);
    t[1].to = t[1].from;
    t[1].back = t[1].fwd;
    t[2].from = Phone_Between(tgt[2], lvl[2], breath);
    t[2].to = t[2].from;
    t[2].back = t[2].fwd;
    t[0].from = Phone_Between(tgt[0], lvl[0], less);
    t[0].to = t[0].from;
    t[0].back = t[0].fwd;
    if (t[3].shape != 0) {
        for (i = 3; i <= 8; i++) {
            t[i].from = Phone_Between(tgt[i], lvl[i], 0);
            t[i].to = t[i].from;
            t[i].back = t[i].fwd;
        }
    }
}

/* Where a consonant, or a pause, meets what is before it.  `slow` gives the
 * formants three frames more. */
/* @0x1001a3b0 */
void TV_THISCALL Phone_Join(Engine *self, uint8_t slow)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target;
    int i;

    Phone_Meet(self);
    if (slow != 0) {
        fwd_more(t, 9, 8, 3);
        if (PREV == ' ')
            t[1].shape = 3;
    }
    switch (PREV) {
    case ' ':
        if (!(F80(CUR) & 4)) {
            for (i = 9; i < 17; i++) {
                t[i].shape = 3;
                t[i].fwd = 2;
            }
        }
        break;
    case '@': case 'A': case 'E': case 'I': case 'O':
    case 'Q': case 'U': case 'a': case 'b': case 'c':
    case 'd': case 'e': case 'i': case 'o': case 'q':
    case 'u': case 'w':
        backs(t, 9, 7, 2);
        t[0].back = 3;
        t[0].from = t[0].from - 6;
        t[0].to = t[0].from;
        break;
    case 'B': case 'D': case 'G':
        t[1].from = tgt[1];
        t[0].from = t[0].from - 6;
        t[0].to = t[0].from;
        break;
    case 'C': case 'F': case 'S': case 'r':
        back_more(t, 9, 8, 3);
        break;
    case 'J': case 'V': case 'Z':
        t[0].from = t[0].from - 6;
        t[0].to = t[0].from;
        back_more(t, 9, 8, 3);
        break;
    case 'K': case 'P': case 'T':
        if (CUR != 'r')
            t[1].from = tgt[1];
        break;
    case 'L':
        t[9].from += 50;
        t[10].from += 50;
        /* fall through */
    case 'M': case 'N': case 'R': case 'W': case 'Y':
    case 'h': case 'n': case '~':
        t[0].from = t[0].from - 6;
        t[0].to = t[0].from;
        break;
    default:
        break;
    }
    if (F80(PREV) & 4)
        shapes(t, 0, 22, 2);
}

/* The same for a vowel, a liquid or a nasal.  `nasal` leaves the level as it
 * is in front of a stop. */
/* @0x1001a630 */
void TV_THISCALL Phone_JoinVoiced(Engine *self, uint8_t nasal)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;

    Phone_Meet(self);
    switch (PREV) {
    case ' ':
        shapes(t, 9, 8, 3);
        if (CUR == 'R') {
            fwds(t, 9, 3, 5);
            t[1].fwd = 2;
            t[2].fwd = 2;
            t[0].back = 4;
            t[1].back = 3;
            if (F100(NEXT) & 2) {
                t[9].to = 600;
                t[9].from = 600;
                t[10].to = 1044;
                t[10].from = 1044;
                t[0].to = 43;
                t[0].from = 43;
                t[2].from = 28;
                t[11].to = 2960;
                t[11].from = 2960;
                t[1].to = 25;
                t[1].from = 25;
            }
        }
        break;
    case '@': case 'A': case 'E': case 'I': case 'O':
    case 'Q': case 'U': case 'a': case 'b': case 'c':
    case 'd': case 'e': case 'i': case 'o': case 'q':
    case 'u': case 'w':
        t[0].back = 3;
        break;
    case 'C': case 'F': case 'S': case 'r':
        back_more(t, 9, 8, 3);
        break;
    case 'G':
        if (CUR == 'O')
            t[9].fwd = 8;
        else if (CUR == 'u')
            t[9].fwd = 6;
        /* fall through */
    case 'B': case 'D':
        if (nasal == 0) {
            t[0].from = t[0].from - 4;
            t[0].to = t[0].from;
        }
        t[1].from = tgt[1];
        if (F100(CUR) & 2) {
            t[0].shape = 2;
            t[0].from = tgt[0] - 10;
            t[0].to = t[0].from;
            if (PREV == 'B' && CUR == 'o' && st->d18->prev != NULL && st->d18->prev->value == ' ') {
                t[13].back = 3;
                t[13].to = 80;
                t[13].from = 90;
                t[9].to = 200;
                t[9].from = 200;
                t[10].to = 1000;
                t[10].from = 1000;
            }
            if (PREV == 'D' && CUR == 'e') {
                t[13].back = 3;
                t[13].to = 80;
                t[13].from = 90;
                t[0].to = 10;
                t[0].from = 10;
                t[13].fwd = 1;
                t[9].to = 250;
                t[9].from = 250;
            }
        }
        break;
    case 'J': case 'V': case 'Z':
        if (nasal == 0) {
            t[0].from = t[0].from - 4;
            t[0].to = t[0].from;
        }
        back_more(t, 9, 8, 3);
        break;
    case 'K': case 'P': case 'T':
        t[1].from = tgt[1];
        break;
    case 'L':
        t[9].from += 50;
        t[10].from += 50;
        break;
    case 'R':
        if (PREV2 == ' ' && (F100(CUR) & 2)) {
            t[0].fwd = 3;
            t[1].to = 35;
            t[9].to = 600;
            switch (CUR) {
            case 'E': case 'I': case 'U': case 'b': case 'u':
                t[9].from = 524;
                break;
            case 'O': case 'Q': case 'c': case 'd': case 'o':
            case 'q':
                t[9].from = 572;
                break;
            case 'e': case 'i':
                t[9].from = 592;
                break;
            default:
                break;
            }
        }
        break;
    case 'x':
        if (CUR == 'w')
            t[0].back = 4;
        break;
    default:
        break;
    }
    if (F80(PREV) & 4)
        shapes(t, 0, 22, 2);
}

/* ---- the whole --------------------------------------------------------------- */

static int32_t quieter(int32_t v, int32_t by)
{
    return v - by < 0 ? 0 : v - by;
}

/* @0x10016b70 */
void TV_THISCALL Phone_Draw(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    Track *t = self->track;
    int32_t *tgt = self->s3_target;
    uint8_t v = CUR;
    int32_t i;

    Phone_Targets(self);
    switch (v) {
    case ' ':
        Phone_Pause(self);
        Phone_Join(self, 0);
        break;
    case '#': case '0': case '1': case '2': case '3': case '4': case '5':
    case '6': case '7': case '8': case '9':
        Phone_Tone(self);
        Phone_Join(self, 1);
        break;
    case '@': case 'A': case 'E': case 'Q': case 'U': case 'a': case 'e':
    case 'q':
        Phone_Vowel(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'O': case 'o': case 'u':
        Phone_BackVowel(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'I':
        Phone_I(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'b': case 'c': case 'd': case 'i':
        Phone_NasalVowel(self);
        Phone_JoinVoiced(self, 1);
        break;
    case 'w':
        Phone_Final(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'x':
        Phone_Release(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'M': case 'N': case 'n': case '~':
        Phone_Nasal(self);
        Phone_JoinVoiced(self, 1);
        break;
    case 'L':
        Phone_L(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'R':
        Phone_R(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'W':
        Phone_W(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'Y':
        Phone_Y(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'h':
        Phone_H(self);
        Phone_JoinVoiced(self, 0);
        break;
    case 'B':
        Phone_B(self);
        Phone_Join(self, 0);
        break;
    case 'D':
        Phone_D(self);
        Phone_Join(self, 0);
        break;
    case 'G':
        Phone_G(self);
        Phone_Join(self, 0);
        break;
    case 'K':
        Phone_K(self);
        Phone_Join(self, 0);
        break;
    case 'P':
        Phone_P(self);
        Phone_Join(self, 0);
        break;
    case 'T':
        Phone_T(self);
        Phone_Join(self, 0);
        break;
    case 'C':
        Phone_C(self);
        Phone_Join(self, 1);
        break;
    case 'F':
        Phone_F(self);
        Phone_Join(self, 1);
        break;
    case 'J':
        Phone_J(self);
        Phone_Join(self, 1);
        break;
    case 'S':
        Phone_S(self);
        Phone_Join(self, 1);
        break;
    case 'V':
        Phone_V(self);
        Phone_Join(self, 1);
        break;
    case 'Z':
        Phone_Z(self);
        Phone_Join(self, 1);
        break;
    case 'r':
        Phone_Rr(self);
        Phone_Join(self, 1);
        break;
    case '|':
        /* as it was, the pitch a little lower */
        for (i = 0; i < 21; i++) {
            tgt[i] = self->s3_last[i];
            t[i].f28 = tgt[i];
            t[i].to = tgt[i];
            t[i].from = tgt[i];
        }
        t[17].shape = 0;
        tgt[17] -= 30;
        st->ctl->arg = 4;
        break;
    default:
        break;
    }

    if (!(F80(v) & 4)) {
        /* the formants are kept two hundred apart */
        for (i = 10; i <= 12; i++)
            t[i].from = larger(t[i].from, t[i - 1].from + 200);
        for (i = 10; i <= 12; i++)
            t[i].to = larger(t[i].to, t[i - 1].to + 200);
    }
    if (st->ctl->b15 == 0) {
        /* with no pitch there is breath and no voice */
        tgt[2] = tgt[0] + 5;
        tgt[0] = 0;
    }
    if (!(F80(v) & 4)) {
        int32_t by = st->volume_atten;

        if (tv_fr_ext_melody)           /* OpenTV: the voice sinks as a sentence ends */
            by += self->mel_hush[st->ctl - self->node_pool];
        for (i = 0; i <= 2; i++) {
            tgt[i] = quieter(tgt[i], by);
            t[i].to = quieter(t[i].to, by);
            t[i].from = quieter(t[i].from, by);
        }
    }
    tgt[21] |= TV_V_TRACK(st->voice);
    tgt[20] |= st->volume_atten << 4;
    for (i = 0; i < 22; i++)
        self->s3_last[i] = tgt[i];
    Tracks_Draw(self, (int32_t)st->ctl->arg);
}
