/*
 * Drawing the tracks.
 *
 * Twenty-two tracks of 256 frames, each a ring.  Where they are written to is one
 * place for all of them here -- every later engine has a cursor for each -- and
 * what each remembers is how far back what is in it may still be bent
 * (trk_rd), which is at most twelve frames.
 *
 * A phoneme is drawn by saying for each track how (struct Track): whether what is
 * before it is bent to meet it, whether it glides to its target or is there from
 * the start, and whether it begins early or late.
 */
#include "fr_engine.h"

/* @0x1004e888 */
extern const uint32_t g_bit_mask[32];
/* @0x10055740 */
extern const uint8_t g_param_init[22];
/* A glide of n frames is drawn as one of so many, ... */
/* @0x10055f08 */
extern const uint8_t g_glide_len[32];
/* ... going down a curve in steps of this from 120. */
/* @0x10055f28 */
extern const uint8_t g_glide_step[32];
/* @0x10055d20 */
extern const int32_t g_glide[122];
/* What each track is half way to when a nasal vowel closes. */
/* @0x10055ca0 */
extern const uint8_t g_track_rest[24];

/* What the tracks are counted in: the bandwidths, for one, in fours. */
static int32_t track_scaled(int32_t track, int32_t v)
{
    switch (track) {
    case 9:
        return v >> 2;
    case 10:
        return (v - 0x1f4) >> 3;
    case 11: case 12:
        return v >> 4;
    case 13: case 14: case 15: case 17:
        return v >> 1;
    case 16:
        return (v - 0xc0) >> 2;
    default:
        return v;
    }
}

/* @0x1000e030 */
void TV_THISCALL Track_Fill(Engine *self, int32_t track, int32_t pos, int32_t n,
                            uint8_t value)
{
    uint8_t *buf = self->trk_buf[track];

    /* the original writes for ever if n is less than nought, which it never is */
    while (n-- > 0)
        buf[pos++ & 0xff] = value;
}

/* The same, each frame being marked as one that is louder than it can be. */
/* @0x1000e070 */
void TV_THISCALL Track_FillMarked(Engine *self, int32_t track, int32_t pos,
                                  int32_t n, uint8_t value)
{
    uint8_t *buf = self->trk_buf[track];

    while (n-- > 0) {
        self->s3_1fbd[(pos & 0xf8) >> 3] |= (uint8_t)g_bit_mask[pos & 7];
        buf[pos++ & 0xff] = value;
    }
}

/*
 * n frames that set out from one value and arrive at another, taking `glide` of
 * them.  A level goes in a straight line and the others down a curve; and a formant
 * may not jump by more than 120 of what it is counted in.
 */
/* @0x1000e0d0 */
void TV_THISCALL Track_Glide(Engine *self, int32_t track, int32_t pos, int32_t n,
                             int32_t glide, uint8_t from, uint8_t to)
{
    uint8_t *buf = self->trk_buf[track];
    int32_t delta = (int32_t)from - (int32_t)to;
    int32_t k = glide <= n ? glide : n;
    int32_t at, step, last, v;

    if (delta == 0)
        k = 0;
    if (k > 0) {
        switch (track) {
        case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8:
        case 18: case 19: case 20: case 21:
            delta *= 32;
            n -= k;
            step = delta / k;
            while (k-- > 0) {
                buf[pos++ & 0xff] = (uint8_t)((delta >> 5) + to);
                delta -= step;
            }
            break;
        case 9: case 10: case 11: case 12:
            at = 0x78;
            k = k > 0x1e ? 0x1e : g_glide_len[k];
            n -= k;
            step = g_glide_step[k];
            last = from;
            while (k-- > 0) {
                v = (Synth_MulQ15(delta, g_glide[at & 0xff]) + to) & 0xff;
                if (last - v < -0x78)
                    v = last + 0x78;
                else if (last - v > 0x78)
                    v = last - 0x78;
                buf[pos++ & 0xff] = (uint8_t)v;
                last = v;
                at -= step;
            }
            break;
        case 13: case 14: case 15: case 16: case 17:
            at = 0x78;
            k = k > 0x1e ? 0x1e : g_glide_len[k];
            n -= k;
            step = g_glide_step[k];
            while (k-- > 0) {
                buf[pos++ & 0xff] =
                    (uint8_t)(Synth_MulQ15(delta, g_glide[at & 0xff]) + to);
                at -= step;
            }
            break;
        default:
            break;
        }
    }
    while (n-- > 0)
        buf[pos++ & 0xff] = to;
}

/*
 * Bend what is before a place to meet a value there, n frames back.
 */
/* @0x1000e2f0 */
void TV_THISCALL Track_BlendBack(Engine *self, int32_t track, int32_t pos,
                                 int32_t n, uint8_t to)
{
    uint8_t *buf = self->trk_buf[track], *p;
    int32_t w, step, at, last, v;

    pos--;
    if (buf[pos & 0xff] == to || n <= 0)
        return;
    switch (track) {
    case 0: case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8:
    case 18: case 19: case 20: case 21:
        w = 0x7fff;
        step = 0x7fff / n;
        while (n-- > 0) {
            w -= step;
            p = &buf[pos-- & 0xff];
            *p = (uint8_t)(*p + Synth_MulQ15((int32_t)to - *p, w));
        }
        break;
    case 9: case 10: case 11: case 12:
        at = 0x78;
        n = n > 0x1e ? 0x1e : g_glide_len[n];
        step = g_glide_step[n];
        last = to;
        while (n-- > 0) {
            at -= step;
            p = &buf[pos-- & 0xff];
            v = (*p + Synth_MulQ15((int32_t)to - *p, g_glide[at & 0xff])) & 0xff;
            if (last - v < -0x78)
                v = last + 0x78;
            else if (last - v > 0x78)
                v = last - 0x78;
            *p = (uint8_t)v;
            last = v;
        }
        break;
    case 13: case 14: case 15: case 16: case 17:
        at = 0x78;
        n = n > 0x1e ? 0x1e : g_glide_len[n];
        step = g_glide_step[n];
        while (n-- > 0) {
            at -= step;
            p = &buf[pos-- & 0xff];
            *p = (uint8_t)(*p + Synth_MulQ15((int32_t)to - *p, g_glide[at & 0xff]));
        }
        break;
    default:
        break;
    }
}

/* Move what is before a place by so much there and less and less n frames back.
 * A level may not go below nought. */
/* @0x1000e540 */
void TV_THISCALL Track_BlendDelta(Engine *self, int32_t track, int32_t pos,
                                  int32_t n, int32_t delta)
{
    uint8_t *buf = self->trk_buf[track], *p;
    int32_t w = 0x7fff, step, v;

    if (n == 0)                 /* the original divides by it */
        return;
    if (track != 17)
        delta = track_scaled(track, delta);
    step = 0x7fff / n;
    while (n-- != 0) {
        p = &buf[pos-- & 0xff];
        v = Synth_MulQ15(delta, w) + *p;
        if (v <= 0 && track < 9)
            v = 0;
        w -= step;
        *p = (uint8_t)v;
    }
}

/* Two frames and two frames, the second two down by 18 parts in a hundred: the
 * trill of an R. */
/* @0x1000e630 */
void TV_THISCALL Track_Trill(Engine *self, int32_t track, int32_t pos, int32_t n)
{
    uint8_t *buf = self->trk_buf[track], *p;
    int32_t sign = 1, k = 0;

    while (n-- > 0) {
        if (k == 2) {
            sign = -sign;
            k = 0;
        }
        if (sign == -1) {
            p = &buf[pos & 0xff];
            *p = (uint8_t)(*p + -(18 * (int32_t)*p) / 100);
        }
        k++;
        pos++;
    }
}

/*
 * OpenTV: the pitch of a phoneme that has a curve (contour.c), from where the last one left
 * off, through its middle, to where the next one begins, with the corners taken off.  What
 * is before it has gone the right way by itself and is not bent.
 */
#define FADES 3                         /* frames */

static int32_t curve_at(const uint16_t *p, int32_t k, int32_t dur)
{
    int32_t at = 2 * k + 1;

    return at < dur ? p[0] + (p[1] - p[0]) * at / dur
                    : p[1] + (p[2] - p[1]) * (at - dur) / dur;
}

static int draw_curve(Engine *self, int32_t dur)
{
    const StageCtx *st = &self->stage_ctx[3];
    const uint16_t *p = &self->mel_curve[3 * (st->ctl - self->node_pool)];
    uint8_t *buf = self->trk_buf[17];
    int32_t pos = self->t_0f4, over = dur, a, b, c, k;

    if (p[0] == 0 || dur <= 0 || self->track[17].mode != 0)     /* 1 has no voice */
        return 0;
    /* the voice is dying away before a pause begins, and the curve is to be over by then */
    if (st->d14 != NULL && st->d14->value == ' ')
        over -= dur / 3 < FADES ? dur / 3 : FADES;
    /* the frame before it, which is done again now that this one is known, and the one
     * before that */
    a = self->mel_drawn ? self->mel_was[0] : 0;
    b = self->mel_drawn ? self->mel_was[1] : 0;
    for (k = 0; k <= dur; k++) {
        c = curve_at(p, k < over ? k : over - 1, over);
        if (b != 0)
            buf[(pos + k - 1) & 0xff] = (uint8_t)(((a != 0 ? a : b) + 2 * b + c + 64) >> 7);
        if (k == dur)
            break;
        a = b;
        b = c;
    }
    self->mel_was[0] = a != 0 ? a : b;
    self->mel_was[1] = b;
    self->mel_drawn = 1;
    self->trk_rd[17] = pos;
    self->s3_level[17] = Synth_ScaleParam(17, buf[(pos + dur - 1) & 0xff]);
    return 1;
}

/*
 * Draw a phoneme of so many frames.
 */
/* @0x1000e6a0 */
void TV_THISCALL Tracks_Draw(Engine *self, int32_t dur)
{
    int32_t i;

    for (i = 0; i < 22; i++) {
        Track *t = &self->track[i];
        uint8_t *buf = self->trk_buf[i];
        int32_t back = t->back < self->t_0ec ? t->back : self->t_0ec;
        int32_t fwd = t->fwd < self->t_0f0 ? t->fwd : self->t_0f0;
        int32_t to = track_scaled(i, t->to < 0 ? 0 : t->to);
        int32_t from = track_scaled(i, t->from < 0 ? 0 : t->from);
        int32_t goal = track_scaled(i, self->s3_target[i]);
        int32_t pos = self->t_0f4;
        int32_t room = pos - self->trk_rd[i];
        int32_t n = dur, part, half, close;

        if (room > self->t_0ec)
            room = self->t_0ec;

        if (i == 17 && tv_fr_ext_melody) {      /* OpenTV */
            if (draw_curve(self, dur))
                continue;
            if (self->mel_drawn)
                back = 0;
            self->mel_drawn = 0;
        }
        switch (t->mode) {
        case 1:                 /* silent */
            if (t->shape == 1) {
                if (room < back)
                    back = room;
                Track_BlendBack(self, i, pos, back, (uint8_t)to);
            }
            Track_Fill(self, i, pos, dur, 0);
            self->trk_rd[i] = pos + dur;
            self->s3_level[i] = self->s3_target[i];
            continue;
        case 2:                 /* a nasal vowel that closes before its end */
            pos += t->hold;
            n -= t->hold;
            t->hold = 0;
            if (room < back)
                back = room;
            part = n / 2 + n / 4;
            n -= part;
            switch (t->shape) {
            case 0:
                Track_Fill(self, i, pos, part, (uint8_t)goal);
                self->trk_rd[i] = self->t_0f4;
                break;
            case 1:
                Track_BlendBack(self, i, pos, back, (uint8_t)to);
                Track_Fill(self, i, pos, part, (uint8_t)goal);
                break;
            case 2:
                Track_Glide(self, i, pos, part, fwd, (uint8_t)from, (uint8_t)goal);
                self->trk_rd[i] = self->t_0f4;
                break;
            case 3:
                Track_BlendBack(self, i, pos, back, (uint8_t)to);
                Track_Glide(self, i, pos, part, fwd, (uint8_t)from, (uint8_t)goal);
                break;
            default:
                break;
            }
            pos += part;
            close = (g_track_rest[i] + goal) / 2;
            half = (close + goal) / 2;
            Track_BlendBack(self, i, pos, 6, (uint8_t)half);
            Track_Glide(self, i, pos, n, 6, (uint8_t)half, (uint8_t)close);
            pos += n;
            self->s3_level[i] = Synth_ScaleParam(i, buf[(pos - 1) & 0xff]);
            continue;
        case 3:                 /* over before its end */
            pos += t->hold;
            if (t->hold != 0) {
                if (t->hold > dur) {
                    n = 0;
                    t->hold = (uint8_t)(t->hold - dur);
                } else {
                    n = dur - t->hold;
                    t->hold = 0;
                }
            }
            if (n < fwd)
                fwd = n;
            Track_Fill(self, i, pos, fwd, (uint8_t)goal);
            Track_Fill(self, i, pos + fwd, n - fwd, 0);
            self->trk_rd[i] = pos + n;
            self->s3_level[i] = Synth_ScaleParam(i, buf[(pos + n - 1) & 0xff]);
            continue;
        case 4:                 /* silent, and there once it is over */
            if (t->hold + dur > self->t_104)
                t->hold = (uint8_t)(self->t_104 - dur);
            Track_Fill(self, i, pos, dur, 0);
            Track_Fill(self, i, pos + dur, t->hold, (uint8_t)goal);
            self->trk_rd[i] = t->hold + pos + dur;
            self->s3_level[i] = self->s3_target[i];
            continue;
        case 5:                 /* early, and on after it is over */
            if (t->hold + dur > self->t_104)
                t->hold = (uint8_t)(self->t_104 - dur);
            pos -= t->early;
            n = t->early + t->hold + dur;
            room -= t->early;
            break;
        case 6:                 /* what is before it is moved */
            if (t->early > room)
                t->early = (uint8_t)room;
            Track_BlendDelta(self, i, pos, t->early, t->delta);
            break;
        case 0: case 7:
            pos += t->hold;
            if (t->hold != 0) {
                if (t->hold > dur) {
                    n = 0;
                    t->hold = (uint8_t)(t->hold - dur);
                } else {
                    n = dur - t->hold;
                    t->hold = 0;
                }
            }
            break;
        default:
            continue;
        }

        if (room < back)
            back = room;
        switch (t->shape) {
        case 0: case 4:
            Track_Fill(self, i, pos, n, (uint8_t)goal);
            self->trk_rd[i] = self->t_0f4;
            break;
        case 1:
            Track_BlendBack(self, i, pos, back, (uint8_t)to);
            Track_Fill(self, i, pos, n, (uint8_t)goal);
            break;
        case 2:
            Track_Glide(self, i, pos, n, fwd, (uint8_t)from, (uint8_t)goal);
            self->trk_rd[i] = self->t_0f4;
            break;
        case 3:
            Track_BlendBack(self, i, pos, back, (uint8_t)to);
            Track_Glide(self, i, pos, n, fwd, (uint8_t)from, (uint8_t)goal);
            break;
        case 5:
            Track_FillMarked(self, i, pos, n, (uint8_t)goal);
            self->trk_rd[i] = self->t_0f4;
            break;
        default:
            break;
        }
        if (t->mode == 7)
            Track_Trill(self, i, pos, n);
        self->s3_level[i] = Synth_ScaleParam(i, t->shape == 4 || t->shape == 5
                                                ? g_param_init[i]
                                                : buf[(pos + n - 1) & 0xff]);
    }
}

/* @0x10015ea0 */
void TV_THISCALL Synth_ResetTracks(Engine *self)
{
    int i, k;

    for (i = 0; i < 22; i++) {
        self->trk_rd[i] = 10;
        self->track[i].mode = 0;
        self->track[i].hold = 0;
        self->trk_buf[i] = self->trk_data[i];
        for (k = 0; k < 22; k++)
            self->trk_buf[i][k] = g_param_init[i];
    }
    self->trk_04 = 0;
    self->t_0f4 = 22;
    self->t_0fc = 22;
    self->t_104 = 0;
    self->synth_busy = 0;
    self->t_100 = 10;
    self->trk_08 = 10;
    self->trk_34 = 0;
    self->t_0f0 = 20;
    self->t_0ec = 12;
    self->t_0f8 = 234;
    for (i = 0; i < 32; i++) {
        self->trk_14[i] = 0;
        self->s3_1fbd[i] = 0;
    }
}

/* How much room there is to be before any more is drawn. */
/* @0x10015f70 */
void TV_THISCALL Tracks_Want(Engine *self, int32_t frames)
{
    self->t_104 = frames;
}

/*
 * 1: is there the room?  2: so many frames have been drawn.  3: is there anything
 * to take that will not be bent any more?  4: a frame has been taken.
 */
/* @0x10015f80 */
uint8_t TV_THISCALL Tracks_Op(Engine *self, int32_t op, int32_t arg)
{
    int i;

    switch (op) {
    case 1:
        return self->t_104 <= self->t_0f8;
    case 2:
        self->t_0f4 += arg;
        self->t_100 += arg;
        self->t_0fc += arg;
        self->t_0f8 -= arg;
        if (self->trk_04 > 0x800) {
            for (i = 0; i < 22; i++)
                self->trk_rd[i] -= 0x800;
            self->t_0f4 -= 0x800;
            self->trk_04 -= 0x800;
            if (tv_fr_ext_fine && self->rs_pos > 0x800)  /* OpenTV: src/tv_retime.h */
                self->rs_pos -= 0x800;
            if (self->trk_08 != -1)
                self->trk_08 -= 0x800;
        }
        return 1;
    case 3:
        return self->trk_04 + self->t_0ec < self->t_0f4;
    case 4:
        self->trk_04++;
        self->t_0fc--;
        self->t_0f8++;
        return 1;
    default:
        Engine_Error(self, 0x21);
        return 0;
    }
}
