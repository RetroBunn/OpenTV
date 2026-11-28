/*
 * Stage 3 helpers.
 *
 * Stage 3 turns phonemes and their durations into the 22 parameter tracks
 * the synthesiser reads, so it is where a phoneme stops being a symbol and
 * becomes a set of formant targets moving over time.
 *
 * Stage3_Build is the driver: one call per phoneme, and every correction
 * pass in lang/spa/engine/adjust.c, lang/spa/engine/phone.c and lang/spa/engine/stage3seg.c hangs off it.
 *
 * Stage3_Insert puts a pause into the stream: two silence nodes, the first
 * carrying the length and the second a fixed tail, with stress bits set so
 * that nothing downstream mistakes them for speech.
 */
#include "it_engine.h"

/* @0x1005c098 */
extern const uint8_t g_param_init[22];

/* @0x10017c70 */
void TV_THISCALL Stage3_Reset(Engine *self)
{
    int i;

    /* English clears two more fields first, s3_2034 and s3_2035, which this
     * engine does not have. */
    self->s3_1fe8 = 4;
    self->s3_1fb0 = 0;
    self->s3_1fbc = 0;
    self->s3_1fdd = 0;
    self->s3_1fae = 1;
    self->s3_1fb4 = 1;
    self->s3_1fe4 = 3;
    self->s3_1fe0 = 2;
    self->stage_ctx[3].type_mask = 0x28; /* types 3 and 5 */
    self->s3_1fb8 = 0;
    for (i = 0; i < 22; i++)
        self->s3_param_raw[i] = self->cfg_bytes[i];
    Stage3_ResetParams(self);
}

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];

/* Row 4 of the flag table.  The rows are 0x80 apart and the character is
 * sign-extended before the row is or-ed in, exactly as the original does it. */
static int32_t cls200(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x200);
}

/* @0x100182b0 */
Node *TV_THISCALL Stage3_Insert(Engine *self, Node *ref, int32_t mode)
{
    StageCtx *st = &self->stage_ctx[3];
    Node *a, *b;
    uint32_t f;

    a = Engine_NodeAlloc(self, ref, 1, 4, ' ');
    /* English uses 4 here; this engine uses 15 */
    if (mode == 1)
        a->arg = 0xf;
    else
        a->arg = (uint32_t)(self->s3_1fe0 + self->s3_1fe4 + 0xa);
    a->b15 = (st->ctl != NULL) ? st->ctl->b15 : 0x32;
    f = a->flags & ~0x20u;
    a->flags = f;
    f &= ~0x40u;
    a->flags = f;
    f = (f & ~8u) | 0x10u;
    a->flags = f;

    b = Engine_NodeAlloc(self, a, 1, 4, ' ');
    b->arg = 4;
    b->b15 = (st->ctl != NULL) ? st->ctl->b15 : 0x32;
    f = b->flags & ~0x20u;
    b->flags = f;
    f &= ~0x40u;
    b->flags = f;
    f |= 0x18u;
    b->flags = f;

    if (st->ctl == NULL) {
        st->ctl = a;
        a = Engine_StageNext(self, a);
    }
    self->trk_08 = -1;
    self->synth_busy = 0;
    return a;
}

/*
 * Back to the start of every track.
 *
 * Every cursor goes to trk_0c -- the read ones s3_1fe0 samples behind it --
 * and every trk_490 to the scaled default for its track.  Called when
 * stage 3 picks up a new phoneme after a pause, and by Stage3_Reset.
 */
/* @0x10018390 */
void TV_THISCALL Stage3_ResetParams(Engine *self)
{
    int32_t i;

    self->s3_454 = -0x3340;
    self->s3_450 = -0x3340;
    self->s3_458 = 0;
    self->s3_448 = 0;
    self->s3_44c = 0;
    self->s3_464 = 0;
    self->s3_460 = 0;
    self->s3_46c = 0;
    self->s3_468 = 0;
    self->s3_474 = 0;
    self->trans_len = 0;
    self->s3_470 = 0;
    self->s3_480 = 0;
    self->s3_47c = 0;
    self->s3_478 = 0;
    for (i = 0; i < 22; i++) {
        self->trk_rd[i] = self->trk_0c - self->s3_1fe0;
        self->trk_wr[i] = self->trk_0c;
        self->trk_490[i] = Synth_ScaleParam(i, g_param_init[i]);
    }
    self->trk_10 = self->trk_0c;
}

/*
 * The pause, one call at a time.
 *
 * When stage 3 is on a pause rather than a phoneme it comes here instead of
 * Stage3_Build.  The first call consumes the node stage 3 has already done,
 * takes the length off the next one, and puts every track cursor back to the
 * start; after that each call hands as much of the length as the buffers have
 * room for to Stage3_FillFrames and keeps what is still owed in s3_60c.  Once
 * that reaches zero s3_1fae goes back up and the next call starts again on
 * whatever follows.
 */
/* @0x100179e0 */
int32_t TV_THISCALL Stage3_Fill(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    int32_t owed, room;

    if (self->s3_1fae != 0) {
        Node *ctl = st->ctl;

        if ((ctl->flags & 7) == 4)
            st->ctl = Engine_NodeFree(self, ctl, 1);
        self->s3_610 = st->ctl->value;
        self->s3_60c = (int32_t)(st->ctl->arg & 0xff);
        Stage3_ResetParams(self);
        self->s3_1fb0 = 3;
        self->s3_1fae = 0;
        self->s3_611 = 1;
    }

    /* how many more samples the track buffers can take */
    room = self->trk_04 - self->trk_10 - self->s3_1fe4 + 0x100;
    owed = self->s3_60c;
    if (owed != 0 && room != 0) {
        self->s3_60c = Stage3_FillFrames(self, self->s3_610, owed, room,
                                         self->s3_611);
        /* the first block of a pause restarts the synthesiser on it */
        if (self->s3_611 != 0) {
            self->trk_08 = -1;
            self->synth_busy = 0;
        }
        self->s3_611 = 0;
    }
    if (self->s3_60c == 0)
        self->s3_1fae = 1;
    /* what is still owed: Stage3_Run stops calling once it is zero */
    return self->s3_60c;
}

/*
 * What ends the current run, and the pause that goes with it.
 *
 * Stage 3 has finished the phonemes it can see; this looks ahead through the
 * window for what stops it and turns that into one of five kinds in s3_1fb0:
 *
 *   1  a 'C' node          4  ten nodes went by without any of the others
 *   2  an 'x' node, or an 'i' once the host has asked to stop
 *   3  a type 5 node       0  a pause is already there, so none is needed
 *
 * and then hands the kind and the node it stopped on to Stage3_Insert.  A
 * type 3 node whose value is one of ! . : ? does not stop the scan, but it does
 * restart the synthesiser and move s3_1fb4 on from 4 to 5.  Those four are bit
 * 8 of the flag table's row 4; Spanish asks the same question of , . ? and
 * keeps the answer in bit 0x80 of row 3, in a table two rows shorter.
 *
 * Before any of that, a pad node goes in ahead of the control node unless
 * the current node is already a pause -- four samples of type 4, carrying the
 * control node's b15, with the three per-stage flag bits rewritten.
 */
/* @0x10018580 */
Node *TV_THISCALL Stage3_Pause(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    Node *at = st->ctl;
    int32_t kind, seen = 0;

    if (at != NULL && (st->cur == at || (st->cur->flags & 7) != 4)) {
        Node *pad = Engine_NodeAlloc(self, at, 0, 4, ' ');
        uint32_t f;

        st->cur = pad;
        pad->arg = 4;
        pad->b15 = st->ctl->b15;
        f = pad->flags & ~0x20u;
        pad->flags = f;
        f &= ~0x40u;
        pad->flags = f;
        f = (f & ~0x10u) | 8u;
        pad->flags = f;
    }

    at = st->ctl;
    while (at != NULL) {
        uint32_t type;

        at = Engine_StageNext(self, at);
        if (at == NULL)
            break;
        type = at->flags & 7;
        if (type == 4) {
            /* a pause of stage 3's own making, already in place */
            if (self->s3_1fb0 == 3 && at->value == ' ' &&
                (at->flags & 0x18) == 0x18)
                return at;
            self->s3_1fb0 = 0;
            break;
        }
        seen++;
        if (type == 0) {
            uint8_t c = at->value;

            if (c == 'C') {
                self->s3_1fb0 = 1;
                break;
            }
            if (c == 'x' || (self->stop_mark != 0 && c == 'i')) {
                at->flags |= 0x20;
                self->s3_1fb0 = 2;
                break;
            }
            continue;
        }
        if (type == 5) {
            self->s3_1fb0 = 3;
            break;
        }
        if (type != 3)
            continue;
        if (!(g_100546c8[cls200(at->value)] & 8))
            continue;
        self->trk_08 = -1;
        self->synth_busy = 0;
        if (self->s3_1fb4 == 4)
            self->s3_1fb4 = 5;
    }

    if (seen >= 10)
        self->s3_1fb0 = 4;

    kind = self->s3_1fb0;
    if (kind != 0 && (at != NULL || kind == 4)) {
        if (kind == 1)
            return Stage3_Insert(self, at, 1);
        if (kind == 3)
            return Stage3_Insert(self, Engine_StagePrev(self, at), 3);
        if (kind == 4)
            return Stage3_Insert(self, st->last, 4);
        if (kind == 2)
            return Stage3_Insert(self, at, 2);
        return at;
    }
    /* nothing to insert, or nowhere to put it */
    self->trk_08 = -1;
    return at;
}
