/*
 * Stage 2: prosody.
 *
 * A window of the list at a time -- to the end of a sentence if it is short
 * enough, and otherwise to the end of a word -- is looked at whole
 * (Stage2_ScanWord), given the breaks it needs (Stage2_Breaks), and then walked
 * a phoneme at a time, each getting its pitch (contour.c) and its length
 * (length.c).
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
 * Look the next window over.  What it ends in comes back, and is in d2_1ec4: 3
 * for a full stop, question or exclamation mark, 5 for a comma if commas are to
 * end one, 1 for a 'C' control, 4 if it has got too long, 2 if it is being
 * walked already and 0 if there is not the whole of one yet.
 */
/* @0x10011100 */
int32_t TV_THISCALL Stage2_ScanWord(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *n, *back;
    uint32_t t;
    uint8_t c;
    int i;

    if (self->d2_1ec4 != 2 && self->d2_1ec4 != 0) {
        self->d2_8a50 = 0;
        self->d2_8a40 = 0;
        self->d2_8a48 = 0;
        self->d2_8adc = 0;
        self->d2_8a3c = 1;
        self->d2_8a60 = 0;
        for (i = 0; i < 15; i++) {
            self->d2_8a64[i] = NULL;
            self->d2_8aa0[i] = 0;
        }
        if (self->d2_1ec4 == 3 || self->d2_1ec4 == 5) {
            self->d2_8a4c = 0;
            self->d2_8afc = 0;
            self->d2_1ee4 = 0;
            self->d2_8ae1 = 0xff;
        }
    }

    while (st->cur != NULL) {
        if (st->scan != st->cur || (st->cur->flags & 7) == 3)
            break;
        Engine_RunControl(self);
        n = st->ctl;
        if ((n->flags & 7) == 0 && n->value == 'P')
            self->d2_1ec8 = n->arg == 0;
        n = st->cur;
        self->s2_1d55 = 0;
        self->d2_1eb4 = 0xc8;
        n = Engine_StageNext(self, n);
        st->cur = n;
        st->ctl = n;
        st->scan = n;
    }

    n = st->scan;
    self->d2_8a44 = n;
    if (st->rate_index < 9)
        self->d2_8adc = 1;
    if (self->d2_1ec4 == 2)
        return 2;
    self->d2_1ec4 = 0;
    while (n != NULL && self->d2_1ec4 == 0) {
        c = n->value;
        self->d2_8a48++;
        t = n->flags & 7;
        if (t == 3 && (F0(c) & 0x80)) {
            self->d2_8a50++;
            if (self->w_212c != 0)
                ByteList_Add(self->s2_trace, c);
            if (F0(n->value) & 1)
                self->d2_8a4c++;
        } else {
            self->d2_8afc += self->d2_8a4c;
            self->d2_8a44 = n;
            self->d2_8a4c = 0;
            self->d2_8a40 += self->d2_8a50;
            self->d2_8a50 = 0;
            if (t == 3) {
                int32_t run = self->d2_8a60 < 15 ? self->d2_8a60 : 14;

                if (c == '%' || c == '&') {
                    self->d2_8aa0[run]++;
                    if (self->d2_8a3c != 0) {
                        self->d2_8a3c = 0;
                        self->d2_8a64[run] = n;
                    }
                    if (self->w_212c != 0)
                        ByteList_Add(self->s2_trace, c);
                } else if (c == '.' || c == '?' || c == '!') {
                    self->d2_1ec4 = 3;
                    self->d2_ask = c == '?';
                    if (self->d2_8a3c != 0) {
                        self->d2_8a3c = 0;
                        self->d2_8a64[run] = n;
                    }
                } else if (c == ',') {
                    if (self->d2_1ec8 != 0)
                        self->d2_1ec4 = 5;
                }
                if ((F80(c) & 0x40) && self->d2_8aa0[run] != 0) {
                    self->d2_8a3c = 1;
                    self->d2_8a60++;
                }
            } else if (t == 0) {
                if (c == 'P') {
                    self->d2_1ec8 = n->arg == 0;
                } else if (c == 'C') {
                    self->d2_1ec4 = 1;
                } else if (c == 'r') {
                    if (n->arg < 9u)
                        self->d2_8adc = 1;
                }
            }
        }

        if (self->d2_1ec4 == 0) {
            if (self->d2_8a48 < 0x10e && self->d2_1eb4 > self->d2_8a40 &&
                self->d2_8a60 < 0xf) {
                st->scan = Engine_StageNext(self, st->scan);
            } else {
                back = Engine_StagePrev(self, self->d2_8a44);
                if (tv_fr_ext_melody && back != NULL)
                    back = fr_melody_cut(self, st->cur, back);
                if (back != NULL) {
                    st->scan = back;
                    self->d2_8afc -= self->d2_8a4c;
                    self->d2_8a48 -= self->d2_8a50;
                } else {
                    /* no word has ended in all that, and there is nothing to
                     * go back to; the original crashes */
                    self->d2_8afc += self->d2_8a4c;
                    self->d2_8a4c = 0;
                    self->d2_8a40 += self->d2_8a50;
                    self->d2_8a50 = 0;
                }
                self->d2_1ec4 = 4;
            }
        }
        n = st->scan;
    }
    return self->d2_1ec4;
}

/*
 * Where a long run of words is to have commas put in it, and which of its words
 * are accented.  A word's category is in its mark's b15; an accent is bit 0x20
 * of the mark's flags.  Then, in a run of fourteen words or more, a comma goes
 * before a word about the middle that its category and its neighbours' allow,
 * and in one of twenty-five or more, two.
 */
/* @0x100118b0 */
void TV_THISCALL Stage2_Breaks(Engine *self, int32_t why)
{
    /* room in front and behind for what looks at a word's neighbours, which
     * the original does beyond the end of its array */
    Node *space[4 + 0x40], **A = space + 4;
    int32_t run, i, cnt, last = 0, breaks = 0, at = 0, span, lo, hi, k;
    int32_t b15 = 0, before;
    uint8_t found = 0;

    (void)why;
    memset(space, 0, sizeof space);
    self->d2_8a60 = 0;
    while (self->d2_8a60 < 15 && self->d2_8aa0[self->d2_8a60] != 0)
        self->d2_8a60++;

    for (run = 0; run < self->d2_8a60; run++) {
        Node *n = self->d2_8a64[run];

        if (self->d2_8aa0[run] >= 0x32)
            self->d2_8aa0[run] = 0x31;
        cnt = 0;
        while (self->d2_8aa0[run] > cnt) {
            if (n == NULL)          /* the original would not come back */
                break;
            if ((n->value == '%' || n->value == '&') && (n->flags & 7) == 3)
                A[++cnt] = n;
            n = Engine_StageNext(self, n);
        }

        for (i = 1; i <= cnt; i++) {
            uint8_t acc = 1;

            n = A[i];
            /* the first word of the first run is compared with whatever was
             * on the stack */
            before = b15;
            b15 = n->b15;
            if (cnt == i && n->value == '%') {
                n->value = '&';
                continue;
            }
            switch (b15) {
            case 2: case 4: case 5: case 6: case 7:
            case 9: case 10: case 11: case 12:
                acc = n->value == '&';
                break;
            case 3:
                acc = before == 7 || before == 10 || before == 11;
                break;
            case 8:
                acc = before == 5 || before == 8;
                break;
            default:
                break;
            }
            n->flags = (n->flags & ~0x20u) | (acc ? 0x20u : 0u);
        }

        if (self->d2_8aa0[run] < 0xe)
            continue;
        if (cnt >= 0x19) {
            breaks = 2;
            at = cnt * 4 / 10;
        } else if (cnt >= 0xe) {
            breaks = 1;
            at = (cnt + 1) >> 1;
        } else if (cnt > 0) {
            breaks = 0;
        }
        found = 0;
        span = (cnt >> 3) + 1;
        for (; breaks > 0; breaks--) {
            int put = 0;

            lo = at - span;
            hi = at + span;
            if (lo < -2)
                lo = -2;
            if (hi > 0x36)
                hi = 0x36;
            for (i = lo; i <= hi; i++) {
                int32_t pb, nb;

                n = A[i];
                if (n == NULL)
                    continue;
                n->flags &= ~0x80u;
                pb = A[i - 1] != NULL ? A[i - 1]->b15 : 0;
                b15 = n->b15;
                nb = A[i + 1] != NULL ? A[i + 1]->b15 : 0;
                if (n->flags & 0x40)
                    continue;
                if (b15 == 9) {
                    int ok = nb == 4 || nb == 0;

                    if (!ok && nb == 0x10 && A[i + 2] != NULL)
                        ok = A[i + 2]->b15 == 4 || A[i + 2]->b15 == 0xd;
                    if (!ok)
                        ok = n->arg == 1 && (nb == 4 || nb == 0xd);
                    if (!ok)
                        ok = pb == 2 || pb == 9 ? nb == 9 : 1;
                    found = (uint8_t)ok;
                } else if (b15 == 0x10) {
                    found = pb == 2 || pb == 9 ? nb == 9 : 1;
                } else if (b15 == 2) {
                    found = nb == 9;
                } else {
                    found = 0;
                }
                if (found != 0 && i - last >= 5) {
                    n = A[fr_melody_comma(self, A, i)];    /* OpenTV */
                    Engine_NodeAlloc(self, n, 0, 3, ',');
                    n->flags |= 0x80u;
                    last = i;
                    put = 1;
                    break;
                }
            }
            (void)put;
            if (found == 0) {
                for (k = lo; k <= hi; k++) {
                    n = A[k];
                    if (n == NULL)
                        continue;
                    n->flags &= ~0x80u;
                    b15 = n->b15;
                    if (n->flags & 0x40)
                        continue;
                    found = 0;
                    if (b15 == 7 && A[k + 1] != NULL) {
                        int32_t nb = A[k + 1]->b15;

                        if (nb == 5 || nb == 0xe || nb == 8)
                            found = (A[k + 2] != NULL ? A[k + 2]->b15 : 0) == 0 ||
                                    A[k + 1]->arg == 1;
                    }
                    if (found != 0 && k - last >= 5) {
                        Engine_NodeAlloc(self, n, 0, 3, ',');
                        n->flags |= 0x80u;
                        last = k;
                        break;
                    }
                }
            }
            if (found != 0) {
                at = cnt * 7 / 10;
            } else {
                span += 2;
                at = (cnt + 1) >> 1;
            }
            found = 0;
        }
    }
}

/* ---- counting ------------------------------------------------------------- */

/* consonants from here on */
/* @0x10011de0 */
int32_t TV_THISCALL Stage2_Consonants(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t k = 0;

    while (n != NULL && (F100(n->value) & 1)) {
        k++;
        n = Engine_StageNext(self, n);
    }
    return k;
}

/* vowels in the word whose mark this is */
/* @0x10011e30 */
int32_t TV_THISCALL Stage2_WordVowels(Engine *self)
{
    Node *n = self->stage_ctx[2].ctl;
    int32_t k = 0;

    if (n->value != '&' && n->value != '%')
        return 0;
    for (n = Engine_StageNext(self, n); n != NULL; n = Engine_StageNext(self, n)) {
        uint8_t f = F0(n->value);

        if (!(f & 0x80))
            break;
        if (f & 1)
            k++;
    }
    return k;
}

/* vowels from a node to the end of the phrase */
/* @0x10011e80 */
int32_t TV_THISCALL Stage2_PhraseVowels(Engine *self, Node *n)
{
    int32_t k = 0;

    for (; n != NULL; n = Engine_StageNext(self, n)) {
        if ((F200(n->value) & 8) || (F80(n->value) & 0x40))
            break;
        if (F0(n->value) & 1)
            k++;
    }
    return k;
}

/* Is no word after this one accented, in a sentence that ends? */
/* @0x10011ee0 */
uint8_t TV_THISCALL Stage2_LastAccent(Engine *self)
{
    Node *n = Engine_StageNext(self, self->stage_ctx[2].ctl);
    uint8_t none = 1;

    while (n != NULL) {
        if (n->value == '.' || n->value == '?' || !none)
            break;
        if ((n->value == '%' || n->value == '&') && (n->flags & 0x20))
            none = 0;
        n = Engine_StageNext(self, n);
    }
    return n == NULL ? 0 : none;
}

/* Is one of the consonants before, up to three, unvoiced? */
/* @0x10011f40 */
uint8_t TV_THISCALL Stage2_AfterUnvoiced(Engine *self)
{
    Node *n = Engine_StagePrev(self, self->stage_ctx[2].ctl);
    int32_t k = 0;

    while (n != NULL && k < 3) {
        uint8_t f = F0(n->value);

        if (!(f & 0x80) || !(F100(n->value) & 1))
            return 0;
        if (!(f & 4))
            return 1;
        k++;
        n = Engine_StagePrev(self, n);
    }
    return 0;
}

/* Is this accented word after another, and before one that is not or the end? */
/* @0x10011fc0 */
uint8_t TV_THISCALL Stage2_AccentEnds(Engine *self)
{
    Node *c = self->stage_ctx[2].ctl, *n;

    if (c->value != '%' && c->value != '&')
        return 0;
    if (!(c->flags & 0x20))
        return 0;
    n = Engine_StagePrev(self, c);
    while (n != NULL && n->value != '%' && n->value != '&' && n->value != ',')
        n = Engine_StagePrev(self, n);
    if (n == NULL || n->value == ',' || !(n->flags & 0x20))
        return 0;
    for (n = Engine_StageNext(self, c); n != NULL; n = Engine_StageNext(self, n)) {
        if (n->value == '%' || n->value == '&')
            return !(n->flags & 0x20);
        if (n->value == '.' || n->value == ',' || n->value == '?')
            return 1;
    }
    return 0;
}

/* ---- walking the window ---------------------------------------------------- */

/* Pauses from one node up to another are done with: what flags stage 3 reads
 * off them go. */
static void s2_settle(Engine *self, Node *n, Node *end, int any)
{
    while (n != end && n != NULL) {
        if ((n->flags & 7) == 4 &&
            (any ? (F0(n->value) & 0x20) != 0 : n->value == ' '))
            n->flags &= ~0x18u;
        n = Engine_StageNext(self, n);
    }
}

/*
 * Move on by a node.  1 says the window is done with, 2 that the node is a
 * control, 3 that it is a phoneme, 4 that stage 3 has enough to be going on
 * with -- which is so at a comma, and whenever the tracks run short.
 */
/* @0x10010f50 */
int32_t TV_THISCALL Stage2_Next(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *end;

    if (self->d2_1ec4 != 2) {
        self->d2_8a38 = 1;
        self->d2_8a34 = self->d2_1ec4;
    }
    self->d2_1ec4 = 2;

    if (self->d2_8a38 == 3) {
        Node *n = st->cur;

        end = Engine_StageNext(self, st->scan);
        s2_settle(self, n, end, 0);
        st->scan = end;
        st->ctl = end;
        st->cur = end;
        self->d2_1ec4 = self->d2_8a34;
        self->d2_8a38 = 1;
        return 1;
    }

    if (st->ctl != NULL && (st->ctl->flags & 7) == 3 && st->ctl->value == ',' &&
        self->s2_1d55 == 0 && self->d2_1ec8 == 0 && self->d2_8a38 != 1) {
        Node *n = st->cur;

        end = Engine_StageNext(self, st->ctl);
        s2_settle(self, n, end, 1);
        self->d2_8a38 = 1;
        st->cur = st->ctl;
        st->ctl = end;
        return 4;
    }

    self->d2_1eb0--;
    if (self->d2_1eb0 < 0 && self->t_100 <= 0x20)
        return 4;

    if (self->d2_8a38 == 2 && st->ctl != NULL)
        st->ctl = Engine_StageNext(self, st->ctl);
    else
        self->d2_8a38 = 2;
    if (st->scan == st->ctl)
        self->d2_8a38 = 3;
    if (st->ctl == NULL) {
        /* run out of window without meeting its end; the original crashes */
        s2_settle(self, st->cur, NULL, 0);
        st->scan = NULL;
        st->cur = NULL;
        self->d2_1ec4 = self->d2_8a34;
        self->d2_8a38 = 1;
        return 1;
    }
    return (st->ctl->flags & 7) == 3 ? 3 : 2;
}

/* @0x10010e50 */
uint8_t TV_THISCALL Stage2_Run(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    uint8_t full = 0;
    int32_t going = 1;

    Engine_StageBegin(self, st);
    self->d2_1eb0 = 2;
    if (self->s2_1d55 == 0 && self->s2_1d54 != 0 && st->rate_index < 0x13)
        self->d2_1eb4 = 0x32;

    switch (Stage2_ScanWord(self)) {
    case 1: case 3: case 4:
        Stage2_Breaks(self, 0x20);
        /* fall through */
    case 5:
        Stage2_BeginLine(self, self->d2_ask);
        /* fall through */
    case 2:
        if (self->s2_1d55 == 0) {
            self->d2_1eb4 = 0xc8;
            self->s2_1d54 = 0;
        }
        do {
            switch (Stage2_Next(self)) {
            case 1:
                going = 0;
                break;
            case 2:
                if (fr_rhythm_stops(self, st->ctl->prev))       /* OpenTV */
                    fr_rhythm_stop(self, st->ctl);
                else
                    Engine_RunControl(self);
                break;
            case 3:
                Stage2_Word(self);
                break;
            case 4:
                full = 1;
                going = 0;
                break;
            default:
                break;
            }
        } while (going == 1);
        break;
    default:
        break;
    }
    return (uint8_t)(Engine_StageEnd(self) != 0 || full != 0);
}

/* @0x100114b0 */
void TV_THISCALL Stage2_Reset(Engine *self)
{
    self->s2_1d55 = 0;
    self->s2_37c = 0;
    self->d2_1ec8 = 0;
    self->s2_378 = 0;
    self->stage_ctx[2].type_mask = 0x1c;
    self->d2_1ec4 = 3;
    self->d2_1eb4 = 0xc8;
    Stage2_InitClusters(self);
    Stage2_InitLengths(self);
}

/* ---- one node -------------------------------------------------------------- */

/*
 * The phoneme and the three on either side of it.
 */
/* @0x10011760 */
void TV_THISCALL Stage2_Context(Engine *self)
{
    Node *c = self->stage_ctx[2].ctl, *n;

    self->d2_val = c->value;
    self->d2_cur = c;
    n = Node_PrevBoundary(self, c);
    self->d2_p1 = n;
    self->d2_8ae8 = n;
    self->d2_n1 = Node_NextWord(self, c);
    self->d2_p1v = n != NULL ? n->value : 0;
    self->d2_988c = self->d2_p1v == '%' || self->d2_p1v == '&';
    self->d2_n1v = self->d2_n1 != NULL ? self->d2_n1->value : 0;
    self->d2_p2 = Node_PrevBoundary(self, self->d2_p1);
    self->d2_n2 = Node_NextWord(self, self->d2_n1);
    self->d2_p2v = self->d2_p2 != NULL ? self->d2_p2->value : 0;
    self->d2_n2v = self->d2_n2 != NULL ? self->d2_n2->value : 0;
    self->d2_p3 = Node_PrevBoundary(self, self->d2_p2);
    self->d2_n3 = Node_NextWord(self, self->d2_n2);
    self->d2_p3v = self->d2_p3 != NULL ? self->d2_p3->value : 0;
    self->d2_n3v = self->d2_n3 != NULL ? self->d2_n3->value : 0;
    self->d2_1f00 = F0(self->d2_val) & 0x80;
}

/*
 * A word's phonemes are gone over before any of them is said, and two things
 * put in: an x, which is a moment of silence, between consonants that need it,
 * and a w, the release of a final one.
 */
/* @0x10015510 */
void TV_THISCALL Stage2_Releases(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];
    Node *keep = st->ctl;

    st->ctl = Engine_StageNext(self, keep);
    while (st->ctl != NULL && (F0(st->ctl->value) & 0x80)) {
        uint8_t b;
        int gap = 0;

        Stage2_Context(self);
        b = self->d2_n1v;
        if (fr_rhythm_stops(self, st->ctl))         /* OpenTV: as one at a comma is */
            b = ',';
        switch (self->d2_val) {
        case 'B': case 'D': case 'G':
            if (F80(b) & 0x40)
                Engine_NodeAlloc(self, st->ctl, 1, 3, 'w');
            break;
        case 'C': case 'F': case 'S': case 'r':
            if (b == 'R' || !(F0(b) & 2))
                gap = (F0(b) & 8) && (F100(self->d2_n2v) & 2);
            else
                gap = b != 'L' || (F0(b) & 0x80) || !(F80(b) & 0x40);
            break;
        case 'K': case 'T':
            if ((F100(b) & 2) || (F180(b) & 0x40) || b == 'L') {
                gap = 1;
                break;
            }
            /* fall through */
        case 'P':
            /* OpenTV: a P is let go like the other two (noise.c) */
            if (tv_fr_ext_consonants && ((F100(b) & 2) || (F180(b) & 0x40) || b == 'L')) {
                gap = 1;
                break;
            }
            if (F80(b) & 0x40)
                Engine_NodeAlloc(self, st->ctl, 1, 3, 'w');
            else
                gap = (F0(b) & 8) && (F100(self->d2_n2v) & 2);
            break;
        case 'L': case 'M': case 'N': case 'R': case 'W': case 'Y':
        case 'h': case '~':
            if (F80(b) & 0x40) {
                Engine_NodeAlloc(self, st->ctl, 1, 3, 'w');
            } else if (!(F0(b) & 0x80)) {
                uint8_t f = F0(self->d2_p1v);

                if ((!(f & 4) || (f & 0x10)) && !(F100(b) & 2))
                    Engine_NodeAlloc(self, st->ctl, 1, 3, 'w');
            }
            break;
        case 'w':
            if (!(F0(self->d2_p1v) & 4) && self->d2_p1v != 'x')
                st->ctl = Engine_NodeAlloc(self, st->ctl, 0, 3, 'x');
            break;
        default:
            break;
        }
        if (gap) {
            Node *x;

            Engine_NodeAlloc(self, st->ctl, 1, 3, 'x');
            x = st->ctl->next;
            x->flags = (x->flags & ~0x20u) | (st->ctl->flags & 0x20u);
        }
        st->ctl = Engine_StageNext(self, st->ctl);
    }
    st->ctl = keep;
    Stage2_Context(self);
}

/*
 * One node.  At a word's mark, what is to be known about the word is worked
 * out; at a phoneme, its pitch and length.
 */
/* @0x10015860 */
void TV_THISCALL Stage2_Phoneme(Engine *self)
{
    Node *n;
    int32_t k, p;

    Stage2_Context(self);
    self->d2_8ae4 = NULL;
    for (n = self->d2_8ae8; n != NULL; n = Node_PrevBoundary(self, n)) {
        if ((n->flags & 7) == 4 && n->value != '%' && n->value != '&') {
            self->d2_8ae4 = n;
            break;
        }
    }

    if (self->d2_val == '%' || self->d2_val == '&') {
        self->d2_8b10 = 0;
        self->d2_8b0d = Stage2_AccentEnds(self);
        self->d2_8b0f = Stage2_LastAccent(self);
        self->d2_acc = (uint8_t)(self->d2_cur->flags >> 5 & 1);
        self->d2_8b0c = (uint8_t)(self->d2_cur->flags >> 7 & 1);
        if (tv_fr_ext_melody && self->mel_on)       /* OpenTV: whose lengths these are for */
            self->d2_8b0c = self->d2_8b0d = 0;
        k = Stage2_WordVowels(self);
        self->d2_syl = k;
        self->d2_left = k;
        if (self->d2_1ec8 != 0) {
            self->d2_8af4 = 2 * k;
            self->d2_8af8 = 2 * k;
            self->d2_8b00 = 2 * k;
        }
        Stage2_Releases(self);
        self->d2_98a8 = 0;
        p = fr_v_contour(&self->stage_ctx[2]);
        if (self->d2_acc != 0) {
            self->d2_98a8 = 1;
            if (self->d2_8b0f != 0)
                self->d2_8b05 = 1;
            if (self->d2_8b04 != 0) {
                self->d2_8b14 = 0;
                self->d2_8b04 = 0;
                self->d2_8b20 = p * 115 / 100;
                self->d2_8b30 = p * 3 / 100;
            } else if (self->d2_8b05 != 0 && self->d2_ask == 0) {
                self->d2_8b20 = p;
                self->d2_8b2c = p * 20 / 100;
                self->d2_8b30 = p * 5 / 100;
            }
        } else if (self->d2_8b05 != 0 && self->d2_ask != 0 &&
                   self->d2_8b28 == 0) {
            self->d2_8b28 = self->d2_8af8 > 0 ? p * 10 / 100 / self->d2_8af8
                                              : p * 10 / 100;
        }
    } else if (self->d2_val == ',') {
        if (tv_fr_ext_melody)
            fr_melody_mark(self);
        self->d2_8b10 = 0;
        self->d2_8b0d = Stage2_AccentEnds(self);
        if (self->d2_1ec8 == 0) {
            k = Stage2_PhraseVowels(self, Engine_StageNext(self, self->d2_cur));
            self->d2_8af4 = k;
            self->d2_8af8 = k;
            self->d2_8b00 -= k;
            if (tv_fr_ext_melody)
                fr_melody_plan(self, Engine_StageNext(self, self->d2_cur), 0);
            if (tv_fr_ext_rhythm)
                fr_rhythm_plan(self, Engine_StageNext(self, self->d2_cur));
        }
    } else if (tv_fr_ext_melody && self->d2_1f00 == 0) {
        fr_melody_mark(self);
    }

    if (self->d2_1f00 == 0) {
        /* The original means to note the sentence's first word's category here,
         * and to take it as no question if that is nine; it compares a byte
         * with -1, and never does. */
        self->d2_cur->arg = 0;
        self->d2_cur->b15 = 0;
        return;
    }
    if (self->d2_val == ' ') {
        Stage2_Space(self);
        return;
    }
    Stage2_Pitch(self);
    Stage2_Length(self);
    if (tv_fr_ext_rhythm)
        fr_rhythm_length(self);
    else if (tv_fr_ext_melody && self->mel_on)
        fr_melody_length(self);
    if (F0(self->d2_val) & 1) {
        self->d2_left--;
        self->d2_8af8--;
    }
}

/* Latch a node's two numbers before it is worked on, or put back what was asked
 * for in them after. */
/* @0x100115d0 */
void TV_THISCALL Stage2_Adjust(Engine *self, int32_t after)
{
    Node *n = self->stage_ctx[2].ctl;

    if (after == 0) {
        uint32_t b = n->b15;

        self->d2_8a5c = n;
        self->d2_8a58 = (int32_t)b;
        self->s2_380 = (int32_t)n->arg;
        self->d2_8a54 = n->value;
        if (b & 0x80)
            self->d2_8a58 = (int32_t)(b | 0xffffff00u);
        if (n->arg & 0x80)
            self->s2_380 = (int32_t)(n->arg | 0xffffff00u);
        self->s2_37c = self->s2_378;
        self->s2_378 = 0;
        if (n->flags & 0x80)
            self->s2_378 = 4;
        if (self->s2_380 != 0)
            self->s2_378 |= 1;
        if (self->d2_8a58 != 0)
            self->s2_378 |= 2;
        if (self->d2_8a54 == ' ' && self->s2_380 > 0xff)
            self->s2_380 = 0xff;
        return;
    }
    if (self->d2_8a5c != n || self->d2_8a54 != n->value)
        return;
    if (self->s2_378 & 1) {
        if (self->s2_378 & 4) {
            self->s2_380 += (int32_t)n->arg;
            if (self->s2_380 < 2)
                self->s2_380 = 2;
            else if (self->s2_380 > 0x3c)
                self->s2_380 = 0x3c;
        }
        n->arg = (uint32_t)self->s2_380;
    }
    if (self->s2_378 & 2) {
        if (self->s2_378 & 4) {
            self->d2_8a58 += n->b15;
            if (self->d2_8a58 < 0x19)
                self->d2_8a58 = 0x19;
            else if (self->d2_8a58 > 0x64)
                self->d2_8a58 = 0x64;
        } else if (self->d2_8a58 == 1) {
            self->d2_8a58 = 0;
        }
        n->b15 = (uint8_t)self->d2_8a58;
    }
}

/* @0x10011560 */
void TV_THISCALL Stage2_Word(Engine *self)
{
    StageCtx *st = &self->stage_ctx[2];

    if (F0(st->ctl->value) & 0x80)
        Stage2_Adjust(self, 0);
    Stage2_Phoneme(self);
    if (F80(st->ctl->value) & 0x40)
        Stage2_Pause(self);
    if (F0(st->ctl->value) & 0x80) {
        st->ctl->flags = (st->ctl->flags & ~3u) | 4u;
        Stage2_Adjust(self, 1);
    }
}
