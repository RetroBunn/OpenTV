/*
 * The pitch of a phoneme.
 *
 * A line falls across the phrase by 36, a vowel at a time, to the voice's own
 * pitch.  On it go the accents: the last vowel of an accented word is up by 8,
 * the others up by 3; consonants before one are part way there.  A question
 * climbs instead, from its last accented word on.
 */
#include "fr_engine.h"

/* @0x100506f0 */
extern const uint8_t g_100506f0[0x300];

/* The phoneme flag table's rows, with the character sign-extended as the
 * original does it. */
#define F0(v)    g_100506f0[(int32_t)(int8_t)(v)]
#define F80(v)   g_100506f0[(int32_t)(int8_t)(v) | 0x80]
#define F100(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x100]
#define F180(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x180]
#define F200(v)  g_100506f0[(int32_t)(int8_t)(v) | 0x200]

/*
 * OpenTV: TVTTS_EXT_PITCH raises the ceiling from 240 to the 500 of the 1997
 * engine, and TVTTS_EXT_CONTOUR makes the excursion a ratio of the pitch and
 * not a number of hertz, around 85.  lang/spa/engine/stage2.c explains both.
 */
int tv_fr_ext_pitch = 0;
int tv_fr_ext_contour = 0;

#define TV_CONTOUR_REF 85

static int32_t contour_scale(int32_t v, int32_t pitch)
{
    if (tv_fr_ext_contour && pitch > 0 && pitch != TV_CONTOUR_REF)
        v = pitch + (v - pitch) * pitch / TV_CONTOUR_REF;
    return v;
}

/* The same for a tone of melody.c's, in 16ths, above a pitch: 16ths of a hertz. */
static int32_t tone_scale(int32_t t, int32_t pitch)
{
    int32_t top = tv_fr_ext_pitch ? 0x1f4 : 0xf0, v;

    if (tv_fr_ext_contour && pitch > 0)
        t = t * pitch / TV_CONTOUR_REF;
    v = 16 * pitch + t;
    return v > 16 * top ? 16 * top : v < 16 * 0x32 ? 16 * 0x32 : v;
}

/*
 * OpenTV: TVTTS_EXT_EXCLAIM; see src/tv_exclaim.h.  The last accent is the
 * last vowel of the sentence, which is where French has it.
 */
int tv_fr_ext_exclaim = 0;
int tv_fr_ext_limit = 0;        /* TVTTS_EXT_LIMIT; see src/tv_limit.h */

#define TV_EX_SPEECH(p)  (F0((p)->value) & 0x80)
#define TV_EX_SHOUT(p)   ((p)->value == '!' || (p)->tv_shout)
#define TV_EX_STRESS     0x18u
#define TV_EX_LETTERS    62
#define TV_EX_AFTER      0
#include "tv_exclaim.h"

/* The mark that the sentence this node is in ends in, or nought if it is not known yet. */
uint8_t tv_fr_ends_in(Engine *self, Node *n)
{
    TvAhead a;

    return tv_ahead(self, n, &a) == TV_EX_YES ? '!' : a.mark;
}

/* A pause's pitch, as so many 85ths of the voice's own. */
static uint8_t pause_pitch(int32_t pitch, int32_t of)
{
    return (uint8_t)(pitch * of / 85 >> 1);
}

/* Where the line begins.  The three divisions leave a constant each. */
/* @0x10011d20 */
void TV_THISCALL Stage2_BeginLine(Engine *self, uint8_t ask)
{
    int32_t n, p;

    self->d2_ask = ask;
    self->d2_8b00 = self->d2_8afc;
    n = Stage2_PhraseVowels(self, self->stage_ctx[2].ctl);
    self->d2_8af8 = n;
    self->d2_8af4 = n;
    p = fr_v_contour(&self->stage_ctx[2]);
    self->d2_8b20 = p;
    self->d2_8b14 = p != 0 ? p * 36 / p : 0;
    self->d2_8b2c = p != 0 ? p * 8 / p : 0;
    self->d2_8b30 = p != 0 ? p * 3 / p : 0;
    self->d2_line = p + self->d2_8b14;
    self->d2_8b04 = self->d2_ask;
    self->d2_8b05 = 0;
    self->d2_8b28 = 0;
    self->d2_8b0d = 0;
    self->d2_9894 = 0;
    self->d2_9890 = 0;
    self->d2_8b00 = self->d2_8afc - n;
    if (tv_fr_ext_melody)
        fr_melody_plan(self, self->stage_ctx[2].ctl, 1);
    if (tv_fr_ext_rhythm)
        fr_rhythm_plan(self, self->stage_ctx[2].ctl);
}

/* A space: a pause of its own length, in nodes of 255 at most. */
/* @0x100120b0 */
void TV_THISCALL Stage2_Space(Engine *self)
{
    Node *c = self->stage_ctx[2].ctl;
    int32_t d;

    if (self->d2_val != ' ')
        return;
    d = (int32_t)c->arg;
    if (d < 1)
        d = 1;
    if (self->s2_380 != 0)
        d = self->s2_380;
    while (d > 0xff && self->free_nodes > 3) {
        Node *n;

        d -= 0xff;
        n = Engine_NodeAlloc(self, c, 0, 4, ' ');
        n->arg = 0xff;
        n->b15 = pause_pitch(fr_v_contour(&self->stage_ctx[2]), 129);
    }
    if (d >= 0xff)
        d = 0xff;
    c->arg = (uint32_t)d;
    c->b15 = pause_pitch(fr_v_contour(&self->stage_ctx[2]), 129);
}

/* The pitch of a consonant that is not going up to an accent. */
static void between(Engine *self, int32_t less)
{
    if (self->d2_8b10 != 0) {
        if (self->d2_8b05 == 0 && self->d2_8af8 != 0) {
            self->d2_8b10 = 0;
            self->d2_8b1c = self->d2_8b24 - self->d2_8b2c / 2;
        } else {
            self->d2_8b1c = self->d2_8b24 - less;
        }
    } else {
        self->d2_8b1c = self->d2_line;
    }
}

/* ... and of a voiced one, which is lower than that by `by`. */
static int32_t voiced(Engine *self, int32_t less, int32_t by)
{
    int low = 0;

    if (self->d2_acc != 0 && self->d2_left != 0) {
        self->d2_8b1c = self->d2_line + self->d2_8b30;
    } else {
        between(self, less);
        if (self->d2_8af8 != 0)
            low = 1;
        else if (self->d2_8b05 != 0 && self->d2_ask == 0)
            low = 1;
        if (low)
            self->d2_8b1c -= self->d2_8b30;
    }
    if (self->d2_8b05 != 0 || self->d2_8af8 == 0)
        return self->d2_8b1c;
    return self->d2_8b1c - by;
}

static int32_t vowel(Engine *self)
{
    int32_t n = self->d2_8af8, c = self->d2_left;
    int32_t pitch = fr_v_contour(&self->stage_ctx[2]);
    int32_t base;

    /* the original divides by a count that can be nought */
    base = self->d2_8b20 + (self->d2_8af4 != 0
                            ? self->d2_8b14 * (n - 1) / self->d2_8af4 : 0);
    self->d2_line = base;
    if (self->d2_acc == 0) {
        if (self->d2_8b05 != 0 && self->d2_ask != 0) {
            self->d2_8b2c += self->d2_8b28;
            self->d2_8b24 = self->d2_8b2c + base;
        } else {
            self->d2_8b24 = base;
        }
        return self->d2_8b24;
    }

    if (c == 1)
        self->d2_8b10 = 1;
    if (self->d2_8b0f != 0) {
        int32_t of = self->d2_8b20 != 0 ? self->d2_8b20 : 1;
        int32_t m = self->d2_syl != 0 ? self->d2_syl : 1;

        if (self->d2_ask != 0) {
            self->d2_8b2c = pitch * 60 / of * (m - c + 1) / m;
            self->d2_8b24 = self->d2_8b2c + base;
        } else if (c == 1) {
            self->d2_8b2c = 0;
            self->d2_8b24 = base;
        } else {
            self->d2_8b2c -= pitch * 15 / of / m;
            self->d2_8b24 = self->d2_8b2c + base;
            if (self->d2_8ae4 != NULL)
                self->d2_8ae4->b15 = (uint8_t)((self->d2_8b30 + self->d2_8b24) >> 1);
        }
        return self->d2_8b24;
    }
    if (n == 1) {
        self->d2_8b24 = base + 2 * self->d2_8b2c;
        return self->d2_8b24;
    }
    if (self->d2_8b10 != 0) {
        if (self->d2_8b0d != 0)
            self->d2_line = base + 0xf;
        if (self->d2_8b0c != 0) {
            self->d2_8b24 = self->d2_8b30 + self->d2_line + self->d2_8b2c;
        } else {
            if (self->d2_8ae4 != NULL)
                self->d2_8ae4->b15 = (uint8_t)((self->d2_line + self->d2_8b2c) >> 1);
            self->d2_8b24 = self->d2_line + self->d2_8b2c / 2;
        }
        if (self->d2_8b0d != 0)
            self->d2_line -= 0xf;
        return self->d2_8b24;
    }
    if (Stage2_AfterUnvoiced(self)) {
        if (self->d2_8ae4 != NULL)
            self->d2_8ae4->b15 = (uint8_t)((self->d2_8b30 + self->d2_line) >> 1);
        self->d2_8b24 = self->d2_line + self->d2_8b30 / 2;
    } else {
        self->d2_8b24 = self->d2_8b30 + self->d2_line;
    }
    return self->d2_8b24;
}

/* @0x10012170 */
void TV_THISCALL Stage2_Pitch(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    int32_t top = tv_fr_ext_pitch ? 0x1f4 : 0xf0;
    int32_t v;

    if (self->d2_1f00 == 0)
        return;
    st->ctl->n_12 = (uint8_t)self->cur_bac;
    if (self->cur_bac == 1) {
        v = 0;
    } else if (self->cur_bac == 2) {
        v = fr_v_contour(st);
    } else if (tv_fr_ext_melody && self->mel_on) {
        uint16_t *curve = &self->mel_curve[3 * (st->ctl - self->node_pool)];
        int32_t tone[3], k, plain;

        self->mel_hush[st->ctl - self->node_pool] = fr_melody_soft(self);
        fr_melody_pitch(self, tone);
        for (k = 0; k < 3; k++)
            curve[k] = (uint16_t)tone_scale(tone[k], fr_v_contour(st));
        v = plain = (curve[1] + 8) >> 4;
        st->ctl->tv_shout = 1;
        if (tv_fr_ext_exclaim)
            v = tv_exclaimed(self, st->ctl, v, fr_v_contour(st));
        if (v != plain)
            curve[0] = 0;               /* an exclamation has its own way */
    } else {
        switch (self->d2_val) {
        case '@': case 'A': case 'E': case 'I': case 'O': case 'Q': case 'U':
        case 'a': case 'b': case 'c': case 'd': case 'e': case 'i': case 'o':
        case 'q': case 'u':
            v = vowel(self);
            break;
        case 'B': case 'D': case 'G': case 'J': case 'V': case 'Z':
            v = voiced(self, 0, 6);
            break;
        case 'L': case 'M': case 'N': case 'R': case 'W': case 'Y': case 'h':
        case 'n': case '~':
            v = voiced(self, self->d2_8b30, 3);
            break;
        default:
            if (self->d2_acc != 0 && self->d2_left != 0) {
                v = self->d2_8b30 + self->d2_line;
            } else {
                between(self, 0);
                v = self->d2_8b1c;
                if (self->d2_8af8 != 0)
                    v -= self->d2_8b30;
                else if (self->d2_8b05 != 0 && self->d2_ask == 0)
                    v -= self->d2_8b30;
            }
            break;
        }
        v = contour_scale(v, fr_v_contour(st));
        if (tv_fr_ext_exclaim)
            v = tv_exclaimed(self, st->ctl, v, fr_v_contour(st));
    }
    if (v > top)
        v = top;
    else if (v < 0x32 && self->cur_bac != 1)
        v = 0x32;
    st->ctl->b15 = (uint8_t)(v >> 1);
}

/* OpenTV: the first of the pauses that have been put in after a sound is where the melody
 * of the phrase was going. */
static void melody_pause(Engine *self, Node *before)
{
    int32_t pitch = fr_v_contour(&self->stage_ctx[2]), v;
    int32_t top = tv_fr_ext_pitch ? 0x1f4 : 0xf0;
    Node *n;

    if (!tv_fr_ext_melody || before == NULL || self->mel_pause == MEL_NONE ||
        self->cur_bac != 0)
        return;
    n = before->next;
    if (n == NULL || n->value != ' ' || (n->flags & 7) != 4)
        return;
    v = contour_scale(pitch + self->mel_pause, pitch);
    v = v > top ? top : v < 0x32 ? 0x32 : v;
    n->b15 = (uint8_t)(v >> 1);
    n->tv_shout = 1;
}

/* OpenTV: a stop that the timing has put in a phrase (rhythm.c).  The pitch waits in it
 * where the last vowel left it. */
void TV_THISCALL fr_rhythm_stop(Engine *self, Node *n)
{
    n->arg = (uint32_t)fr_length_at_speed(self, self->rhy_ms[n - self->node_pool], 0);
    n->b15 = pause_pitch(fr_v_contour(&self->stage_ctx[2]), 93);
    if (tv_fr_ext_melody && self->mel_on && self->mel_at > 0) {
        self->mel_pause = self->mel_tune[3 * self->mel_at - 1] / 16;
        melody_pause(self, n->prev);
        self->mel_pause = MEL_NONE;
    }
}

/*
 * The pause at a mark of punctuation, in front of it.  How long it is does not
 * come out of the speed: the original looks the length it wants up in the
 * table of speeds by the length itself.
 */
/* @0x1004d2f8 */
extern const uint32_t g_pause_pct[46];

/* @0x10015b20 */
void TV_THISCALL Stage2_Pause(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    int32_t pitch = fr_v_contour(st), d;
    uint8_t v;
    int spoke = 0, full = 0;
    uint32_t k;
    Node *n, *before;

    tv_exclaim_end(self, self->d2_val);         /* OpenTV */
    if (self->d2_val == ')' && st->rate_index >= 6)
        return;
    v = st->ctl->prev->value;
    if (v != 0 && v != ' ' && (F0(v) & 0x80))
        spoke = 1;
    before = spoke ? st->ctl->prev : NULL;      /* OpenTV */

    if (st->rate_index < 0x13 && self->s2_1d55 == 0) {
        if (self->d2_val == '.' || self->d2_val == '?') {
            full = 1;
            k = 30;
        } else {
            k = self->d2_val == ',' ? 18 : 10;
        }
        d = (int32_t)(g_pause_pct[k] * k / 100u);
        if (tv_fr_ext_rhythm && !tv_fr_ext_fine)
            d = d * 100 / RHY_PACE;             /* OpenTV: as the sounds are (length.c) */
        while (d > 0) {
            if (full && d < 0xff) {
                int32_t third = d / 3;

                n = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
                n->arg = (uint32_t)third;
                n->b15 = pause_pitch(pitch, 129);
                if (spoke) {
                    if (self->d2_val == '?')
                        n->b15 = pause_pitch(pitch, 115);
                    else if (self->d2_val == '.')
                        n->b15 = pause_pitch(pitch, 95);
                }
                spoke = 0;
                n = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
                n->arg = (uint32_t)third;
                n->b15 = pause_pitch(pitch, 129);
                n = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
                n->arg = (uint32_t)third;
                n->b15 = pause_pitch(pitch, 129);
                full = 0;
            } else {
                n = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
                n->arg = (uint32_t)(d < 0xff ? d : 0xff);
                n->b15 = pause_pitch(pitch, spoke ? 93 : 129);
                spoke = 0;
            }
            d -= 0xff;
            if (self->free_nodes < 3)
                break;
        }
        melody_pause(self, before);
        Stage2_Context(self);
        return;
    }

    n = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
    if (self->s2_1d55 != 0) {
        n->arg = 0;
        n->b15 = pause_pitch(pitch, 129);
        if (spoke) {
            if (self->d2_val == '?')
                n->b15 = pause_pitch(pitch, 115);
            else if (self->d2_val == '.')
                n->b15 = pause_pitch(pitch, 93);
        }
        n = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
        n->arg = 0;
    } else {
        n->arg = 5;
        n->b15 = pause_pitch(pitch, spoke ? 93 : 129);
        n = Engine_NodeAlloc(self, st->ctl, 0, 4, ' ');
        n->arg = 5;
    }
    n->b15 = pause_pitch(pitch, 129);
    melody_pause(self, before);
    Stage2_Context(self);
}
