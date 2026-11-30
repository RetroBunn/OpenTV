/*
 * Stops, and what comes out of one when it is let go.
 */
#include "phone.h"

/* @0x1001af80 */
void TV_THISCALL Locus_Fricative(Engine *self)
{
    Track *t = self->track;

    shape_but_2(t, 3);
    t[9].frac = 0x4010;
    t[10].frac = 0;
    t[11].frac = 0;
}

/* @0x1001afc0 */
void TV_THISCALL Release_AfterFricative(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;

    Locus_Fricative(self);
    t[17].shape = 0;
    t[0].shape = 0;
    t[0].fwd = 1;
    if (!(st->d18->flags & 0x20))
        tgt[2] -= 13;
    else
        tgt[2] -= 10;
}

/* @0x1001b000 */
void TV_THISCALL Release_Front(Engine *self)
{
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    if (NEXT == 'h') {
        lvl[10] = 1700;
    } else if (NEXT == 'e' || NEXT == 'E' || NEXT == 'I' || NEXT == 'i') {
        lvl[11] = 2700;
        lvl[10] = tgt[10] - 300;
    }
}

/* @0x1001b050 */
void TV_THISCALL Locus_Stop(Engine *self)
{
    Track *t = self->track;

    t[17].shape = 0;
    t[0].shape = 0;
    t[9].fwd = (t[9].fwd >> 1) + 1;
    t[10].frac = 0;
    t[9].frac = 0x4010;
    t[11].frac = 0;
}

/* @0x1001b090 */
void TV_THISCALL Release_AfterStop(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;

    Locus_Stop(self);
    t[2].shape = 0;
    t[0].fwd = 1;
    if (!(st->d18->flags & 0x20))
        tgt[2] -= 3;
    tgt[13] = 220;
}

/* @0x1001b0d0 */
void TV_THISCALL Release_Labial(Engine *self)
{
    int32_t *lvl = self->s3_level;

    switch (NEXT) {
    case 'B': case 'F': case 'M': case 'P': case 'V':
    case 'W': case 'h':
        lvl[11] += 400;
        break;
    default:
        break;
    }
}

/* @0x1001b140 */
void TV_THISCALL Pause_Breathe(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    t[2].mode = 5;
    t[2].hold = 0;
    lvl[2] = 30;
    t[0].mode = 6;
    t[0].early = 10;
    t[0].delta = -4;
    t[2].early = 3;
    t[2].fwd = 3;
}

/* @0x1001b190 */
void TV_THISCALL Pause_AfterNasal(Engine *self)
{
    Track *t = self->track;

    t[17].shape = 1;
    Pause_Breathe(self);
    t[13].mode = 6;
    t[13].early = 6;
    t[13].delta = 100;
    shapes(t, 9, 8, 2);
    t[10].shape = 3;
    t[9].frac = 0x47c0;
    t[11].frac = 0x4010;
    t[0].shape = 2;
    t[2].shape = 2;
}

/* @0x1001b200 */
void TV_THISCALL Pause_VelarLocus(Engine *self)
{
    int32_t *lvl = self->s3_level;

    lvl[10] = self->s3_want[0] * 2 - 400 + self->s3_want[1];
    if (lvl[11] - 200 < lvl[10])
        lvl[10] = lvl[11] - 200;
    if ((lvl[10] - 500) >> 3 > g_track_max[10])
        lvl[10] = F2_MAX;
}

/* x. */
/* @0x1001b260 */
void TV_THISCALL Phone_Release(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    t[17].mode = 1;
    t[17].frac = 0x67c8;
    fwds(t, 3, 6, 2);
    switch (PREV) {
    case ' ':
        t[0].fwd = 1;
        t[17].shape = 0;
        t[0].shape = 0;
        if (!(st->d18->flags & 0x20))
            tgt[2] -= 3;
        break;
    case 'C':
        Release_AfterFricative(self);
        t[10].fwd += 3;
        break;
    case 'F':
        Release_AfterFricative(self);
        Release_Front(self);
        break;
    case 'K':
        Release_AfterStop(self);
        Release_Labial(self);
        switch (NEXT) {
        case 'E': case 'e':
            tgt[2] -= 14;
            break;
        case 'I':
            tgt[2] -= 18;
            break;
        case 'O': case 'c': case 'o': case 'u':
            t[10].fwd += 8;
            t[13].frac = 0;
            self->s3_want[2] = lvl[11];
            tgt[11] = self->s3_want[2];
            /* fall through */
        default:
            tgt[2] -= 11;
            break;
        }
        break;
    case 'P':
        if ((F180(NEXT) & 0x20) && !(F100(NEXT) & 0x20)) {
            lvl[10] = 800;
            if (NEXT == 'c' || NEXT == 'b')
                tgt[2] -= 8;
        } else if (NEXT == 'I' || NEXT == 'c' || NEXT == 'b') {
            tgt[2] -= 8;
        }
        Release_AfterStop(self);
        Release_Front(self);
        break;
    case 'S':
        Release_AfterFricative(self);
        break;
    case 'T':
        Release_AfterStop(self);
        switch (NEXT) {
        case 'I':
            tgt[2] -= 6;
            break;
        case 'Q': case 'a': case 'd': case 'e': case 'i':
        case 'o': case 'q':
            tgt[2] -= 8;
            break;
        default:
            break;
        }
        break;
    case 'r':
        Release_AfterFricative(self);
        Release_Labial(self);
        break;
    default:
        break;
    }
}

/* What is before it has its first formant widened. */
/* @0x100202d0 */
void TV_THISCALL Stop_Widen(Engine *self)
{
    Track *t = self->track;

    t[13].delta = 100;
    t[13].mode = 6;
    t[13].early = 6;
}

/* @0x100202f0 */
void TV_THISCALL Stop_RaiseF1(Engine *self)
{
    int32_t *tgt = self->s3_target;

    self->s3_want[0] = self->s3_want[0] + 100;
    tgt[9] = self->s3_want[0];
}

/* @0x10020310 */
void TV_THISCALL Stop_Breathe(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    t[2].mode = 5;
    t[2].hold = 0;
    t[2].fwd = 3;
    lvl[2] = 30;
    t[2].early = 1;
    t[2].shape = 1;
}

/* If a vowel, a liquid or a glide is next the noise comes after the closure;
 * if not there is none. */
/* @0x10020350 */
void TV_THISCALL Stop_Burst(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target;
    int i;

    switch (NEXT) {
    default:
        tgt[1] = 0;
        break;
    case '@': case 'A': case 'E': case 'I': case 'L':
    case 'O': case 'Q': case 'R': case 'U': case 'W':
    case 'Y': case 'a': case 'b': case 'c': case 'd':
    case 'e': case 'h': case 'i': case 'o': case 'q':
    case 'u': case 'w':
        t[1].mode = 4;
        t[1].hold = 1;
        for (i = 3; i < 9; i++) {
            t[i].mode = 5;
            t[i].hold = 1;
            t[i].early = 0;
        }
        break;
    }
}

/* @0x10020420 */
void TV_THISCALL Stop_AfterVoice(Engine *self)
{
    Track *t = self->track;

    t[9].frac = 0x4010;
    t[11].frac = 0x7ffe;
    t[0].shape = 1;
    t[2].shape = 1;
    t[9].shape = 1;
}

/* @0x10020450 */
void TV_THISCALL Stop_AfterFricative(Engine *self)
{
    Track *t = self->track;

    shapes(t, 3, 6, 3);
}

/* @0x10020470 */
void TV_THISCALL Stop_AfterNoVoice(Engine *self)
{
    Track *t = self->track;

    t[0].shape = 0;
    t[2].shape = 1;
    t[17].shape = 0;
    t[9].shape = 1;
    t[9].frac = 0x4010;
    t[10].frac = 0x7ffe;
    t[11].frac = 0x7ffe;
}

/* @0x100204b0 */
void TV_THISCALL Stop_AfterVowel(Engine *self)
{
    Track *t = self->track;

    t[9].frac = 0x4010;
    t[17].shape = 1;
    t[0].shape = 1;
    t[9].shape = 1;
    t[10].frac = 0x7ffe;
    t[11].frac = 0x7ffe;
}

/* @0x100204f0 */
void TV_THISCALL Stop_Voice(Engine *self)
{
    int32_t *tgt = self->s3_target;

    tgt[18] = 10;
    tgt[19] = 8;
}

/* @0x10020510 */
void TV_THISCALL Phone_B(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;

    Stop_Voice(self);
    if (!(F0(PREV) & 4)) {
        tgt[18] = 12;
    } else {
        tgt[19] = 15;
        tgt[18] = 10;
    }
    Stop_Burst(self);
    if (F100(NEXT) & 2) {
        t[8].hold = 1;
        t[8].mode = 4;
        switch (NEXT) {
        case 'A':
            t[10].frac = 0x3340;
            if (!(F0(PREV) & 4))
                tgt[18] = 15;
            break;
        case 'I':
            tgt[14] += 120;
            tgt[15] += 220;
            break;
        case 'a':
            tgt[8] -= 5;
            tgt[7] = 42;
            break;
        case 'b':
            tgt[7] = 46;
            tgt[14] += 70;
            tgt[15] += 120;
            break;
        case 'c':
            tgt[14] += 10;
            /* fall through */
        case 'd': case 'i':
            tgt[8] += 5;
            tgt[1] += 5;
            break;
        case 'q': case 'u':
            tgt[0] += 5;
            break;
        case 'w':
            tgt[0] += 5;
            tgt[8] -= 5;
            tgt[1] -= 2;
            break;
        default:
            break;
        }
    } else if (NEXT == 'R') {
        st->ctl->arg >>= 1;
    }
    switch (PREV) {
    case ' ':
        t[17].shape = 2;
        t[17].frac = 0x1710;
        Stop_AfterVoice(self);
        t[10].frac = 0x4010;
        break;
    case '@': case 'A': case 'E': case 'I': case 'L':
    case 'Q': case 'R': case 'U': case 'Y': case 'a':
    case 'b': case 'd': case 'e': case 'h': case 'i':
    case 'q': case 'w':
        Stop_AfterVoice(self);
        t[10].frac = 0x4010;
        break;
    case 'C': case 'F': case 'S': case 'r':
        Stop_AfterFricative(self);
        t[17].shape = 2;
        t[17].frac = 0x1710;
        Stop_AfterVoice(self);
        t[10].frac = 0x4010;
        break;
    case 'J': case 'V': case 'Z':
        Stop_AfterFricative(self);
        Stop_AfterVoice(self);
        t[10].frac = 0x4010;
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 2;
        t[0].shape = 2;
        t[17].frac = 0x1710;
        break;
    case 'O': case 'W': case 'c': case 'o': case 'u':
        Stop_AfterVoice(self);
        t[10].frac = 0x4010;
        tgt[10] = 600;
        break;
    case 'x':
        t[17].shape = 2;
        t[17].frac = 0x1710;
        Stop_AfterVoice(self);
        t[10].frac = 0x4010;
        break;
    default:
        break;
    }
}

/* @0x10020890 */
void TV_THISCALL Phone_D(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target;

    Stop_Voice(self);
    if (F0(PREV) & 4) {
        tgt[18] = 10;
        tgt[19] = 15;
    }
    Stop_Burst(self);
    switch (NEXT) {
    case 'A':
        t[8].hold = 1;
        t[8].mode = 4;
        tgt[8] = 55;
        break;
    case 'I':
        tgt[11] -= 200;
        break;
    case 'O':
        tgt[1] -= 5;
        break;
    case 'b':
        tgt[1] -= 5;
        tgt[13] -= 60;
        break;
    case 'c':
        tgt[13] += 20;
        tgt[14] -= 120;
        tgt[15] -= 220;
        break;
    case 'u':
        tgt[0] -= 5;
        /* fall through */
    case 'e':
        tgt[0] -= 5;
        /* fall through */
    case 'E': case 'd': case 'i':
        tgt[13] -= 110;
        tgt[14] -= 120;
        tgt[15] -= 220;
        break;
    case 'w':
        tgt[0] += 5;
        tgt[1] -= 7;
        break;
    default:
        break;
    }
    switch (PREV) {
    case 'C': case 'F': case 'S': case 'r':
        Stop_AfterFricative(self);
        t[17].shape = 2;
        t[17].frac = 0x1710;
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        break;
    case 'I':
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[11] = 3000;
        break;
    case 'J': case 'V': case 'Z':
        Stop_AfterFricative(self);
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        break;
    case 'K': case 'P': case 'T':
        t[17].frac = 0x1710;
        t[17].shape = 2;
        t[0].shape = 2;
        break;
    case ' ': case 'x':
        t[17].shape = 2;
        t[17].frac = 0x1710;
        /* fall through */
    case '@': case 'A': case 'E': case 'L': case 'O':
    case 'Q': case 'R': case 'U': case 'W': case 'Y':
    case 'a': case 'b': case 'c': case 'd': case 'e':
    case 'h': case 'i': case 'o': case 'q': case 'u':
    case 'w':
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        break;
    default:
        break;
    }
    if (NEXT == 'I' || NEXT == 'e')
        self->s3_want[1] = 1850;
}

/* @0x10020b50 */
void TV_THISCALL Phone_G(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;

    Stop_Voice(self);
    if (!(F0(PREV) & 4)) {
        tgt[18] = 8;
    } else {
        tgt[19] = 15;
        tgt[18] = 10;
    }
    Stop_Burst(self);
    switch (PREV) {
    case 'C': case 'S': case 'r':
        Stop_AfterFricative(self);
        t[17].shape = 2;
        t[17].frac = 0x1710;
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'F':
        Stop_AfterFricative(self);
        t[17].shape = 2;
        t[17].frac = 0x1710;
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[11] += 400;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'I':
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[11] = 2500;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'J': case 'Z':
        Stop_AfterFricative(self);
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'K': case 'P': case 'T':
        t[17].frac = 0x1710;
        t[17].shape = 2;
        t[0].shape = 2;
        break;
    case 'O': case 'c': case 'o': case 'u':
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[10] = lvl[10];
        break;
    case 'V':
        Stop_AfterFricative(self);
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        tgt[11] = self->s3_want[2] + 400;
        break;
    case 'W':
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[10] = lvl[10];
        tgt[11] = self->s3_want[2] + 400;
        break;
    case 'h':
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        tgt[11] = self->s3_want[2] + 400;
        break;
    case ' ': case 'x':
        t[17].shape = 2;
        t[17].frac = 0x1710;
        /* fall through */
    case '@': case 'A': case 'E': case 'L': case 'Q':
    case 'R': case 'U': case 'Y': case 'a': case 'b':
    case 'd': case 'e': case 'i': case 'q': case 'w':
        Stop_AfterVoice(self);
        t[10].frac = 0x7ffe;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    default:
        break;
    }
    switch (NEXT) {
    case 'A':
        tgt[13] = 70;
        tgt[15] = 80;
        tgt[14] = 80;
        tgt[1] -= 5;
        if (!(F0(PREV) & 4))
            tgt[18] = 15;
        /* fall through */
    case 'e':
        tgt[3] = 0;
        tgt[4] += 22;
        tgt[5] += 16;
        tgt[6] -= 14;
        tgt[7] = 45;
        break;
    case 'E':
        tgt[3] -= 12;
        tgt[4] += 20;
        tgt[7] = 36;
        tgt[13] -= 100;
        break;
    case 'I':
        tgt[1] -= 7;
        tgt[3] -= 6;
        tgt[6] -= 24;
        tgt[7] = 42;
        tgt[14] += 100;
        self->s3_want[1] = 2500;
        break;
    case 'Q': case 'i':
        tgt[1] -= 5;
        /* fall through */
    case 'd':
        tgt[13] = 70;
        tgt[15] = 80;
        tgt[14] = 80;
        tgt[3] -= 12;
        tgt[4] += 20;
        break;
    case 'U':
        tgt[3] += 5;
        /* fall through */
    case 'h': case 'q':
        tgt[3] -= 12;
        tgt[4] += 20;
        tgt[14] += 100;
        break;
    case 'a':
        tgt[1] -= 5;
        tgt[3] -= 26;
        tgt[7] = 47;
        tgt[13] = 70;
        tgt[15] = 80;
        tgt[14] = 80;
        tgt[6] -= 10;
        if (!(F0(PREV) & 4))
            tgt[18] = 15;
        break;
    case 'b':
        tgt[1] -= 5;
        tgt[7] = 46;
        tgt[13] += 80;
        tgt[14] += 50;
        tgt[15] += 110;
        if (!(F0(PREV) & 4))
            tgt[18] = 15;
        break;
    case 'u':
        tgt[4] += 22;
        /* fall through */
    case 'O': case 'c': case 'o':
        tgt[10] = 1200;
        self->s3_want[1] = 1200;
        tgt[1] -= 7;
        lvl[10] = 1200;
        tgt[11] = 1700;
        self->s3_want[2] = 1700;
        tgt[13] = 70;
        tgt[14] = 96;
        tgt[15] = 120;
        lvl[11] = 1700;
        tgt[8] = 0;
        tgt[5] = 0;
        tgt[6] = 0;
        tgt[7] = 0;
        break;
    case 'w':
        tgt[1] -= 7;
        tgt[0] += 5;
        break;
    default:
        break;
    }
    if (tgt[10] > tgt[11] - 200)
        tgt[10] = tgt[11] - 200;
}

/* @0x10021160 */
void TV_THISCALL Phone_K(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    t[17].mode = 1;
    if (NEXT == 'x') {
        t[1].mode = 4;
        t[1].hold = g_place_hold[6];
        for (i = 3; i < 9; i++) {
            t[i].mode = 5;
            t[i].hold = g_place_hold[6];
            t[i].early = 0;
        }
        t[8].hold = 1;
        if (F100(NEXT2) & 2) {
            tgt[4] += 22;
            tgt[6] -= 10;
        }
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
    } else {
        tgt[1] = 0;
    }
    t[17].frac = 0x67c8;
    if (NEXT == 'x') {
        switch (NEXT2) {
        case 'E': case 'e':
            tgt[8] -= 5;
            /* fall through */
        case 'A':
            Stop_RaiseF1(self);
            tgt[3] -= 19;
            tgt[5] += 16;
            tgt[14] += 100;
            tgt[1] -= 2;
            break;
        case 'I':
            tgt[10] = 2500;
            self->s3_want[1] = 2500;
            tgt[1] -= 10;
            tgt[8] -= 10;
            tgt[3] -= 19;
            tgt[4] -= 22;
            tgt[6] -= 20;
            tgt[14] += 100;
            break;
        case 'O': case 'c': case 'o': case 'u':
            Stop_RaiseF1(self);
            tgt[10] = 1400;
            self->s3_want[1] = 1400;
            tgt[1] -= 2;
            tgt[8] = 0;
            tgt[5] = 0;
            tgt[6] = 0;
            tgt[7] = 0;
            tgt[13] = 70;
            tgt[14] = 96;
            tgt[15] = 120;
            tgt[11] = 1700;
            self->s3_want[2] = 1700;
            break;
        case 'U':
            tgt[1] -= 2;
            tgt[8] -= 13;
            tgt[4] -= 22;
            tgt[6] += 10;
            tgt[7] += 6;
            break;
        case 'b':
            tgt[1] -= 2;
            tgt[4] -= 22;
            tgt[13] -= 180;
            tgt[14] -= 140;
            tgt[15] -= 170;
            t[13].frac = 0;
            t[14].frac = 0;
            t[15].frac = 0;
            /* fall through */
        case 'a':
            tgt[3] -= 19;
            tgt[5] += 16;
            /* fall through */
        case '@':
            tgt[1] -= 2;
            Stop_RaiseF1(self);
            break;
        case 'd': case 'i':
            tgt[13] -= 180;
            tgt[14] -= 140;
            tgt[15] -= 170;
            /* fall through */
        case 'Q': case 'q':
            Stop_RaiseF1(self);
            tgt[3] -= 12;
            tgt[4] -= 2;
            tgt[1] -= 2;
            break;
        case 'h':
            tgt[3] -= 12;
            tgt[4] -= 2;
            tgt[14] += 100;
            break;
        case 'w':
            Stop_RaiseF1(self);
            break;
        default:
            break;
        }
    } else {
        switch (NEXT) {
        case 'L': case 'M': case 'N': case 'R': case 'n':
        case '~':
            Stop_RaiseF1(self);
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case '@': case 'A': case 'E': case 'L': case 'Q':
    case 'R': case 'U': case 'Y': case 'a': case 'e':
    case 'h': case 'q': case 'w':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'C': case 'F': case 'S': case 'r':
        Stop_AfterNoVoice(self);
        Stop_AfterFricative(self);
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'I':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        tgt[11] = 2500;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'J': case 'V': case 'Z':
        Stop_AfterVowel(self);
        Stop_AfterFricative(self);
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 0;
        t[0].shape = 0;
        break;
    case 'M': case 'N': case 'n': case '~':
        t[17].shape = 1;
        Stop_Breathe(self);
        Stop_Widen(self);
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
        break;
    case 'O': case 'W': case 'o': case 'u':
        Stop_Breathe(self);
        Stop_Widen(self);
        Stop_AfterVowel(self);
        tgt[10] = lvl[10];
        break;
    case 'b': case 'd': case 'i':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    case 'c':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
        tgt[10] = lvl[10];
        break;
    case 'x':
        Stop_Breathe(self);
        /* fall through */
    case ' ':
        Stop_AfterNoVoice(self);
        tgt[10] = lvl[9] * 2 - 400 + lvl[10];
        break;
    default:
        break;
    }
    if (tgt[10] > tgt[11] - 200)
        tgt[10] = tgt[11] - 200;
}

/* @0x10021780 */
void TV_THISCALL Phone_P(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;
    int i;

    t[17].mode = 1;
    if (NEXT == 'x') {
        t[1].mode = 4;
        t[1].hold = g_place_hold[1];
        for (i = 3; i < 9; i++) {
            t[i].mode = 5;
            t[i].hold = g_place_hold[1];
            t[i].early = 0;
        }
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
    } else {
        tgt[1] = 0;
    }
    t[17].frac = 0x67c8;
    if (NEXT == 'x') {
        switch (NEXT2) {
        case 'A':
            tgt[13] += 50;
            tgt[14] += 10;
            tgt[15] -= 34;
            Stop_RaiseF1(self);
            break;
        case 'E': case 'Q': case 'e': case 'q':
            tgt[1] -= 5;
            tgt[8] -= 5;
            Stop_RaiseF1(self);
            break;
        case 'I': case 'U': case 'u':
            tgt[1] -= 10;
            tgt[8] -= 5;
            Stop_RaiseF1(self);
            break;
        case 'O': case 'o':
            tgt[1] -= 10;
            tgt[8] -= 10;
            Stop_RaiseF1(self);
            break;
        case 'b': case 'c': case 'd': case 'i':
            tgt[1] -= 10;
            tgt[8] -= 10;
            tgt[13] -= 180;
            tgt[14] -= 110;
            tgt[15] -= 100;
            if (NEXT2 == 'c')
                tgt[13] = 200;
            Stop_RaiseF1(self);
            break;
        case 'w':
            tgt[1] -= 7;
            tgt[8] -= 5;
            /* fall through */
        case '@': case 'a':
            Stop_RaiseF1(self);
            break;
        default:
            break;
        }
    } else {
        switch (NEXT) {
        case 'L': case 'M': case 'N': case 'R': case 'n':
        case '~':
            Stop_RaiseF1(self);
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case ' ':
        Stop_AfterNoVoice(self);
        t[10].frac = 0x4010;
        break;
    case '@': case 'A': case 'E': case 'L': case 'Q':
    case 'R': case 'U': case 'Y': case 'a': case 'e':
    case 'h': case 'q':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        t[10].frac = 0x4010;
        break;
    case 'C': case 'F': case 'S': case 'r':
        Stop_AfterNoVoice(self);
        Stop_AfterFricative(self);
        t[10].frac = 0x4010;
        break;
    case 'I':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        t[10].frac = 0x4010;
        t[11].frac = 0x67c8;
        tgt[10] = 1550;
        break;
    case 'J': case 'V': case 'Z':
        Stop_AfterVowel(self);
        Stop_AfterFricative(self);
        t[10].frac = 0x4010;
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 0;
        t[0].shape = 0;
        break;
    case 'M': case 'N': case 'n': case '~':
        t[17].shape = 1;
        Stop_Breathe(self);
        Stop_Widen(self);
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
        break;
    case 'O': case 'W': case 'o': case 'u':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        t[10].frac = 0x4010;
        tgt[10] = 600;
        break;
    case 'c':
        tgt[10] = 600;
        /* fall through */
    case 'b': case 'd': case 'i':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        t[10].frac = 0x4010;
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
        break;
    case 'x':
        Stop_AfterNoVoice(self);
        Stop_Breathe(self);
        t[10].frac = 0x4010;
        break;
    default:
        break;
    }
}

/* @0x10021c20 */
void TV_THISCALL Phone_T(Engine *self)
{
    Track *t = self->track;
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;
    int i;

    t[17].mode = 1;
    switch (NEXT) {
    default:
        tgt[1] = 0;
        break;
    case 'x':
        t[8].hold = 1;
        /* fall through */
    case 'C': case 'F': case 'S': case 'r':
        t[1].mode = 4;
        t[1].hold = g_place_hold[3];
        for (i = 3; i < 9; i++) {
            t[i].mode = 5;
            t[i].hold = g_place_hold[3];
            t[i].early = 0;
        }
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
        break;
    }
    t[17].frac = 0x67c8;
    if (NEXT == 'x') {
        switch (NEXT2) {
        case 'I':
            tgt[7] = 42;
            /* fall through */
        case 'E':
            tgt[1] -= 5;
            tgt[8] -= 5;
            self->s3_want[1] = 1850;
            tgt[10] = 1850;
            break;
        case 'c': case 'i':
            tgt[13] -= 180;
            tgt[14] -= 100;
            tgt[15] -= 140;
            /* fall through */
        case '@': case 'A': case 'O': case 'Q': case 'U':
        case 'a': case 'b': case 'd': case 'e': case 'o':
        case 'q': case 'u':
            tgt[1] -= 5;
            /* fall through */
        case 'w':
            tgt[8] -= 5;
            Stop_RaiseF1(self);
            break;
        default:
            break;
        }
    } else {
        switch (NEXT) {
        case 'L': case 'M': case 'N': case 'R': case 'n':
        case '~':
            Stop_RaiseF1(self);
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case ' ':
        Stop_AfterNoVoice(self);
        break;
    case '@': case 'A': case 'E': case 'L': case 'O':
    case 'Q': case 'R': case 'U': case 'W': case 'Y':
    case 'a': case 'e': case 'h': case 'o': case 'q':
    case 'u': case 'w':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        break;
    case 'C': case 'F': case 'S': case 'r':
        Stop_AfterNoVoice(self);
        Stop_AfterFricative(self);
        break;
    case 'I':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        tgt[11] = 3000;
        break;
    case 'J': case 'V': case 'Z':
        Stop_AfterVowel(self);
        Stop_AfterFricative(self);
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 0;
        t[0].shape = 0;
        break;
    case 'M': case 'N': case 'n': case '~':
        t[17].shape = 1;
        Stop_Breathe(self);
        Stop_Widen(self);
        if (!(st->ctl->flags & 0x20))
            tgt[1] -= 3;
        break;
    case 'b': case 'c': case 'd': case 'i':
        Stop_AfterVowel(self);
        Stop_Breathe(self);
        Stop_Widen(self);
        break;
    case 'x':
        Stop_AfterNoVoice(self);
        Stop_Breathe(self);
        break;
    default:
        break;
    }
}
