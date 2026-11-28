/*
 * Track parameter buffers.
 *
 * The four `trk_` arrays in the engine are 22 tracks of 256 bytes each, and
 * the stages that fill them do so in runs: "take this track from value A to
 * value B over the next N samples".  Ramp_Fill is that operation.
 */
#include "it_engine.h"

/*: the transition contours, indexed by TCon.  Contour n is n bytes long
 * and decays 255, ..., 1 before a terminating zero, so TCon is both the
 * shape and the number of samples the glide takes. */
/* @0x1005c8d8 */
extern const tv_ref g_1005c8d8[21];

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
/* @0x1000af40 */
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
    shape = TV_REF(uint8_t, g_1005c8d8[tcon]);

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

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x200];

/*: the two flag-table index modes this file needs; see lang/spa/engine/adjust.c on
 * why g_100546c8 is indexed four different ways across the engine. */
static int32_t cls0_trk(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t cls100_trk(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x100);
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
/* @0x10011410 */
void TV_THISCALL Track_BlendDelta(Engine *self, uint8_t *buf, int32_t mode,
                                  int32_t pos, int32_t tcon, int32_t n,
                                  int32_t delta)
{
    const uint8_t *s = TV_REF(uint8_t, g_1005c8d8[tcon]);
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

/*
 * Wind tracks 0 and 2 back and redraw the tail.
 *
 * s3_458 samples come off track 2's write cursor, the vacated run is blended
 * back toward s3_47c, and the same number is added to the track's duration
 * so the time is accounted for rather than lost.  Two more tracks get the
 * same treatment conditionally -- 13 when the current phoneme is flagged,
 * 0 when the control node is a space -- and track 0's cursor is wound back
 * at the end.
 */
/* @0x100114b0 */
void TV_THISCALL Track_Shorten(Engine *self)
{
    int32_t n = self->s3_458;
    int32_t wr = self->trk_wr[2];
    uint8_t *buf;
    int32_t delta;

    if (wr < n)
        return;
    wr -= n;
    buf = self->trk_buf[2];
    self->trk_wr[2] = wr;
    delta = self->s3_47c - (int32_t)buf[wr & 0xff];
    Track_BlendDelta(self, buf, 2, wr, 3, wr - self->trk_rd[2], delta);

    self->trk_param[2][2] = 3;
    self->trk_490[2] = self->s3_47c;
    self->trk_param[2][3] += self->s3_458;

    if (g_100546c8[cls0_trk(self->stage_ctx[3].cur->value)] & 4) {
        int32_t w = self->trk_wr[2];

        Track_BlendDelta(self, self->trk_buf[13], 0xd, w, 6,
                         w - self->trk_rd[13], 0x32);
    }
    if (self->stage_ctx[3].ctl->value == ' ') {
        int32_t w = self->trk_wr[2];

        Track_BlendDelta(self, self->trk_buf[0], 0, w, 0xa,
                         w - self->trk_rd[0], -4);
    }
    if (g_100546c8[cls100_trk(self->stage_ctx[3].ctl->value)] & 1)
        self->trk_param[2][0] = 5;
    if (self->trk_wr[0] >= self->s3_458) {
        self->trk_param[0][3] += self->s3_458;
        self->trk_wr[0] -= self->s3_458;
    }
}
