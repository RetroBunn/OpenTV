/*
 * Stage 4 and the track writers.
 *
 * Stage 4 is the last stage and the one with nowhere to pass work to: it
 * walks its window executing control nodes and counting off the phonemes the
 * synthesiser has already consumed, and whatever it finishes goes back to the
 * node pool.  It is also the only stage the host drives directly --
 * Engine_Step calls it before and after the synthesis loop.
 *
 * The three track helpers write the 22 parameter tracks the synthesiser
 * reads.  Each track is a 256-byte ring, which is why every write is masked
 * with 0xff.  Track_Fill writes a constant; the two blends walk a shape
 * curve, easing the track from where it is towards a target, forwards from a
 * position or backwards from one.  A shape is a run of weights terminated by
 * a zero, so the curve decides its own length and the count is only a cap.
 */
#include "fr_engine.h"

/* One curve per shape number: bytes of Q15 weight, scaled by 128 on read and
 * terminated by a zero. */
extern const tv_ref g_track_shape[];

/* @0x10004830 */
void TV_THISCALL Stage4_Reset(Engine *self)
{
    self->stage_ctx[4].type_mask = 0x3f; /* every live type */
}

/* @0x10004840 */
int32_t TV_THISCALL Stage4_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[4];
    int32_t ret = 2;

    if (!Engine_StageBegin(self, st)) {
        Engine_StageEnd(self);
        return 2;
    }
    /* English stops before the last node of the window; this one processes
     * it and leaves on the null Engine_StageNext returns afterwards. */
    while (st->ctl != NULL) {
        uint32_t type = NODE_TYPE(st->ctl);
        if (type == NODE_CONTROL) {
            if (!Engine_RunControl(self)) {
                ret = 1;
                break;
            }
        } else if (type == 4) {
            if (self->trk_34 == 0) {
                ret = 0;
                break;
            }
            self->trk_34--;
        }
        st->ctl = Engine_StageNext(self, st->ctl);
    }
    st->scan = st->ctl;
    st->cur = st->ctl;
    Engine_StageEnd(self);
    return ret;
}
