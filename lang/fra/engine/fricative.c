/*
 * Fricatives.
 */
#include "phone.h"

/* The noise begins under what is before it. */
/* @0x1001cf80 */
void TV_THISCALL Fric_Breathe(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;
    int i;

    if (t[1].mode == 5) {
        for (i = 1; i <= 8; i++) {
            if (i == 2)
                continue;
            t[i].early = 2;
            t[i].shape = 3;
        }
    } else {
        for (i = 1; i <= 8; i++) {
            if (i == 2)
                continue;
            t[i].mode = 5;
            t[i].shape = 3;
            t[i].early = 1;
            t[i].hold = 0;
        }
    }
    t[2].mode = 5;
    t[2].early = 1;
    t[2].hold = 0;
    t[2].fwd = 3;
    lvl[2] = 36;
}

/* @0x1001d010 */
void TV_THISCALL Fric_VoicedAfterNasal(Engine *self)
{
    Track *t = self->track;

    shape_but_2(t, 1);
    shapes(t, 9, 8, 2);
    t[0].shape = 2;
    t[2].shape = 2;
    t[9].frac = 0x47c0;
    t[11].frac = 0x4010;
    t[9].fwd = (t[9].fwd >> 1) + 1;
}

/* @0x1001d080 */
void TV_THISCALL Fric_AfterNasal(Engine *self)
{
    Track *t = self->track;

    t[13].mode = 6;
    t[13].early = 6;
    t[17].shape = 1;
    t[13].delta = 100;
    Fric_Breathe(self);
    shapes(t, 9, 8, 2);
    t[2].shape = 2;
    t[0].shape = 2;
    t[9].frac = 0x47c0;
    t[11].frac = 0x4010;
    t[9].fwd = (t[9].fwd >> 1) + 1;
}

/* @0x1001d100 */
void TV_THISCALL Fric_AfterFricative(Engine *self)
{
    Track *t = self->track;

    t[17].shape = 0;
    t[0].shape = 0;
    shape_but_2(t, 3);
    t[10].frac = 0;
    t[11].frac = 0;
    t[9].frac = 0x4010;
    if (PREV == 'C')
        t[10].fwd += 3;
}

/* @0x1001d160 */
void TV_THISCALL Fric_VoicedAfterFricative(Engine *self)
{
    Track *t = self->track;

    t[17].shape = 2;
    t[0].shape = 2;
    t[17].frac = 0x1710;
    shape_but_2(t, 3);
    t[10].frac = 0;
    t[11].frac = 0;
    t[9].frac = 0x4010;
    if (PREV == 'C')
        t[10].fwd += 3;
}

/* @0x1001d1d0 */
void TV_THISCALL Fric_AfterVoiced(Engine *self)
{
    Track *t = self->track;

    shape_but_2(t, 3);
    t[10].frac = 0;
    t[11].frac = 0;
    t[9].frac = 0x4010;
    if (PREV == 'J')
        t[10].fwd += 3;
}

/* @0x1001d220 */
void TV_THISCALL Fric_AfterStop(Engine *self)
{
    Track *t = self->track;
    int32_t *lvl = self->s3_level;

    t[2].shape = 2;
    shapes(t, 3, 6, 2);
    t[9].frac = 0x4010;
    t[9].fwd = (t[9].fwd >> 1) + 1;
    t[10].frac = 0;
    t[11].frac = 0;
    if (PREV == 'K' || PREV == 'G') {
        lvl[10] = self->s3_want[0] * 2 - 400 + self->s3_want[1];
        if (lvl[11] - 200 < lvl[10])
            lvl[10] = lvl[11] - 200;
    }
}

/* A short one is louder, unless another is next. */
/* @0x1001d2b0 */
void TV_THISCALL Fric_Short(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;

    switch (NEXT) {
    case 'C': case 'F': case 'J': case 'S': case 'V':
    case 'Z': case 'r':
        break;
    default:
        if (st->ctl->arg < 8u)
            tgt[1] += 8 - (int32_t)st->ctl->arg;
        break;
    }
}

/* The same again. */
/* @0x1001d340 */
void TV_THISCALL Fric_VoicedShort(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    int32_t *tgt = self->s3_target;

    switch (NEXT) {
    case 'C': case 'F': case 'J': case 'S': case 'V':
    case 'Z': case 'r':
        break;
    default:
        if (st->ctl->arg < 8u)
            tgt[1] += 8 - (int32_t)st->ctl->arg;
        break;
    }
}

/* @0x1001d3d0 */
void TV_THISCALL Fric_AfterVowel(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target;

    t[0].fwd += 2;
    tgt[9] = 850;
}

/* @0x1001d3f0 */
void TV_THISCALL Fric_Voice(Engine *self)
{
    int32_t *tgt = self->s3_target;

    tgt[18] = 8;
    tgt[19] = 15;
}

/* @0x1001d410 */
void TV_THISCALL Phone_C(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    t[17].mode = 1;
    t[17].frac = 0x67c8;
    if (NEXT == ' ') {
        tgt[1] -= 4;
    } else if (NEXT == 'x') {
        for (i = 1; i <= 8; i++) {
            if (i == 2)
                continue;
            t[i].mode = 5;
            t[i].hold = g_place_hold[4];
            t[i].early = 0;
        }
        if (!(F200(NEXT2) & 0x40)) {
            tgt[9] = tgt[9] + 100;
            self->s3_want[0] = tgt[9];
        }
        switch (NEXT2) {
        case 'O': case 'Q': case 'U': case 'c': case 'd':
        case 'o': case 'q': case 'u':
            tgt[10] = tgt[10] - 50;
            self->s3_want[1] = tgt[10];
            tgt[11] = tgt[11] - 200;
            self->s3_want[2] = tgt[11];
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case ' ':
        t[17].shape = 0;
        t[0].shape = 0;
        Fric_Short(self);
        break;
    case '@': case 'A': case 'E': case 'I': case 'L':
    case 'O': case 'Q': case 'R': case 'U': case 'W':
    case 'Y': case 'a': case 'b': case 'c': case 'd':
    case 'e': case 'h': case 'i': case 'o': case 'q':
    case 'u': case 'w':
        Fric_AfterVowel(self);
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        t[10].fwd += 3;
        break;
    case 'B': case 'D': case 'G':
        t[17].shape = 1;
        t[0].shape = 2;
        Fric_AfterStop(self);
        break;
    case 'C': case 'F': case 'S': case 'r':
        Fric_AfterFricative(self);
        break;
    case 'J': case 'V': case 'Z':
        t[17].shape = 1;
        t[0].shape = 1;
        Fric_AfterVoiced(self);
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 0;
        t[0].shape = 0;
        Fric_AfterStop(self);
        break;
    case 'M':
        Fric_AfterNasal(self);
        t[10].frac = 0x67c8;
        t[10].shape = 3;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Fric_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'n':
        Fric_AfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
        lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
        break;
    case '~':
        Fric_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* @0x1001d7e0 */
void TV_THISCALL Phone_F(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    t[17].mode = 1;
    t[17].frac = 0x67c8;
    t[1].frac = 0x4010;
    if (NEXT == ' ') {
        tgt[1] -= 4;
    } else if (NEXT == 'x') {
        for (i = 1; i <= 8; i++) {
            if (i == 2)
                continue;
            t[i].mode = 5;
            t[i].hold = g_place_hold[1];
            t[i].early = 0;
        }
        if (!(F200(NEXT2) & 0x40)) {
            self->s3_want[0] = self->s3_want[0] + 100;
            tgt[9] = self->s3_want[0];
        }
    }
    switch (PREV) {
    case ' ':
        t[17].shape = 0;
        t[0].shape = 0;
        Fric_Short(self);
        break;
    case '@': case 'A': case 'E': case 'L': case 'Q':
    case 'R': case 'U': case 'Y': case 'a': case 'b':
    case 'd': case 'e': case 'h': case 'i': case 'q':
    case 'w':
        Fric_AfterVowel(self);
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        break;
    case 'B': case 'D': case 'G':
        t[17].shape = 1;
        t[0].shape = 2;
        Fric_AfterStop(self);
        break;
    case 'C': case 'F': case 'S': case 'r':
        Fric_AfterFricative(self);
        break;
    case 'I':
        Fric_AfterVowel(self);
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[9].frac = 0x4010;
        t[10].frac = 0x7ffe;
        t[11].frac = 0x67c8;
        tgt[10] = 1550;
        break;
    case 'J': case 'V': case 'Z':
        t[17].shape = 2;
        t[0].shape = 2;
        Fric_AfterVoiced(self);
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 0;
        t[0].shape = 0;
        Fric_AfterStop(self);
        break;
    case 'M':
        Fric_AfterNasal(self);
        t[10].frac = 0x67c8;
        t[10].shape = 3;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Fric_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'O': case 'W': case 'c': case 'o': case 'u':
        Fric_AfterVowel(self);
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        tgt[10] = 600;
        break;
    case 'n':
        Fric_AfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
        lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
        break;
    case '~':
        Fric_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* @0x1001dbf0 */
void TV_THISCALL Phone_J(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    Fric_Voice(self);
    if (NEXT == ' ') {
        tgt[1] -= 4;
    } else {
        switch (NEXT) {
        case '@': case 'A': case 'E': case 'I': case 'L':
        case 'M': case 'N': case 'O': case 'Q': case 'R':
        case 'U': case 'W': case 'Y': case 'a': case 'b':
        case 'c': case 'd': case 'e': case 'h': case 'i':
        case 'n': case 'o': case 'q': case 'u': case 'w':
        case 'x': case '~':
            for (i = 1; i <= 8; i++) {
                if (i == 2)
                    continue;
                t[i].mode = 5;
                t[i].hold = 1;
                t[i].early = 0;
            }
            switch (NEXT2) {
            case 'O': case 'Q': case 'U': case 'c': case 'd':
            case 'o': case 'q': case 'u':
                tgt[10] = tgt[10] - 50;
                self->s3_want[1] = tgt[10];
                tgt[11] = tgt[11] - 200;
                self->s3_want[2] = tgt[11];
                break;
            default:
                break;
            }
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case ' ':
        t[17].shape = 2;
        t[0].shape = 2;
        t[17].frac = 0x1710;
        Fric_Short(self);
        break;
    case '@': case 'A': case 'E': case 'I': case 'O':
    case 'Q': case 'U': case 'a': case 'b': case 'c':
    case 'd': case 'e': case 'i': case 'o': case 'q':
    case 'u': case 'w':
        shape_but_2(t, 1);
        Fric_VoicedShort(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        t[10].fwd += 3;
        break;
    case 'B': case 'D': case 'G':
        t[0].shape = 2;
        Fric_AfterStop(self);
        break;
    case 'C': case 'F': case 'S': case 'r':
        Fric_VoicedAfterFricative(self);
        break;
    case 'J': case 'V': case 'Z':
        Fric_AfterVoiced(self);
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 2;
        t[0].shape = 2;
        t[17].frac = 0x1710;
        Fric_AfterStop(self);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        shape_but_2(t, 1);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        t[10].fwd = 3;
        break;
    case 'M':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x67c8;
        t[10].shape = 3;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'n':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
        lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
        break;
    case '~':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* r, an R with no voice. */
/* @0x1001e050 */
void TV_THISCALL Phone_Rr(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    t[17].mode = 1;
    t[17].frac = 0x67c8;
    if (NEXT == ' ') {
        tgt[1] -= 4;
    } else {
        switch (NEXT) {
        case '@': case 'A': case 'E': case 'I': case 'L':
        case 'M': case 'N': case 'O': case 'Q': case 'R':
        case 'U': case 'W': case 'Y': case 'a': case 'b':
        case 'c': case 'd': case 'e': case 'h': case 'i':
        case 'n': case 'o': case 'q': case 'u': case 'w':
        case '~':
            for (i = 1; i <= 8; i++) {
                if (i == 2)
                    continue;
                t[i].mode = 5;
                t[i].hold = g_place_hold[6];
                t[i].early = 0;
            }
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case '@': case 'A': case 'E': case 'Q': case 'U':
    case 'a': case 'b': case 'd': case 'e': case 'i':
    case 'q':
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[9].frac = 0x4010;
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        break;
    case 'C': case 'F': case 'S': case 'r':
        Fric_AfterFricative(self);
        t[3].fwd = 3;
        t[4].fwd = 3;
        t[5].fwd = 3;
        t[6].fwd = 3;
        t[8].fwd = 3;
        break;
    case 'I':
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[9].frac = 0x4010;
        tgt[11] = 2500;
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 0;
        t[0].shape = 0;
        t[1].shape = 2;
        Fric_AfterStop(self);
        lvl[1] = 60;
        if (PREV == 'K') {
            t[9].fwd = 10;
            t[10].fwd = 10;
            t[11].fwd = 10;
        } else {
            t[9].fwd = 7;
            t[10].fwd = 7;
            t[11].fwd = 7;
        }
        break;
    case 'O': case 'c': case 'o': case 'u':
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        tgt[10] = lvl[10];
        break;
    default:
        break;
    }
    if (tgt[10] > tgt[11] - 200)
        tgt[10] = tgt[11] - 200;
}

/* @0x1001e3c0 */
void TV_THISCALL Phone_S(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    t[17].mode = 1;
    t[17].frac = 0x67c8;
    if (NEXT == ' ') {
        tgt[1] -= 4;
    } else if (NEXT == 'x') {
        for (i = 1; i <= 8; i++) {
            if (i == 2)
                continue;
            t[i].mode = 5;
            t[i].hold = g_place_hold[3];
            t[i].early = 0;
        }
        if (!(F200(NEXT2) & 0x40)) {
            self->s3_want[0] = self->s3_want[0] + 100;
            tgt[9] = self->s3_want[0];
        }
    }
    switch (PREV) {
    case ' ':
        t[17].shape = 0;
        t[0].shape = 0;
        Fric_Short(self);
        break;
    case '@': case 'A': case 'E': case 'L': case 'O':
    case 'Q': case 'R': case 'U': case 'W': case 'Y':
    case 'a': case 'b': case 'c': case 'd': case 'e':
    case 'h': case 'i': case 'o': case 'q': case 'u':
    case 'w':
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        break;
    case 'B': case 'D': case 'G':
        t[17].shape = 1;
        t[0].shape = 2;
        Fric_AfterStop(self);
        break;
    case 'C': case 'F': case 'S': case 'r':
        Fric_AfterFricative(self);
        break;
    case 'I':
        t[13].delta = 100;
        t[17].shape = 1;
        t[0].shape = 1;
        t[13].mode = 6;
        t[13].early = 6;
        Fric_Breathe(self);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        tgt[11] = 3000;
        break;
    case 'J': case 'V': case 'Z':
        t[17].shape = 1;
        t[0].shape = 1;
        Fric_AfterVoiced(self);
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 0;
        t[0].shape = 0;
        Fric_AfterStop(self);
        break;
    case 'M':
        Fric_AfterNasal(self);
        t[10].frac = 0x67c8;
        t[10].shape = 3;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Fric_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'n':
        Fric_AfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
        lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
        break;
    case '~':
        Fric_AfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* @0x1001e740 */
void TV_THISCALL Phone_V(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    Fric_Voice(self);
    tgt[13] += 100;
    t[0].fwd += 3;
    if (NEXT == ' ') {
        tgt[1] -= 4;
    } else {
        switch (NEXT) {
        case '@': case 'A': case 'E': case 'I': case 'L':
        case 'M': case 'N': case 'O': case 'Q': case 'R':
        case 'U': case 'W': case 'Y': case 'a': case 'b':
        case 'c': case 'd': case 'e': case 'h': case 'i':
        case 'n': case 'o': case 'q': case 'u': case 'w':
        case 'x': case '~':
            for (i = 1; i <= 8; i++) {
                if (i == 2)
                    continue;
                t[i].mode = 5;
                t[i].hold = 1;
                t[i].early = 0;
            }
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case ' ':
        t[17].shape = 2;
        t[0].shape = 2;
        t[17].frac = 0x1710;
        Fric_Short(self);
        break;
    case '@': case 'A': case 'E': case 'I': case 'Q':
    case 'U': case 'a': case 'b': case 'd': case 'e':
    case 'i': case 'q': case 'w':
        shape_but_2(t, 1);
        Fric_VoicedShort(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        break;
    case 'B': case 'D': case 'G':
        t[0].shape = 2;
        Fric_AfterStop(self);
        break;
    case 'C': case 'F': case 'S': case 'r':
        Fric_VoicedAfterFricative(self);
        break;
    case 'J': case 'V': case 'Z':
        Fric_AfterVoiced(self);
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 2;
        t[0].shape = 2;
        t[17].frac = 0x1710;
        Fric_AfterStop(self);
        break;
    case 'L': case 'R': case 'Y': case 'h':
        shape_but_2(t, 1);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        break;
    case 'M':
        Fric_VoicedAfterNasal(self);
        t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'O': case 'c': case 'o': case 'u':
        shape_but_2(t, 1);
        Fric_VoicedShort(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        tgt[10] = 600;
        if (!(F100(NEXT) & 2))
            tgt[1] += 3;
        break;
    case 'W':
        shape_but_2(t, 1);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        tgt[10] = 600;
        break;
    case 'n':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
        lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
        break;
    case '~':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}

/* @0x1001ebc0 */
void TV_THISCALL Phone_Z(Engine *self)
{
    Track *t = self->track;
    int32_t *tgt = self->s3_target, *lvl = self->s3_level;
    int i;

    Fric_Voice(self);
    if (NEXT == ' ') {
        tgt[1] -= 4;
    } else {
        switch (NEXT) {
        case '@': case 'A': case 'E': case 'I': case 'L':
        case 'M': case 'N': case 'O': case 'Q': case 'R':
        case 'U': case 'W': case 'Y': case 'a': case 'b':
        case 'c': case 'd': case 'e': case 'h': case 'i':
        case 'n': case 'o': case 'q': case 'u': case 'w':
        case 'x': case '~':
            for (i = 1; i <= 8; i++) {
                if (i == 2)
                    continue;
                t[i].mode = 5;
                t[i].hold = 1;
                t[i].early = 0;
            }
            break;
        default:
            break;
        }
    }
    switch (PREV) {
    case ' ':
        t[17].shape = 2;
        t[0].shape = 2;
        t[17].frac = 0x1710;
        Fric_Short(self);
        break;
    case '@': case 'A': case 'E': case 'O': case 'Q':
    case 'U': case 'a': case 'b': case 'c': case 'd':
    case 'e': case 'i': case 'o': case 'q': case 'u':
    case 'w':
        shape_but_2(t, 1);
        Fric_VoicedShort(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        break;
    case 'B': case 'D': case 'G':
        t[0].shape = 2;
        Fric_AfterStop(self);
        break;
    case 'C': case 'F': case 'S': case 'r':
        Fric_VoicedAfterFricative(self);
        break;
    case 'I':
        shape_but_2(t, 1);
        Fric_VoicedShort(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        tgt[11] = 3000;
        break;
    case 'J': case 'V': case 'Z':
        Fric_AfterVoiced(self);
        break;
    case 'K': case 'P': case 'T':
        t[17].shape = 2;
        t[0].shape = 2;
        t[17].frac = 0x1710;
        Fric_AfterStop(self);
        break;
    case 'L': case 'R': case 'W': case 'Y': case 'h':
        shape_but_2(t, 1);
        Fric_Short(self);
        t[10].frac = 0x7ffe;
        t[11].frac = 0x7ffe;
        t[9].frac = 0x4010;
        break;
    case 'M':
        Fric_VoicedAfterNasal(self);
        t[10].shape = 3;
        t[10].frac = 0x67c8;
        lvl[10] = 0;
        lvl[11] = 2200;
        break;
    case 'N':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 1650;
        lvl[11] = 2770;
        break;
    case 'n':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x67c8;
        lvl[10] = (self->s3_want[1] + lvl[10]) / 2;
        lvl[11] = (self->s3_want[2] + lvl[11]) / 2;
        break;
    case '~':
        Fric_VoicedAfterNasal(self);
        t[10].frac = 0x4010;
        lvl[10] = 2300;
        lvl[11] = 2350;
        break;
    default:
        break;
    }
}
