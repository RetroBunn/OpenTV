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
/* @0x10049828 */
extern const uint32_t g_bit_mask[8];

/* Ten rows of 22, one byte per track, chosen by four bits of the pause
 * node's flags.  The flags can in principle make an index of up to 15, which
 * is past the tenth row; both implementations then read the same following
 * bytes of .rdata, so the array is declared wide enough to say so rather
 * than to claim sixteen rows exist. */
/* @0x1005c0b0 */
extern const uint8_t g_pause_param[16 * 22];
/* Sixteen levels, indexed by s3_628 >> 4. */
/* @0x1005c1a8 */
extern const uint8_t g_pause_level[16];

/*
 * A pause, written straight into the tracks.
 *
 * A type 4 node does not go through the phoneme machinery at all.  It names
 * one 22-byte parameter frame -- `mode` says where the frame comes from --
 * and that same frame is then written into all 22 track buffers once per
 * sample, for `count` samples or until the `room` the buffers have left runs
 * out, whichever comes first.  What is still owed comes back as the result,
 * and the caller asks again next time round.
 *
 * Only 't' builds the frame from anything; every type 4 node this engine
 * makes has the value ' ', which is none of the three, so the frame is then
 * whatever the last 't' left -- zeroes, for a pause before any speech.  The
 * 'g' and 's' arms are reachable only from outside.
 *
 * 't' takes a row of g_pause_param picked by four bits of the node's flags.
 * An 0xff in a cell means "not in the table", and each of those is filled in
 * from the engine instead: tracks 9 to 11 from s3_628, track 17 from the
 * node's b15, and tracks 0 and 1 from a level less the host's attenuation.
 * Spanish has a fourth case, tracks 13 to 15 from a fixed 0x2d once s3_628
 * has gone over 0xb4; this engine does not.
 */
/* @0x10017ac0 */
int32_t TV_THISCALL Stage3_FillFrames(Engine *self, uint8_t mode, int32_t count,
                                      int32_t room, uint8_t rebuild)
{
    int32_t cursor, i;

    if (rebuild) {
        self->s3_628 = 0;
        if (mode == 'g') {
            for (i = 0; i < 22; i++)
                self->s3_frame[i] = self->s3_param_raw[i];
        } else if (mode == 's') {
            for (i = 0; i < 22; i++)
                self->s3_frame[i] = g_param_init[i];
        } else if (mode == 't') {
            Node *ctl = self->stage_ctx[3].ctl;
            uint32_t f = ctl->flags;
            int32_t row = (int32_t)((f & 0x18) >> 3);
            if (f & 0x20)
                row += 4;
            if (f & 0x40)
                row += 8;
            row *= 22;
            if (g_pause_param[row + 9] == 0xff)
                self->s3_628 = ctl->b15;

            for (i = 0; i < 22; i++) {
                int32_t v = g_pause_param[row + i];

                if (v == 0xff) {
                    if (i >= 9 && i <= 11) {
                        v = self->s3_628;
                    } else if (i == 17) {
                        v = self->stage_ctx[3].ctl->b15;
                    } else if (i == 0 || i == 1) {
                        v = 0x3c - self->stage_ctx[3].volume_atten;
                        if (self->s3_628 != 0)
                            v -= g_pause_level[self->s3_628 >> 4];
                    }
                }
                self->s3_frame[i] = (uint8_t)v;
            }
        }
    }

    cursor = self->trk_0c;
    while (count > 0 && room > 0) {
        int32_t at = cursor & 0xff;

        for (i = 0; i < 22; i++)
            self->trk_buf[i][at] = self->s3_frame[i];
        if (self->s3_628 != 0) {
            uint32_t p = (uint32_t)(cursor - 1);

            self->s3_1fbd[(p & 0xf8u) >> 3] |= (uint8_t)g_bit_mask[p & 7u];
        }
        count--;
        cursor++;
        room--;
    }

    for (i = 0; i < 22; i++) {
        self->trk_rd[i] = cursor - self->s3_1fe0;
        self->trk_wr[i] = cursor;
    }
    self->trk_0c = cursor;
    self->trk_10 = cursor;
    return count;
}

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
 * Commit what stage 3 has laid down.
 *
 * Every track's write cursor moves on by the duration it was given, its last
 * written sample becomes its new trk_490 -- scaled the way that track wants
 * it, so the next segment starts where this one ended -- and its read cursor
 * is pulled forward if it has fallen more than s3_1fe0 behind.  trk_0c and
 * trk_10 come out as the earliest and the latest cursor, so the synthesiser
 * knows how much of the 22 tracks is complete.
 */
/* @0x100184b0 */
void TV_THISCALL Track_Commit(Engine *self)
{
    int32_t lo = 0x1000, hi = -1;
    int32_t i;

    for (i = 0; i < 22; i++) {
        int32_t at = self->trk_wr[i] + self->trk_param[i][3];
        int32_t back;

        self->trk_wr[i] = at;
        self->trk_490[i] = Synth_ScaleParam(i,
                               self->trk_buf[i][(at - 1) & 0xff]);
        if (lo > at)
            lo = at;
        if (hi < at)
            hi = at;
        back = at - self->s3_1fe0;
        if (self->trk_rd[i] < back)
            self->trk_rd[i] = back;
    }
    {
        uint32_t p = (uint32_t)(lo - 1);

        self->trk_14[(p & 0xf8u) >> 3] |= (uint8_t)g_bit_mask[p & 7u];
    }
    self->trk_10 = hi;
    self->trk_0c = lo;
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

/* Row 0 of the flag table: the character itself, sign-extended. */
static int32_t cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

/*
 * Stage 3, one step at a time.
 *
 * Engine_Step calls this in turn with the other four stages and reads the
 * result: 0 means the window had nothing in it, 1 that a pause was handed a
 * block and the step is over, 2 that a phoneme was built.  Everything below
 * is a decision about which of three things this step is -- fill a pause,
 * hold on a node the synthesiser is not ready for, or build a phoneme -- and
 * then the bookkeeping that moves the window on.
 *
 * s3_1fb4 is a small state machine over the whole utterance, running 0 -> 1
 * -> 2 -> 3 and 0 -> 4 -> 5, and what moves it is how far ahead of the
 * synthesiser the tracks have got: trk_0c - trk_04 against s3_1fe0.  Those
 * three margins are set at the top, and they are three times wider for a
 * slow voice than a fast one.
 */
/* @0x100175a0 */
int32_t TV_THISCALL Stage3_Run(Engine *self)
{
    enum { FILL, HOLD, PAUSE };
    StageCtx *st = &self->stage_ctx[3];
    Node *ctl, *nx;
    int32_t kind, owed, what;
    int32_t freed = 0;         /* the pad was taken out of the list */

    Engine_StageBegin(self, st);
    if (st->cur == NULL && st->ctl == NULL && st->scan == NULL)
        return Engine_StageEnd(self) == 0 ? 0 : 2;

    if (!(st->p_34 & 0x2000) && st->rate_index <= 0x13) {
        self->s3_1fe8 = 0x14;
        self->s3_1fe4 = 0xf;
        self->s3_1fe0 = 0xc;
    } else {
        self->s3_1fe8 = 4;
        self->s3_1fe4 = 3;
        self->s3_1fe0 = 2;
    }

    if (self->trk_08 != -1 &&
        self->trk_0c - self->trk_04 - self->s3_1fe0 <= 8 &&
        self->s3_1fb4 == 0)
        self->s3_1fb4 = 1;

    ctl = st->ctl;
    kind = self->s3_1fb0;
    if (kind == 2 && (ctl->flags & 7) == 4 && ctl->value == ' ' &&
        (ctl->flags & 0x18) == 0x18) {
        self->s3_1fbc = 1;
        return Engine_StageEnd(self) == 0 ? 0 : 2;
    }

    /* which of the three this step is.  The order matters: a step that
     * goes straight to the pause below leaves s3_1fb0 alone, while one that
     * gets as far as choosing between filling and holding sets it to 3
     * first. */
    if (kind != 3 && ctl == NULL) {
        what = PAUSE;
    } else if (kind != 3 && (ctl->flags & 7) == 4) {
        what = HOLD;
    } else {
        self->s3_1fb0 = 3;
        if (ctl == NULL)
            what = PAUSE;
        else if ((ctl->flags & 7) == 4 &&
                 !(ctl->value == ' ' && (ctl->flags & 0x18) == 0x18))
            what = HOLD;
        else
            what = FILL;
    }

    if (what == FILL) {
        /* a pause node: hand it as much as the tracks will take */
        owed = Stage3_Fill(self);
        Tracks_Op(self, 2, 0);
        self->s3_1fdd = 1;
        self->trk_38 = owed < 1 ? owed : 1;
        if (owed == 0) {
            Node *c = st->ctl;

            st->cur = c;
            c = Engine_StageNext(self, c);
            st->scan = c;
            st->ctl = c;
            self->s3_1fb0 = 0;
        }
        self->s3_1fb4 = 5;
        return Engine_StageEnd(self) == 0 ? 1 : 2;
    }

    if (what == HOLD) {
        /* the node carries a length the synthesiser has to take first */
        self->trk_38 = (int32_t)ctl->arg;
        if (Tracks_Op(self, 1, (int32_t)ctl->arg) == 0) {
            self->trk_08 = -1;
            self->synth_busy = 0;
            if (self->s3_1fb4 == 4)
                self->s3_1fb4 = 5;
            return Engine_StageEnd(self) == 0 ? 1 : 2;
        }
        if (st->p_20 == 0) {
            self->trk_08 = -1;
            self->synth_busy = 0;
            if (self->s3_1fb4 == 4)
                self->s3_1fb4 = 5;
        }
    }

    nx = Stage3_Pause(self);
    if (nx == NULL)
        return Engine_StageEnd(self) == 0 ? 0 : 2;
    st->scan = nx;

    if (st->ctl->value != ' ') {
        if (self->s3_1fb4 == 0)
            self->s3_1fb4 = 4;
        else if (self->s3_1fb4 == 1)
            self->s3_1fb4 = 2;
    }

    Stage3_Build(self);
    Track_Commit(self);

    ctl = st->ctl;
    if (!(g_100546c8[cls0(ctl->value)] & 4))
        self->trk_490[17] = self->s3_1fb8;
    if (ctl->n_12 == 1) {
        self->s3_1fb8 = 100;
        self->trk_490[17] = 100;
    }

    /* the pad Stage3_Pause put in front of the node is done with */
    {
        Node *cur = st->cur;
        uint32_t f = cur->flags;

        if ((f & 7) == 4 && cur->value == ' ' && (f & 0x18) == 8) {
            freed = 1;
            Engine_NodeFree(self, cur, 1);
        }
    }

    if (self->s3_1fb4 == 2 &&
        self->trk_0c - self->trk_04 - self->s3_1fe0 > 8) {
        self->trk_08 = -1;
        self->synth_busy = 0;
        self->s3_1fb4 = 3;
    }

    {
        Node *c = st->ctl;

        st->cur = c;
        st->ctl = Engine_StageNext(self, c);
        st->scan = Engine_StageNext(self, st->scan);
    }

    ctl = st->ctl;
    if ((ctl->flags & 7) == 4 && ctl->value == ' ' &&
        (ctl->flags & 0x18) == 0x18) {
        Node *at = ctl;

        self->synth_busy = 0;
        self->trk_08 = self->trk_0c - self->s3_1fe0;
        for (;;) {
            uint32_t t;

            at = Engine_StageNext(self, at);
            if (at == NULL)
                break;
            t = at->flags & 7;
            if (t == 4 || t == 5)
                break;
        }
        /* nothing else in the window, so the whole utterance is over */
        if (at == NULL) {
            uint32_t p;

            Engine_NodeFree(self, st->ctl, 0);
            st->cur = NULL;
            st->ctl = NULL;
            st->scan = NULL;
            p = (uint32_t)(self->trk_0c - 1);
            self->trk_14[(p & 0xf8u) >> 3] &=
                (uint8_t)~(uint32_t)(uint8_t)g_bit_mask[p & 7u];
            p = (uint32_t)(self->trk_0c - self->s3_1fe0 - 1);
            self->trk_14[(p & 0xf8u) >> 3] |= (uint8_t)g_bit_mask[p & 7u];
        }
    }

    Tracks_Op(self, 2, 0);
    /* Spanish answers 2 here whatever Engine_StageEnd says.  This engine
     * answers 2 only if the stage ended or the pad was freed on the way. */
    return (Engine_StageEnd(self) != 0 || freed) ? 2 : 0;
}

/* Which pairs of phonemes have numbers of their own, a bit for each: eight
 * bytes' worth of words for each phoneme from '@', and the bit within the
 * word for the phoneme before it.  The second table is read at two places 32
 * entries apart, so that either case of a letter finds the same bit. */
/* @0x1005b930 */
extern const uint32_t g_pair_bits[];
/* @0x1005be50 */
extern const uint32_t g_pair_mask[];

/*
 * One phoneme's worth of stage 3.
 *
 * Stage3_Run walks the node list and calls this once per phoneme.  It loads
 * the phoneme's targets, and then either the pair is one the engine has
 * numbers for, in which case Pair_Build does the rest, or the corrections run
 * in order, each gated on the class flags.  After that a handful of phonemes
 * are set right by name, the voicing track is set up, the host's attenuation
 * comes off the amplitudes, and all 22 tracks are emitted.
 *
 * Two things at the end.  Flag 0x40 on the node -- the word starts with a
 * vowel that has been set apart, see Stage2_Detach -- emits track 17 again
 * with a fixed shape.  And a vowel after a stop has four frames of track 17
 * levelled, at the place track 21 has got to rather than 17, which is how the
 * original has it.
 */
/* @0x10017ce0 */
void TV_THISCALL Stage3_Build(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    int32_t (*P)[7] = self->trk_param;
    uint8_t cb = st->ctl->value;
    int32_t cc = (int32_t)(int8_t)cb;
    int32_t cu = (int32_t)(int8_t)st->cur->value;
    int32_t f, f1, atten, i, k;
    Node *n;
    uint8_t c, pair = 0;

    Stage3_LoadPhone(self);
    Track_AdjustVoice(self);

    if (cc != ' ' && cu != ' ' &&
        (g_pair_mask[cu > 'Z' ? cu : cu + 32] &
         g_pair_bits[((cu - 0x40) >> 3) + cc * 8 - 0x200]) != 0)
        pair = 1;

    if (pair) {
        Pair_Build(self);
    } else {
        f = g_100546c8[cc];
        f1 = g_100546c8[cc | 0x100];
        if (f & 4)
            Track_AdjustVoiced(self);
        else
            Track_AdjustPause(self);

        if (!(f1 & 1) && (g_100546c8[cu | 0x100] & 1)) {
            if (g_100546c8[cu] & 0x20)
                Track_AfterStop(self);
            Track_SetShapes(self);
        }
        if (f & 2) {
            if (!(cc == 'L' && cu == 'Z'))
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
                if (f & 0x20) {
                    int32_t sc = (int32_t)(int8_t)st->scan->value;

                    if (!(g_100546c8[sc | 0x100] & 1) &&
                        !(st->ctl->flags & 0x40u) && sc != ' ')
                        Stage3_StopClosure(self);
                }
                if (f & 0x10)
                    Track_AdjustNasal(self);
            }
            if (cc == 'g')
                Track_AdjustNasal(self);
        }
        Track_AdjustTransition(self);
        Track_AdjustLoci(self);
        Track_Adjust(self);
        Track_Average(self);
    }

    if (cc == 'g') {
        P[16][6] = 0x1c2;
        P[13][6] = 0x64;
        P[14][6] = 0x12c;
        P[15][6] = 0x12c;
    }
    if (cc == 'G') {
        P[10][6] = 0x76c;
        P[11][6] = 0x898;
        if (cu == ' ') {
            P[0][5] = 0;
            P[0][4] = 0;
            P[1][6] += 5;
            P[0][2] = 3;
            P[0][0] = 3;
        } else {
            P[1][6] = 0x3a;
            P[6][6] = 0x3c;
        }
    }
    if (cu == 'G') {
        P[10][0] &= ~1;
        P[11][0] &= ~1;
    }
    if (cc == 'P' &&
        !(g_100546c8[(int32_t)(int8_t)st->scan->value | 0x100] & 1)) {
        P[1][6] = 0x40;
        P[8][6] = 0x3e;
    }
    if (cc == 'K' && cu == ' ') {
        P[1][6] = 0x3f;
        P[6][6] = 0x3c;
        P[10][6] = 0x708;
        P[1][0] = 4;
        P[6][0] = 4;
    }
    if (cc == 'V' && cu == ' ') {
        P[0][6] = 0x32;
        P[0][0] = 7;
        P[0][1] = 7;
    }
    if (cc == 'Y' && P[10][5] < 0x5dc) {
        P[10][4] = 0x5dc;
        P[10][5] = 0x5dc;
    }
    if (cc == 'L' && cu == 'Z') {
        P[1][4] = 0;
        P[1][5] = 0;
        P[0][6] = 0x40;
    }
    if (cc == 'M' && st->scan->value == 'E') {
        P[10][6] = 0x4b0;
        P[10][1] = 4;
        P[10][4] = 0x578;
        P[10][5] = 0x578;
    }
    if (cc == 'E' && cu == 'M') {
        P[10][2] = 4;
        P[10][4] = 0x640;
        P[10][5] = 0x640;
    }

    n = st->ctl;
    P[17][0] = 6;
    P[17][2] = (int32_t)n->arg;
    P[17][3] = (int32_t)n->arg;
    P[17][5] = self->trk_490[17];
    if (!(g_100546c8[(int32_t)(int8_t)n->value] & 4)) {
        P[17][0] = 4;
        self->s3_1fb8 = P[17][6];
        P[17][6] = 0;
    }
    if (n->b15 == 0) {
        P[17][0] &= ~2;
        P[2][6] = P[0][6] + 5;
        P[0][6] = 0;
    }
    n = st->cur;
    if (!(g_100546c8[(int32_t)(int8_t)n->value] & 4) || n->b15 == 0)
        P[17][0] &= ~1;

    atten = st->volume_atten;
    for (i = 0; i < 3; i++)
        for (k = 4; k < 7; k++) {
            int32_t v = P[i][k] - atten;

            P[i][k] = v < 0 ? 0 : v;
        }
    P[21][6] |= TV_V_TRACK(st->voice);

    if (self->s3_1fdd != 0) {
        for (i = 0; i < 22; i++)
            self->trk_rd[i] = self->trk_wr[i];
        self->s3_1fdd = 0;
    }
    for (i = 0; i < 22; i++)
        Track_Emit(self, i);

    if (st->ctl->flags & 0x40u) {
        P[17][4] = 0x28;
        P[17][5] = 0x28;
        P[17][2] = 3;
        P[17][1] = 5;
        P[17][0] = 3;
        Track_Emit(self, 17);
    }

    c = st->cur->value;
    if (c == 'P' || c == 'T' || c == 'K' || c == 'B' || c == 'D' ||
        c == 'G') {
        c = st->ctl->value;
        if ((g_100546c8[(int32_t)(int8_t)c | 0x100] & 2) && c != 0x40)
            Track_Fill(self->trk_buf[17], self->trk_wr[21], 4,
                       self->trk_buf[17][(self->trk_wr[21] + 4) & 0xff]);
    }
}
