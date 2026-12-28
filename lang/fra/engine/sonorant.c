/*
 * Nasals, liquids and glides.
 */
#include "phone.h"

/* The voice comes in from nothing. */
/* @0x1001ab20 */
void TV_THISCALL Phone_Devoice(Engine *self)
{
    Track *t = self->track;

    t[17].frac = 0x1710;
    t[0].fwd = 1;
    t[17].shape = 2;
    t[0].shape = 2;
}

/* What a nasal asks of the formants, as Phone_Nasal put it down. */
/* @0x1001ab50 */
void TV_THISCALL Nasal_Locus(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target;

    t[9].frac = 0x5348;
    t[11].frac = 0x4010;
    t[16].frac = 0x4ce0;
    t[10].frac = self->s3_nasal_frac;
    tgt[10] = self->s3_nasal_f2;
    t[13].frac = 0x59b0;
    t[14].frac = 0x59b0;
    t[15].frac = 0x59b0;
    tgt[11] = self->s3_nasal_f3;
}

/* M, N, n and ~. */
/* @0x1001abb0 */
void TV_THISCALL Phone_Nasal(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    switch (CUR) {
    case 'M':
        self->s3_nasal_f2_front = 0;
        self->s3_nasal_f2 = 0;
        self->s3_nasal_frac = 0x19a0;
        self->s3_nasal_f2_r = 3000;
        self->s3_nasal_f3 = 2200;
        self->s3_nasal_f3_front = lvl[11];
        break;
    case 'N':
        self->s3_nasal_f2_r = 1650;
        self->s3_nasal_f2 = 1650;
        self->s3_nasal_frac = 0x7ffe;
        self->s3_nasal_f2_front = 2300;
        self->s3_nasal_f3 = 2770;
        self->s3_nasal_f3_front = lvl[11];
        break;
    case 'n':
        self->s3_nasal_frac = 0x7ffe;
        self->s3_nasal_f2_front = (lvl[10] + self->s3_want[1]) / 2;
        self->s3_nasal_f2_r = self->s3_nasal_f2_front;
        self->s3_nasal_f2 = self->s3_nasal_f2_r;
        self->s3_nasal_f3 = (lvl[11] + self->s3_want[2]) / 2;
        self->s3_nasal_f3_front = self->s3_nasal_f3;
        break;
    case '~':
        self->s3_nasal_frac = 0x6680;
        self->s3_nasal_f2_front = 2300;
        self->s3_nasal_f2_r = 2300;
        self->s3_nasal_f2 = 2300;
        self->s3_nasal_f3 = 2800;
        self->s3_nasal_f3_front = self->s3_nasal_f3;
        break;
    default:
        break;
    }
    shapes(t, 9, 7, 1);
    t[0].shape = 1;
    t[2].shape = 1;
    t[13].frac = 0x4010;
    t[14].frac = 0x4010;
    t[16].frac = 0x7ffe;
    t[15].frac = 0x4010;
    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        Nasal_Locus(self);
        break;
    case '@': case 'A': case 'O': case 'Q': case 'U':
    case 'a': case 'b': case 'c': case 'd': case 'o':
    case 'q': case 'u': case 'w':
        Nasal_Locus(self);
        t[10].shape = 3;
        break;
    case 'C': case 'F': case 'S': case 'r':
        shape_but_2(t, 3);
        Phone_Devoice(self);
        Nasal_Locus(self);
        break;
    case 'E': case 'I': case 'e': case 'i':
        self->s3_nasal_f2 = self->s3_nasal_f2_front;
        self->s3_nasal_f3 = self->s3_nasal_f3_front;
        Nasal_Locus(self);
        t[10].shape = 3;
        t[11].shape = 3;
        t[12].shape = 3;
        break;
    case 'J': case 'V': case 'Z':
        shape_but_2(t, 3);
        Nasal_Locus(self);
        break;
    case 'K': case 'P': case 'T':
        Phone_Devoice(self);
        break;
    case 'L': case 'W': case 'Y': case 'h':
        Nasal_Locus(self);
        break;
    case 'M': case 'N': case 'n': case '~':
        t[0].frac = 0x7728;
        break;
    case 'R':
        self->s3_nasal_f2 = self->s3_nasal_f2_r;
        Nasal_Locus(self);
        break;
    case 'x':
        Phone_Devoice(self);
        Nasal_Locus(self);
        if (F0(PREV2) & 0x40)
            shape_but_2(t, 3);
        break;
    default:
        break;
    }
}

/* After a K or G. */
/* @0x1001efc0 */
void TV_THISCALL Son_VelarLocus(Engine *self)
{
    int32_t *lvl = self->s3_level;

    lvl[10] = smaller(self->s3_want[0] * 2 - 400 + self->s3_want[1], lvl[11] - 200);
}

/* @0x1001eff0 */
void TV_THISCALL Son_Stop(Engine *self)
{
    Track *t = self->track;

    t[9].frac = 0x4010;
    t[2].shape = 2;
    t[0].shape = 2;
    t[10].frac = 0;
    t[11].frac = 0;
}

/* @0x1001f020 */
void TV_THISCALL Son_AfterGlide(Engine *self)
{
    Track *t = self->track;

    fwds(t, 9, 8, 5);
}

/* @0x1001f040 */
void TV_THISCALL Son_AfterNasal(Engine *self)
{
    Track *t = self->track;

    shapes(t, 9, 8, 2);
    t[0].shape = 2;
    t[2].shape = 2;
    t[0].frac = 0x7728;
    t[14].frac = 0x67c8;
    t[9].frac = 0x47c0;
    t[11].frac = 0x4010;
    t[9].fwd = (t[9].fwd >> 1) + 1;
}

/* @0x1001f0a0 */
void TV_THISCALL Son_AfterRelease(Engine *self)
{
    Track *t = self->track;

    Phone_Devoice(self);
    t[9].frac = 0;
    t[10].frac = 0;
    t[11].frac = 0;
    if (F0(PREV2) & 0x40)
        shape_but_2(t, 3);
}

/* @0x1001f0f0 */
void TV_THISCALL Son_AfterStop(Engine *self)
{
    Track *t = self->track;

    t[9].fwd = (t[9].fwd >> 1) + 1;
    Son_Stop(self);
}

/* Nothing: what an R was to do before a vowel is not there. */
/* @0x1001f110 */
void TV_THISCALL R_Before(Engine *self)
{
    (void)self;
}

/* @0x1001f120 */
void TV_THISCALL R_Slow(Engine *self)
{
    Track *t = self->track;

    fwds(t, 9, 8, 9);
}

/* @0x1001f140 */
void TV_THISCALL R_AfterStop(Engine *self)
{
    Son_Stop(self);
    R_Slow(self);
}

/* @0x1001f160 */
void TV_THISCALL R_AfterFricative(Engine *self)
{
    Locus_Fricative(self);
    R_Slow(self);
}

/* @0x1001f180 */
void TV_THISCALL Son_AfterNg(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    Son_AfterNasal(self);
    t[10].frac = 0x67c8;
    lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
    lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
}

/* @0x1001f1d0 */
void TV_THISCALL R_AfterVowel(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target;

    fwds(t, 9, 8, 9);
    t[0].fwd = 2;
    tgt[10] = (3 * self->s3_want[1] + formant2(PREV)) / 4;
    self->s3_want[1] = tgt[10];
    switch (NEXT) {
    case ' ': case '@': case 'B': case 'C': case 'D':
    case 'F': case 'G': case 'I': case 'J': case 'K':
    case 'L': case 'M': case 'N': case 'P': case 'R':
    case 'S': case 'T': case 'U': case 'V': case 'W':
    case 'Y': case 'Z': case 'h': case 'n': case 'r':
    case 'w': case 'x': case '~':
        tgt[0] -= 2;
        break;
    default:
        break;
    }
}

/* @0x1001f2f0 */
void TV_THISCALL Phone_L(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        st->ctl->arg = st->ctl->arg - (st->ctl->arg >> 2);
        break;
    case '@': case 'A': case 'E': case 'I': case 'O':
    case 'Q': case 'U': case 'a': case 'e': case 'o':
    case 'q': case 'u': case 'w':
        t[9].frac = 0x6f78;
        t[10].frac = 0x6f78;
        t[11].frac = 0x6f78;
        break;
    case 'B': case 'D':
        Son_AfterStop(self);
        break;
    case 'C':
        Phone_Devoice(self);
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'F': case 'S':
        Phone_Devoice(self);
        Locus_Fricative(self);
        break;
    case 'G':
        Son_AfterStop(self);
        Son_VelarLocus(self);
        break;
    case 'J':
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'K':
        Phone_Devoice(self);
        Son_AfterStop(self);
        tgt[10] = (self->s3_want[1] + formant2(NEXT)) / 2;
        self->s3_want[1] = tgt[10];
        Son_VelarLocus(self);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        t[9].frac = 0x6f78;
        t[10].frac = 0x6f78;
        t[11].frac = 0x6f78;
        Son_AfterGlide(self);
        break;
    case 'M':
        Son_AfterNasal(self);
        t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'P': case 'T':
        Phone_Devoice(self);
        Son_AfterStop(self);
        tgt[10] = (self->s3_want[1] + formant2(NEXT)) / 2;
        self->s3_want[1] = tgt[10];
        break;
    case 'V': case 'Z':
        Locus_Fricative(self);
        break;
    case 'n':
        Son_AfterNg(self);
        break;
    case 'r':
        Phone_Devoice(self);
        Locus_Fricative(self);
        if (lvl[10] > lvl[11] - 200)
            lvl[10] = lvl[11] - 200;
        break;
    case 'x':
        Son_AfterRelease(self);
        break;
    case '~':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
    if (NEXT == 'I' || NEXT == 'U' || NEXT == 'h') {
        self->s3_want[1] = self->s3_want[1] + 200;
        tgt[10] = self->s3_want[1];
    }
    if (NEXT2 == ' ')
        st->ctl->arg = st->ctl->arg - (st->ctl->arg >> 2);
}

/*
 * OpenTV: TVTTS_EXT_CONSONANTS, an R that is not rolled.  Phone_R has the voice of one before a
 * vowel go down by 18 parts in a hundred, some ten decibels, for two frames in every four, and
 * a French R is made at the back of the mouth and does not beat.  Without that it is still a
 * short dip with little in it, which is a tap of the tongue to the ear, so where it is voiced
 * it is nearer to what a French reader's is: louder, and with formants that can be heard.
 */
static void R_Steady(Engine *self)
{
    int32_t *tgt = self->s3_target;

    if (PREV == ' ' || (PREV != 0 && strchr("CFKPSTr", PREV) != NULL))
        return;                                 /* there it is breath more than voice */
    tgt[0] += PREV == 'B' || PREV == 'D' || PREV == 'G' ? 2 : 4;
    tgt[9] = 500;
    tgt[14] = 100;
}

/* @0x1001f690 */
void TV_THISCALL Phone_R(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    Fric_Voice(self);
    if (((F100(NEXT) & 2) || (F180(NEXT) & 0x40)) && NEXT != 'w' && !tv_fr_ext_consonants)
        t[0].mode = 7;                          /* OpenTV: a French R is not rolled */
    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        fwds(t, 9, 8, 9);
        t[0].fwd = 6;
        lvl[0] = 30;
        t[0].shape = 3;
        t[1].shape = 3;
        break;
    case '@': case 'A': case 'I': case 'O': case 'Q':
    case 'U': case 'a': case 'b': case 'c': case 'd':
    case 'i': case 'o': case 'q': case 'u': case 'w':
        R_AfterVowel(self);
        break;
    case 'B': case 'D':
        R_AfterStop(self);
        break;
    case 'C':
        Phone_Devoice(self);
        R_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'E': case 'e':
        R_AfterVowel(self);
        tgt[15] = 100;
        break;
    case 'F': case 'S':
        Phone_Devoice(self);
        R_AfterFricative(self);
        break;
    case 'G':
        R_AfterStop(self);
        Son_VelarLocus(self);
        break;
    case 'J':
        R_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'K':
        Phone_Devoice(self);
        R_AfterStop(self);
        Son_VelarLocus(self);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        Son_AfterGlide(self);
        break;
    case 'M':
        Son_AfterNasal(self);
        R_Slow(self);
        t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 3000;
        lvl[11] = 2200;
        break;
    case 'N':
        Son_AfterNasal(self);
        R_Slow(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'P': case 'T':
        Phone_Devoice(self);
        R_AfterStop(self);
        break;
    case 'V': case 'Z':
        R_AfterFricative(self);
        break;
    case 'n':
        Son_AfterNg(self);
        R_Slow(self);
        break;
    case 'r':
        Phone_Devoice(self);
        R_AfterFricative(self);
        if (lvl[10] > lvl[11] - 200)
            lvl[10] = lvl[11] - 200;
        break;
    case '~':
        Son_AfterNasal(self);
        R_Slow(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
    switch (NEXT) {
    case '@': case 'A': case 'I': case 'O': case 'Q':
    case 'U': case 'a': case 'b': case 'c': case 'd':
    case 'i': case 'o': case 'q': case 'u':
        R_Before(self);
        break;
    case 'E': case 'e':
        tgt[15] = 100;
        R_Before(self);
        break;
    default:
        break;
    }
    if (tv_fr_ext_consonants)
        R_Steady(self);
}

/* @0x1001fa70 */
void TV_THISCALL Phone_W(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        break;
    case 'B':
        Son_AfterStop(self);
        lvl[10] = 600;
        lvl[11] -= 200;
        break;
    case 'C':
        Phone_Devoice(self);
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'D':
        Son_AfterStop(self);
        t[12].frac = 0;
        t[12].fwd = 3;
        lvl[10] = 1200;
        lvl[11] = 2050;
        lvl[12] = 2500;
        break;
    case 'F':
        Phone_Devoice(self);
        Locus_Fricative(self);
        lvl[10] = 600;
        lvl[11] -= 200;
        break;
    case 'G':
        Son_AfterStop(self);
        lvl[11] = lvl[11] + 400;
        lvl[10] = smaller(self->s3_want[1], lvl[11] - 200);
        break;
    case 'J':
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'K':
        Phone_Devoice(self);
        Son_AfterStop(self);
        lvl[11] = lvl[11] + 400;
        lvl[10] = smaller(self->s3_want[1], lvl[11] - 200);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        Son_AfterGlide(self);
        break;
    case 'M':
        Son_AfterNasal(self);
        t[10].shape = 3;
        t[10].frac = 0;
        break;
    case 'N':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'P':
        Phone_Devoice(self);
        Son_AfterStop(self);
        lvl[10] = 600;
        lvl[11] -= 200;
        break;
    case 'S':
        Phone_Devoice(self);
        Locus_Fricative(self);
        break;
    case 'T':
        Phone_Devoice(self);
        Son_AfterStop(self);
        t[12].frac = 0;
        t[12].fwd = 3;
        lvl[10] = 1200;
        lvl[11] = 2050;
        lvl[12] = 2500;
        break;
    case 'V':
        Locus_Fricative(self);
        lvl[10] = 600;
        lvl[11] -= 200;
        break;
    case 'Z':
        Locus_Fricative(self);
        break;
    case 'n':
        Son_AfterNg(self);
        break;
    case 'r':
        Phone_Devoice(self);
        Locus_Fricative(self);
        lvl[11] = lvl[11] + 400;
        lvl[10] = smaller(self->s3_want[1], lvl[11] - 200);
        break;
    case 'x':
        Son_AfterRelease(self);
        break;
    case '~':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* @0x1001fdd0 */
void TV_THISCALL Phone_H(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        break;
    case 'B': case 'D':
        Son_AfterStop(self);
        break;
    case 'C':
        Phone_Devoice(self);
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'F': case 'S':
        Phone_Devoice(self);
        Locus_Fricative(self);
        break;
    case 'G':
        Son_AfterStop(self);
        lvl[11] += 400;
        Son_VelarLocus(self);
        break;
    case 'J':
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'K':
        Phone_Devoice(self);
        Son_AfterStop(self);
        lvl[11] += 400;
        Son_VelarLocus(self);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        Son_AfterGlide(self);
        break;
    case 'M':
        Son_AfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'P': case 'T':
        Phone_Devoice(self);
        Son_AfterStop(self);
        break;
    case 'V': case 'Z':
        Locus_Fricative(self);
        break;
    case 'n':
        Son_AfterNg(self);
        break;
    case 'r':
        Phone_Devoice(self);
        Locus_Fricative(self);
        lvl[11] = lvl[11] + 400;
        if (lvl[10] > lvl[11] - 200)
            lvl[10] = lvl[11] - 200;
        break;
    case 'x':
        Son_AfterRelease(self);
        break;
    case '~':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* @0x10020020 */
void TV_THISCALL Phone_Y(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *lvl = self->s3_level;

    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        break;
    case 'B':
        Son_AfterStop(self);
        break;
    case 'C':
        Phone_Devoice(self);
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'D':
        Son_AfterStop(self);
        lvl[10] = 1850;
        break;
    case 'F': case 'S':
        Phone_Devoice(self);
        Locus_Fricative(self);
        break;
    case 'G':
        Son_AfterStop(self);
        Son_VelarLocus(self);
        break;
    case 'J':
        Locus_Fricative(self);
        t[10].fwd += 3;
        break;
    case 'K':
        Phone_Devoice(self);
        Son_AfterStop(self);
        Son_VelarLocus(self);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        Son_AfterGlide(self);
        break;
    case 'M':
        Son_AfterNasal(self);
        t[10].frac = 0xcd0;
        break;
    case 'N':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'P':
        Phone_Devoice(self);
        Son_AfterStop(self);
        break;
    case 'T':
        Phone_Devoice(self);
        Son_AfterStop(self);
        lvl[10] = 1850;
        break;
    case 'V': case 'Z':
        Locus_Fricative(self);
        break;
    case 'n':
        Son_AfterNg(self);
        break;
    case 'r':
        Phone_Devoice(self);
        Locus_Fricative(self);
        lvl[10] = smaller(lvl[11] - 200, self->s3_want[1]);
        break;
    case 'x':
        Son_AfterRelease(self);
        break;
    case '~':
        Son_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
    if (CUR == 'Y' && (F100(PREV) & 2))
        st->ctl->arg = st->ctl->arg - st->ctl->arg / 3u;
}
