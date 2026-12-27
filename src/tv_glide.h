/*
 * OpenTV: smooth pitch glides, for every engine (TVTTS_EXT_GLIDE).
 *
 * The pitch track is a byte for each hundredth of a second, in steps of 2 Hz once the
 * engine has doubled it, and each frame turns it into a period of whole samples.  So a
 * slow fall is a staircase: 2 Hz, held for several frames, then 2 Hz more; and at
 * 11025 Hz a whole sample is 0.9 Hz of a 100 Hz voice and 3.6 Hz of a 200 Hz one.
 *
 * Here the pitch each frame asks for goes through two smoothings of 12 ms one after the
 * other, taken twice a frame, one for each of its two periods -- which is a tone
 * generator's glide: a step comes out as a slide that starts and ends gently and is over
 * in about 40 ms, a staircase as a slope, and a pitch held as that pitch exactly.  When
 * speech is played faster than the voice's own rate the slide is shorter by as much.  And
 * the periods are given in 256ths of a sample, what is left over adding a sample to a
 * period whenever it makes one, so that nothing is rounded to a whole sample either.
 *
 * Only the frames already spoken go into it: nothing is read ahead, so it never waits for
 * the writer, which keeps the pipeline as it was, and frames traced and spoken again
 * (tvtts_speak_frames) glide just as the text did.  Where a voice starts again after a
 * frame without one it starts at its pitch, as before.
 *
 * The frame builder, once it has jittered its two pitches and before it divides them into
 * periods, with `plain` and `quirked` the pitch it jittered before and after it moved
 * five values of it up by one (a rounding of its own, not wanted in a glide):
 *
 *     if (glide && tv_gl_periods(self, plain, quirked, sr, j30, j31, &s30, &s31))
 *         ... the slots are s30 and s31, whole samples less one, as Synth_Generate counts
 *
 * and, for a frame without a voice: if (glide) tv_gl_silent(self).  Its Synth_Generate,
 * where a period begins: o_2076 += tv_gl_latch(self), which adds a sample whenever the
 * fractions the slots left over make one.  The fields (gl_*) are touched only while
 * TVTTS_EXT_FINE is on too, as tv_retime.h's are, and the port clears them for each
 * utterance.
 */
#ifndef TV_GLIDE_H
#define TV_GLIDE_H

#include <stdint.h>
#include <math.h>
#include "tv_rate.h"

/* one step of a smoothing of 12 ms taken every 5 ms: 1 - e^(-5/12), in 65536ths */
#define TV_GL_STEP 22362

/*
 * The same for this frame.  Speech that is played faster (src/tv_retime.h) moves its pitch
 * faster, and a slide that still took 40 ms would be longer than a syllable: at 600 words a
 * minute half of the melody was lost, and a question did not get up to where it ends.  So
 * the slide is as long in the tracks as it is at the voice's own rate, and shorter in the
 * ear by as much as the speech is.  Slower speech has the slide as it is.
 */
static int32_t tv_gl_step(const Engine *self)
{
    if (self->rs_step <= TV_RATE_ONE)
        return TV_GL_STEP;
    return (int32_t)(65536.5 - 65536.0 * pow(1.0 - TV_GL_STEP / 65536.0,
                                             (double)self->rs_step / TV_RATE_ONE));
}

/* one slot's period, in 256ths of a sample: the jittered pitch `j`, moved as the glide at
   `glide` (in 256ths) is from the frame's own `plain` */
static int32_t tv_gl_one(int32_t sr, int32_t j, int32_t plain, int32_t glide)
{
    int64_t q;

    if (j <= 0 || glide <= 0)
        return 0;
    /* the original plays sr / j samples, rounded down, and one more: half a sample more
       than sr / j, taken over all the periods */
    q = ((int64_t)sr * 256 * plain * 256) / ((int64_t)j * glide) + 128;
    if (q < 7 * 256)
        q = 7 * 256;
    if (q > 0x7fff * 256)
        q = 0x7fff * 256;
    return (int32_t)q;
}

/* the glide moves half a frame towards `target`, in 256ths, by `step` */
static int32_t tv_gl_toward(Engine *self, int32_t target, int32_t step)
{
    if (self->gl_f2 <= 0) {
        self->gl_f1 = self->gl_f2 = target;
        return target;
    }
    self->gl_f1 += (int32_t)(((int64_t)(target - self->gl_f1) * step + 32768) >> 16);
    self->gl_f2 += (int32_t)(((int64_t)(self->gl_f1 - self->gl_f2) * step + 32768) >> 16);
    return self->gl_f2;
}

/*
 * The frame's two slots from the glide.  j30 and j31 are its two jittered pitches; the
 * first period that starts in a frame is slot 30's and the next 31's, so they are the
 * glide after the first half of the frame and after the second.  Returns 0, and leaves
 * the slots as they were, where there is no pitch to glide to.
 */
static int tv_gl_periods(Engine *self, int32_t plain, int32_t quirked, int32_t sr,
                         int32_t j30, int32_t j31, int16_t *s30, int16_t *s31)
{
    int32_t g30, g31, q30, q31, step = tv_gl_step(self);

    self->gl_next = -1;
    if (plain <= 0 || quirked <= 0) {
        self->gl_f1 = self->gl_f2 = 0;
        return 0;
    }
    g30 = tv_gl_toward(self, plain * 256, step);
    g31 = tv_gl_toward(self, plain * 256, step);
    q30 = tv_gl_one(sr, (int32_t)((int64_t)j30 * plain / quirked), plain, g30);
    q31 = tv_gl_one(sr, (int32_t)((int64_t)j31 * plain / quirked), plain, g31);
    if (q30 == 0 || q31 == 0)
        return 0;
    *s30 = (int16_t)((q30 >> 8) - 1);
    *s31 = (int16_t)((q31 >> 8) - 1);
    self->gl_part0 = q30 & 0xff;
    self->gl_part1 = q31 & 0xff;
    self->gl_next = 0;
    return 1;
}

/* a frame without a voice: the next one with a voice starts at its own pitch */
static void tv_gl_silent(Engine *self)
{
    self->gl_next = -1;
    self->gl_f1 = self->gl_f2 = 0;
}

/* A period is beginning: a sample more whenever the slots' leftovers make one. */
static int32_t tv_gl_latch(Engine *self)
{
    if (self->gl_next < 0)
        return 0;
    self->gl_sum += self->gl_next ? self->gl_part1 : self->gl_part0;
    self->gl_next ^= 1;
    if (self->gl_sum < 256)
        return 0;
    self->gl_sum -= 256;
    return 1;
}

#endif
