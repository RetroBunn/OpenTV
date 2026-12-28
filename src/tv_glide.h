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
 * the periods are given in 256ths of a sample, so that nothing is rounded to a whole sample
 * either.
 *
 * A period that is not a whole number of samples begins between two of them.  The generator
 * can only begin one on a sample, so what is left over is added up, and makes a period a
 * sample longer whenever it comes to one.  Left at that, the periods take turns at two
 * lengths, a pulse is as much as half a sample from where it belongs, and the voice is
 * hoarse: of a period of 37 samples that is more than a hundredth, which is what a hoarse
 * voice has.  So the pulse of each period is moved on by the part of a sample its period
 * begins at.  It is still the engine's pulse: the samples it would have made are worked out
 * a little ahead (tv_gl_ahead), and each sample of the source is a sum of the ones around
 * it, weighted as tools/gen_glide.py says, which is how a sound is moved by less than a
 * sample.  A pulse that begins on a sample is not changed at all.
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
 * with `slot` the period it has just taken and `shape` its table of the pulse:
 *
 *     where a period begins:           o_2076 += tv_gl_latch(self, slot);
 *     where it starts the pulse:       tv_gl_begin(self, shape);
 *     and once the sample's source is worked out, in place of it:
 *                                      source = tv_gl_source(self, shape);
 *
 * The fields (gl_*) are touched only while TVTTS_EXT_FINE is on too, as tv_retime.h's are,
 * and the port clears them for each utterance (tv_gl_clear).
 */
#ifndef TV_GLIDE_H
#define TV_GLIDE_H

#include <stdint.h>
#include <string.h>
#include <math.h>
#include "tv_rate.h"
#include "tv_glide_tab.h"

/* the samples a sample is made of, which is how long gl_ring is: a power of two */
#define TV_GL_RING (2 * TV_GL_W)
#define TV_GL_WRAP(i) ((i) & (TV_GL_RING - 1))
typedef char tv_gl_ring_fits[sizeof(((Engine *)0)->gl_ring) == TV_GL_RING * sizeof(int16_t) &&
                             (TV_GL_RING & (TV_GL_RING - 1)) == 0 ? 1 : -1];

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

/* Nothing has been said yet. */
static void tv_gl_clear(Engine *self)
{
    self->gl_sum = self->gl_part0 = self->gl_part1 = 0;
    self->gl_next = -1;
    self->gl_f1 = self->gl_f2 = 0;
    self->gl_at = self->gl_live = self->gl_pos = 0;
    self->gl_speed = self->gl_amp = self->gl_gain = self->gl_big = 0;
    self->gl_phase = self->gl_left = self->gl_row = 0;
    self->gl_state = 1;
    memset(self->gl_ring, 0, sizeof self->gl_ring);
    memset(self->gl_tag, 0, sizeof self->gl_tag);
}

/* A frame was given its periods (tvtts_speak_frames_periods): what is left of its two past
   their whole samples.  They are added up as a glide's are. */
static void tv_gl_given(Engine *self, int32_t part0, int32_t part1)
{
    self->gl_part0 = part0;
    self->gl_part1 = part1;
    self->gl_next = 0;
}

/*
 * A period is beginning, `slot` samples long and one more: a sample more than that whenever
 * the slots' leftovers make one.  What they came to before this period is how far into this
 * sample it begins.  Where there is no voice the next period begins on a sample.
 */
static int32_t tv_gl_latch(Engine *self, int32_t slot)
{
    if (slot <= 0) {
        self->gl_sum = self->gl_at = 0;
        return 0;
    }
    self->gl_at = self->gl_sum;
    if (self->gl_next < 0)
        return 0;
    self->gl_sum += self->gl_next ? self->gl_part1 : self->gl_part0;
    self->gl_next ^= 1;
    if (self->gl_sum < 256)
        return 0;
    self->gl_sum -= 256;
    return 1;
}

/*
 * The next sample of the pulse in hand, as Synth_Generate makes it: the same sums, on a copy
 * of what it keeps (gl_phase for o_20e0, gl_state for o_207a), which is some samples ahead
 * of it.  Nought once the period is over, where Synth_Generate begins the next.
 */
static int32_t tv_gl_ahead(Engine *self, const int16_t *shape)
{
    int32_t ph, lo, hi, k, v, t, w;

    if (self->gl_left <= 0)
        return 0;
    self->gl_left--;
    if (self->gl_state & 1)
        return 0;
    ph = self->gl_speed + self->gl_phase;
    self->gl_phase = ph;
    if (ph > 0xffff) {
        ph &= 0xffff;
        self->gl_phase = ph;
        if (self->gl_state & 2) {
            self->gl_state = 3;
            return 0;
        }
        self->gl_state = 2;
    }
    lo = ph & 0xff;
    hi = (ph >> 8) & 0xff;
    k = 0x80 - hi;
    if (k < 0)
        k = -k;
    v = shape[hi] - (int16_t)((shape[k] * lo) >> 15);
    if (!(self->gl_state & 2)) {
        t = self->gl_amp >> 1;
        return (int16_t)(t - (int16_t)((v * t) >> 15));
    }
    w = v * self->gl_gain;
    t = (w - (int32_t)((uint32_t)self->gl_gain << 15)) >> 15;
    if (self->gl_big) {
        int32_t u = (int32_t)(((uint32_t)t << 16) + (uint32_t)((w & 0x7fff) * 2) + 0x7fffffu);

        if (u < 0) {
            self->gl_state = 3;
            return 0;
        }
        return (int16_t)((self->gl_amp * ((u & 0xffff00) >> 8)) >> 15);
    }
    t += 0x7fff;
    if ((int32_t)((uint32_t)t << 16) < 0) {
        self->gl_state = 3;
        return 0;
    }
    return (int16_t)((self->gl_amp * (int16_t)t) >> 15);
}

/*
 * Synth_Generate has begun a pulse on this sample, and its period begins gl_at 256ths of a
 * sample on.  The pulse is taken as it has just been set up, and its first samples are made
 * at once, all but the last of those that the sample now being made is made of.  They go
 * where the pulse before left noughts, its period being over.
 */
static void tv_gl_begin(Engine *self, const int16_t *shape)
{
    int32_t j;

    self->gl_speed = self->o_207e;
    self->gl_amp = self->o_20e4;
    self->gl_gain = self->o_20dc;
    self->gl_big = (self->o_2080 & 0x4000) != 0;
    self->gl_phase = 0;
    self->gl_left = self->o_2076;
    self->gl_row = self->gl_at;
    self->gl_state = self->gl_amp == 0;         /* no voice: shut from the first */
    if (self->gl_amp == 0)
        return;
    self->gl_live = TV_GL_RING;
    for (j = 0; j < TV_GL_W - 1; j++) {
        int32_t i = TV_GL_WRAP(self->gl_pos + j);

        self->gl_ring[i] = (int16_t)(j == 0 ? 0 : tv_gl_ahead(self, shape));
        self->gl_tag[i] = (uint8_t)self->gl_row;
    }
}

/*
 * A sample of the voice's source.  The sample W - 1 on is made first, as the engine would
 * make it; and this one is the sum of those from there back to W before it, each weighted
 * by how far its own period is into a sample.
 */
static int32_t tv_gl_source(Engine *self, const int16_t *shape)
{
    int32_t at = self->gl_pos, v = tv_gl_ahead(self, shape), i, sum = 0;

    i = TV_GL_WRAP(at + TV_GL_W - 1);
    self->gl_ring[i] = (int16_t)v;
    self->gl_tag[i] = (uint8_t)self->gl_row;
    self->gl_pos = TV_GL_WRAP(at + 1);
    if (v != 0)
        self->gl_live = TV_GL_RING;
    if (self->gl_live == 0)
        return 0;
    self->gl_live--;
    /* (the weights of a row come to 2.1 at the most with their signs taken off, so the sum
       is inside 32 bits: tools/gen_glide.py sees to it) */
    for (i = 0; i < TV_GL_RING; i++) {
        int32_t k = TV_GL_WRAP(at + TV_GL_W - 1 - i);

        sum += self->gl_ring[k] * tv_gl_taps[self->gl_tag[k]][i];
    }
    sum = (sum + (1 << (TV_GL_BITS - 1))) >> TV_GL_BITS;
    return sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum;
}

#endif
