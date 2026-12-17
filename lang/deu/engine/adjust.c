/*
 * Stage 3: the adjustments Stage3_Build makes to the tracks of a phoneme once
 * Stage3_LoadPhone has filled them in, and Stage3_Build itself.
 *
 * Each looks at the three phonemes the stage holds -- cu the one before, cc
 * the one being built, sc the one after -- through the phoneme flag table, and
 * moves a target, a duration or a transition shape.  The tracks are 0 the
 * voicing, 1 the noise, 2 the breath, 3 to 8 the noise's filters, 9 to 12 the
 * formants, 13 to 15 their bandwidths, 16 the nasal zero and 17 the pitch; a
 * track's seven numbers are the mode, how far back and forward it blends, its
 * length, the levels it blends to at either end, and its own.
 */
#include "de_engine.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];
/* the vowels' selector, the places', and by place the transition's length
 * and the burst's */
/* @0x100519fc */
extern const tv_ref g_100519fcp;
/* @0x10051840 */
extern const tv_ref g_1005efd0p;
/* @0x10051b10 */
extern const uint8_t g_10051b10[8];
/* @0x10051b18 */
extern const uint8_t g_10051b18[8];
/* @0x10051b68 */
extern const uint8_t g_10051b68[8];
/* @0x10051b70 */
extern const uint8_t g_10051b70[8];
/* @0x10051b90 */
extern const uint8_t g_10051b90[32];
/* @0x10051bb0 */
extern const uint8_t g_10051bb0[32];
/* @0x10051bd0 */
extern const uint8_t g_10051bd0[32];
/* @0x10051cd8 */
extern const uint8_t g_10051cd8[32];
/* the phonemes' lengths; see length.c */
/* @0x10051770 */
extern const tv_ref g_len_full;
/* ten noughts, one for each voice: what each would have been scaled by */
/* @0x100549e8 */
extern const int32_t g_100549e8[10];

#define P(t, c)   (self->trk_param[t][c])
#define W(t)      (self->trk_490[t])
/* a row of the flag table: 0, 0x80, 0x100, 0x180, 0x200 or 0x280 */
#define F(v, row) (g_10048f08[(v) | (row)])

static int32_t ph_cc(Engine *self)
{
    return (int32_t)(int8_t)self->stage_ctx[3].ctl->value;
}

static int32_t ph_cu(Engine *self)
{
    return (int32_t)(int8_t)self->stage_ctx[3].cur->value;
}

static int32_t ph_sc(Engine *self)
{
    return (int32_t)(int8_t)self->stage_ctx[3].scan->value;
}

/* the levels of the five filters from track 3 on */
static void noise(Engine *self, int32_t a, int32_t b, int32_t c, int32_t d)
{
    P(3, 6) = a;
    P(4, 6) = b;
    P(5, 6) = c;
    P(6, 6) = d;
}

static void flat(Engine *self, int32_t v)
{
    int32_t t;

    for (t = 3; t < 8; t++)
        P(t, 6) = v;
}

/* The pitch, and the voicing at either end. */
/* @0x10017870 */
void TV_THISCALL Track_AdjustVoice(Engine *self)
{
    Node *ctl = self->stage_ctx[3].ctl;
    Node *scan = self->stage_ctx[3].scan;
    int32_t cc = ph_cc(self), cu = ph_cu(self), sc = ph_sc(self);

    self->trk_4e8[17] = 0;
    P(17, 0) = 6;
    if ((F(cc, 0) & 1) && (ctl->flags & 0x20u)) {
        int32_t v = self->s3_470;

        self->s3_470 = 0;
        P(17, 3) -= v;
    }
    if ((F(sc, 0) & 1) && (scan->flags & 0x20u) && !(F(cc, 0x180) & 2)) {
        self->s3_470 = (int32_t)(scan->arg >> 2);
        if (self->s3_1fe4 < self->s3_470)
            self->s3_470 = self->s3_1fe4;
        P(17, 3) += self->s3_470;
    }
    if (F(cu, 0x180) & 2) {
        self->trk_4e8[11] = 0x7ffe;
        self->trk_4e8[10] = 0x7ffe;
        self->trk_4e8[9] = 0x7ffe;
    }
    if (F(cu, 0) & 0x20)
        self->trk_rd[1] = self->trk_wr[1];
    if (!(F(cu, 0) & 4)) {
        P(0, 0) = 6;
        self->trk_rd[17] = self->trk_wr[17];
    }
}

/* How strongly something voiced is voiced. */
/* @0x10017970 */
void TV_THISCALL Track_AdjustVoiced(Engine *self)
{
    int32_t cc = ph_cc(self);
    uint8_t f = F(cc, 0);

    P(0, 6) = 0x3c;
    if ((f & 0x10) || (F(cc, 0x180) & 1)) {
        P(0, 6) = 0x39;
        return;
    }
    if (f & 0x40) {
        P(0, 6) = 0x32;
        P(13, 6) += 0x64;
        if ((F(ph_cu(self), 0x100) & 2) && (F(ph_sc(self), 0x100) & 2))
            P(0, 6) = 0x36;
    }
    if (f & 0x20) {
        P(0, 6) = 0x32;
        P(18, 6) = 8;
        P(19, 6) = 0xf;
    }
}

/* Something without voice, and how soon the voice stops for it. */
/* @0x10017a30 */
void TV_THISCALL Track_AdjustPause(Engine *self)
{
    int32_t cc = ph_cc(self), cu = ph_cu(self);
    int32_t lv = self->s3_478 - self->stage_ctx[3].volume_atten;

    if (lv < 0)
        lv = 0;
    self->s3_47c = lv;
    if ((F(cu, 0x180) & 0x10) && cc == ' ') {
        /* nothing */
    } else if (cc == ' ' && cu != ' ') {
        if (F(cu, 0) & 0x20) {
            self->s3_458 = cu == 'T' || cu == 'K' ? 3 : 2;
            lv -= 2;
        } else {
            self->s3_458 = 3;
            lv -= 6;
        }
        self->s3_47c = lv;
        Track_Shorten(self);
    } else if ((F(cu, 0) & 2) && !(F(cc, 0x100) & 1)) {
        self->s3_458 = 1;
        if ((F(cc, 0) & 0x40) && self->trk_wr[1] >= 2) {
            P(1, 3) += 2;
            self->trk_wr[1] -= 2;
        }
        Track_Shorten(self);
    } else if ((cu == 'P' && (cc == 'S' || cc == 'F')) ||
               (cu == 'c' && cc == 'S')) {
        self->s3_458 = cu == 'P' ? 2 : 3;
        self->s3_47c = lv - 0x26;
        Track_Shorten(self);
    }
    P(17, 0) = 4;
    P(0, 0) = 5;
}

/* One sample of the last filter at the burst of the stop just gone. */
/* @0x10017b60 */
void TV_THISCALL Track_AfterStop(Engine *self)
{
    int32_t cc = ph_cc(self), cu = ph_cu(self);
    int32_t at = cc == ' ' || cc == 'S' || cc == 'F' ? 0 : 1;
    int32_t v;

    if (cc == ' ')
        v = cu == 'K' ? 0x39 : 0x37;
    else if ((cc == 'S' || cc == 'F') && cu == 'K')
        v = 0x39;
    else
        v = cu == 'c' ? 0x37 : 0x3c;
    Track_Fill(self->trk_buf[8], self->trk_wr[8] - self->s3_460 + at, 1, v);
}

/* Out of an obstruent into something that is not one. */
/* @0x10017c10 */
void TV_THISCALL Track_SetShapes(Engine *self)
{
    const uint8_t *place = TV_REF(uint8_t, g_1005efd0p);
    int32_t cc = ph_cc(self), cu = ph_cu(self), t;

    for (t = 9; t < 17; t++)
        P(t, 2) = g_10051b10[place[cu]];
    P(9, 2) = P(9, 2) / 2 + 1;
    for (t = 0; t < 9; t++)
        P(t, 0) = 6;
    for (t = 9; t < 17; t++)
        P(t, 0) = 7;
    if (F(cu, 0) & 0x20)
        for (t = 3; t < 8; t++)
            P(t, 0) = 7;
    if (cu == 'P' && cc == 'S')
        P(7, 0) = 6;
    if ((cc == 'R' || cc == 'L') && (cu == 'P' || cu == 'T' || cu == 'K'))
        P(2, 0) = 7;
    if ((F(cu, 0) & 0x10) && (F(cc, 0) & 4))
        P(0, 0) = 4;
}

/* Into something voiced and open. */
/* @0x10017d20 */
void TV_THISCALL Track_AdjustBoundary(Engine *self)
{
    Node *cur = self->stage_ctx[3].cur;
    int32_t cc = ph_cc(self), cu = ph_cu(self), t;

    if (((F(cc, 0x180) & 1) && (F(cu, 0) & 0x40) && (F(cu, 0) & 4)) ||
        (!(F(cu, 0) & 4) && cu != ' ' && cu != 'H' && !(cur->flags & 0x40u)))
        Track_EmitPause(self);
    if (F(cu, 0) & 0x60)
        P(1, 3) -= self->s3_464;
    if (cu == 'P' && (cc == 'L' || cc == 'R')) {
        P(1, 2) += 3;
        for (t = 3; t < 8; t++)
            P(t, 2)++;
    }
    if (F(cu, 0x180) & 1) {
        for (t = 9; t < 17; t++)
            P(t, 2) = 7;
        if (F(cu, 0x100) & 8)
            P(11, 2) = 9;
    }
}

/*
 * A vowel.  If it is one that ends somewhere else than it began, the three
 * formants are drawn in two pieces: held where they are for a time, and then
 * moved to where they end.
 */
/* @0x10017e00 */
void TV_THISCALL Stage3_Segment(Engine *self)
{
    Node *ctl = self->stage_ctx[3].ctl;
    const uint8_t *vowel = TV_REF(uint8_t, g_100519fcp);
    const uint8_t *length = TV_REF(uint8_t, g_len_full);
    int32_t cc = ph_cc(self), cu = ph_cu(self), t;

    if (cc == 'b' || cc == 'k' || cc == 'v' || cc == 'w')
        P(16, 6) = 0x15e;
    if (cc == '@' && ctl->next->value == 'r') {
        P(9, 6) = 0x208;
        P(10, 6) = 0x514;
    }
    if (!(F(cc, 0x180) & 0x10))
        return;

    self->s3_468 = (self->s3_468 + P(9, 3) * self->s3_468 / (int32_t)length[cc]) >> 1;
    self->s3_46c = (int32_t)g_10051cd8[vowel[cc]] * P(9, 3) / (int32_t)length[cc];
    if (cu == 'H' && !(F(cc, 0x180) & 0x80))
        self->s3_46c = Synth_MulQ15(self->s3_46c, 0x55d8);

    for (t = 9; t <= 11; t++) {
        int32_t *p = self->trk_param[t];
        int32_t keep[7];
        int32_t rd = self->trk_rd[t], wr = self->trk_wr[t];
        int32_t to = self->trk_540[t - 9];
        int32_t mid = (to + p[6]) / 2;
        int32_t k;

        for (k = 0; k < 7; k++)
            keep[k] = p[k];
        p[0] = 7;
        if (self->s3_46c > 0) {
            int32_t v = t == 9 ? p[6] >> 2 : t == 10 ? (p[6] - 0x1f4) >> 3 : p[6] >> 4;

            if (p[3] <= self->s3_46c) {
                p[0] = 3;
                mid = to;
                self->s3_46c = p[3];
            }
            Track_Fill(self->trk_buf[t], self->trk_wr[t], self->s3_46c, v);
            p[3] -= self->s3_46c;
            self->trk_wr[t] += self->s3_46c;
        } else {
            mid = p[6];
        }
        self->trk_rd[t] = wr;
        p[6] = to;
        p[4] = mid;
        p[5] = mid;
        p[2] = self->s3_468 < self->s3_1fe8 ? self->s3_468 : self->s3_1fe8;
        p[1] = p[2];
        Track_Emit(self, t);

        for (k = 1; k < 7; k++)
            p[k] = keep[k];
        p[0] = 3;
        self->trk_rd[t] = rd;
        self->trk_wr[t] = wr;
    }
}

/* One of the formants moved some of the way to a vowel's. */
static void toward(Engine *self, int32_t t, int32_t v, int32_t by)
{
    int32_t own = P(t, 6);

    own -= Synth_MulQ15(own, by);
    P(t, 6) = own + Synth_MulQ15(v, by);
}

static void toward_vowel(Engine *self, int32_t c, int32_t a, int32_t b)
{
    int32_t id = TV_REF(uint8_t, g_100519fcp)[c];

    toward(self, 9, (int32_t)g_10051b90[id] << 2, a);
    toward(self, 10, ((int32_t)g_10051bb0[id] << 3) + 0x1f4, b);
    toward(self, 11, (int32_t)g_10051bd0[id] << 4, b);
}

/* Something open that is not a vowel: the r after a vowel takes a quarter of
 * its colour, and an l some of the one ahead's. */
/* @0x10018080 */
void TV_THISCALL Track_AdjustSonorant(Engine *self)
{
    int32_t cc = ph_cc(self), cu = ph_cu(self), sc = ph_sc(self);
    int32_t d, t;

    if (F(cc, 0x200) & 0x20) {
        P(19, 6) = 0xf;
        P(18, 6) = 8;
        P(2, 6) = 0x3c;
        P(13, 6) = 0x96;
    }
    if (cu == ' ' && (F(cc, 0) & 4))
        P(0, 6) = 0x38;

    if (cc == 'r' && (F(cu, 0x100) & 2) && cu != '@') {
        toward_vowel(self, cu, 0x2008, 0x2008);
    } else if (cc == 'L' && (F(sc, 0x100) & 2) && !(F(sc, 0x280) & 0x40)) {
        if (!(F(sc, 0x100) & 0x20) ||
            ((F(cu, 0x100) & 0x20) && !(F(cu, 0x180) & 0x20)))
            toward_vowel(self, sc, 0x2670, 0x4010);
    }

    d = 9;
    if (F(cc, 0x180) & 1)
        d = (F(cu, 0x180) & 1) ? 5 : 7;
    for (t = 9; t < 17; t++)
        P(t, 2) = d;
    if (F(cc, 0x100) & 8)
        P(11, 2) = 9;
}

/* The same four amounts on the voicing and the bandwidths, for a b or a g. */
static void voiced_stop(Engine *self, int32_t a, int32_t b, int32_t c, int32_t d)
{
    P(0, 6) += a;
    P(13, 6) += b;
    P(14, 6) += c;
    P(15, 6) += d;
}

/* The k's noise, by the vowel after it. */
static void velar_k(Engine *self, int32_t sc)
{
    uint8_t after = self->stage_ctx[3].scan->next->value;

    switch (sc) {
    case 'E':
    case 'W':
        noise(self, 0x1e, 0x46, 0x14, 0x32);
        break;
    case 'L':
        if (after == 'I' || after == 'E' || after == 'e')
            noise(self, 0x19, 0x50, 0x50, 0x19);
        else
            noise(self, 0x4b, 0x19, 0x19, 0x32);
        break;
    case 'O':
        noise(self, 0x19, 0x46, 0x41, 0x19);
        break;
    case 'R':
        if (after == 'i')
            noise(self, 0x19, 0x50, 0x50, 0x19);
        else if (after == 'e')
            noise(self, 0x50, 0x50, 0x46, 0x32);
        else
            noise(self, 0x50, 0x19, 0x19, 0x32);
        break;
    case 'U':
    case 'u':
        noise(self, 0x4b, 0x46, 0x4b, 0x19);
        break;
    case 'a':
        noise(self, 0x1e, 0x37, 0x19, 0x32);
        break;
    case 'e':
        noise(self, 0x1e, 0x50, 0x4b, 0x37);
        break;
    case 'i':
        noise(self, 0x19, 0x4b, 0x50, 0x32);
        break;
    case 'o':
        noise(self, 0x4b, 0x41, 0x43, 0x19);
        break;
    case 'p':
        noise(self, 0x1e, 0x46, 0x41, 0x32);
        break;
    case 'y':
        noise(self, 0x19, 0x46, 0x41, 0x32);
        break;
    default:
        break;
    }
}

/* The g's, likewise; a little different between vowels. */
static void velar_g(Engine *self, int32_t sc, int between)
{
    switch (sc) {
    case 'I':
        noise(self, 0x4b, 0x50, 0x4b, 0x1e);
        break;
    case 'R':
    case 'U':
    case 'u':
        noise(self, 0x50, 0x50, 0x50, 0x50);
        break;
    case 'Y':
        noise(self, 0x1e, 0x4b, 0x14, 0x41);
        break;
    case 'e':
        noise(self, 0x1e, 0x41, between ? 0x3c : 0x1e, 0x46);
        break;
    case 'i':
        noise(self, 0x1e, 0x50, 0x4b, 0x1e);
        break;
    case 'o':
        noise(self, 0x4b, 0x4b, 0x4b, 0x41);
        break;
    case 'y':
        if (!between)
            noise(self, 0x1e, 0x4b, 0x14, 0x32);
        break;
    default:
        break;
    }
}

/* The filters the noise of a stop or a fricative goes through, by where in the
 * mouth it is made and what is next to it. */
/* @0x100183b0 */
void TV_THISCALL Track_AdjustBurst(Engine *self)
{
    Node *scan = self->stage_ctx[3].scan;
    int32_t cc = ph_cc(self), cu = ph_cu(self), sc = ph_sc(self);
    uint8_t s1 = F(sc, 0x100), f1 = F(cc, 0x100);
    int between = (F(cu, 0x100) & 2) && (s1 & 2);

    if (!(s1 & 2))
        P(0, 6) -= (F(cc, 0) & 0x40) ? 0x1e : 0xa;
    if (!(F(cc, 0) & 4) && !(F(cc, 0x180) & 2))
        P(9, 6) += 0x64;

    if (f1 & 0x10) {                                        /* the lips */
        flat(self, 0);
        P(8, 6) = 0x48;
        if (cc == 'B' || cc == 'P')
            P(8, 6) = 0;
        if (cc == 'F' || cc == 'V') {
            P(10, 6) = 0x46a;
            P(8, 6) = 0x40;
        }
        if (cc == 'P') {
            if (sc == ' ') {
                noise(self, 0x3c, 0x2d, 0x2d, 0x2d);
                P(7, 6) = 0x32;
            } else {
                flat(self, between && sc != 'S' && sc != 'F' ? 0x28 : 0x2d);
            }
        } else if (cc == 'B') {
            if (between) {
                flat(self, 0x28);
                voiced_stop(self, 5, 0x94, 0xa6, 0xb4);
            } else if (sc != ' ') {
                flat(self, 0x2d);
                voiced_stop(self, 0x17, 0x94, 0xa6, 0xb4);
            }
        }
    } else if (F(cc, 0x200) & 0x10) {
        noise(self, 0, 0, 0, 0);
        P(7, 6) = 0x3e;
        P(8, 6) = 0x3a;
    } else if (f1 & 4) {                                    /* the teeth */
        noise(self, 0, 0, 0, 0x32);
        P(7, 6) = 0x52;
        P(10, 6) -= 0xc8;
        if ((F(cc, 0) & 0x20) && !(s1 & 4)) {
            P(4, 6) = 0x34;
            P(5, 6) = 0x3c;
            P(6, 6) = 0x46;
            P(7, 6) = 0x49;
            if (s1 & 8) {
                P(4, 6) = 0x43;
                P(7, 6) = 0x41;
                P(6, 6) = 0x41;
            }
        }
        if (cc == 'D' && sc != ' ') {
            if (cu == 'N') {
                P(0, 6) = W(0);
            } else {
                P(0, 6) += 0x17;
                P(0, 0) = 6;
            }
            P(13, 6) = 0x10e;
            P(14, 6) = 0xdc;
            P(15, 6) = 0x104;
        }
    } else if (F(cc, 0x180) & 4) {
        noise(self, 0, 0x49, 0x34, 0x3c);
        P(7, 6) = 0x3f;
        P(12, 6) -= 0x96;
    } else if (f1 & 0x80) {                                 /* the back */
        noise(self, 0x48 - self->trk_55c[9] / 32, 0x19, 0x19, 0x32);
        P(7, 6) = 8;
        if (sc == '@')
            P(5, 6) = 0x3c;
        if (s1 & 0x20) {
            noise(self, 0x1e, 0x3c, 0x14, 0x32);
            P(7, 6) = 5;
            self->s3_454 = 0x3340;
        }
        if (cc == 'K') {
            if (between) {
                if (sc == 'u')
                    noise(self, 0x4b, 0x46, 0x41, 0x32);
                else if (sc == 'i')
                    noise(self, 0x1e, 0x4b, 0x50, 0x32);
            } else if (sc == ' ' || sc == 'S' || sc == 'F' ||
                       cu == 'S' || cu == 'F') {
                P(3, 6) = 0x50;
            } else {
                velar_k(self, sc);
            }
        } else if (cc == 'G') {
            if (between)
                voiced_stop(self, 5, 0x9e, 0xb0, 0xbe);
            else
                voiced_stop(self, 0x17, 0x94, 0xa6, 0xb4);
            velar_g(self, sc, between);
        }
        if (!(s1 & 2))
            self->s3_480 -= 5;
    }

    if (cc == 'c')
        noise(self, 0x34, 0x3c, 0x46, 0x49);
    if (F(sc, 0) & 2) {
        self->s3_464 = (F(cc, 0) & 0x20) ? 1 : 2;
        if (scan->arg <= 2u)
            self->s3_464 = (int32_t)scan->arg - 1;
        P(1, 3) += self->s3_464;
    }
    if ((F(cc, 0) & 4) && (F(cc, 0) & 0x20) &&
        !((F(cu, 0) & 4) && (F(cu, 0) & 2)))
        P(0, 6) -= 0x1e;
    if (P(0, 6) > 0x3c)
        P(0, 6) = 0x3c;
}

/* A fricative's levels: the ich-sound, the ach-sound, the sch, and the rest. */
/* @0x10019070 */
void TV_THISCALL Track_AdjustGap(Engine *self)
{
    int32_t cc = ph_cc(self), cu = ph_cu(self), sc = ph_sc(self);

    if (cc == 'x') {
        noise(self, 0x32, 0x34, 0, 0);
        P(9, 6) = 0x1c2;
        P(10, 6) = 0x988;
        P(11, 6) = 0xb54;
        P(12, 6) = 0xce4;
        P(8, 6) = 0;
        P(7, 6) = 0;
    }
    if (cc == 'X') {
        noise(self, 0x48, 0x41, 0x28, 0x14);
        P(9, 6) = 0xfa;
        P(8, 6) = 0;
        P(7, 6) = 0;
    }
    if (cc == 's') {
        P(4, 6) = 0x4e;
        P(11, 6) = 0x7d0;
        P(1, 6) = 0x39;
    }
    P(9, 6) += 0x64;
    if (cc != 's')
        P(1, 6) = 0x3c;
    if (F(cc, 0) & 4) {
        P(18, 6) = 8;
        P(19, 6) = 0xe;
        P(1, 6) -= 5;
        P(19, 2) = 3;
        P(18, 2) = 3;
    }
    if (sc == ' ') {
        P(18, 6) = 8;
        P(19, 6) = 0xe;
        P(1, 6) -= 4;
        P(19, 2) = 3;
        P(18, 2) = 3;
    }
    if (!(F(cu, 0) & 0x40) && !(F(cu, 0x100) & 1) && !(F(sc, 0) & 0x40) &&
        P(1, 3) < 8)
        P(1, 6) += 8 - P(1, 3);
    if (!(F(cc, 0) & 4))
        P(2, 6) = self->s3_478 - 0x14;
}

/* Transition modes keyed on the phoneme before, and shapes on the one being
 * built -- Track_SetShapes' sibling. */
/* @0x10019240 */
void TV_THISCALL Track_SetModes(Engine *self)
{
    int32_t cc = ph_cc(self), cu = ph_cu(self), t, v = 5;

    if (!(F(cu, 0x100) & 1)) {
        for (t = 0; t < 10; t++)
            P(t, 0) = 5;
        for (t = 10; t < 17; t++)
            P(t, 0) = 7;
    }
    if (!(F(cu, 0x200) & 1))
        v = g_10051b10[TV_REF(uint8_t, g_1005efd0p)[cc]];
    for (t = 9; t < 17; t++)
        P(t, 2) = v;
    P(9, 2) = P(9, 2) / 2 + 1;
}

/* A stop: silence, and then the burst, in the last few samples. */
/* @0x100192f0 */
void TV_THISCALL Stage3_StopClosure(Engine *self)
{
    Node *ctl = self->stage_ctx[3].ctl;
    int32_t cc = ph_cc(self), cu = ph_cu(self), sc = ph_sc(self);
    int32_t wr, n;

    self->s3_460 = g_10051b18[TV_REF(uint8_t, g_1005efd0p)[cc]];
    if (!(F(cc, 0) & 4) && !(F(cc, 0x100) & 0x10)) {
        self->s3_460++;
        if (cc == 'T' && (F(sc, 0x100) & 8))
            self->s3_460++;
    }
    self->s3_474 = P(1, 3);
    if (self->s3_460 >= P(1, 3))
        self->s3_460 = P(1, 3) / 2;
    self->s3_460++;
    if (self->s3_460 <= 0)
        self->s3_460 = 1;

    wr = self->trk_wr[1];
    Track_BlendDelta(self, self->trk_buf[1], 1, wr, 3, wr - self->trk_rd[1], -0x14);
    n = P(1, 3) - self->s3_460;
    if (n > 0) {
        self->s3_474 = n;
        Track_Fill(self->trk_buf[1], self->trk_wr[1], n, 0);
        self->trk_wr[1] += self->s3_474;
    }
    W(1) = 0;
    P(1, 3) = self->s3_460;
    if (!(F(cc, 0) & 4))
        self->s3_480 += 6;
    if (!(ctl->flags & 0x20u)) {
        self->s3_480 -= 3;
        if (F(cu, 0) & 0x10)
            self->s3_480 -= 3;
    }
    if ((cc == 'P' && sc == ' ') ||
        (cc == 'K' && (sc == ' ' || sc == 'S' || sc == 'F')))
        self->s3_480 -= 5;
    else if (cc == 'T' && sc == ' ')
        self->s3_480 -= 0xa;
    if (cc == 'K' && sc == 'N')
        self->s3_480 += 5;
    P(1, 0) = 4;
    P(1, 6) = self->s3_480;
}

/* The three nasals. */
/* @0x100194b0 */
void TV_THISCALL Track_AdjustNasal(Engine *self)
{
    Node *ctl = self->stage_ctx[3].ctl;
    int32_t cc = ph_cc(self);

    P(9, 6) = 0x208;
    P(13, 6) = 0xc8;
    P(14, 6) = 0xc8;
    P(15, 6) = 0xc8;
    P(16, 6) = 0x1a4;
    P(16, 0) = 5;
    self->trk_4e8[16] = 0x7ffe;
    P(0, 0) = 4;
    if (ctl->prev != NULL && ctl->prev->value == 'd' &&
        ctl->next->value == '@') {
        P(14, 6) = 0x96;
        P(15, 6) = 0xaf;
    }
    if (cc == 'N') {
        P(9, 6) = 0x118;
        P(10, 6) = 0x708;
        P(11, 6) = 0x960;
    } else if (cc == 'M') {
        P(9, 6) = 0x12c;
        P(10, 6) = 0x44c;
        P(11, 6) = 0x9c4;
    } else if (cc == '~') {
        P(9, 6) = 0xc8;
        P(10, 6) = 0x7d0;
        P(11, 6) = 0x960;
    }
}

/* Exchange the two ends of the transition; see below. */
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
 * How the formants go from the phoneme behind to this one.  The rules are
 * written for a consonant and then a vowel; the other way about, which
 * s3_448 < s3_44c says it is, the two ends are exchanged, the rules applied,
 * and the ends exchanged back.
 */
/* @0x100195b0 */
void TV_THISCALL Track_AdjustTransition(Engine *self)
{
    int32_t cc = ph_cc(self), cu = ph_cu(self);
    int flip = self->s3_448 < self->s3_44c;
    int32_t a = flip ? cc : cu;                 /* the consonant */
    int32_t b = flip ? cu : cc;                 /* the vowel */
    uint8_t fa = F(a, 0x100), fb = F(b, 0x100);

    if (flip)
        aj_flip(self);
    if (fb & 8) {
        self->trk_4e8[11] = 0x6018;
        self->trk_4e8[10] = 0x6018;
    }
    if ((F(a, 0x180) & 4) && !(F(a, 0) & 2)) {
        self->trk_4e8[10] = 0x19a0;
        P(10, 2) += 3;
    }
    if ((F(b, 0x180) & 4) && (F(a, 0x80) & 8))
        P(11, 6) += 0x12c;

    if (!(fb & 1) && (fa & 1)) {
        self->trk_4e8[9] = 0x4010;
        self->trk_4e8[11] = 0;
        self->trk_4e8[10] = 0;
        if (F(a, 0) & 0x10)
            P(16, 0) = 6;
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
                W(10) = 0x708;
            if (fb & 0x40)
                W(10) = 0x41a;
            else if (fb & 8)
                W(11) = 0x8fc;
        }
        if (fa & 0x80) {
            int32_t second = P(10, 6);
            int32_t w = second + P(9, 6) * 2 - 0x258;

            W(10) = w;
            w += 0x190;
            W(11) = w;
            if (fb & 0x10)
                W(11) = w + 0x190;
            if ((fb & 0x20) || b == 'a') {
                W(10) = ((int32_t)g_10051b68[5] << 3) + 0x1f4;
                W(11) = (int32_t)g_10051b70[5] << 4;
            }
            if (a == '~') {
                W(10) = (second + W(10)) / 2;
                W(11) = (P(11, 6) + W(11)) / 2;
            }
        }
    }
    if (!(F(b, 0) & 0x10) && (F(a, 0) & 0x10))
        self->trk_4e8[16] = 0;
    if (flip)
        aj_flip(self);

    if (cc == 'K' && !(F(cu, 0x100) & 2) && ph_sc(self) == 'i') {
        P(10, 6) = 0x79c;
        P(11, 6) = 0x920;
    }
}

/* Single corrections to where the second and third formants go. */
/* @0x10019970 */
void TV_THISCALL Track_AdjustLoci(Engine *self)
{
    int32_t cc = ph_cc(self), cu = ph_cu(self);
    uint8_t fu = F(cu, 0x100), fc = F(cc, 0x100);

    if ((fu & 8) || (F(cu, 0x200) & 2)) {
        if (fc & 4) {
            P(12, 6) -= 0x1f4;
            P(10, 6) = 0x73a;
            P(11, 6) = 0x898;
        } else if (fc & 0x80) {
            P(10, 6) = 0x6a4;
            P(11, 6) = 0x76c;
        }
    }
    if (fc & 8) {
        if (fu & 0x10) {
            W(11) = 0x6a4;
        } else if (fu & 4) {
            W(11) = 0x834;
        } else if (fu & 0x80) {
            W(10) = 0x44c;
            W(11) = 0x514;
        }
    } else if ((F(cu, 0x180) & 0x40) && (fc & 4)) {
        P(10, 6) = 0x76c;
    } else if ((fc & 0x80) && (F(cu, 0x200) & 4)) {
        P(10, 6) = 0x384;
        P(11, 6) = 0x7d0;
    } else if ((F(cc, 0x180) & 8) && (fu & 4) && (fu & 1)) {
        W(10) = 0x73a;
    }
}

/* Keep the formants apart, the lengths in bounds, and work out from how far
 * the transition is whose, trk_4e8, the level between the two phonemes. */
/* @0x10019ac0 */
void TV_THISCALL Track_Adjust(Engine *self)
{
    Node *cur = self->stage_ctx[3].cur;
    int32_t cc = ph_cc(self), cu = ph_cu(self), sc = ph_sc(self);
    int32_t t;

    if (F(cu, 0x180) & 8)
        P(10, 2) -= 2;
    if (P(0, 6) > 0 || P(2, 6) > 0) {
        for (t = 10; t < 13; t++) {
            int32_t least = P(t - 1, 6) + 0xc8;

            if (P(t, 6) < least)
                P(t, 6) = least;
        }
    }
    for (t = 0; t < 22; t++) {
        int32_t *p = self->trk_param[t];

        if (p[2] > self->s3_1fe8)
            p[2] = self->s3_1fe8;
        p[1] = p[2];
        if (p[3] > 0x3c)
            p[3] = 0x3c;
        if (t >= 9 && t <= 17) {
            int32_t v = Synth_MulQ15(W(t), 0x7ffe - self->trk_4e8[t]);

            v += Synth_MulQ15(p[6], self->trk_4e8[t]);
            p[5] = v;
            p[4] = v;
        }
    }
    if (F(cu, 0x100) & 0x40) {
        P(9, 4) -= 0x32;
        P(9, 5) += 0x32;
        P(10, 4) -= 0x32;
        P(10, 5) += 0x32;
    }
    P(17, 2) = P(17, 3);
    if (P(17, 2) < 7)
        P(17, 2) = 7;
    if (P(17, 2) > self->s3_1fe8)
        P(17, 2) = self->s3_1fe8;
    P(17, 1) = 0;
    if (cu == 'L' && (F(cc, 0) & 0x20)) {
        P(11, 1) = 0;
        P(10, 1) = 0;
        P(9, 1) = 0;
    }
    if (!(F(cc, 0x100) & 1) && (F(cu, 0) & 0x20))
        for (t = 3; t < 8; t++)
            P(t, 1) = self->s3_474;
    if ((cc == 'R' || cc == 'L') && (cu == 'P' || cu == 'T' || cu == 'K'))
        P(2, 1) += 2;
    if (cc == 'u' || cc == 'U') {
        if (cu == 'K' && !(F((int32_t)(int8_t)cur->prev->value, 0x100) & 2)) {
            P(10, 4) = 0x47c;
            P(10, 5) = 0x47c;
        }
        if (cu == 'G') {
            P(10, 4) = 0x4b0;
            P(10, 5) = 0x4b0;
        }
    }
    if (cc == 'G' && sc == 'e') {
        P(10, 6) = 0x7dc;
        P(11, 6) = 0x8ac;
        P(10, 4) = 0x714;
        P(10, 5) = 0x714;
    }
    if (cc == 'e' && cu == 'G')
        P(10, 0) = 6;
    if (cu == 'd')
        P(10, 0) = 6;
}

/* The level between the two phonemes for every track that is not a formant:
 * half way, but not far below either. */
/* @0x10019d80 */
void TV_THISCALL Track_Average(Engine *self)
{
    Node *cur = self->stage_ctx[3].cur;
    int32_t cc = ph_cc(self), cu = ph_cu(self), t;
    uint8_t fc = F(cc, 0), fu = F(cu, 0);

    for (t = 0; t < 22; t++) {
        int32_t *p = self->trk_param[t];
        int32_t d;

        if (t >= 9 && t <= 17)
            continue;
        p[5] = (W(t) + p[6]) / 2;
        d = cc == ' ' ? 0xf : 9;
        if (t == 2)
            d = 0;
        if (!(fu & 4))
            d = 0xa;
        if (t > 2)
            d = 0;
        if (t == 0 && (fc & 0x10) && cu == ' ')
            d = 0x14;
        if (t <= 9) {
            if (p[6] - d > p[5])
                p[5] = p[6] - d;
            if (p[5] < W(t) - d)
                p[5] = W(t) - d;
        }
        p[4] = p[5];
    }

    if (fu & 4) {
        if (!(fc & 4) || !(fc & 2))
            P(0, 4) -= 6;
        if ((fc & 2) && !(fc & 0x10) && ((F(cu, 0x100) & 1) || (fu & 0x40)))
            P(0, 4) -= 4;
        if ((fc & 4) && (fc & 2) && !(fu & 2))
            P(0, 5) -= 9;
    }
    if ((cc == 'R' || cc == 'L') && (cu == 'P' || cu == 'T' || cu == 'K')) {
        P(2, 4) -= cu == 'P' ? 0x14 : 0x26;
        P(2, 5) = P(2, 4);
    }
    if ((F(cc, 0x100) & 2) && cu == 'N' && cur->prev->value == 'K') {
        P(2, 1) += 3;
        P(2, 0) = 7;
        P(2, 5) = 0;
        P(2, 4) = 0;
    }
}

static void fill(Engine *self, int32_t t, int32_t from, int32_t n, int32_t v)
{
    Track_Fill(self->trk_buf[t], self->trk_wr[t] + from, n, v);
}

/* The breath between something without voice and the voice starting: a few
 * samples of track 2 alone, with the voicing held off and its first bandwidth
 * wide. */
/* @0x10019f50 */
void TV_THISCALL Track_EmitPause(Engine *self)
{
    Node *cur = self->stage_ctx[3].cur;
    int32_t cc = ph_cc(self), cu = ph_cu(self);
    int32_t early = 0, n;

    self->trans_len = 4;
    self->s3_47c = self->s3_478 - self->stage_ctx[3].volume_atten;
    if (self->s3_47c < 0)
        self->s3_47c = 0;
    if (!(cur->flags & 0x20u)) {
        self->trans_len = 2;
        self->s3_47c -= 3;
        if (self->s3_47c < 0)
            self->s3_47c = 0;
    }
    if (!(F(cc, 0) & 1))
        self->trans_len = 5;
    if (cu == 'P' || cu == 'T' || cu == 'K') {
        switch (cc) {
        case 'A': case 'O': case 'W': case 'a': case 'h': case 'o':
            self->trans_len = 3;
            break;
        case 'C': case 'E': case 'Y': case 'e': case 'i': case 'p': case 'u':
        case 'y':
            self->trans_len = 4;
            break;
        default:
            break;
        }
        if (cu == 'K' && cc == 'N')
            self->trans_len = 0xa;
    }
    if (F(cu, 0) & 0x20) {
        n = g_10051b18[TV_REF(uint8_t, g_1005efd0p)[cu]];
        self->trans_len += n;
        P(2, 3) += n;
        P(0, 3) += n;
        P(13, 3) += n;
        self->trk_wr[2] -= n;
        self->trk_wr[0] -= n;
        self->trk_wr[13] -= n;
        self->trk_rd[2] = self->trk_wr[2];
    }
    if (F(cu, 0) & 0x40) {
        self->trans_len = 1;
        if (!(F(cc, 0) & 1))
            self->trans_len = P(2, 3) / 2;
    }
    if (self->trans_len > P(2, 3))
        self->trans_len = P(2, 3);
    if (self->trans_len > P(0, 3))
        self->trans_len = P(0, 3);
    if (self->trans_len <= 0)
        return;

    if ((F(cc, 0x100) & 8) && (F(cu, 0x100) & 4))
        self->s3_47c += 9;
    if (F(cu, 0) & 0x40) {
        int32_t wr = self->trk_wr[2];

        Track_BlendDelta(self, self->trk_buf[2], 2, wr, 3,
                         wr - self->trk_rd[2], self->s3_47c - W(2));
    }
    n = self->trans_len;
    if (cu == 'P' && (cc == 'L' || cc == 'R')) {
        fill(self, 0, 0, n - 2, 0);
        fill(self, 0, n - 2, 2, 0x39);
    } else if ((cu == 'T' || cu == 'K') && cc == 'R') {
        fill(self, 0, 0, n - 3, 0);
        fill(self, 0, n - 3, 3, 0x38);
    } else if (cu == 'K' && cc == 'L') {
        fill(self, 0, 0, n - 2, 0);
        fill(self, 0, n - 2, 2, 0x38);
    } else {
        fill(self, 0, 0, n, 0);
    }
    if (cu == 'T')
        early = cc == 'R' ? 2 : 1;
    else if (cu == 'K')
        early = 1;
    fill(self, 2, -early, n + early, self->s3_47c);
    fill(self, 13, 0, n, 0x4b);
    W(2) = self->s3_47c;
    P(2, 3) -= n;
    self->trk_wr[2] += n;
    P(0, 3) -= n;
    self->trk_wr[0] += n;
    P(13, 3) -= n;
    W(13) = 0x96;
    P(0, 0) = 6;
    self->trk_wr[13] += n;
}

/* One phoneme's worth of stage 3. */
/* @0x10016f80 */
void TV_THISCALL Stage3_Build(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    int32_t cc = ph_cc(self), cu = ph_cu(self), sc = ph_sc(self);
    uint8_t f = F(cc, 0), f1 = F(cc, 0x100);
    uint8_t after = 0;
    int32_t t, k;

    Stage3_LoadPhone(self);
    Track_AdjustVoice(self);
    if (f & 4)
        Track_AdjustVoiced(self);
    else
        Track_AdjustPause(self);
    if (!(f1 & 1) || (cc == 'N' && (cu == 'K' || cu == 'G'))) {
        if (F(cu, 0x100) & 1) {
            if (F(cu, 0) & 0x20)
                Track_AfterStop(self);
            Track_SetShapes(self);
        }
    }
    if (f & 2) {
        Track_AdjustBoundary(self);
        if (f1 & 2)
            Stage3_Segment(self);
        else
            Track_AdjustSonorant(self);
    }
    if (!(f & 2) || (f & 0x10)) {
        if (f & 0x60) {
            Track_AdjustBurst(self);
            if (f & 0x40)
                Track_AdjustGap(self);
        }
        if (f1 & 1) {
            Track_SetModes(self);
            if ((f & 0x20) && !(st->ctl->flags & 0x40u) &&
                (!(F(sc, 0x100) & 1) ||
                 ((cc == 'K' || cc == 'G') && sc == 'N')))
                Stage3_StopClosure(self);
            if (f & 0x10)
                Track_AdjustNasal(self);
        }
    }
    Track_AdjustTransition(self);
    Track_AdjustLoci(self);
    Track_Adjust(self);
    Track_Average(self);

    if (st->ctl->next != NULL)
        after = st->ctl->next->value;
    if (cc == 'I' && after == 'T')
        P(9, 6) += 0x28;
    if (cc == '@' && (after == '&' || after == '.' || after == ' ')) {
        P(10, 6) -= 0x96;
        P(11, 6) += 0xc8;
        P(0, 6) -= 5;
    }

    if (!(f & 4)) {
        P(17, 0) &= ~2;
        self->s3_1fb8 = P(17, 6);
        P(17, 6) = 0;
    }
    if (st->ctl->b15 == 0) {
        P(17, 0) &= ~2;
        P(2, 6) = P(0, 6) + 5;
        P(0, 6) = 0;
    }
    if (!(F(cu, 0) & 4) || st->cur->b15 == 0)
        P(17, 0) &= ~1;

    for (t = 0; t < 3; t++)
        for (k = 4; k < 7; k++) {
            P(t, k) -= st->volume_atten;
            if (P(t, k) < 0)
                P(t, k) = 0;
        }
    if (st->voice != 0) {
        /* none of the ten is scaled, and ours are not */
        int32_t by = st->voice < DE_STOCK_VOICES ? g_100549e8[st->voice] : 0;

        for (t = 9; t < 12; t++)
            P(t, 6) += Synth_MulQ15(P(t, 6), by);
        P(12, 6) += Synth_MulQ15(P(11, 6), by);
        if (P(12, 6) > 0xfff)
            P(12, 6) = 0xfff;
    }
    P(21, 6) |= TV_V_TRACK(st->voice);
    P(20, 6) |= st->volume_atten << 4;

    if (self->s3_1fdd != 0) {
        for (t = 0; t < 22; t++)
            self->trk_rd[t] = self->trk_wr[t];
        self->s3_1fdd = 0;
    }
    for (t = 0; t < 22; t++)
        Track_Emit(self, t);
    if (st->ctl->flags & 0x40u) {
        P(17, 1) = 5;
        P(17, 4) = 0x28;
        P(17, 5) = 0x28;
        P(17, 2) = 3;
        P(17, 0) = 3;
        Track_Emit(self, 17);
    }
    if (cc == 'R') {
        int32_t n = (int32_t)st->ctl->arg;

        Track_Trill(self, self->trk_buf[9], self->trk_wr[9], n, 0x19);
        Track_Trill(self, self->trk_buf[10], self->trk_wr[10], n, 0x1e);
        Track_Trill(self, self->trk_buf[11], self->trk_wr[11], n, 0x1e);
    }
}
