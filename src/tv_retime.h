/*
 * OpenTV: the speed split's retiming, as SoftVoice does it, for every engine.
 *
 * TVTTS_EXT_FINE used to make the rate's time by longer or shorter frames.  That puts
 * the amplitudes, which change every frame, out of step with the formants, which the
 * generator takes once a pitch period, and at slow rates it steps the pitch.  Instead
 * the parameter tracks are read at a fractional position, `span` 4096ths of a frame
 * further on for each frame made, and every frame is a full hundredth of a second.
 * Formants and bandwidths are interpolated; F0 only between two frames that have one;
 * voicing and the source bytes follow the nearer frame; when frames are passed over
 * (faster) the amplitudes are averaged in power over the frames each new one covers,
 * so a burst is kept; and a negative AF is written as 0.  The last frame of an
 * utterance is as long as what is left of it, so that its length moves with the rate
 * by less than a frame too.
 *
 * An engine includes this after its own header, so that Engine is its own struct (the
 * field names are the same in every engine), with:
 *
 *   TV_RT_WRITTEN(self)   the first track position not yet final: the write cursor less
 *                         the lag its Tracks_Op(3) keeps
 *   TV_RT_MASK            its table of the eight bit masks of a byte
 *   TV_RT_FLOOR           1 when it raises tracks 13-15 to a floor of 0x16 before
 *                         reading them (English, Spanish), else 0
 *   TV_RT_PACE            if it has one, how fast it reads them at a voice's own rate
 *                         (TvRateCurve.pace), or nought
 *
 * Its frame builder, after reading the tracks of frame trk_04 into p[] and taking
 * that frame's formant-coding bit into `flag`:
 *
 *     span = tv_rt_span(self, &curve, ext_fine);
 *     if (span != TV_RATE_ONE) flag = tv_rt_frame(self, p, span, flag);
 *     else if (ext_fine) tv_rt_off(self);
 *
 * and at its end, in place of advancing the tracks by one:
 *
 *     if (span == TV_RATE_ONE) Tracks_Op(self, 4, -1); else tv_rt_advance(self, span);
 *
 * and first of all, before its own checks: if (ext_fine && !tv_rt_catch_up(self)) return;
 *
 * Its Synth_Generate asks tv_rt_last_len for the length of the frame it makes, and the
 * fields (rs_*) are touched only while TVTTS_EXT_FINE is on, so that a build hooked over
 * an original engine, whose struct ends where the original's did, never reaches them.
 */
#ifndef TV_RETIME_H
#define TV_RETIME_H

#include <math.h>
#include "tv_rate.h"

#ifndef TV_RT_PACE
#define TV_RT_PACE 0
#endif

/* how far the tracks move for one frame, in 4096ths of a frame: 4096 is the original */
static int32_t tv_rt_span(Engine *self, const TvRateCurve *c, int fine)
{
    int32_t q;

    if (!fine || !c->retime)
        return TV_RATE_ONE;
    q = tv_rate_now(c, self->rate_st, self->stage_ctx[4].rate_index);
    if (q <= 0)
        return TV_RATE_ONE;
    return (int32_t)(((int64_t)TV_RATE_ONE * TV_RATE_ONE + q / 2) / q);
}

/* may frame trk_04 + k be read: final, which once the utterance's last frame is known is
   everything up to it, and before that what is behind the writer's lag */
static int tv_rt_have(const Engine *self, int32_t k)
{
    int32_t at = self->trk_04 + k;

    if (self->trk_08 != -1)
        return at <= self->trk_08;
    return at < TV_RT_WRITTEN(self);
}

static int32_t tv_rt_track(const Engine *self, int i, int32_t k)
{
    int32_t v = self->trk_buf[i][(self->trk_04 + k) & 0xff];

    if (TV_RT_FLOOR && i >= 13 && i <= 15 && v * 2 < 0x2d)
        v = 0x16;
    return v;
}

/* The same where the voice's own rate is itself a quicker reading of the tracks.  The burst of
   a P is one frame, and averaged with the silence beside it there would be little left of it
   at the rate that is heard most.  So a frame of the tracks goes to one new frame only, the one
   its middle is in, and there the loudest is taken; and faster than the voice's own rate, the
   average over as many as the rate alone passes over, if that is less. */
static int32_t tv_rt_kept(const Engine *self, int i, int32_t f, int32_t span, int32_t last,
                          int silent, int32_t near)
{
    double sum = 0, most = 0;
    int32_t k;

    for (k = 0; k <= last && k * TV_RATE_ONE + TV_RATE_ONE / 2 < f + span; k++) {
        int32_t v = (int8_t)tv_rt_track(self, i, k);

        if (silent || v <= 0 || k * TV_RATE_ONE + TV_RATE_ONE / 2 < f)
            continue;
        sum += pow(10.0, v / 10.0);
        if (pow(10.0, v / 10.0) > most)
            most = pow(10.0, v / 10.0);
    }
    if (most == 0)
        return near;
    sum = sum * TV_RT_PACE / 100.0 * TV_RATE_ONE / span;
    return (int32_t)floor(10.0 * log10(sum < most ? sum : most) + 0.5);
}

static void tv_rt_resample(Engine *self, int32_t *p, int32_t span)
{
    int32_t f = self->rs_frac, k, i, last = 0;
    int32_t ka, kb, fr;
    int32_t a[22], b[22];
    const int32_t *near;

    while (last < 64 && tv_rt_have(self, last + 1))
        last++;
    if (span < TV_RATE_ONE) {           /* slower: between this frame and the next */
        ka = 0;
        fr = f;
    } else {                            /* faster: at the middle of what this frame covers */
        int32_t c = f + span / 2;
        ka = c >> 12;
        fr = c & (TV_RATE_ONE - 1);
    }
    if (ka > last)
        ka = last, fr = 0;
    kb = ka + 1 > last ? ka : ka + 1;
    for (i = 0; i < 22; i++) {
        a[i] = tv_rt_track(self, i, ka);
        b[i] = tv_rt_track(self, i, kb);
    }
    near = fr < TV_RATE_ONE / 2 ? a : b;
    for (i = 9; i <= 16; i++)
        p[i] = a[i] + (((b[i] - a[i]) * fr + TV_RATE_ONE / 2) >> 12);
    p[17] = (a[17] > 0 && b[17] > 0) ? a[17] + (((b[17] - a[17]) * fr + TV_RATE_ONE / 2) >> 12)
                                     : near[17];
    for (i = 18; i < 22; i++)
        p[i] = near[i];
    if (span < TV_RATE_ONE) {
        for (i = 0; i <= 8; i++) {
            int32_t va = (int8_t)a[i], vb = (int8_t)b[i];

            p[i] = (va > 0 && vb > 0) ? va + (((vb - va) * fr + TV_RATE_ONE / 2) >> 12) : near[i];
        }
    } else {
        int32_t s1 = (f + span - 1) >> 12;

        if (s1 > last)
            s1 = last;
        for (i = 0; i <= 8; i++) {
            double sum = 0;
            int any = 0;

            if (TV_RT_PACE != 0) {
                p[i] = tv_rt_kept(self, i, f, span, last, i == 0 && near[0] == 0, near[i]);
                continue;
            }
            for (k = 0; k <= s1; k++) {
                int32_t v = (int8_t)tv_rt_track(self, i, k);

                if (i == 0 && near[0] == 0)
                    v = 0;
                if (v > 0) {
                    sum += pow(10.0, v / 10.0);
                    any = 1;
                }
            }
            p[i] = any ? (int32_t)floor(10.0 * log10(sum / (s1 + 1)) + 0.5) : near[i];
        }
    }
    if (p[1] >= 0x80)
        p[1] = 0;
}

/* A retimed frame: p[] resampled, and the frame's formant-coding bit, which the
   builder takes out of its bitmap, kept for when the same frame is read again. */
static int tv_rt_frame(Engine *self, int32_t *p, int32_t span, int flag)
{
    if (self->rs_pos == self->trk_04 + 1)
        flag = self->rs_flag;
    self->rs_pos = self->trk_04 + 1;
    self->rs_flag = flag;
    tv_rt_resample(self, p, span);
    self->rs_left = self->rs_frac;      /* for tv_rt_last_len */
    self->rs_step = span;
    return flag;
}

/* a frame read at the original's pace, with the extension on */
static void tv_rt_off(Engine *self)
{
    self->rs_frac = 0;
    self->rs_pos = 0;
    self->rs_step = 0;
}

/* the segment mark of the frame at trk_04, counted as the builder counts it */
static void tv_rt_take_mark(Engine *self)
{
    int32_t pos = self->trk_04 & 0xff, k = pos >> 3, v = pos & 7;

    if ((uint32_t)self->trk_14[k] & TV_RT_MASK[v]) {
        self->trk_34++;
        self->trk_14[k] = (uint8_t)(self->trk_14[k] & (uint8_t)~(uint8_t)TV_RT_MASK[v]);
    }
    self->s3_1fbd[k] = (uint8_t)(self->s3_1fbd[k] & (uint8_t)~(uint8_t)TV_RT_MASK[v]);
}

/* Move the tracks on while rs_frac holds a whole frame or more.  The frame the builder
   last read has had its mark taken; any other is passed over and has it taken here. */
static void tv_rt_move(Engine *self)
{
    int32_t full = self->o_rate_div100;

    while (self->rs_frac >= TV_RATE_ONE && tv_rt_have(self, 1) && self->trk_04 != self->trk_08) {
        if (self->rs_pos != self->trk_04 + 1)
            tv_rt_take_mark(self);
        Tracks_Op(self, 4, -1);
        self->rs_frac -= TV_RATE_ONE;
        /* what has been voiced against frames of full length, for the positions of events */
        self->rate_st[TV_RATE_DRIFT] -= full;
    }
}

/* after a frame: the tracks move on by its span, as far as they are final */
static void tv_rt_advance(Engine *self, int32_t span)
{
    self->rs_frac += span;
    self->rate_st[TV_RATE_DRIFT] += self->o_rate_div100;
    tv_rt_move(self);
}

/* Before the builder reads a frame, with the extension on: the rest of the last move,
   if the tracks were not final far enough then.  0 means wait, as the builder waits
   when its reader has caught up with the writer. */
static int tv_rt_catch_up(Engine *self)
{
    if (self->rs_frac < TV_RATE_ONE)
        return 1;
    tv_rt_move(self);
    if (self->rs_frac < TV_RATE_ONE)
        return 1;
    if (self->trk_08 != -1 && self->trk_04 == self->trk_08) {
        self->rs_frac = 0;              /* the end: nothing more to move to */
        return 1;
    }
    return 0;
}

/* The length of the frame about to be made: the last frame of a retimed utterance is
   as long as what is left of it, any other a full hundredth of a second. */
static int16_t tv_rt_last_len(const Engine *self, int fine)
{
    if (fine && self->rs_step > 0 && self->trk_08 != -1 && self->trk_04 == self->trk_08 &&
        self->rs_pos > 0) {
        int32_t left = (self->trk_08 - (self->rs_pos - 1)) * TV_RATE_ONE - self->rs_left;

        if (left > 0 && left < self->rs_step) {
            int32_t n = (int32_t)((int64_t)self->o_rate_div100 * left / self->rs_step);

            return (int16_t)(n < 1 ? 1 : n);
        }
    }
    return (int16_t)self->o_rate_div100;
}

#endif
