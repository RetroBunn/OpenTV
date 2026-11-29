/*
 * Stage 2: the pitch.
 *
 * The pitch falls across a sentence.  At the head of a window the syllables
 * are counted from the end back, and for each stretch between pauses a height
 * and a slope are worked out, in tenths of a semitone; Stage2_BasePitch is
 * that line, read off at the syllable in hand.  On top of it each stressed
 * syllable starts a tone, chosen by Stage2_PickTone from what is left of the
 * phrase and how it ends, and a tone is a small machine: s2_8890 is its state
 * and every phoneme that carries a pitch takes one step of it.  The states
 * jump by so many tenths, or start a glide that is spread over the syllables
 * up to some mark and then carries on to another state.
 *
 * Nothing in the Spanish engine is like it.  Spanish's Stage2_Contour is one
 * formula.
 */
#include "it_engine.h"

/* @0x100546c8 */
extern const uint8_t g_100546c8[0x300];
/* The semitones as ratios: the top halves and the bottom halves. */
/* @0x1005efd8 */
extern const int32_t g_semi_num[14];
/* @0x1005f010 */
extern const int32_t g_semi_den[14];

int tv_it_ext_pitch = 0;

/*
 * OpenTV: how much of its contour a voice asks for, as a percentage of the
 * distance from the pitch, going on to a node and coming back off one.  A
 * stock voice asks for all of it and nothing happens.
 */
static int32_t ct_narrow(Engine *self, int32_t v)
{
    int32_t pct = it_v_inton(self->stage_ctx[2].voice);
    int32_t pitch = self->stage_ctx[2].pitch;

    if (pct != 100 && pitch > 0 && v > 0)
        v = pitch + (v - pitch) * pct / 100;
    return v;
}

static int32_t ct_widen(Engine *self, int32_t v)
{
    int32_t pct = it_v_inton(self->stage_ctx[2].voice);
    int32_t pitch = self->stage_ctx[2].pitch;

    if (pct != 100 && pct > 0 && pitch > 0 && v > 0)
        v = pitch + (v - pitch) * 100 / pct;
    return v;
}

static int32_t ct_cls0(uint8_t v)
{
    return (int32_t)(int16_t)(int8_t)v;
}

static int32_t ct_cls80(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x80);
}

static int32_t ct_cls200(uint8_t v)
{
    return (int32_t)(int16_t)((int16_t)(int8_t)v | 0x200);
}

/*
 * A pitch moved by so many tenths of a semitone.
 *
 * Whole octaves are doublings and halvings, the rest is a ratio out of the
 * table, and a fraction of a semitone is that many tenths of a seventeenth
 * of the result.
 */
/* @0x1001ba10 */
int32_t TV_STDCALL Pitch_Transpose(int32_t pitch, int32_t tenths)
{
    int32_t frac = tenths % 10;
    int32_t semi = tenths / 10;
    int32_t oct, v;

    if (semi < 0) {
        semi = -semi;
        if (semi > 12) {
            oct = (semi - 1) / 12;
            semi -= oct * 12;
            for (; oct > 0; oct--)
                pitch /= 2;
        }
        v = g_semi_den[semi] * pitch / g_semi_num[semi];
    } else {
        if (semi > 12) {
            oct = (semi - 1) / 12;
            semi -= oct * 12;
            for (; oct > 0; oct--)
                pitch += pitch;
        }
        v = g_semi_num[semi] * pitch / g_semi_den[semi];
    }
    if (frac != 0)
        v += v / 17 * frac / 10;
    return v;
}

/* The line the pitch falls along, here, between 50 and 400 -- or 500, which is
 * what the pitch itself is held to, with TVTTS_EXT_PITCH. */
/* @0x1001bae0 */
int32_t TV_THISCALL Stage2_BasePitch(Engine *self)
{
    int32_t i = self->s2_8934;
    int32_t v;

    if (self->s2_88e4[i] == 0)
        self->s2_88e4[i] = 10;
    v = self->s2_8894[i] - self->s2_8944 / self->s2_88e4[i];
    v = Pitch_Transpose(self->stage_ctx[2].pitch, v);
    if (v < 0x32)
        v = 0x32;
    {
        int32_t top = tv_it_ext_pitch ? 0x1f4 : 0x190;

        if (v > top)
            v = top;
    }
    return v;
}

/* One number if a pause comes next and another if not. */
/* @0x1001bb40 */
int32_t TV_THISCALL Stage2_AtPause(Engine *self, int32_t no, int32_t yes)
{
    Node *n = Engine_StageNext(self, self->stage_ctx[2].ctl);

    return (g_100546c8[ct_cls80(n->value)] & 0x40) ? yes : no;
}

/* One step of a glide.  What does not divide evenly is handed out `step` at a
 * time until it is gone, and the last step goes on to the state `then`. */
/* @0x1001bb70 */
void TV_THISCALL Stage2_Glide(Engine *self, int32_t step, int32_t then)
{
    self->s2_888c += self->s2_8950;
    if (self->s2_8954 != 0) {
        self->s2_8954 -= step;
        self->s2_888c += step;
    }
    self->s2_8948--;
    if (self->s2_8948 == 0)
        self->s2_8890 = then;
}

/*
 * Start a glide of `by` tenths, over the syllables up to some mark.
 *
 * `until` is a mask for the node that ends it, or one of three special cases:
 * 0x64 is the next stress, if no pause comes before it; 0xc8 is the next
 * pause, if it is no more than two syllables away; and 0x12c is two
 * syllables, or fewer if a pause comes first.  When there are syllables to
 * spread it over the state becomes `tone`, and the step and remainder are
 * worked out; when there are not it becomes `otherwise`, or 0 when the next
 * pause was right there.
 */
/* @0x1001bbc0 */
void TV_THISCALL Stage2_StartGlide(Engine *self, int32_t by, int32_t until,
                                   int32_t tone, int32_t otherwise)
{
    Node *n = Engine_StageNext(self, self->stage_ctx[2].ctl);
    int32_t k = 0, v;

    switch (until) {
    case 0x64:
        while (n != NULL) {
            if (n->flags & 0x18u)
                break;
            if (g_100546c8[ct_cls0(n->value)] & 0x80) {
                k++;
            } else if (g_100546c8[ct_cls80(n->value)] & 0x40) {
                k = 0;
                break;
            }
            n = Engine_StageNext(self, n);
            if (n == NULL)
                k = 0;
        }
        break;
    case 0xc8:
        if (n == NULL)
            break;
        while (!(g_100546c8[ct_cls80(n->value)] & 0x40)) {
            if (g_100546c8[ct_cls0(n->value)] & 0x80)
                k++;
            n = Engine_StageNext(self, n);
            if (n == NULL) {
                k = 0;
                break;
            }
        }
        if (k == 0)
            k = -1;
        if (k > 2)
            k = 0;
        break;
    case 0x12c:
        while (n != NULL && k < 2) {
            if (g_100546c8[ct_cls0(n->value)] & 0x80)
                k++;
            else if (g_100546c8[ct_cls80(n->value)] & 0x40)
                break;
            n = Engine_StageNext(self, n);
        }
        break;
    default:
        while (n != NULL) {
            if (g_100546c8[(int32_t)(int8_t)n->value |
                           ((until & 0xff00) >> 1)] & (uint8_t)until)
                break;
            if (g_100546c8[ct_cls0(n->value)] & 0x80)
                k++;
            n = Engine_StageNext(self, n);
            if (n == NULL)
                k = 0;
        }
        break;
    }

    self->s2_8948 = k;
    if (k > 0) {
        self->s2_8890 = tone;
        v = Pitch_Transpose(self->s2_888c, by) - self->s2_888c;
        self->s2_8954 = v % k;
        self->s2_8950 = v / k;
    } else if (k == -1) {
        self->s2_8890 = 0;
    } else {
        self->s2_8890 = otherwise;
    }
}

/*
 * Which tone the syllable that starts here takes.
 *
 * An unstressed one takes 0x1c when the next phoneme is emphasised, else 1.
 * A stressed one with no other stress before the next pause takes the tone of
 * the mark that pause is; with another to come it takes 2, unless that one is
 * the last of its sentence and the sentence ends in a full stop or a colon,
 * which is 4.
 *
 * Both searches are made by moving the stage's control node and putting it
 * back.
 */
/* @0x1001c990 */
int32_t TV_THISCALL Stage2_PickTone(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *save = st->ctl;
    Node *n = save, *m;
    uint8_t r;

    while (n != NULL && !(g_100546c8[ct_cls0(n->value)] & 0x80))
        n = Engine_StageNext(self, n);
    if (n == NULL)
        return 1;
    if (!(n->flags & 0x18u)) {
        m = Engine_StageNext(self, n);
        return (m->flags & 0x18u) == 0x18u ? 0x1c : 1;
    }

    st->ctl = n;
    r = Stage2_Scan(self, 1, 0x14, 0x140, -2, 2);
    st->ctl = save;
    if (r) {
        m = Engine_StageNext(self, n);
        while (m != NULL && !(g_100546c8[ct_cls80(m->value)] & 0x40))
            m = Engine_StageNext(self, m);
        switch (m->value) {
        case '!':
            return 0x1e;
        case ')':
        case '}':
            return 0x13;
        case ',':
            return 8;
        case '.':
        case ':':
            return 0x20;
        case '?':
            return self->s2_895a != 0 ? 0x1a : 0x18;
        case '^':
        case '{':
            return 0xc;
        default:
            return 2;
        }
    }

    n = Engine_StageNext(self, n);
    while (n != NULL && !(n->flags & 0x18u))
        n = Engine_StageNext(self, n);
    if (n == NULL || (n->flags & 0x18u) == 0x18u)
        return 2;
    st->ctl = n;
    r = Stage2_Scan(self, 1, 0x14, 0x408, -2, 2);
    st->ctl = save;
    if (r) {
        while (n != NULL && !(g_100546c8[ct_cls200(n->value)] & 8))
            n = Engine_StageNext(self, n);
        if (n->value == '.' || n->value == ':')
            return 4;
    }
    return 2;
}

/* The slope of a stretch `k` syllables long, and its height. */
static void ct_stretch(Engine *self, int32_t k)
{
    int32_t i = self->s2_8934;
    int32_t v = self->s2_894c * k;

    self->s2_8944 = v;
    self->s2_88e4[i] = v > 0x190 ? v / 0x28 : 10;
    self->s2_8894[i] = self->s2_8938 + v / self->s2_88e4[i];
}

/* The vowel, or whatever carries a pitch, just before a node; and NULL if it
 * is not one.  A word mark in between is stepped over. */
static Node *ct_before(Engine *self, Node *n)
{
    n = Engine_StagePrev(self, n);
    if (n != NULL && (g_100546c8[ct_cls0(n->value)] & 8))
        n = Engine_StagePrev(self, n);
    if (n != NULL && !(g_100546c8[ct_cls0(n->value)] & 0x80))
        n = NULL;
    return n;
}

/* A jump, from wherever the pitch is or from the line. */
static void ct_jump(Engine *self, int32_t by)
{
    self->s2_888c = Pitch_Transpose(self->s2_888c, by);
}

static void ct_from_base(Engine *self, int32_t by)
{
    self->s2_888c = Pitch_Transpose(Stage2_BasePitch(self), by);
}

/*
 * One node of the pitch.
 *
 * A node that carries no pitch is a mark.  The one at the head of the window
 * works out the line for all of it: the count goes from the end backwards,
 * and s2_8938 is the height a stretch has to come down to, which each kind of
 * pause changes for the stretch in front of it.  A pause moves on to the next
 * stretch, and sets how high the tones in it go.
 *
 * Anything else takes a step of its tone and has the result, halved, written
 * to its b15.  n_12 carries the host's bac setting down to stage 3, and
 * setting 1 there is a whisper, no pitch, and 2 a monotone.
 *
 * At most twenty stretches are kept, and the window ends before there could
 * be more.
 */
/* @0x1001bde0 */
void TV_THISCALL Stage2_Contour(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n = st->ctl, *p;
    int32_t k, i;
    uint8_t c;

    if (self->s2_3d8 == 0) {
        if (st->cur == n && !(g_100546c8[ct_cls200(n->value)] & 8)) {
            self->s2_894c = 6;
            if (self->s2_895a != 0)
                self->s2_893c = 0xa;
            else if (self->s2_895d == 0 && self->s2_895c == 0)
                self->s2_893c = 0x28;
            else
                self->s2_893c = 0x1e;
            if (self->s2_895a == 0 && self->s2_895c == 0)
                self->s2_8940 = self->s2_893c + 0x14;
            else
                self->s2_8940 = self->s2_893c + 0x1e;

            self->s2_8959 = 1;
            p = n;
            while (st->scan != p) {
                p = Engine_StageNext(self, p);
                if (g_100546c8[ct_cls0(p->value)] & 8)
                    self->s2_8959 = 0;
                if (g_100546c8[ct_cls200(p->value)] & 8)
                    break;
            }
            c = p->value;
            if (g_100546c8[ct_cls200(c)] & 8) {
                self->s2_8938 = c == '?' ? 0x14 : 0;
                if (self->s2_8959 != 0)
                    self->s2_8938 = 0x1e;
                k = 0;
            } else {
                self->s2_8938 = 0xa;
                k = 1;
            }

            self->s2_8934 = 0;
            while ((p = Engine_StagePrev(self, p)) != NULL) {
                c = p->value;
                if (g_100546c8[ct_cls0(c)] & 0x80) {
                    k++;
                } else if (g_100546c8[ct_cls80(c)] & 0x40) {
                    ct_stretch(self, k);
                    i = self->s2_8894[self->s2_8934];
                    switch (c) {
                    case ')':
                    case ',':
                    case '{':
                        self->s2_8938 = i - 0x14 < 0 ? i : i - 0x14;
                        break;
                    case '^':
                    case '}':
                        self->s2_8938 = i - 0x14 < 0 ? 0 : i - 0x14;
                        break;
                    default:
                        self->s2_8938 = i;
                        break;
                    }
                    k = 0;
                    self->s2_8934++;
                } else if (p == n) {
                    ct_stretch(self, k);
                }
            }

            if (self->s2_8888 == -1) {
                self->s2_8944 = 0;
                self->s2_8890 = 0;
                self->s2_8958 = 0;
                self->s2_8888 = n->b15;
            } else {
                i = self->s2_8934;
                self->s2_8894[i] = self->s2_8958 != 0 ? -0x14 : 0xa;
                self->s2_88e4[i] = self->s2_8944 / 10;
                self->s2_8944 = 0;
            }
        }

        if (!(g_100546c8[ct_cls80(n->value)] & 0x40))
            return;
        i = self->s2_8934 - 1;
        if (i <= 0)
            i = 0;
        self->s2_8944 = 0;
        self->s2_8934 = i;
        if (n->value == '}')
            self->s2_8958 = 1;
        else if (n->value == '^')
            self->s2_8958 = 0;
        if (self->s2_8958 != 0)
            self->s2_8894[i] -= 0x1e;
        if (self->s2_895a != 0)
            self->s2_893c = 0xa;
        else if (self->s2_8958 == 0 && self->s2_895d == 0 &&
                 self->s2_895c == 0)
            self->s2_893c = 0x28;
        else
            self->s2_893c = 0x1e;
        self->s2_8940 = self->s2_893c + 0xa;
        return;
    }

    self->s2_8944 += self->s2_894c;
    switch (self->s2_8890) {
    case 0:
        self->s2_8890 = Stage2_PickTone(self);
        break;
    case 3: case 14: case 15:
        if (n->flags & 0x18u)
            self->s2_8890 = Stage2_PickTone(self);
        break;
    default:
        break;
    }

    switch (self->s2_8890) {
    case 1:
        self->s2_888c = Stage2_BasePitch(self);
        self->s2_8890 = 0;
        break;
    case 2:
        ct_from_base(self, self->s2_8940);
        Stage2_StartGlide(self, -self->s2_8940, 0x12c, 3, 0);
        self->s2_8940 = self->s2_893c;
        break;
    case 4:
        ct_from_base(self, 0x1e);
        Stage2_StartGlide(self, -0x14, 0x64, 5, 6);
        break;
    case 5:
        Stage2_Glide(self, -1, 6);
        break;
    case 6:
        ct_jump(self, -0x28);
        Stage2_StartGlide(self, -0x14, 0x408, 7, 0);
        if (self->s2_8948 == 0)
            ct_jump(self, -0x14);
        break;
    case 3: case 7: case 0x21:
        Stage2_Glide(self, -1, 0);
        break;
    case 8:
        ct_from_base(self, -0x1e);
        Stage2_StartGlide(self, 0x3c, 0xc8, 0xb, 9);
        break;
    case 9:
        ct_jump(self, -0xa);
        self->s2_8890 = 0xa;
        break;
    case 0xa:
        Stage2_StartGlide(self, 0x3c, 0x140, 0xb, 0);
        break;
    case 0xb: case 0x16: case 0x19: case 0x1b:
        Stage2_Glide(self, 1, 0);
        break;
    case 0xc:
        ct_from_base(self, 0x28);
        Stage2_StartGlide(self, -0xa, 0x140, 0xd, 0xe);
        break;
    case 0xd:
        Stage2_Glide(self, -1, 0xe);
        break;
    case 0xe:
        ct_jump(self, -0xf);
        self->s2_8890 = Stage2_AtPause(self, 0xf, 0);
        break;
    case 0xf:
        ct_jump(self, -0xf);
        self->s2_8890 = 0;
        break;
    case 0x13:
        ct_from_base(self, self->s2_8940);
        Stage2_StartGlide(self, 0x14, 0xc8, 0x16, 0x14);
        break;
    case 0x14:
        ct_jump(self, -(self->s2_8940 / 2));
        self->s2_8890 = 0x15;
        break;
    case 0x15:
        ct_jump(self, -(self->s2_8940 / 2));
        Stage2_StartGlide(self, 0x3c, 0x140, 0x16, 0);
        break;
    case 0x18:
        ct_from_base(self, -0x50);
        Stage2_StartGlide(self, 0x64, 0x140, 0x19, 0);
        if (self->s2_8948 < 2) {
            /* too close to the end to rise in, so start from below */
            p = ct_before(self, n);
            if (p != NULL) {
                self->s2_888c = Pitch_Transpose(
                    ct_widen(self, (int32_t)p->b15 * 2), -0x46);
                p->b15 = (uint8_t)(ct_narrow(self, self->s2_888c) >> 1);
                ct_jump(self, 0x3c);
                self->s2_8950 = 0x14;
            }
        }
        break;
    case 0x1a:
        self->s2_888c = Stage2_BasePitch(self);
        Stage2_StartGlide(self, 0x28, 0x140, 0x1b, 0);
        break;
    case 0x1c:
        ct_from_base(self, self->s2_8940 + 0x14);
        self->s2_8890 = Stage2_AtPause(self, 0x1d, 0);
        break;
    case 0x1d:
        ct_from_base(self, -0x1e);
        self->s2_8890 = Stage2_AtPause(self, 0x1d, 0);
        if (self->s2_8890 == 0)
            ct_jump(self, -0x1e);
        break;
    case 0x1e:
        p = ct_before(self, n);
        if (p != NULL) {
            self->s2_888c = Pitch_Transpose(
                ct_widen(self, (int32_t)p->b15 * 2), self->s2_8940 + 0x14);
            p->b15 = (uint8_t)(ct_narrow(self, self->s2_888c) >> 1);
            ct_from_base(self, -0x1e);
        } else {
            ct_from_base(self, self->s2_8940 + 0x14);
        }
        self->s2_8890 = Stage2_AtPause(self, 0x1f, 0);
        break;
    case 0x1f:
        ct_from_base(self, -0x1e);
        self->s2_8890 = Stage2_AtPause(self, 0x1f, 0);
        if (self->s2_8890 == 0)
            ct_jump(self, -0x1e);
        break;
    case 0x20:
        ct_from_base(self, -0x1e);
        Stage2_StartGlide(self, -0xa, 0x408, 0x21, 0);
        break;
    default:
        break;
    }

    if (st->pitch == 0)
        self->s2_888c = 0;
    else if (self->s2_888c > 0x1f4)
        self->s2_888c = 0x1f4;
    else if (self->s2_888c < 0x32)
        self->s2_888c = 0x32;
    n->n_12 = (uint8_t)self->cur_bac;
    if (self->cur_bac == 1)
        self->s2_888c = 0;
    else if (self->cur_bac == 2)
        self->s2_888c = st->pitch;
    n->b15 = (uint8_t)(ct_narrow(self, self->s2_888c) >> 1);
}
