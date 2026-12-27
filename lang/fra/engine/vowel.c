/*
 * Vowels.
 */
#include "phone.h"

/*
 * OpenTV: TVTTS_EXT_VOWELS, the vowels where French speakers have them.
 *
 * Most of the engine's are, and some are not.  Its "deux" has nearly the first formant of
 * "jeune", so that it opens where it should close.  Its "tu" has the second and third
 * formants twice as far apart as they are, which is on the way to English "too".  Its "si"
 * has the third next to the second, as in English; in French it is next to the fourth, and
 * that is what makes it sharp.  "Dans" is too far forward, and "bon" too open.
 *
 * These are for a man's voice, in hertz, as the table is; the voices do the rest.  Nought
 * is a formant that is left alone.  docs/FRENCH.md has the measurements they are between.
 */
int tv_fr_ext_vowels = 0;

int32_t fr_vowel_formant(int track, uint8_t v, int32_t hz)
{
    static const struct { uint8_t v; int16_t f[4]; } OWN[] = {
        { 'I', {   0, 2164, 3008, 3440 } },     /* si */
        { 'Y', {   0, 2204, 2960, 3440 } },     /* hier */
        { 'U', {   0, 1780, 2144,    0 } },     /* tu */
        { 'h', { 300, 1764, 2144,    0 } },     /* huit */
        { 'e', { 528, 1780, 2544,    0 } },     /* sept */
        { 'A', { 704, 1420,    0,    0 } },     /* patte */
        { 'Q', { 388, 1420, 2256,    0 } },     /* deux */
        { 'q', { 520, 1412, 2384,    0 } },     /* neuf */
        { '@', { 456, 1420, 2336,    0 } },     /* le */
        { 'O', { 404,  804, 2304,    0 } },     /* dos */
        { 'o', { 520, 1012, 2400,    0 } },     /* note */
        { 'i', { 584, 1548, 2448,    0 } },     /* vin */
        { 'd', { 604, 1404, 2400,    0 } },     /* un */
        { 'b', { 680, 1004, 2448,    0 } },     /* dans */
        { 'c', { 476,  756, 2240,    0 } },     /* bon */
    };
    int i;

    if (!tv_fr_ext_vowels)
        return hz;
    for (i = 0; i < (int)(sizeof OWN / sizeof OWN[0]); i++)
        if (OWN[i].v == v)
            return OWN[i].f[track - 9] != 0 ? OWN[i].f[track - 9] : hz;
    return hz;
}

/* @0x1001bab0 */
void TV_THISCALL Vowel_FromPause(Engine *self)
{
    Track *t = self->track;

    fracs(t, 9, 7, 0x6ce8);
}

/* The bandwidths are the vowel's own from the start. */
/* @0x1001bad0 */
void TV_THISCALL Vowel_OwnBands(Engine *self)
{
    Track *t = self->track;

    t[13].frac = 0;
    t[14].frac = 0;
    t[15].frac = 0;
}

/* @0x1001baf0 */
void TV_THISCALL Vowel_AfterRelease(Engine *self)
{
    Track *t = self->track;

    Phone_Devoice(self);
    t[9].frac = 0;
    t[10].frac = 0;
    t[11].frac = 0;
}

/* @0x1001bb10 */
void TV_THISCALL Vowel_AfterFricative(Engine *self)
{
    Track *t = self->track;

    shapes(t, 3, 6, 3);
    t[1].shape = 3;
    t[9].frac = 0x4010;
    t[10].frac = 0;
    t[11].frac = 0;
}

/* @0x1001bb50 */
void TV_THISCALL Vowel_AfterFricativeRelease(Engine *self)
{
    Track *t = self->track;

    if (F0(PREV2) & 0x40) {
        shapes(t, 3, 6, 3);
        t[1].shape = 3;
    }
}

/* @0x1001bb80 */
void TV_THISCALL Vowel_AfterStop(Engine *self)
{
    Track *t = self->track;

    t[9].frac = 0x4010;
    t[9].fwd = (t[9].fwd >> 1) + 1;
    t[2].shape = 2;
    t[0].shape = 2;
    t[10].frac = 0;
    t[11].frac = 0;
}

/* @0x1001bbc0 */
void TV_THISCALL Vowel_QuickF1(Engine *self)
{
    Track *t = self->track;

    t[9].fwd = (t[9].fwd >> 1) + 1;
}

/* Where the second formant comes from after a K or G: near the third. */
/* @0x1001bbe0 */
void TV_THISCALL Vowel_VelarLocus(Engine *self)
{
    int32_t *lvl = self->s3_level;

    if (self->s3_want[0] * 2 - 400 + self->s3_want[1] + 200 > lvl[11])
        lvl[10] = lvl[11] - 200;
    else
        lvl[10] = self->s3_want[0] * 2 - 400 + self->s3_want[1];
    lvl[10] = smaller(F2_MAX, lvl[10]);
}

/* @0x1001bc40 */
void TV_THISCALL Vowel_AfterR(Engine *self)
{
    Track *t = self->track;

    t[0].fwd = 2;
    fwds(t, 9, 8, 9);
}

/* @0x1001bc60 */
void TV_THISCALL Vowel_AfterGlide(Engine *self)
{
    Track *t = self->track;

    fwds(t, 9, 8, 7);
}

/* @0x1001bc80 */
void TV_THISCALL Vowel_AfterL(Engine *self)
{
    Track *t = self->track;

    Vowel_AfterGlide(self);
    t[9].shape = 2;
    t[10].shape = 2;
    t[11].shape = 2;
}

/* @0x1001bcb0 */
void TV_THISCALL Vowel_AfterGn(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    t[9].fwd += 3;
    t[10].fwd += 5;
    t[9].frac = 0x19a0;
    t[10].frac = 0x2008;
    lvl[10] = 2450;
}

/* @0x1001bce0 */
void TV_THISCALL Vowel_AfterNasal(Engine *self)
{
    Track *t = self->track;

    shapes(t, 9, 8, 2);
    t[2].shape = 2;
    t[0].shape = 2;
    t[14].frac = 0x67c8;
    t[9].frac = 0x47c0;
    t[11].frac = 0x4010;
    t[9].fwd = (t[9].fwd >> 1) + 1;
}

/* @0x1001bd40 */
void TV_THISCALL Vowel_AfterNg(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    Vowel_AfterNasal(self);
    t[10].frac = 0x67c8;
    lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
    lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
}

/* @, A, E, Q, U, a, e and q. */
/* @0x1001bd90 */
void TV_THISCALL Phone_Vowel(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    if (CUR == '@') {
        self->s3_want[2] = (formant3(NEXT) + lvl[11] + self->s3_want[2]) / 3;
        tgt[11] = self->s3_want[2];
    }
    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        Vowel_FromPause(self);
        break;
    case 'B':
        Vowel_AfterStop(self);
        Vowel_OwnBands(self);
        break;
    case 'D':
        Vowel_AfterStop(self);
        break;
    case 'G':
        Vowel_AfterStop(self);
        Vowel_VelarLocus(self);
        switch (CUR) {
        case 'A': case 'E': case 'Q': case 'a': case 'q':
        case 'u':
            Vowel_OwnBands(self);
            break;
        default:
            break;
        }
        break;
    case 'J':
        Vowel_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'L':
        Vowel_AfterL(self);
        break;
    case 'M':
        Vowel_AfterNasal(self);
        if (CUR == 'a' || CUR == '@')
            t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        if (CUR != 'e' && CUR != 'E')
            lvl[11] = 2200;
        else
            lvl[11] = self->s3_want[2];
        break;
    case 'N':
        Vowel_AfterNasal(self);
        t[10].frac = 0x4010;
        if (CUR != 'e' && CUR != 'E') {
            lvl[10] = 1650;
            lvl[11] = 2770;
        } else {
            lvl[10] = self->s3_want[1] - 200;
            lvl[11] = self->s3_want[2];
        }
        break;
    case 'R':
        Vowel_AfterR(self);
        if (PREV2 == ' ') {
            t[9].fwd = 7;
            t[10].fwd = 7;
            t[11].fwd = 7;
            t[11].frac = 0x7ffe;
            switch (CUR) {
            case 'A':
                t[9].frac = 0x5ed0;
                t[10].frac = 0x70c0;
                break;
            case 'E': case 'U':
                t[10].frac = 0x4ce0;
                t[11].frac = 0x6680;
                break;
            case 'Q': case 'q':
                t[10].frac = 0x3d80;
                break;
            case 'a':
                t[9].frac = 0x4ce0;
                t[10].frac = 0x70c0;
                break;
            case 'e':
                t[10].frac = 0x5348;
                break;
            default:
                break;
            }
        }
        break;
    case 'V': case 'Z':
        Vowel_AfterFricative(self);
        break;
    case 'W': case 'h':
        if (CUR != 'Q' && CUR != 'q' && CUR != 'U')
            Vowel_AfterGlide(self);
        else
            fwds(t, 9, 8, 11);
        break;
    case 'n':
        Vowel_AfterNg(self);
        break;
    case 'r':
        Vowel_AfterFricative(self);
        Phone_Devoice(self);
        t[1].fwd = 1;
        break;
    case 'x':
        Vowel_AfterRelease(self);
        Vowel_AfterFricativeRelease(self);
        if (F0(PREV2) & 0x20) {
            Vowel_QuickF1(self);
            if (PREV2 == 'C') {
                t[10].fwd += 3;
            } else if (PREV2 == 'K') {
                Vowel_VelarLocus(self);
                if (CUR == 'i' || CUR == 'd')
                    Vowel_OwnBands(self);
            } else if (PREV2 == 'P') {
                t[10].fwd >>= 1;
                if (CUR == 'A')
                    Vowel_OwnBands(self);
            }
        }
        break;
    case '~':
        Vowel_AfterNasal(self);
        Vowel_AfterGn(self);
        lvl[11] = 3100;
        break;
    default:
        break;
    }
}

/* O, o and u. */
/* @0x1001c220 */
void TV_THISCALL Phone_BackVowel(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    if (CUR == 'o' && NEXT == 'R' && !tv_fr_ext_vowels)
        tgt[10] -= 200;
    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        Vowel_FromPause(self);
        break;
    case 'B':
        Vowel_AfterStop(self);
        lvl[10] = 600;
        lvl[11] -= 200;
        break;
    case 'C':
        Vowel_AfterFricative(self);
        Phone_Devoice(self);
        break;
    case 'D':
        Vowel_AfterStop(self);
        break;
    case 'G':
        Vowel_AfterStop(self);
        if (CUR == 'u')
            Vowel_OwnBands(self);
        break;
    case 'J':
        Vowel_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'L':
        Vowel_AfterL(self);
        break;
    case 'M':
        Vowel_AfterNasal(self);
        t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Vowel_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'R':
        Vowel_AfterR(self);
        if (PREV2 == ' ') {
            t[0].fwd = 6;
            t[9].fwd = 7;
            t[10].fwd = 7;
            t[11].fwd = 7;
            t[10].frac = 0x4010;
            t[11].frac = 0x4010;
        }
        break;
    case 'V':
        Vowel_AfterFricative(self);
        lvl[10] = 600;
        lvl[11] -= 200;
        break;
    case 'W': case 'h':
        Vowel_AfterGlide(self);
        break;
    case 'Y':
        fwds(t, 9, 8, 11);
        break;
    case 'Z':
        Vowel_AfterFricative(self);
        break;
    case 'n':
        Vowel_AfterNg(self);
        break;
    case 'r':
        Vowel_AfterFricative(self);
        Phone_Devoice(self);
        t[1].fwd = 1;
        lvl[10] = smaller(self->s3_want[1], lvl[11] - 200);
        break;
    case 'x':
        Vowel_AfterRelease(self);
        Vowel_AfterFricativeRelease(self);
        if (PREV2 == 'C') {
            t[10].fwd += 3;
        } else if (PREV2 == 'F') {
            lvl[10] = 600;
            lvl[11] -= 200;
        } else if (PREV2 == 'P') {
            lvl[10] = 600;
            lvl[11] -= 200;
        }
        break;
    case '~':
        Vowel_AfterNasal(self);
        Vowel_AfterGn(self);
        lvl[10] = 2200;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* @0x1001c550 */
void TV_THISCALL Phone_I(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        Vowel_FromPause(self);
        break;
    case 'B':
        Vowel_AfterStop(self);
        t[10].frac = 0;
        Vowel_OwnBands(self);
        break;
    case 'D':
        Vowel_AfterStop(self);
        lvl[10] = 1850;
        lvl[11] = 3000;
        break;
    case 'G':
        Vowel_AfterStop(self);
        lvl[11] = 3000;
        Vowel_VelarLocus(self);
        break;
    case 'J':
        Vowel_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'L':
        Vowel_AfterL(self);
        break;
    case 'M':
        Vowel_AfterNasal(self);
        t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = self->s3_want[2];
        break;
    case 'N':
        Vowel_AfterNasal(self);
        t[10].frac = 0x6018;
        lvl[10] = 1850;
        lvl[11] = self->s3_want[2];
        break;
    case 'R':
        t[10].frac = 0x4f70;
        Vowel_AfterR(self);
        if (PREV2 == ' ') {
            t[9].fwd = 7;
            t[10].fwd = 7;
            t[10].frac = 0x3340;
            t[11].frac = 0x5348;
            t[11].fwd = 7;
        }
        break;
    case 'V':
        Vowel_AfterFricative(self);
        t[10].frac = 0x4010;
        break;
    case 'W': case 'Y':
        Vowel_AfterGlide(self);
        break;
    case 'Z':
        Vowel_AfterFricative(self);
        lvl[11] = 3000;
        break;
    case 'h':
        t[10].frac = 0x7728;
        Vowel_AfterGlide(self);
        break;
    case 'n':
        Vowel_AfterNg(self);
        break;
    case 'r':
        Vowel_AfterFricative(self);
        Phone_Devoice(self);
        t[1].fwd = 1;
        lvl[11] = 3000;
        if (self->s3_want[1] > 2800)
            lvl[10] = 2800;
        break;
    case 'x':
        Vowel_AfterRelease(self);
        Vowel_AfterFricativeRelease(self);
        if (F100(PREV2) & 0x10) {
            lvl[10] = 1850;
            t[10].frac = 0x4010;
        } else if (F0(PREV2) & 0x20) {
            lvl[11] = 3000;
            if (F100(PREV2) & 4)
                lvl[10] = 1850;
            else
                Vowel_VelarLocus(self);
        } else if (F100(PREV2) & 4) {
            lvl[11] = 3000;
        } else {
            t[10].fwd += 3;
        }
        break;
    case '~':
        Vowel_AfterNasal(self);
        Vowel_AfterGn(self);
        lvl[11] = 2800;
        break;
    default:
        break;
    }
}

/* w, what is left of a vowel at the end of a word. */
/* @0x1001c880 */
void TV_THISCALL Phone_Final(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    self->s3_want[2] = (formant3(NEXT) + lvl[11] + self->s3_want[2]) / 3;
    tgt[11] = self->s3_want[2];
    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        tgt[0] -= 20;
        break;
    case 'B': case 'D':
        Vowel_AfterStop(self);
        tgt[0] -= 4;
        break;
    case 'C':
        Vowel_AfterFricative(self);
        Phone_Devoice(self);
        tgt[0] -= 20;
        t[10].fwd += 3;
        break;
    case 'F': case 'S':
        Vowel_AfterFricative(self);
        tgt[0] -= 20;
        break;
    case 'G':
        Vowel_AfterStop(self);
        Vowel_VelarLocus(self);
        tgt[0] -= 4;
        break;
    case 'J':
        Vowel_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'K':
        Phone_Devoice(self);
        Vowel_AfterStop(self);
        Vowel_VelarLocus(self);
        tgt[0] -= 20;
        break;
    case 'L':
        Vowel_AfterL(self);
        break;
    case 'M':
        Vowel_AfterNasal(self);
        t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Vowel_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'P': case 'T':
        Phone_Devoice(self);
        Vowel_AfterStop(self);
        tgt[0] -= 20;
        break;
    case 'R':
        Vowel_AfterR(self);
        break;
    case 'V': case 'Z':
        Vowel_AfterFricative(self);
        break;
    case 'W': case 'Y': case 'h':
        Vowel_AfterGlide(self);
        break;
    case 'n':
        Vowel_AfterNg(self);
        break;
    case 'r':
        Vowel_AfterFricative(self);
        Phone_Devoice(self);
        tgt[0] -= 20;
        t[1].fwd = 1;
        break;
    case 'x':
        Vowel_AfterRelease(self);
        tgt[18] = 14;
        tgt[0] -= 7;
        t[0].shape = 3;
        Vowel_AfterFricativeRelease(self);
        break;
    case '~':
        Vowel_AfterNasal(self);
        Vowel_AfterGn(self);
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* b, c, d and i. */
/* @0x1001cb40 */
void TV_THISCALL Phone_NasalVowel(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *lvl = self->s3_level;

    if (st->ctl->arg > 17u && st->ctl->next->value != ' ') {
        modes(t, 9, 8, 2);
        t[0].mode = 2;
    }
    if (PREV == 'B' || PREV == 'D' || PREV == 'G')
        Vowel_OwnBands(self);
    switch (PREV) {
    case ' ':
        Phone_Devoice(self);
        Vowel_FromPause(self);
        break;
    case 'B':
        Vowel_AfterStop(self);
        if (CUR == 'c') {
            lvl[10] = 600;
            lvl[11] -= 200;
        }
        break;
    case 'D':
        Vowel_AfterStop(self);
        break;
    case 'G':
        Vowel_AfterStop(self);
        Vowel_VelarLocus(self);
        break;
    case 'J':
        Vowel_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'L':
        Vowel_AfterL(self);
        break;
    case 'M':
        Vowel_AfterNasal(self);
        if (CUR == 'b' || CUR == 'c')
            t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        if (CUR == 'i')
            lvl[11] = self->s3_want[2];
        else
            lvl[11] = 2200;
        break;
    case 'N':
        Vowel_AfterNasal(self);
        t[10].frac = 0x4010;
        if (CUR == 'i') {
            lvl[10] = self->s3_want[1] - 200;
            lvl[11] = self->s3_want[2];
        } else {
            lvl[10] = 1650;
            lvl[11] = 2770;
        }
        break;
    case 'R':
        Vowel_AfterR(self);
        if (PREV2 == ' ') {
            lvl[0] = 42;
            t[11].frac = 0x7ffe;
            t[9].fwd = 7;
            t[10].fwd = 7;
            t[11].fwd = 7;
            t[1].shape = 1;
            t[0].fwd = 6;
            switch (CUR) {
            case 'b':
                t[9].frac = 0x7ffe;
                t[10].frac = 0x5af8;
                break;
            case 'c':
                t[11].frac = 0x4010;
                /* fall through */
            case 'i':
                t[10].frac = 0x4010;
                break;
            case 'd':
                t[10].frac = 0x5348;
                break;
            default:
                break;
            }
        }
        break;
    case 'V':
        Vowel_AfterFricative(self);
        if (CUR == 'c') {
            lvl[10] = 600;
            lvl[11] -= 200;
        }
        break;
    case 'W': case 'h':
        Vowel_AfterGlide(self);
        break;
    case 'Y':
        if (CUR != 'd' && CUR != 'c')
            Vowel_AfterGlide(self);
        else
            fwds(t, 9, 8, 11);
        break;
    case 'Z':
        Vowel_AfterFricative(self);
        break;
    case 'n':
        Vowel_AfterNg(self);
        break;
    case 'r':
        Vowel_AfterFricative(self);
        Phone_Devoice(self);
        t[1].fwd = 1;
        if (self->s3_want[1] > lvl[11] - 200)
            lvl[10] = lvl[11] - 200;
        break;
    case 'x':
        Vowel_AfterRelease(self);
        Vowel_AfterFricativeRelease(self);
        if (F100(PREV2) & 0x10) {
            if (PREV2 == 'P')
                Vowel_OwnBands(self);
            if (CUR == 'c') {
                lvl[10] = 600;
                lvl[11] -= 200;
            } else if (PREV2 == 'K') {
                Vowel_VelarLocus(self);
            } else if (PREV2 == 'C') {
                t[10].fwd += 3;
            }
        }
        break;
    case '~':
        Vowel_AfterNasal(self);
        Vowel_AfterGn(self);
        if (CUR == 'i')
            lvl[11] = 2800;
        else
            lvl[11] = 2350;
        break;
    default:
        break;
    }
}
