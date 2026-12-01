/*
 * The pitch of a phoneme.
 *
 * The line falls by 30 across the sentence, from 30 above the voice's pitch to
 * it, and on top of that go the accents: 50, 30 or 20 for a vowel as its
 * stress is, less where the sentence has an emphasised word in it.  The last
 * accent before a comma or the end of the sentence is found ahead of time, and
 * from there on the pitch either falls in steps to 20 below the voice's own --
 * f & 2, when the mark ahead is a full stop or an exclamation -- or climbs by
 * 30 or 40, f & 4, when it is anything else.
 *
 * All of it is in units of pitch, as in Spanish, and not in semitones, as in
 * Italian.
 */
#include "de_engine.h"

/* @0x10048f08 */
extern const uint8_t g_10048f08[0x300];
/* the steps of the fall and of the climb, in 48ths of the whole */
/* @0x100516e8 */
extern const int32_t g_fall[10];
/* @0x10051680 */
extern const int32_t g_rate_pct[26];

#define PF_SAID      0x01       /* a full stop or an exclamation is coming */
#define PF_FALL      0x02
#define PF_CLIMB     0x04
#define PF_ASKED     0x08       /* a question mark is */
#define PF_SHOUTED   0x10       /* an exclamation is */
#define PF_CLIMBED   0x20

/*
 * OpenTV: TVTTS_EXT_PITCH raises the ceiling from 400 to the 500 of the 1997
 * engine, and TVTTS_EXT_CONTOUR makes the excursion a ratio of the pitch and
 * not a number of hertz, around 85.  lang/spa/engine/stage2.c explains both,
 * and measures them: the contour there is built the same way.
 */
int tv_de_ext_pitch = 0;
int tv_de_ext_contour = 0;

#define TV_CONTOUR_REF 85

static int32_t contour_scale(int32_t v, int32_t pitch)
{
    if (tv_de_ext_contour && pitch > 0 && pitch != TV_CONTOUR_REF)
        v = pitch + (v - pitch) * pitch / TV_CONTOUR_REF;
    return v;
}

/*
 * OpenTV: TVTTS_EXT_EXCLAIM; see src/tv_exclaim.h.  The stress that this
 * engine raises for an exclamation it still does.
 */
int tv_de_ext_exclaim = 0;
int tv_de_ext_limit = 0;        /* TVTTS_EXT_LIMIT; see src/tv_limit.h */

#define TV_EX_SPEECH(p)  (Phone_TestMask((Node *)(p), 0x80, 0))
#define TV_EX_SHOUT(p)   ((p)->value == '!')
#define TV_EX_STRESS     0x10u
#define TV_EX_LETTERS    85
#define TV_EX_AFTER      2
#include "tv_exclaim.h"

/* A step of the fall.  The original's subscript can go below nought, where its
 * table of speeds stands. */
static int32_t fall_step(int32_t i)
{
    if (i >= 0)
        return g_fall[i];
    return i >= -26 ? g_rate_pct[26 + i] : 0;
}

/* @0x10015bb0 */
void TV_THISCALL Stage2_Contour(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n = st->ctl, *p;
    int32_t v = 0, a;
    uint32_t s;

    if (self->s2_3d8 != 0) {
        self->d2_1d68++;
        if (self->d2_1d3c == 0)
            self->d2_1d3c = 1;
        v = de_v_contour(st) + (-(self->d2_1d68 * 30)) / self->d2_1d3c + 0x1e;
    }

    /* the beginning of a phrase: what is it going to end in? */
    if (Phone_TestMask(n, 0x408, 0) || self->d2_1d68 == 1) {
        self->d2_8930 &= ~(PF_SHOUTED | PF_ASKED | PF_FALL | PF_CLIMB | PF_SAID);
        self->d2_8924 = 1;
        if (self->d2_1d68 == 1)
            self->d2_8930 &= ~PF_CLIMBED;
        p = n;
        for (;;) {
            p = Node_NextWord(self, p);
            if (p == NULL)
                break;
            if (Phone_TestMask(p, 0x408, 0) && Phone_TestMask(p, 0x140, -1))
                break;
            if (p->value == ',')
                break;
            if ((p->flags & 0x18u) == 0x18u)
                self->d2_8924 = 2;
            if (!Phone_TestMask(p, 0x140, 0))
                continue;
            switch (p->value) {
            case '!':
                self->d2_8930 |= PF_SHOUTED | PF_SAID;
                break;
            case ')':
            case '.':
                self->d2_8930 |= PF_SAID;
                break;
            case '?':
                self->d2_8930 |= PF_ASKED;
                break;
            default:
                break;
            }
        }
    }

    if (!(self->d2_8930 & (PF_FALL | PF_CLIMB))) {
        int last = 0;           /* nothing as strong comes before the end */

        self->d2_8920 = 0;
        p = n;
        for (;;) {
            p = Node_NextWord(self, p);
            if (p == NULL)
                break;
            s = p->flags & 0x18u;
            if (s == 0x18u)
                break;
            if (s == 0x10u) {
                if ((n->flags & 0x18u) == 0x18u)
                    continue;
                break;
            }
            if (s == 8u) {
                uint32_t mine = n->flags & 0x18u;

                if (mine == 0x18u || mine == 0x10u)
                    continue;
                break;
            }
            if (Phone_TestMask(p, 0x408, 0)) {
                last = 1;
                break;
            }
            if (Phone_TestMask(p, 1, 0))
                self->d2_8920++;
        }
        if (last) {
            int32_t f = self->d2_8930;
            int32_t way = (f & PF_SAID) ? PF_FALL : PF_CLIMB;

            s = n->flags & 0x18u;
            if ((f & PF_SHOUTED) && s != 0 && s < 0x18u) {
                n->flags |= 0x18u;
                if (n->next != NULL)
                    de_split_vowel(self, n);
                Stage2_Cache(self);
            } else if (s != 0) {
                self->d2_8930 = f | way;
            } else if (Phone_TestMask(n, 4, 0) && self->d2_8920 <= 1) {
                self->d2_8930 = f | way;
            }
        }

        if (self->d2_8930 & (PF_FALL | PF_CLIMB)) {
            int32_t f, climb, cnt;

            self->d2_8918 = 0;
            p = n;
            for (;;) {
                p = Node_NextWord(self, p);
                if (p == NULL || Phone_TestMask(p, 0x408, 0))
                    break;
                if (Phone_TestMask(p, 4, 0))
                    self->d2_8918++;
            }
            if (self->d2_8930 & PF_FALL) {
                self->d2_8920 = Stage2_Count(self, n, 1, 0x408, 8);
                if (self->d2_8920 >= 1) {
                    s = n->flags & 0x18u;
                    a = s == 0x10u ? 0x1e : s == 8u ? 0x14
                        : self->d2_893c != 0 ? 0xa : 0;
                    v += a / (self->d2_8924 != 0 ? self->d2_8924 : 1);
                }
            }
            f = self->d2_8930;
            climb = f & PF_CLIMB;
            if (climb) {
                s = n->flags & 0x18u;
                if (self->d2_8920 >= 1) {
                    if (s == 0x18u)
                        v += 0x32;
                } else if (s != 0 && s < 0x18u) {
                    v += 0x1e;
                }
            }
            self->d2_891c = (f & PF_ASKED) ? 0x28 : 0x1e;
            cnt = self->d2_8918;
            if (cnt <= 0) {
                self->d2_8928 = 0;
            } else {
                int32_t whole = climb ? self->d2_891c : v - de_v_contour(st) + 0x14;

                self->d2_8928 = (int32_t)((uint32_t)whole << 8) /
                                g_fall[cnt < 10 ? cnt : 9];
            }
            self->d2_8918 = 0;
            self->d2_891c = cnt;
        }
    }

    if (self->d2_8930 & PF_CLIMB)
        self->d2_8930 |= PF_CLIMBED;
    if (Phone_TestMask(n, 4, 0)) {
        int32_t f = self->d2_8930;

        if (f & PF_CLIMB) {
            int32_t i = self->d2_8918++;

            v += (fall_step(i <= 8 ? i : 9) * self->d2_8928) >> 8;
        } else if (f & PF_FALL) {
            int32_t i = self->d2_891c - self->d2_8918;

            self->d2_8918++;
            v = ((fall_step(i <= 9 ? i : 9) * self->d2_8928) >> 8) +
                de_v_contour(st) - 0x14;
        } else if ((f & PF_SAID) && (f & PF_CLIMBED) &&
                   (n->flags & 0x18u) != 0x18u) {
            v += 0xf / (self->d2_8924 != 0 ? self->d2_8924 : 1);
        }
    }

    s = n->flags & 0x18u;
    if (s == 0x18u) {
        int32_t f = self->d2_8930;

        if (!(f & (PF_FALL | PF_CLIMB))) {
            v += 0x32;
        } else if (f & PF_FALL) {
            self->d2_8920 = Stage2_Count(self, n, 1, 0x408, 0xa);
            if (self->d2_8920 >= 1)
                v += 0x32;
        }
    } else {
        int32_t f = self->d2_8930;
        int32_t full = s == 0x10u ? 0x1e : s == 8u ? 0x14
                       : self->d2_893c != 0 ? 0xa : 0;

        if (full != 0) {
            a = 0;
            if (!(f & (PF_FALL | PF_CLIMB)) &&
                !((f & PF_CLIMBED) && (f & PF_SAID)))
                a = full;
            else if ((f & PF_SAID) && !(f & PF_FALL) && (f & PF_CLIMBED))
                a = full / 2;
            if (a != 0)
                v += a / (self->d2_8924 != 0 ? self->d2_8924 : 1);
        }
    }

    if (de_v_contour(st) == 0) {
        v = 0;
    } else {
        int32_t top = tv_de_ext_pitch ? 0x1f4 : 0x190;

        v = contour_scale(v, de_v_contour(st));
        if (tv_de_ext_exclaim && NODE_TYPE(n) == 3) {
            tv_exclaim_end(self, n->value);
            if (Phone_TestMask(n, 0x80, 0))
                v = tv_exclaimed(self, n, v, de_v_contour(st));
        }
        if (v > top)
            v = top;
        else if (v < 0x32)
            v = 0x32;
    }
    n->n_12 = (uint8_t)self->cur_bac;
    if (self->cur_bac == 1) {
        n->b15 = 0;
        return;
    }
    if (self->cur_bac == 2)
        v = de_v_contour(st);
    n->b15 = (uint8_t)(v >> 1);
}
