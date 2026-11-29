/*
 * Stage 3: the adjustments Stage3_Build makes to the tracks of a phoneme
 * once Stage3_LoadPhone has filled them in.
 *
 * Each is small and each looks at the three phonemes the stage holds -- cur
 * the one before, ctl the one being built, scan the one after -- through the
 * phoneme flag table, and moves a target, a duration or a transition shape.
 * Spanish has functions of the same names in the same places in its
 * Stage3_Build, but they are not the same functions: Spanish's ask about
 * particular phonemes by letter, r and R and Z, and these ask only about
 * classes.
 */
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];
/* A second selector, phoneme letter to one of sixteen classes, reached
 * through a pointer variable; and the transition length for each class. */
/* @0x1005efd0 */
extern const tv_ref g_1005efd0p;
/* @0x1005c738 */
extern const uint8_t g_1005c738[8];
/* ... and the length of a stop's closure. */
/* @0x1005c740 */
extern const uint8_t g_1005c740[8];
/* The phoneme letter -> id selector and the second formant by id, and how
 * much of a vowel its first glide takes; see phone.c. */
/* @0x1005c218 */
extern const tv_ref g_1005c218p;
/* @0x1005c260 */
extern const uint8_t g_1005c260[64];
/* @0x1005c598 */
extern const int32_t g_1005c598[18];
/* Each letter's own length; see length.c. */
/* @0x1005ef00 */
extern const tv_ref g_len_own;

static int32_t aj_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t aj_cls100(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x100);
}

static int32_t aj_cls180(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x180);
}

static int32_t aj_cls200(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x200);
}

/*
 * The level the phoneme is built at, and whether it is cut short.
 *
 * s3_47c is s3_478 less the volume attenuation, and not below zero.  A pause
 * after anything but a pause is six lower and shortened.  So is a phoneme
 * after one that row 0 marks 2 unless row 2 marks the new one 1 -- and there,
 * if the new one is a 0x40 phoneme, two frames move from track 1's write
 * position to its duration first.
 */
/* @0x1001a250 */
void TV_THISCALL Track_AdjustPause(Engine *self)
{
    uint8_t c_ctl = self->stage_ctx[3].ctl->value;
    int32_t v = self->s3_478 - self->stage_ctx[3].volume_atten;

    if (v < 0)
        v = 0;
    self->s3_47c = v;
    if (c_ctl == ' ' && self->stage_ctx[3].cur->value != ' ') {
        self->s3_458 = 1;
        self->s3_47c = v - 6;
        Track_Shorten(self);
    } else if ((g_100546c8[aj_cls0(self->stage_ctx[3].cur->value)] & 2) &&
               !(g_100546c8[aj_cls100(c_ctl)] & 1)) {
        self->s3_458 = 1;
        if ((g_100546c8[aj_cls0(c_ctl)] & 0x40) && self->trk_wr[1] >= 2) {
            self->trk_param[1][3] += 2;
            self->trk_wr[1] -= 2;
        }
        Track_Shorten(self);
    }
    self->trk_param[17][0] = 4;
    self->trk_param[0][0] = 5;
}

/*
 * Transition shapes keyed on the phoneme before: tracks 9 to 16 take the
 * length its class has, track 9 half of that and one, and the modes are 6
 * for tracks 0 to 8 and 7 for 9 to 16.
 */
/* @0x1001a400 */
void TV_THISCALL Track_SetShapes(Engine *self)
{
    const uint8_t *sel = TV_REF(uint8_t, g_1005efd0p);
    int32_t i;

    for (i = 0; i < 8; i++)
        self->trk_param[9 + i][2] =
            g_1005c738[sel[aj_cls0(self->stage_ctx[3].cur->value)]];
    self->trk_param[9][2] = self->trk_param[9][2] / 2 + 1;

    for (i = 0; i < 9; i++)
        self->trk_param[i][0] = 6;
    for (i = 0; i < 8; i++)
        self->trk_param[9 + i][0] = 7;

    if ((g_100546c8[aj_cls0(self->stage_ctx[3].cur->value)] & 0x10) &&
        (g_100546c8[aj_cls0(self->stage_ctx[3].ctl->value)] & 4))
        self->trk_param[0][0] = 4;
}

/*
 * A pause after a row 0 bit 4 phoneme lengthens track 0's target; a short
 * closure between two phonemes that are neither 0x40 nor row 2 bit 1 is made
 * up to eight; and a row 3 bit 4 phoneme before a row 3 bit 0x20 one pulls
 * tracks 10 and 11 down.
 */
/* @0x1001aa60 */
void TV_THISCALL Track_AdjustGap(Engine *self)
{
    uint8_t c_ctl = self->stage_ctx[3].ctl->value;
    uint8_t c_cur = self->stage_ctx[3].cur->value;
    uint8_t c_scan;

    if ((g_100546c8[aj_cls0(c_ctl)] & 4) &&
        self->stage_ctx[3].scan->value == ' ')
        self->trk_param[0][6] += 8;

    if (!(g_100546c8[aj_cls0(c_cur)] & 0x40) &&
        !(g_100546c8[aj_cls100(c_cur)] & 1) &&
        !(g_100546c8[aj_cls0(self->stage_ctx[3].scan->value)] & 0x40) &&
        self->trk_param[1][3] < 8)
        self->trk_param[1][6] += 8 - self->trk_param[1][3];

    if (g_100546c8[aj_cls180(c_ctl)] & 4) {
        c_scan = self->stage_ctx[3].scan->value;
        if (g_100546c8[aj_cls180(c_scan)] & 0x20) {
            self->trk_param[10][6] -= 0x32;
            self->trk_param[11][6] -= 0xc8;
        }
    }
}

/*
 * Transition modes keyed on the phoneme before, and shapes on the one being
 * built -- Track_SetShapes' sibling.
 */
/* @0x1001ab20 */
void TV_THISCALL Track_SetModes(Engine *self)
{
    uint8_t c_cur = self->stage_ctx[3].cur->value;
    int32_t i, v;

    if (!(g_100546c8[aj_cls100(c_cur)] & 1)) {
        for (i = 0; i < 10; i++)
            self->trk_param[i][0] = 5;
        for (i = 0; i < 7; i++)
            self->trk_param[10 + i][0] = 7;
    }
    if (g_100546c8[aj_cls100(c_cur)] & 0x40) {
        self->trk_param[10][0] = 6;
        self->trk_param[11][0] = 6;
    }

    v = 5;
    if (!(g_100546c8[aj_cls200(c_cur)] & 1))
        v = g_1005c738[TV_REF(uint8_t, g_1005efd0p)
                       [aj_cls0(self->stage_ctx[3].ctl->value)]];
    for (i = 0; i < 8; i++)
        self->trk_param[9 + i][2] = v;
    self->trk_param[9][2] = self->trk_param[9][2] / 2 + 1;
}

#define P(t, c)   (self->trk_param[t][c])
#define W(t)      (self->trk_490[t])

static int32_t aj_row(int32_t v, int32_t row)
{
    return g_100546c8[v | row];
}

/* The three phonemes, as the table is indexed by them. */
static int32_t aj_ctl(Engine *self)
{
    return (int32_t)(int8_t)self->stage_ctx[3].ctl->value;
}

static int32_t aj_cur(Engine *self)
{
    return (int32_t)(int8_t)self->stage_ctx[3].cur->value;
}

static int32_t aj_scan(Engine *self)
{
    return (int32_t)(int8_t)self->stage_ctx[3].scan->value;
}

/*
 * Track 17, the voicing, around a stressed vowel.
 *
 * A vowel that is stressed and not held -- flag 0x20 without 0x40 -- starts
 * early: a quarter of its length, or s3_1fe4 if that is less, is added to
 * what track 17 does for the phoneme before it, and taken off here.  s3_470
 * is how much was added.  Then the weights and cursors that a boundary, a
 * stop and a voiceless phoneme before this one each reset.
 */
/* @0x1001a140 */
void TV_THISCALL Track_AdjustVoice(Engine *self)
{
    Node *ctl = self->stage_ctx[3].ctl;
    Node *scan = self->stage_ctx[3].scan;
    int32_t cu = aj_cur(self);
    int32_t v;

    self->trk_4e8[17] = 0;
    P(17, 0) = 6;
    if ((g_100546c8[aj_cls0(ctl->value)] & 1) && (ctl->flags & 0x20u) &&
        !(ctl->flags & 0x40u)) {
        v = self->s3_470;
        self->s3_470 = 0;
        P(17, 3) -= v;
    }
    if ((g_100546c8[aj_cls0(scan->value)] & 1) && (scan->flags & 0x20u) &&
        !(scan->flags & 0x40u)) {
        v = (int32_t)(scan->arg >> 2);
        self->s3_470 = v;
        if (self->s3_1fe4 < v)
            self->s3_470 = self->s3_1fe4;
        P(17, 3) += self->s3_470;
    }
    if (aj_row(cu, 0x180) & 2) {
        self->trk_4e8[11] = 0x7ffe;
        self->trk_4e8[10] = 0x7ffe;
        self->trk_4e8[9] = 0x7ffe;
    }
    if (aj_row(cu, 0) & 0x20)
        self->trk_rd[1] = self->trk_wr[1];
    if (!(aj_row(cu, 0) & 4)) {
        P(0, 0) = 6;
        self->trk_rd[17] = self->trk_wr[17];
    }
}

/* What a voiced phoneme gets where a voiceless one gets Track_AdjustPause:
 * nothing.  Spanish has its trill cases here. */
/* @0x1001a240 */
void TV_THISCALL Track_AdjustVoiced(Engine *self)
{
    (void)self;
}

/*
 * After a stop: the burst in track 8, one or two frames of it, and track 0
 * cut short before a D, a G or a B.
 *
 * The original asks, where it sets the two modes, that the phoneme not be a
 * 'q' and also a 't', so it always sets them.
 */
/* @0x1001a310 */
void TV_THISCALL Track_AfterStop(Engine *self)
{
    int32_t cu = aj_cur(self);
    int stop = aj_row(cu, 0) & 0x20;
    int held = aj_row(cu, 0x80) & 8;

    if (stop) {
        Track_Fill(self->trk_buf[8], self->trk_wr[8] - self->s3_460 + 1,
                   held ? 2 : 1, 0x37);
        if (!held)
            P(0, 0) = 4;
    }
    if (cu == 'D' || cu == 'G' || cu == 'B') {
        Track_Fill(self->trk_buf[0], self->trk_wr[0] - 1, 1, 0);
        self->trk_wr[0]++;
        P(0, 3)--;
    }
    if (stop && !held)
        P(1, 0) = 4;
}

/* Into a vowel or a nasal: a pause first if a voiced 0x40 phoneme came
 * before, and then how long the glides take. */
/* @0x1001a4b0 */
void TV_THISCALL Track_AdjustBoundary(Engine *self)
{
    int32_t cu = aj_cur(self);
    int32_t cc = aj_ctl(self);
    int32_t i, v;

    if ((aj_row(cc, 0x180) & 1) && (aj_row(cu, 0) & 0x40) &&
        (aj_row(cu, 0) & 4))
        Track_EmitPause(self);
    if (aj_row(cu, 0x180) & 1) {
        v = (aj_row(cc, 0x180) & 0x20) && cu == 'Y' ? 0xb : 7;
        for (i = 0; i < 8; i++)
            P(9 + i, 2) = v;
    }
    if ((aj_row(cu, 0x200) & 4) || (aj_row(cu, 0x180) & 0x40)) {
        self->trk_4e8[9] = 0x64;
        self->trk_4e8[10] = 0x64;
        self->trk_4e8[11] = 0x64;
    }
    if ((aj_row(cc, 0x180) & 0x20) && (aj_row(cu, 0x180) & 4))
        P(10, 2) += 5;
}

/*
 * A vowel's own glide, tracks 9 to 11.
 *
 * s3_468 is how long it takes, worked out from the phoneme's own length.  Each
 * track is emitted once towards the first of the phoneme's two targets, in
 * trk_540, from where the track stands, with its parameters put aside and put
 * back; what the phoneme ends on is emitted by Stage3_Build in the ordinary
 * way afterwards.  The r and R cases give those first glides no length.
 *
 * The original puts the parameters aside in the engine, at 0x89bc, which
 * nothing else looks at.
 */
/* @0x1001a570 */
void TV_THISCALL Stage3_Segment(Engine *self)
{
    int32_t cc = aj_ctl(self);
    int32_t cu = aj_cur(self);
    int32_t n, v, t;

    if ((aj_row(cu, 0x180) & 8) && (aj_row(cc, 0x180) & 0x20))
        P(10, 2) += 5;
    if (aj_row(cc, 0x180) & 8)
        P(10, 2) -= 2;

    n = P(9, 3);
    v = n * self->s3_468 / (int32_t)TV_REF(uint8_t, g_len_own)[cc];
    self->s3_468 = (v + self->s3_468) >> 1;
    self->s3_46c = Synth_MulQ15(
        n, g_1005c598[TV_REF(uint8_t, g_1005c218p)[cc]]);

    for (t = 9; t < 12; t++) {
        int32_t rd = self->trk_rd[t];
        int32_t wr = self->trk_wr[t];
        int32_t p2 = P(t, 2), p1 = P(t, 1), p5 = P(t, 5), p4 = P(t, 4);
        int32_t p6 = P(t, 6), p3 = P(t, 3);

        P(t, 0) = 7;
        if (cc == 'r' && cu != 'R') {
            p2 = 0;
            p1 = t == 9 ? 0 : t == 10 ? 4 : 3;
            P(t, 0) = t == 9 ? 4 : 5;
        }
        if ((cc == 'R' && cu == 'r') || (cc == 'r' && cu == 'R')) {
            if (t == 9) {
                p2 = 0;
                p1 = 0;
                P(t, 0) = 4;
            } else {
                p2 = 2;
                p1 = 2;
            }
        }
        if (cc != 'r' && cc != 'R' && (cu == 'r' || cu == 'R')) {
            p2 = t == 10 ? 5 : 3;
            p1 = 0;
            P(t, 0) = 6;
        }

        self->trk_rd[t] = wr;
        P(t, 6) = self->trk_540[t - 9];
        v = (self->trk_540[t - 9] + p6) / 2;
        P(t, 4) = v;
        P(t, 5) = v;
        v = self->s3_468 < self->s3_1fe8 ? self->s3_468 : self->s3_1fe8;
        P(t, 2) = v;
        P(t, 1) = v;
        Track_Emit(self, t);

        P(t, 6) = p6;
        P(t, 3) = p3;
        self->trk_wr[t] = wr;
        self->trk_rd[t] = rd;
        P(t, 2) = p2;
        P(t, 1) = p1;
        P(t, 5) = p5;
        P(t, 4) = p4;
    }
}

/* A phoneme between a vowel and a consonant: an L leans toward the vowel
 * after it, one after a pause starts lower, and the glides are shorter
 * between two of them. */
/* @0x1001a850 */
void TV_THISCALL Track_AdjustSonorant(Engine *self)
{
    int32_t cc = aj_ctl(self);
    int32_t cu = aj_cur(self);
    int32_t i, v;

    if (cu == ' ' && (aj_row(cc, 0) & 4)) {
        P(0, 6) = 0x38;
    } else if (cc == 'L' && (aj_row(aj_scan(self), 0x100) & 2)) {
        P(0, 6) -= 3;
        v = P(10, 6);
        P(10, 6) = v - Synth_MulQ15(v, 0xcd0);
        v = ((int32_t)g_1005c260[TV_REF(uint8_t, g_1005c218p)
                                 [aj_scan(self)]] << 3) + 0x1f4;
        P(10, 6) += Synth_MulQ15(v, 0xcd0);
    }
    if ((aj_row(cc, 0x100) & 0x40) && (aj_row(cu, 0) & 2) &&
        !(aj_row(cu, 0) & 0x10)) {
        self->trk_4e8[11] = 0x7350;
        self->trk_4e8[10] = 0x7350;
        self->trk_4e8[9] = 0x7350;
    }
    v = 9;
    if (aj_row(cc, 0x180) & 1)
        v = (aj_row(cu, 0x180) & 1) ? 5 : 7;
    for (i = 0; i < 8; i++)
        P(9 + i, 2) = v;
}

/* The noise of a stop or a fricative, by what it opens into. */
/* @0x1001a980 */
void TV_THISCALL Track_AdjustBurst(Engine *self)
{
    int32_t cc = aj_ctl(self);
    int32_t sc = aj_scan(self);
    int32_t f = aj_row(cc, 0x100);

    if (f & 4) {
        if ((aj_row(cc, 0) & 0x20) && !(aj_row(sc, 0x100) & 4)) {
            if (cc != 'T')
                P(4, 6) = 0x34;
            P(5, 6) = 0x3c;
            P(6, 6) = 0x46;
            P(7, 6) = 0x49;
        }
        return;
    }
    if (f & 0x80) {
        if (aj_row(sc, 0x100) & 0x20) {
            P(3, 6) = 0x1e;
            P(4, 6) = 0x40;
            P(5, 6) = 0x14;
            P(6, 6) = 0x35;
            P(7, 6) = 5;
            self->s3_454 = 0x3340;
        }
        if (!(aj_row(sc, 0x100) & 2))
            self->s3_480 -= 5;
    }
}

/*
 * A stop's closure: how long before the end the burst starts, silence in
 * track 1 up to there, and how loud the burst is.
 *
 * The last thing taken off the level is for a voiced stop that is not both a
 * 'q' and a 'J', which is all of them.
 */
/* @0x1001abf0 */
void TV_THISCALL Stage3_StopClosure(Engine *self)
{
    int32_t cc = aj_ctl(self);
    int32_t sc = aj_scan(self);
    int32_t n;

    self->s3_460 = g_1005c740[TV_REF(uint8_t, g_1005efd0p)[cc]];
    if (!(aj_row(cc, 0) & 4) && !(aj_row(cc, 0x100) & 0x10))
        self->s3_460++;
    if (cc == 'G')
        self->s3_460++;
    n = P(1, 3);
    self->s3_474 = n;
    if (self->s3_460 >= n)
        self->s3_460 = n / 2;
    self->s3_460++;
    if (cc == 'T' || cc == 'P')
        self->s3_460 = 1;
    if (self->s3_460 <= 0)
        self->s3_460 = 1;

    Track_BlendDelta(self, self->trk_buf[1], 1, self->trk_wr[1], 3,
                     self->trk_wr[1] - self->trk_rd[1], -0x14);
    if (self->s3_460 < P(1, 3)) {
        n = P(1, 3) - self->s3_460;
        self->s3_474 = n;
        Track_Fill(self->trk_buf[1], self->trk_wr[1], n, 0);
        self->trk_wr[1] += self->s3_474;
    }
    W(1) = 0;
    P(1, 3) = self->s3_460;

    if (!(aj_row(cc, 0) & 4))
        self->s3_480 += 6;
    if (!(self->stage_ctx[3].ctl->flags & 0x20u)) {
        self->s3_480 -= 3;
        if (aj_row(aj_cur(self), 0) & 0x10)
            self->s3_480 -= 3;
        if ((aj_row(cc, 0) & 0x20) && (aj_row(cc, 0) & 4))
            self->s3_480 -= 4;
    }
    if (aj_row(sc, 0) & 0x40)
        self->s3_480 -= 3;
    P(1, 0) = 4;
    P(1, 6) = cc == 'T' || cc == 't' ? 0x3f : self->s3_480;
}

/* A nasal: track 16 all the way over, and quickly. */
/* @0x1001adc0 */
void TV_THISCALL Track_AdjustNasal(Engine *self)
{
    P(9, 0) = 7;
    P(16, 0) = 7;
    P(16, 2) = 6;
    self->trk_4e8[16] = 0x7ffe;
    P(10, 2) = 5;
    P(0, 0) = (aj_row(aj_cur(self), 0) & 4) ? 4 : 6;
}

/* Exchange the two ends of the transition; see Track_AdjustTransition. */
static void aj_flip(Engine *self)
{
    int32_t t, v;

    for (t = 9; t < 12; t++) {
        v = P(t, 6);
        P(t, 6) = W(t);
        W(t) = v;
        self->trk_4e8[t] = 0x7ffe - self->trk_4e8[t];
    }
}

/*
 * Corrections for the transition between two phonemes, in whichever
 * direction it runs.
 *
 * Which of the two counts as the start depends on the class of this segment
 * against the class of the last one.  When the new class is the higher the
 * roles are exchanged: the levels are swapped, the weights are complemented,
 * and the control node takes the near role.  The same flip runs again at the
 * end, which puts everything back, so it is a way of writing the body once
 * for both directions rather than a lasting change.
 *
 * Spanish's is this with fewer cases and three more: it does nothing after a
 * space, and has two for d, b and g that Italian lacks.
 */
/* @0x1001ae20 */
void TV_THISCALL Track_AdjustTransition(Engine *self)
{
    int32_t a = aj_cur(self);           /* the end it starts from */
    int32_t b = aj_ctl(self);
    int32_t fa, fb, f2, lo, hi;

    if (self->s3_448 < self->s3_44c) {
        fa = a;
        a = b;
        b = fa;
        aj_flip(self);
    }
    fa = aj_row(a, 0x100);
    fb = aj_row(b, 0x100);

    if (fb & 8) {
        self->trk_4e8[11] = 0x6018;
        self->trk_4e8[10] = 0x6018;
    }
    if ((aj_row(a, 0x180) & 4) && !(aj_row(a, 0) & 2)) {
        self->trk_4e8[10] = 0x19a0;
        P(10, 2) += 3;
    }
    if ((aj_row(b, 0x180) & 4) && (aj_row(a, 0x80) & 8))
        P(11, 6) += 0x12c;

    if (!(fb & 1) && (fa & 1)) {
        self->trk_4e8[9] = 0x4010;
        self->trk_4e8[11] = 0;
        self->trk_4e8[10] = 0;
        if (aj_row(a, 0) & 0x10) {
            self->trk_4e8[9] = 0x2008;
            P(16, 0) = 6;
        }
        if (fa & 0x10) {
            self->trk_4e8[10] = 0x19a0;
            self->trk_4e8[11] = 0x59b0;
            if (fb & 0x20) {
                self->trk_4e8[10] = 0x5348;
                self->trk_4e8[11] = 0x19a0;
            }
            if (fb & 8) {
                self->trk_4e8[10] = 0x19a0;
                W(11) = 0x6d6;
            }
        }
        if (fa & 4) {
            W(10) = 0x640;
            W(11) = 0xa3c;
            if (a == 'N')
                W(10) = 0x578;
            if (fb & 0x40)
                W(10) = 0x41a;
            else if (fb & 8)
                W(11) = 0x8fc;
        }
        if (fa & 0x80) {
            f2 = P(10, 6);
            lo = f2 + P(9, 6) * 2 - 0x258;
            hi = lo + 0x190;
            if (fb & 0x10)
                hi += 0x190;
            if (fb & 0x20) {
                lo = 0x79e;
                hi = 0xaf0;
            }
            if (a == '~') {
                lo = (f2 + lo) / 2;
                hi = (P(11, 6) + hi) / 2;
                if (!(fb & 0x20))
                    lo += 0x12c;
            }
            if (b == 'I') {
                lo += 0xfa;
                hi = P(11, 6) + 0x32;
            }
            W(10) = lo;
            W(11) = hi;
        }
    }
    if (!(aj_row(b, 0) & 0x10) && (aj_row(a, 0) & 0x10))
        self->trk_4e8[16] = 0;

    if (self->s3_448 < self->s3_44c)
        aj_flip(self);

    b = aj_ctl(self);
    if ((aj_row(b, 0) & 0x10) && b != 'a') {
        P(16, 0) = 7;
        self->trk_4e8[16] = 0x7ffe;
    }
}

/* Where the second and third formants start from or head for, next to a W
 * and a few others. */
/* @0x1001b1e0 */
void TV_THISCALL Track_AdjustLoci(Engine *self)
{
    int32_t cu = aj_cur(self);
    int32_t cc = aj_ctl(self);
    int dental = (aj_row(cu, 0x100) & 4) && (aj_row(cu, 0x100) & 1);

    if (cc == 'W' && dental) {
        W(10) = 0x4b0;
        W(11) = 0x802;
        W(12) = 0x9c4;
        self->trk_4e8[12] = 0;
        P(12, 2) = 3;
    }
    if ((aj_row(cu, 0x180) & 0x40) && (aj_row(cc, 0x100) & 4)) {
        P(10, 6) = 0x76c;
        return;
    }
    if ((aj_row(cc, 0x100) & 0x80) && (aj_row(cu, 0x200) & 4)) {
        P(10, 6) = 0x384;
        P(11, 6) = 0x7d0;
        return;
    }
    if ((aj_row(cc, 0x180) & 8) && dental)
        W(10) = 0x73a;
}

/*
 * The last of the targets: formants kept 200 apart, every length held to
 * what there is, and for tracks 9 to 21 the level the two glides meet at,
 * which is the weighted middle of the two phonemes' levels by trk_4e8.
 *
 * Beside an r or an R the lengths of tracks 9, 10, 11 and 16 are left as
 * they were given, however long, and 13 to 15 are given none.
 */
/* @0x1001b2e0 */
void TV_THISCALL Track_Adjust(Engine *self)
{
    int32_t cc = aj_ctl(self);
    int32_t cu = aj_cur(self);
    int rr = cc == 'r' || cc == 'R' || cu == 'r' || cu == 'R';
    int32_t i, v;

    if ((aj_row(cu, 0x180) & 8) && !(aj_row(cc, 0) & 0x10))
        P(10, 2) -= 2;
    if (P(0, 6) > 0 || P(2, 6) > 0)
        for (i = 10; i < 13; i++) {
            v = P(i - 1, 6) + 0xc8;
            if (P(i, 6) < v)
                P(i, 6) = v;
        }

    for (i = 0; i < 22; i++) {
        if (P(i, 2) > self->s3_1fe8 && !rr)
            P(i, 2) = self->s3_1fe8;
        if (!rr || !(i == 9 || i == 10 || i == 11 || i == 16))
            P(i, 1) = P(i, 2);
        if (rr && (i == 13 || i == 14 || i == 15)) {
            P(i, 1) = 0;
            P(i, 2) = 0;
            P(i, 0) = 4;
        }
        if (P(i, 3) > 0x3c)
            P(i, 3) = 0x3c;
        if (i >= 9) {
            v = Synth_MulQ15(W(i), 0x7ffe - self->trk_4e8[i]) +
                Synth_MulQ15(P(i, 6), self->trk_4e8[i]);
            P(i, 5) = v;
            P(i, 4) = v;
        }
    }
    P(21, 0) = 4;

    if (aj_row(cu, 0x100) & 0x40) {
        P(9, 4) -= 0x32;
        P(9, 5) += 0x32;
        P(10, 4) -= 0x32;
        P(10, 5) += 0x32;
        if (aj_row(cc, 0x180) & 4) {
            P(10, 1) = 3;
            P(11, 1) = 3;
        }
    }
    P(17, 2) = P(17, 3);
    if (P(17, 3) < 7)
        P(17, 2) = 7;
    if (P(17, 2) > self->s3_1fe8)
        P(17, 2) = self->s3_1fe8;
    P(17, 1) = 0;
}

/* A stop, by name. */
static int aj_stop(int32_t c)
{
    return c == 'P' || c == 'T' || c == 'K' || c == 'B' || c == 'G' ||
           c == 'D';
}

/*
 * Average each amplitude's old level with its new one, tracks 0 to 8, and
 * hold the result within a limit of both; and then the r's, the vowel after
 * a stop, and a few steps down in track 0 where voicing starts or ends.
 */
/* @0x1001b520 */
void TV_THISCALL Track_Average(Engine *self)
{
    int32_t cc = aj_ctl(self);
    int32_t cu = aj_cur(self);
    int32_t f = aj_row(cc, 0);
    int32_t i, v, t, lim;

    for (i = 0; i < 9; i++) {
        v = (W(i) + P(i, 6)) / 2;
        P(i, 5) = v;
        lim = cc == ' ' ? 0xf : 9;
        if (i == 2)
            lim = 0;
        if (!(aj_row(cu, 0) & 4))
            lim = 0xa;
        if (i > 2)
            lim = 0;
        if (i == 0 && (f & 0x10) && cu == ' ')
            lim = 0x14;
        t = P(i, 6) - lim;
        if (v < t)
            P(i, 5) = t;
        t = W(i) - lim;
        if (P(i, 5) < t)
            P(i, 5) = t;
        P(i, 4) = P(i, 5);
    }

    if (cc == 'r' && cu != 'R') {
        P(0, 1) = 2;
        P(0, 2) = 0;
        P(0, 0) = 5;
    }
    if ((cc == 'R' && cu == 'r') || (cc == 'r' && cu == 'R')) {
        P(0, 1) = 0;
        P(0, 2) = 0;
        P(0, 0) = 4;
    }
    if (cc != 'r' && cc != 'R' && (cu == 'r' || cu == 'R')) {
        P(0, 1) = 0;
        P(0, 2) = 2;
        P(0, 0) = 6;
    }
    if ((aj_row(cc, 0x100) & 2) && aj_stop(cu)) {
        P(1, 4) = 0;
        P(1, 5) = 0;
        P(1, 0) = 4;
        P(0, 0) = 4;
    }
    P(21, 0) = 4;

    if (cc == 'S' && cu == 't') {
        P(1, 0) = 6;
        P(1, 5) = 0x14;
        P(1, 2) = 4;
    }
    if (aj_row(cu, 0) & 4) {
        if (!((f & 4) && (f & 2)))
            P(0, 4) -= 6;
        if ((f & 2) && !(f & 0x10) &&
            ((aj_row(cu, 0x100) & 1) || (aj_row(cu, 0) & 0x40)))
            P(0, 4) -= 4;
        if ((f & 4) && (f & 2) && !(aj_row(cu, 0) & 2))
            P(0, 5) -= 9;
    }
}
