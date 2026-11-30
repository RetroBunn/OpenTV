/*
 * Stage 3: phonemes to tracks.
 *
 * Stage3_Run waits until it has seen the two phonemes after the one it is to draw,
 * and until the tracks have room for it, and draws it.  Where the list runs out, or
 * a control wants what is before it finished, Stage3_Insert puts a pause in, of
 * three nodes so that there are two after the first.
 */
#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];
/* @0x1004e888 */
extern const uint32_t g_bit_mask[32];
/* @0x10055740 */
extern const uint8_t g_param_init[22];
/* Ten rows of 22, one byte per track, and 0xff for what is to be worked out. */
/* @0x10055758 */
extern const uint8_t g_tone[16 * 22];
/* @0x10055850 */
extern const uint8_t g_tone_level[16];

/* A node of four frames of nothing, which nothing after this stage is to see. */
static void blank(Engine *self, Node *n)
{
    uint32_t f;

    n->arg = 4;
    n->b15 = self->stage_ctx[3].ctl != NULL ? self->stage_ctx[3].ctl->b15 : 0x32;
    f = n->flags & ~0x60u;
    n->flags = (f & ~0x10u) | 8u;
}

/* @0x10016b10 */
void TV_THISCALL Stage3_Reset(Engine *self)
{
    int i;

    self->s3_state = 0;
    self->s3_1fb8 = 0;
    self->stage_ctx[3].type_mask = 0x28;
    self->s3_98aa = 1;
    self->s3_blanks = 0;
    for (i = 0; i < 22; i++) {
        self->s3_param_raw[i] = self->cfg_bytes[i];
        self->s3_level[i] = Synth_ScaleParam(i, g_param_init[i]);
    }
}

/* A pause put in, in front of a node or after it.  What comes back is the first
 * node of it. */
/* @0x10017100 */
Node *TV_THISCALL Stage3_Insert(Engine *self, Node *ref, int32_t after)
{
    Node *a, *b, *c, *first;

    a = Engine_NodeAlloc(self, ref, after, 4, ' ');
    blank(self, a);
    b = Engine_NodeAlloc(self, a, after, 4, ' ');
    blank(self, b);
    c = Engine_NodeAlloc(self, b, after, 4, ' ');
    blank(self, c);
    first = after == 1 ? a : c;
    first->arg = (uint32_t)(self->t_0ec + 10);
    return first;
}

/* Wait for nothing: let the synthesizer take all there is. */
static void s3_let_go(Engine *self)
{
    self->trk_08 = -1;
    self->synth_busy = 0;
}

static int blanked(const Node *n)
{
    return (n->flags & 7) == 4 && (n->flags & 0x18) == 8;
}

/*
 * The next phoneme after a node, or NULL if it is not there yet.  A pause is put
 * in and is it, in front of a control that wants what is before it spoken first;
 * and at the end of the list, if the tracks have little left to say or ten nodes
 * have gone by.
 *
 * OpenTV: a space that has been given a stress -- there is a way to write phonemes,
 * and a 2 after one does it -- looks like a pause that was put in, and has the two
 * nodes after it taken away with it.  If those were a real pause's there are two
 * or one of it left, another is put in after them, and so on for ever, saying
 * nothing.  So that is stopped once it has gone on for longer than the tracks hold.
 */
/* @0x100164e0 */
Node *TV_THISCALL Stage3_Look(Engine *self, Node *n)
{
    Node *from = n;
    int32_t seen = 0;
    uint32_t type;

    for (;;) {
        n = Engine_StageNext(self, n);
        if (n == NULL)
            break;
        seen++;
        type = n->flags & 7;
        if (type == 4)
            return n;
        if (type == 0) {
            if (n->value == 'C')
                return Stage3_Insert(self, n, 0);
            if (n->value == 'x' || (self->stop_mark != 0 && n->value == 'i')) {
                n->flags |= 0x20;
                return Stage3_Insert(self, n, 0);
            }
        } else if (type == 3) {
            if (g_100506f0[(int32_t)(int8_t)n->value | 0x200] & 8) {
                s3_let_go(self);
            }
        } else if (type == 5) {
            return Stage3_Insert(self, n, 0);
        }
    }
    if (seen >= 10 || self->t_0f4 - self->trk_04 - self->t_0ec <= 8) {
        if (!blanked(from))
            self->s3_blanks = 0;
        else if (++self->s3_blanks > 64)
            return NULL;
        return Stage3_Insert(self, self->stage_ctx[3].last, 1);
    }
    return NULL;
}

/*
 * A tone, or a frame given outright, written straight into the tracks: of type 5,
 * which nothing in the engine makes.  What is still owed comes back.
 */
/* @0x100165e0 */
int32_t TV_THISCALL Stage3_FillFrames(Engine *self, uint8_t mode, int32_t count,
                                      int32_t room, uint8_t rebuild)
{
    StageCtx *st = &self->stage_ctx[3];
    int32_t i, at, k;

    if (rebuild != 0) {
        self->s3_628 = 0;
        if (mode == 'g') {
            for (i = 0; i < 22; i++)
                self->s3_frame[i] = self->s3_param_raw[i];
        } else if (mode == 's') {
            for (i = 0; i < 22; i++)
                self->s3_frame[i] = g_param_init[i];
        } else if (mode == 't') {
            uint32_t f = st->ctl->flags;
            int32_t row = (int32_t)((f & 0x18) >> 3);

            if (f & 0x20)
                row += 4;
            if (f & 0x40)
                row += 8;
            row *= 22;
            if (g_tone[row + 9] == 0xff)
                self->s3_628 = st->ctl->b15;
            for (i = 0; i < 22; i++) {
                int32_t v = g_tone[row + i];

                if (v == 0xff) {
                    if (i >= 9 && i <= 11) {
                        v = self->s3_628;
                    } else if (i == 17) {
                        v = st->ctl->b15;
                    } else if (i == 0 || i == 1) {
                        v = 0x3c - st->volume_atten;
                        if (self->s3_628 != 0)
                            v -= g_tone_level[self->s3_628 >> 4];
                    }
                }
                self->s3_frame[i] = (uint8_t)v;
            }
        }
    }

    at = self->t_0f4;
    for (k = 0x80; k > 0 && count > 0 && room > 0; k--) {
        for (i = 0; i < 22; i++)
            self->trk_buf[i][at & 0xff] = self->s3_frame[i];
        if (self->s3_628 != 0)
            self->s3_1fbd[((at - 1) & 0xf8) >> 3] |=
                (uint8_t)g_bit_mask[(at - 1) & 7];
        room--;
        count--;
        at++;
    }
    for (i = 0; i < 22; i++)
        self->trk_rd[i] = at - self->t_0ec;
    self->t_0f4 = at;
    return count;
}

/* @0x10016490 */
int32_t TV_THISCALL Stage3_End(Engine *self, int32_t how)
{
    uint8_t moved;

    if ((uint32_t)how > 2)
        return 0;
    moved = Engine_StageEnd(self);
    return how == 2 || moved ? 2 : how;
}

/*
 * 0 says it wants more of the list, 1 that it wants room, 2 that it has done
 * something.
 */
/* @0x10016040 */
int32_t TV_THISCALL Stage3_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[3];
    Node *n;
    int32_t dur;
    uint32_t k;

    Engine_StageBegin(self, st);
    switch (self->s3_state) {
    case 0:
        if (st->ctl == NULL)
            break;
        if ((st->ctl->flags & 7) == 4) {
            st->d14 = Stage3_Look(self, st->ctl);
            if (st->d14 == NULL) {
                self->s3_state = 1;
                break;
            }
            st->scan = Stage3_Look(self, st->d14);
            self->s3_state = st->scan == NULL ? 2 : 3;
        } else if ((st->ctl->flags & 7) == 5) {
            self->s3_left = (int32_t)(st->ctl->arg & 0xff);
            self->s3_left = Stage3_FillFrames(self, st->ctl->value, self->s3_left,
                                              self->t_0f8, 1);
            s3_let_go(self);
            if (self->s3_left != 0) {
                self->s3_state = 5;
                return Stage3_End(self, 2);
            }
            n = Engine_StageNext(self, st->ctl);
            self->s3_state = 0;
            st->ctl = n;
            return Stage3_End(self, 2);
        }
        break;
    case 1:
        st->d14 = Stage3_Look(self, st->ctl);
        if (st->d14 == NULL)
            break;
        st->scan = Stage3_Look(self, st->d14);
        self->s3_state = st->scan == NULL ? 2 : 3;
        break;
    case 2:
        st->scan = Stage3_Look(self, st->d14);
        self->s3_state = st->scan == NULL ? 2 : 3;
        break;
    case 5:
        self->s3_left = Stage3_FillFrames(self, st->ctl->value, self->s3_left,
                                          self->t_0f8, 0);
        if (self->s3_left != 0)
            break;
        n = Engine_StageNext(self, st->ctl);
        self->s3_state = 0;
        st->ctl = n;
        return Stage3_End(self, 2);
    default:
        break;
    }

    if (self->s3_state != 3)
        return Stage3_End(self, 0);
    Tracks_Want(self, (int32_t)st->ctl->arg + 15);
    if (!Tracks_Op(self, 1, -1)) {
        s3_let_go(self);
        return Stage3_End(self, 1);
    }
    if (st->p_20 == 0)
        s3_let_go(self);
    if (st->ctl == st->cur || (st->cur->flags & 7) != 4) {
        /* nothing before it to draw it from */
        st->d18 = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
        blank(self, st->d18);
        st->cur = Engine_NodeAlloc(self, st->d18, 0, 4, ' ');
        blank(self, st->cur);
    }
    Phone_Draw(self);
    if (st->ctl->n_12 == 1) {
        self->s3_1fb8 = 100;
        self->s3_level[17] = 100;
    }
    if (blanked(st->cur))
        Engine_NodeFree(self, st->cur, 1);
    st->cur = st->d18;
    dur = (int32_t)st->ctl->arg;
    if ((st->ctl->flags & 0x18) == 8) {
        /* a pause that was put in: it goes, all three of it */
        n = Engine_NodeFree(self, st->ctl, 1);
        n = Engine_NodeFree(self, n, 1);
        n = Engine_NodeFree(self, n, 1);
        st->ctl = n;
        st->scan = n;
        self->s3_state = n != NULL && (n->flags & 7) == 0 && (n->flags & 0x20)
                         ? 4 : 0;
        if (blanked(st->cur))
            Engine_NodeFree(self, st->cur, 1);
        st->cur = st->ctl;
        self->trk_08 = self->t_0f4 - self->t_0ec;
        self->synth_busy = 0;
    } else {
        st->d18 = st->ctl;
        st->ctl = Engine_StageNext(self, st->ctl);
        self->s3_state = 0;
        k = (uint32_t)(self->t_0f4 + dur - 1);
        self->trk_14[(k & 0xf8) >> 3] |= (uint8_t)g_bit_mask[k & 7];
        if (self->t_0f4 - self->t_0ec - self->trk_04 > 8)
            s3_let_go(self);
    }
    Tracks_Op(self, 2, dur);
    return Stage3_End(self, 2);
}
