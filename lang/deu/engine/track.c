/*
 * Track parameter buffers.
 *
 * The four `trk_` arrays in the engine are 22 tracks of 256 bytes each, and
 * the stages that fill them do so in runs: "take this track from value A to
 * value B over the next N samples".  Ramp_Fill is that operation.
 */
#include "de_engine.h"

/*: the transition contours, indexed by TCon.  Contour n is n bytes long
 * and decays 255, ..., 1 before a terminating zero, so TCon is both the
 * shape and the number of samples the glide takes. */
/* @0x10051e40 */
extern const tv_ref g_10051e40[21];

/*
 * Glide a track from `to` back to `from` over `tcon` samples, then hold at
 * `from` for the rest of the `n` bytes.
 *
 * The original's error string names its own source: "Arith.c Extend()".
 * The contour byte is taken to Q15 by shifting it seven places -- 255
 * becomes 32640 against a divisor of 32767, so the first sample is `to`
 * bar a rounding step -- and the product is added to `from` in eight bits.
 *
 * Whichever runs out first ends the glide: a zero in the contour, or the
 * `n` bytes.  Either way exactly `n` bytes are written, wrapping at 256.
 * A TCon above 20 is traced and clamped, and since the tracer is stubbed
 * out in the shipping build that is silent.
 */
/* @0x1000b170 */
void TV_THISCALL Extend(Engine *self, uint8_t *buf, int32_t start,
                        int32_t tcon, int32_t n, int32_t to, int32_t from)
{
    int32_t base = (int32_t)(uint8_t)from;
    int32_t delta = (int32_t)(uint8_t)to - base;
    const uint8_t *shape;
    int32_t left = n;
    int32_t v, k;

    if (tcon > 0x14) {
        Engine_Trace(self, "ERROR: Arith.c Extend():   TCon=%d \n", tcon);
        tcon = 0x14;
    }
    shape = TV_REF(uint8_t, g_10051e40[tcon]);

    for (v = (int32_t)shape[0] << 7; v != 0; v = (int32_t)shape[0] << 7) {
        k = left;
        left--;
        if (k == 0)
            break;
        buf[start & 0xff] = (uint8_t)(Synth_MulQ15(delta, v) + base);
        start++;
        shape++;
    }
    for (k = 0; k < left; k++) {
        buf[start & 0xff] = (uint8_t)base;
        start++;
    }
}

/*
 * Blend a track backward toward a level it has already been told, rather
 * than toward one recomputed each step.
 *
 * Track_BlendBack takes a target and works out `target - *p` fresh at every
 * position, so it converges.  This one is handed a single `delta` and scales
 * that by the contour, so the whole run moves by the same amount shaped the
 * same way.  The caller computes the delta once, and this clamps it at the
 * start so the first sample cannot go below zero.
 *
 * `mode` only gates the floor: a result of zero or less is pinned to zero
 * unless the mode is 3 or more, in which case the eight-bit truncation is
 * left to stand.  It runs backward from `pos`, wrapping at 256, and stops
 * on the contour's terminator or when the count runs out.
 */
/* @0x1000e4f0 */
void TV_THISCALL Track_BlendDelta(Engine *self, uint8_t *buf, int32_t mode,
                                  int32_t pos, int32_t tcon, int32_t n,
                                  int32_t delta)
{
    const uint8_t *s = TV_REF(uint8_t, g_10051e40[tcon]);
    int32_t p = pos - 1;
    int32_t first = buf[p & 0xff];
    int32_t w;

    (void)self;
    if (delta + first < 0)
        delta = -first;
    s++;
    for (w = (int32_t)*s << 7; w != 0; w = (int32_t)*s << 7) {
        uint8_t *q;
        int32_t r, k = n;

        n--;
        if (k == 0)
            return;
        q = buf + (p & 0xff);
        r = Synth_MulQ15(delta, w) + (int32_t)*q;
        if (r <= 0 && mode < 3)
            r = 0;
        p--;
        s++;
        *q = (uint8_t)r;
    }
}

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];

/*
 * Draw one track for the phoneme that has just been built, as its mode says:
 * blended forward out of what came before, blended back into it, held or
 * glided to its level.  Both lengths are held to twenty samples here, which
 * they are not in Italian.
 */
/* @0x1000e240 */
void TV_THISCALL Track_Emit(Engine *self, int32_t track)
{
    const int32_t *p = self->trk_param[track];
    int32_t mode = p[0];
    int32_t back = p[1] < 0x14 ? p[1] : 0x14;
    int32_t fwd = p[2] < 0x14 ? p[2] : 0x14;
    int32_t lo = p[4] < 0 ? 0 : p[4];
    int32_t hi = p[5] < 0 ? 0 : p[5];
    int32_t top = p[6];
    uint8_t *buf = self->trk_buf[track];
    int32_t wr = self->trk_wr[track];
    int32_t gap = wr - self->trk_rd[track];

    switch (track - 9) {
    case 0:
        lo >>= 2; hi >>= 2; top >>= 2;
        break;
    case 1:
        lo -= 0x1f4; hi -= 0x1f4; top -= 0x1f4;
        lo >>= 3; hi >>= 3; top >>= 3;
        break;
    case 2:
    case 3:
        lo >>= 4; hi >>= 4; top >>= 4;
        break;
    case 7:
        lo -= 0xc0; hi -= 0xc0; top -= 0xc0;
        lo >>= 2; hi >>= 2; top >>= 2;
        break;
    case 4:
    case 5:
    case 6:
    case 8:
        lo >>= 1; hi >>= 1; top >>= 1;
        break;
    default:
        break;
    }

    /* the backward blend has nothing to work over if the track is empty */
    if ((mode & 1) && gap <= 0)
        mode &= ~1;

    switch (mode) {
    case 2:
        Track_BlendFwd(self, buf, wr, fwd, p[3], (uint8_t)hi);
        break;
    case 3:
        Track_BlendBack(self, buf, wr, back, gap, (uint8_t)lo);
        Track_BlendFwd(self, buf, wr, fwd, p[3], (uint8_t)hi);
        break;
    case 4:
        Extend(self, buf, wr, 0, p[3], 0, top);
        break;
    case 5:
        Track_BlendBack(self, buf, wr, back, gap, (uint8_t)lo);
        Extend(self, buf, wr, 0, p[3], 0, top);
        break;
    case 6:
        Extend(self, buf, wr, fwd, p[3], hi, top);
        break;
    case 7:
        Track_BlendBack(self, buf, wr, back, gap, (uint8_t)lo);
        Extend(self, buf, wr, fwd, p[3], hi, top);
        break;
    default:
        break;
    }
}

/* Wind tracks 0 and 2 back by s3_458 and redraw the vacated run. */
/* @0x1000e590 */
void TV_THISCALL Track_Shorten(Engine *self)
{
    int32_t cc = (int32_t)(int8_t)self->stage_ctx[3].ctl->value;
    int32_t cu = (int32_t)(int8_t)self->stage_ctx[3].cur->value;
    int32_t n = self->s3_458;
    int32_t wr = self->trk_wr[2];
    uint8_t *buf = self->trk_buf[2];
    int sharp = (g_10048f08[cu] & 0x20) && (cc == ' ' || cc == 'S' || cc == 'F');

    if (n > wr)
        return;
    wr -= n;
    self->trk_wr[2] = wr;
    Track_BlendDelta(self, buf, 2, wr, sharp ? 1 : 3, wr - self->trk_rd[2],
                     self->s3_47c - (int32_t)buf[wr & 0xff]);
    self->trk_param[2][3] += self->s3_458;
    self->trk_490[2] = self->s3_47c;
    if (sharp)
        self->trk_param[2][2] = cu == 'T' || cu == 'K' ? 6 : 5;
    else
        self->trk_param[2][2] = 3;

    if (g_10048f08[cu] & 4) {
        int32_t w = self->trk_wr[2];

        Track_BlendDelta(self, self->trk_buf[13], 0xd, w, 6,
                         w - self->trk_rd[13], 0x32);
    }
    if (cc == ' ') {
        int32_t w = self->trk_wr[2];

        Track_BlendDelta(self, self->trk_buf[0], 0, w, 0xa,
                         w - self->trk_rd[0], -4);
    }
    if (g_10048f08[cc | 0x100] & 1)
        self->trk_param[2][0] = 5;
    if (self->trk_wr[0] >= self->s3_458) {
        self->trk_param[0][3] += self->s3_458;
        self->trk_wr[0] -= self->s3_458;
    }
}

/*
 * The tongue-tip r: a stretch of a track swung down and up a sample at a
 * time, with one sample left alone between the swings.  `depth` is in 328ths
 * of the Q15 scale.
 */
/* @0x1000e720 */
void TV_THISCALL Track_Trill(Engine *self, uint8_t *buf, int32_t pos, int32_t n,
                             int32_t depth)
{
    int32_t swing = depth * 328;
    int32_t k = 1;

    (void)self;
    while (n-- != 0) {
        uint8_t *p = &buf[pos & 0xff];
        int32_t by;

        pos++;
        if (k++ == 2) {
            k = 0;
            by = 0;
        } else {
            swing = -swing;
            by = swing;
        }
        *p = (uint8_t)(*p + (uint8_t)Synth_MulQ15(*p, by));
    }
}

