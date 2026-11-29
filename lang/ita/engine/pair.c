/*
 * Stage 3: the pairs of phonemes the engine has numbers of its own for.
 *
 * Stage3_Build looks every pair up in a bit matrix before anything else, and
 * a pair that is in it skips all the general corrections and comes here.  So
 * this starts by doing what the last two of them would have -- the blend and
 * the average -- and then goes through the cases: j, g, N, M and L beside a
 * vowel, and after those the stops G, K and T, going into one, out of one,
 * and a stop twice over.
 *
 * Everything is a target or a length written into a track's parameters.  A
 * track's seven are its mode, the lengths of the glide out of the phoneme
 * before and into this one, how long it lasts, the level where the two
 * glides meet as each sees it, and the level this phoneme settles at; so
 * what most of these say is where between the two levels the meeting point
 * is, and how quickly each side gets there.
 *
 * Spanish has no such matrix.  Where it treats pairs of its own it does so
 * with the cluster records in its segment files, which Italian lacks.
 */
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];
/* The class selector and the closure length for each class; see adjust.c. */
/* @0x1005efd0 */
extern const tv_ref g_1005efd0p;
/* @0x1005c740 */
extern const uint8_t g_1005c740[8];

static int32_t pr_at(int32_t v, int32_t row)
{
    return g_100546c8[v | row];
}

#define P(t, c)   (self->trk_param[t][c])
#define W(t)      (self->trk_490[t])

/* Both halves of a track's meeting point. */
static void pr_meet(Engine *self, int32_t t, int32_t v)
{
    P(t, 5) = v;
    P(t, 4) = v;
}

/* Half way between the level before and the level to come. */
static int32_t pr_mid(Engine *self, int32_t t)
{
    return (P(t, 6) + W(t)) >> 1;
}

/* The same, but so much of one and so much of the other. */
static int32_t pr_mix(Engine *self, int32_t t, int32_t new_, int32_t old)
{
    return Synth_MulQ15(P(t, 6), new_) + Synth_MulQ15(W(t), old);
}

/* The blend and the average the general path ends with; see Track_Adjust and
 * Track_Average in adjust.c, of which this is the plainer half. */
static void pr_start(Engine *self, int32_t cc, int32_t cu)
{
    int32_t i, v, t, lim;

    if (P(0, 6) > 0 || P(2, 6) > 0)
        for (i = 10; i < 13; i++) {
            v = P(i - 1, 6) + 0xc8;
            if (P(i, 6) < v)
                P(i, 6) = v;
        }

    for (i = 0; i < 22; i++) {
        if (P(i, 2) > self->s3_1fe8)
            P(i, 2) = self->s3_1fe8;
        P(i, 1) = P(i, 2);
        if (P(i, 3) > 0x3c)
            P(i, 3) = 0x3c;
        if (i >= 9)
            pr_meet(self, i,
                    Synth_MulQ15(W(i), 0x7ffe - self->trk_4e8[i]) +
                    Synth_MulQ15(P(i, 6), self->trk_4e8[i]));
    }
    P(21, 0) = 4;
    P(17, 2) = P(17, 3);
    if (P(17, 3) < 7)
        P(17, 2) = 7;
    if (P(17, 2) > self->s3_1fe8)
        P(17, 2) = self->s3_1fe8;
    P(17, 1) = 0;

    for (i = 0; i < 9; i++) {
        v = pr_mid(self, i);
        P(i, 5) = v;
        lim = cc == ' ' ? 0xf : 9;
        if (i == 2)
            lim = 0;
        if (!(pr_at(cu, 0) & 4))
            lim = 0xa;
        if (i > 2)
            lim = 0;
        if (i == 0 && (pr_at(cc, 0) & 0x10) && cu == ' ')
            lim = 0x14;
        t = P(i, 6) - lim;
        if (t > v)
            P(i, 5) = t;
        t = W(i) - lim;
        if (P(i, 5) < t)
            P(i, 5) = t;
        P(i, 4) = P(i, 5);
    }
}

/* @0x1000fa10 */
void TV_THISCALL Pair_Build(Engine *self)
{
    int32_t cc = (int32_t)(int8_t)self->stage_ctx[3].ctl->value;
    int32_t cu = (int32_t)(int8_t)self->stage_ctx[3].cur->value;
    int32_t sc = (int32_t)(int8_t)self->stage_ctx[3].scan->value;
    int32_t fc = pr_at(cc, 0x100);      /* row 2 of each of the three */
    int32_t fu = pr_at(cu, 0x100);
    int32_t fs = pr_at(sc, 0x100);
    int32_t i, v;

    pr_start(self, cc, cu);
    P(21, 0) = 4;

    if (cc == 'j' || cu == 'j') {
        for (i = 9; i < 16; i++) {
            P(i, 2) = 4;
            P(i, 1) = 4;
        }
        P(0, 2) = 4;
        P(0, 1) = 4;
        pr_meet(self, 9, pr_mid(self, 9));
        if (cu == 'j')
            P(9, 1) = 6;
        pr_meet(self, 10, 0x640);
        P(14, 1) = cu == 'j' ? 3 : 5;
        P(10, 1) = cu == 'j' ? 3 : 5;
        P(14, 2) = cu == 'j' ? 5 : 8;
        P(10, 2) = cu == 'j' ? 5 : 8;
        pr_meet(self, 14, 0x12c);
        pr_meet(self, 11, 0x960);
        if ((cc == 'j' && (fu & 0x20)) || ((fc & 0x20) && cu == 'j')) {
            pr_meet(self, 10, 0x708);
            pr_meet(self, 11, 0xa8c);
        }
        if (cc == 'E' && cu == 'j') {
            pr_meet(self, 9, 0x12c);
            pr_meet(self, 10, 0x79e);
            pr_meet(self, 11, 0xbb8);
        }
    }

    if (cc == 'g' || cu == 'g') {
        for (i = 9; i < 17; i++) {
            P(i, 2) = 4;
            P(i, 1) = 4;
        }
        if (!(fu & 0x20) && cc == 'g') {
            P(10, 1) = 6;
            P(10, 2) = 7;
            pr_meet(self, 10, 0x640);
        }
        if (cu == 'g' && !(fc & 0x20)) {
            P(10, 1) = 3;
            pr_meet(self, 10, 0x640);
        }
        if (cc == 'g') {
            P(16, 6) = 0x1c2;
            P(11, 2) = 6;
            v = pr_mix(self, 11, 0x19a0, 0x665e);
        } else {
            v = pr_mix(self, 11, 0x665e, 0x19a0);
        }
        pr_meet(self, 11, v);
        pr_meet(self, 14, 0x96);
        pr_meet(self, 15, 0x12c);
        P(0, 0) = 7;
        pr_meet(self, 0, pr_mid(self, 0));
        P(16, 0) = 7;
        pr_meet(self, 16, pr_mid(self, 16));
    }

    if ((cc == 'N' && (fu & 2)) || ((fc & 2) && cu == 'N')) {
        for (i = 9; i < 17; i++) {
            pr_meet(self, i, pr_mid(self, i));
            P(i, 2) = 2;
            P(i, 1) = 2;
        }
        pr_meet(self, 0, pr_mid(self, 0));
        P(0, 2) = 2;
        P(0, 1) = 2;
        pr_meet(self, 13, P(13, 6));
        if (cc == 'N') {
            P(16, 1) = 4;
            pr_meet(self, 16, P(16, 6));
        }
        pr_meet(self, 11, 0xa8c);
        pr_meet(self, 10, (fu & 0x20) || (fc & 0x20) ? 0x6a4 : 0x578);
        if (fu & 2) {
            P(10, 1) = 5;
            P(10, 2) = 6;
        }
        if (fc & 2) {
            P(10, 1) = 3;
            P(10, 2) = 5;
        }
    }

    if ((cc == 'M' && (fu & 2)) || ((fc & 2) && cu == 'M')) {
        for (i = 9; i < 17; i++) {
            pr_meet(self, i, pr_mid(self, i));
            P(i, 1) = 4;
            P(i, 2) = 2;
        }
        P(0, 1) = 4;
        P(0, 2) = 3;
        pr_meet(self, 0, pr_mid(self, 0));
        if (cu == 'A' || cc == 'A')
            pr_meet(self, 9, 0x15e);
        if (cu == 'A' || (sc == 'A' && cc == 'M')) {
            P(10, 6) = 0x384;
            pr_meet(self, 10, 0x3e8);
        }
        if (fc & 0x20) {
            pr_meet(self, 10, cc == 'I' && cu == 'M' ? 0x60e : 0x79e);
            pr_meet(self, 11, 0xa28);
            pr_meet(self, 14, 0x82);
        } else {
            pr_meet(self, 11, 0x960);
            pr_meet(self, 13, 0x64);
            pr_meet(self, 14, 0xc8);
        }
    }

    if (cc == 'L') {
        if (fu & 2) {
            if (sc != 'L') {
                if (!(fu & 0x20) && !(fs & 0x20))
                    P(10, 6) = 0x514;
                else if ((fu & 0x20) && (fs & 0x20))
                    P(10, 6) = 0x708;
            }
            for (i = 9; i < 16; i++) {
                pr_meet(self, i, pr_mid(self, i));
                P(i, 1) = 5;
                P(i, 2) = i <= 0xc && sc == 'L' ? 7 : 3;
            }
            pr_meet(self, 0, pr_mid(self, 0));
            P(0, 2) = 2;
            P(0, 1) = 2;
            if (!(fu & 0x20) && !(fs & 0x20)) {
                pr_meet(self, 14, 0x96);
            } else {
                P(14, 6) = 0x12c;
                P(14, 1) = 3;
                pr_meet(self, 14, 0x50);
            }
            if (cu == 'I') {
                P(0, 4) = 0x3c;
                P(0, 5) = 0x38;
                pr_meet(self, 10, 0x802);
            }
        }
        if (cu == 'L') {
            /* the first of two; remembered for the vowel after the second */
            self->s3_89d0 = 1;
            pr_meet(self, 14, 0x96);
        }
    }

    if (cu == 'L' && (fc & 2)) {
        for (i = 9; i < 16; i++) {
            pr_meet(self, i, pr_mid(self, i));
            P(i, 1) = self->s3_89d0 != 0 && i <= 0xc ? 5 : 2;
            P(i, 2) = 5;
        }
        pr_meet(self, 0, pr_mid(self, 0));
        P(0, 2) = 2;
        P(0, 1) = 2;
        if (fc & 0x20) {
            P(14, 1) = 5;
            P(14, 2) = 3;
            pr_meet(self, 14, 0x50);
        } else {
            pr_meet(self, 14, 0x96);
        }
        if (cc == 'I') {
            P(9, 1) = 5;
            pr_meet(self, 9, 0x140);
            pr_meet(self, 10, 0x834);
            pr_meet(self, 0, 0x3e);
            pr_meet(self, 13, 0x41);
            P(10, 1) = 7;
            P(10, 2) = 7;
        }
        self->s3_89d0 = 0;
    }

    if ((pr_at(cc, 0) & 0x20) && (fc & 1)) {
        if ((fu & 2) || cu == 'Y')
            Pair_Closure(self);
        if (cu == cc)
            Pair_Double(self);
    }
    if ((pr_at(cu, 0) & 0x20) && (fu & 1) && (fc & 2))
        Pair_Release(self);
}

/* Silence in track 1 up to where the burst starts, which is s3_460 before
 * the end of what the track has left. */
static void pr_silence(Engine *self)
{
    int32_t n;

    self->s3_474 = 0;
    if (self->s3_460 < P(1, 3)) {
        n = P(1, 3) - self->s3_460;
        self->s3_474 = n;
        Track_Fill(self->trk_buf[1], self->trk_wr[1], n, 0);
        self->trk_wr[1] += self->s3_474;
    }
    W(1) = 0;
    P(1, 3) -= self->s3_474;
    P(1, 0) = 4;
}

/*
 * Into a stop, from a vowel or a Y.  G, K and T have their numbers; any
 * other stop gets the halfway glides and the closure, whose length is
 * whatever s3_460 was left at.
 */
/* @0x10010510 */
void TV_THISCALL Pair_Closure(Engine *self)
{
    int32_t cc = (int32_t)(int8_t)self->stage_ctx[3].ctl->value;
    int32_t cu = (int32_t)(int8_t)self->stage_ctx[3].cur->value;
    int32_t sc = (int32_t)(int8_t)self->stage_ctx[3].scan->value;
    int32_t fu = pr_at(cu, 0x100);
    int32_t fs = pr_at(sc, 0x100);
    int32_t i, v, gap;

    for (i = 9; i < 17; i++) {
        pr_meet(self, i, (pr_at(cc, 0) & 4)
                             ? pr_mix(self, i, 0x19a0, 0x665e)
                             : pr_mid(self, i));
        P(i, 1) = 5;
        P(i, 2) = 3;
    }

    if (cc == 'G') {
        pr_meet(self, 9, pr_mix(self, 9, 0x665e, 0x19a0));
        P(9, 2) = 7;
        P(13, 1) = 5;
        pr_meet(self, 13, pr_mix(self, 13, 0x732e, 0xcd0));
        P(13, 2) = 2;
    } else if (cc == 'K') {
        pr_meet(self, 9, pr_mix(self, 9, 0xcd0, 0x732e));
        P(9, 2) = 0xa;
        P(9, 1) = 2;
        P(13, 2) = 2;
    } else if (cc == 'T') {
        pr_meet(self, 13, pr_mix(self, 13, 0xcd0, 0x732e));
        P(13, 2) = 0xa;
    }

    if (cc == 'G') {
        if (cu == 'A') {
            pr_meet(self, 10, 0x5dc);
            P(10, 1) = 6;
        } else if (fu & 0x20) {
            pr_meet(self, 10, 0x8ca);
            P(10, 1) = 6;
        } else {
            P(10, 1) = 8;
        }
        P(10, 2) = 8;
    } else if (cc == 'K') {
        if (!(fs & 0x20)) {
            P(14, 6) = 0x96;
            if (sc != 'A')
                P(10, 6) = 0x640;
        }
        if (cu == 'A') {
            pr_meet(self, 10, 0x578);
            P(10, 1) = 0xa;
        } else if (fu & 0x20) {
            pr_meet(self, 10, 0x8ca);
        } else {
            pr_meet(self, 10, 0x640);
        }
        P(10, 2) = 0xa;
        if (!(fu & 0x20) && !(fs & 0x20))
            P(10, 6) = 0x640;
    } else if (cc == 'T') {
        if ((fu & 0x20) || cu == 'A') {
            pr_meet(self, 10, pr_mix(self, 10, 0xcd0, 0x732e));
            P(10, 2) = 5;
        }
        pr_meet(self, 14, pr_mix(self, 14, 0xcd0, 0x732e));
    }

    if (cc == 'G') {
        pr_meet(self, 11, pr_mix(self, 11, 0x665e, 0x19a0));
        P(15, 1) = 3;
        P(15, 2) = 6;
        P(12, 0) = 5;
        P(1, 6) = 0;
        pr_meet(self, 12, P(12, 6));
        P(3, 6) = 0x32;
        P(4, 6) = 0x32;
    } else if (cc == 'K') {
        for (i = 11; i < 13; i++) {
            P(i, 0) = 5;
            pr_meet(self, i, P(i, 6));
        }
        if (cu == 'A') {
            P(11, 0) = 7;
            P(11, 2) = 5;
            pr_meet(self, 11, 0x8fc);
        }
        P(15, 0) = 5;
    }

    v = self->s3_478 - self->stage_ctx[3].volume_atten;
    if (v < 0)
        v = 0;
    self->s3_47c = v;
    if (!(fs & 2))
        self->s3_480 = v - 5;
    if (fs & 0x20)
        self->s3_454 = 0x3340;
    for (i = 0; i < 9; i++)
        P(i, 0) = 5;

    gap = g_1005c740[TV_REF(uint8_t, g_1005efd0p)[cc]];
    if (cc == 'G') {
        P(0, 0) = 7;
        self->s3_460 = gap + 3;
        P(0, 1) = 5;
        P(0, 2) = 5;
        pr_meet(self, 0, pr_mid(self, 0));
    } else if (cc == 'K') {
        self->s3_460 = gap + 4;
        Track_Fill(self->trk_buf[0], self->trk_wr[0] - 1, 1, 0x20);
        Track_Fill(self->trk_buf[0], self->trk_wr[0] - 2, 1, 0x30);
        Track_Fill(self->trk_buf[0], self->trk_wr[0] - 3, 1, 0x38);
    } else if (cc == 'T') {
        self->s3_460 = gap + 1;
    }

    pr_silence(self);
    if (sc == cc)
        P(1, 6) = 0;
}

/* The second of two of the same stop. */
/* @0x10010bc0 */
void TV_THISCALL Pair_Double(Engine *self)
{
    int32_t cc = (int32_t)(int8_t)self->stage_ctx[3].ctl->value;
    int32_t gap = g_1005c740[TV_REF(uint8_t, g_1005efd0p)[cc]];

    self->s3_460 = cc != 'T' ? gap + 4 : gap + 1;
    if (pr_at(cc, 0) & 4)
        self->s3_460--;
    pr_silence(self);
}

/* Out of a stop, into a vowel. */
/* @0x10010c80 */
void TV_THISCALL Pair_Release(Engine *self)
{
    int32_t cc = (int32_t)(int8_t)self->stage_ctx[3].ctl->value;
    int32_t cu = (int32_t)(int8_t)self->stage_ctx[3].cur->value;
    int32_t fc = pr_at(cc, 0x100);
    int32_t i;

    for (i = 9; i < 17; i++) {
        pr_meet(self, i, pr_mix(self, i, 0x665e, 0x19a0));
        P(i, 1) = 3;
        P(i, 2) = 5;
    }

    if (cu == 'G') {
        pr_meet(self, 13, pr_mix(self, 13, 0x19a0, 0x665e));
        if (fc & 0x20) {
            P(10, 2) = 7;
            pr_meet(self, 10, 0x8ca);
        } else if (cc == 'A') {
            P(10, 2) = 8;
            pr_meet(self, 10, 0x640);
        }
        pr_meet(self, 11, (fc & 0x20) ? pr_mix(self, 11, 0x732e, 0xcd0)
                                      : pr_mid(self, 11));
        P(11, 1) = 5;
        P(15, 1) = 6;
        P(12, 0) = 5;

        pr_meet(self, 0, 0x3a);
        P(0, 1) = 4;
        P(1, 0) = 3;
        pr_meet(self, 1, 0);
        P(1, 1) = 3;
        for (i = 4; i < 8; i++) {
            P(i, 0) = 3;
            P(i, 1) = 3;
            if (i < 7)
                P(i, 2) = 3;
        }
        pr_meet(self, 4, 0x28);
        pr_meet(self, 5, 0x28);
        pr_meet(self, 6, 0x37);
        pr_meet(self, 7, 0x1e);
        P(0, 2) = 3;
        P(8, 0) = 4;
        pr_meet(self, 8, 0);
        P(8, 2) = 0;
        P(8, 1) = 0;
        P(8, 6) = 0;
        P(0, 0) = 7;
        P(0, 6) = 0x3f;
        P(1, 2) = 5;
    } else if (cu == 'K') {
        if (fc & 0x20) {
            pr_meet(self, 11, pr_mid(self, 11));
        } else {
            pr_meet(self, 11, 0x834);
            P(11, 1) = 6;
            if (cc != 'A') {
                P(11, 1) = 3;
                P(11, 2) = 7;
            }
        }
        if (cc == 'A') {
            pr_meet(self, 11, 0x7d0);
            P(11, 2) = 0xa;
            P(11, 1) = 0xa;
        }
        P(12, 0) = 5;
        pr_meet(self, 15, 0xb4);
        if (pr_at(cu, 0) & 0x20)
            P(0, 0) = 4;
        pr_meet(self, 0, 0x40);
        P(0, 2) = 5;
    } else if (cu == 'T') {
        pr_meet(self, 9, pr_mid(self, 9));
        pr_meet(self, 13, pr_mid(self, 13));
        if (!(fc & 0x20) && cc != 'A')
            pr_meet(self, 10, pr_mid(self, 10));
        P(14, 1) = 5;
        pr_meet(self, 11, 0x9c4);
        pr_meet(self, 15, 0xe1);
        pr_meet(self, 12, pr_mid(self, 12));
        pr_meet(self, 0, 0x40);
    }
}
