/*
 * OpenTV: what an engine tells the wide-band filter, for every engine.
 *
 * At 16000 samples a second and up an engine goes on at 11025, with the sound it has always
 * had, and has nothing above 5.5 kHz.  What goes there is made by a second synthesizer beside
 * it (src/port/wide_top.c), at twice the rate, of the same pulses and the same friction.  So a
 * Synth_Generate says what it has just made a sample with, once it has:
 *
 *     TV_TOP_TAP(self, coef, fric, sixth, muted, tilt, level);
 *
 * with `fric` the filters of the friction if the voice has its own, or NULL, `sixth` whether
 * the engine has one more of them, as those of 1995 do, for an s, `tilt` the voice's in
 * hundredths, and `level` what the sample was multiplied by at the end, in 32768ths.
 * Engine.top is NULL at 8000 and 11025, and then nothing is done.  Nothing here changes a
 * sample of the engine's.
 */
#ifndef TV_TOP_H
#define TV_TOP_H

#include <stdint.h>

#define TV_TOP_HELD 0x5000      /* samples an engine's output buffer has room for, or more */
#define TV_TOP_KEEP 4           /* bits that the top has below a sample */

/* a filter of two poles, and what it was made from */
typedef struct {
    double  y1, y2, a1, a2, gain;
    int32_t c1, c2, by;
} TvTopPole;

typedef struct {
    const int16_t *base;                /* the engine's output buffer */
    int32_t    made[2 * TV_TOP_HELD];   /* and the two samples made beside each of it */

    /* the pulse of the voice: how long since it began, in the engine's samples, and how fast
     * it goes, how loud it is, how sharply it shuts and when the next is due */
    double     since, speed, loud, shut, period, before;
    uint32_t   seed;
    double     hiss_end[2][2], hiss_low[4][2], voice_low[4][2];
    TvTopPole  over[3], fric[5];
    double     fric_was, tilt[2];
} TvTop;

typedef struct {
    int32_t begins, at, speed, loud, shut, sharp, period;
    const int16_t *coef, *held, *fric;
    int32_t sixth, closed, muted, tilt, level;
} TvTopNow;

/* An utterance begins. */
void tv_top_begin(TvTop *w);

/* The engine has made the sample at `place` of its buffer. */
void tv_top_sample(TvTop *w, uint32_t place, const TvTopNow *now);

#define TV_TOP_TAP(self, coef_, fric_, sixth_, muted_, tilt_, level_)                      \
    do {                                                                                   \
        if ((self)->top != NULL) {                                                         \
            TvTopNow now_;                                                                 \
                                                                                           \
            now_.begins = (self)->o_2082 < 0;                                              \
            now_.at = (self)->gl_at;                                                       \
            now_.speed = (self)->o_207e;                                                   \
            now_.loud = (self)->o_20e4;                                                    \
            now_.shut = (self)->o_20dc;                                                    \
            now_.sharp = ((self)->o_2080 & 0x4000) != 0;                                   \
            now_.period = (self)->o_2076;                                                  \
            now_.coef = (coef_);                                                           \
            now_.held = (self)->o_2092;                                                    \
            now_.fric = (fric_);                                                           \
            now_.sixth = (sixth_);                                                         \
            now_.closed = (self)->o_2076 != 0 && (self)->o_2078 < 0;                       \
            now_.muted = (muted_);                                                         \
            now_.tilt = (tilt_);                                                           \
            now_.level = (level_);                                                         \
            tv_top_sample((self)->top, (self)->out_count >> 1, &now_);                     \
        }                                                                                  \
    } while (0)

#endif
