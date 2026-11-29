/*
 * Stage 1: letters to phonemes, by rule.
 *
 * The rules are strings, a list for each letter, tried in order until one
 * fits.  A rule reads
 *
 *     <n><alternatives>,<alternatives>,...=<phonemes>
 *
 * where n is a digit saying how many nodes before the letter the rule starts
 * and each comma-separated group is the set of letters allowed at the next
 * node along.  '%' after the digit ties the rule to the start of the word,
 * and a '1' in a group lets a stress mark stand there.  The word has a '#'
 * put after it for the length of the pass, so a rule can ask for the end.
 * So "1S,C,E,R,V=ts" is the C of -SCERV-, and "0C=K" is any other.
 *
 * What follows the '=' is the phonemes for the one letter, with three
 * exceptions.  "=0" is nothing.  "=1" and "=2" make the answer depend on the
 * word: each names a list of word beginnings by first letter, and a word
 * that starts with one of them takes the phonemes that follow, while any
 * other takes the ones three bytes on -- which is in the bytes after the
 * string's end.  List 1 is the words with a voiceless S between vowels, and
 * list 2 the ones with a voiced Z.
 *
 * The phonemes collect in a buffer, and a stress mark met on the way is put
 * back after the phonemes of the letter that followed it.  At the end they
 * are written over the word's nodes, with nodes added or freed to fit.
 *
 * Two things the original gets wrong are not reproduced.  Its buffer is in the
 * engine, at 0x87a0, and has fifty-two bytes before stage 2's own state
 * begins, which a longer word runs into.  And a '`' that stage 1 did not turn
 * into a stress -- two together, or one more than twelve vowels from the end
 * of its word -- is looked up among the rules as the thirty-second letter of
 * twenty-six, and faults.  Here it is passed over.
 */
#include "it_engine.h"

/* The rules by letter: for each a list of stored strings. */
/* @0x1005cda0 */
extern const tv_ref g_s1_rules[26];
/* The two lists of word beginnings, by the word's first letter, each ended
 * by "$". */
/* @0x1005d180 */
extern const tv_ref g_s1_except1[26];
/* @0x1005d450 */
extern const tv_ref g_s1_except2[26];

void TV_THISCALL Stage1_Letters(Engine *self);

/*
 * The place the word-list search has reached is kept between one rule and
 * the next, and only goes back to the start of the word when an entry fails
 * to match.  So a second "=1" or "=2" letter in a word that matched the
 * first time starts comparing from where the first match ended.
 */
/* @0x10018d70 */
void TV_THISCALL Stage1_Letters(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    int32_t n = 0, stress = 0, more, nomatch, rule, first, i;
    Node *at, *nd, *wp, *w0, *end;
    const tv_ref *tab, *lst;
    const uint8_t *s, *e;
    uint8_t c, b, v;
    uint8_t out[2048];

    Engine_NodeAlloc(self, st->d18, 1, 2, 0x23);
    st->d18 = Engine_StageNext(self, st->d18);

    at = st->d14;
    wp = at->value == 0x31 ? at->next : at;
    first = (int32_t)(int8_t)wp->value - 0x41;
    w0 = wp;

    if (st->d18 != at) {
        do {
            c = at->value;
            if (c == 0x31) {
                stress = 1;
            } else if (c >= 0x41 && c <= 0x5a) {
                nomatch = 1;
                rule = 0;
                tab = &g_s1_rules[(int8_t)(c - 0x41)];
                do {
                    nd = at;
                    s = TV_REF(uint8_t, TV_REF(tv_ref, *tab)[rule]);
                    rule++;
                    b = s[0];
                    if (b != 0x30) {
                        int stuck = 0;

                        for (;;) {
                            if (st->d14 == nd && (int8_t)b > 0x30) {
                                stuck = 1;
                                break;
                            }
                            b--;
                            nd = Engine_StagePrev(self, nd);
                            if (b == 0x30)
                                break;
                        }
                        if (stuck)
                            continue;
                    }
                    s++;
                    if (*s == 0x25) {
                        if (st->d14 != nd)
                            continue;
                        s++;
                    }
                    more = 1;
                    do {
                        c = *s;
                        if (nd->value != c) {
                            if (c == 0x2c || c == 0x3d)
                                more = 0;
                            else
                                s++;
                            continue;
                        }
                        if (c != 0x2c) {
                            int emit = 0;

                            for (;;) {
                                if (*s == 0x3d) {
                                    emit = 1;
                                    break;
                                }
                                s++;
                                if (*s == 0x2c)
                                    break;
                            }
                            if (emit) {
                                s++;
                                nomatch = 0;
                                more = 0;
                                c = *s;
                                if (c == 0x31 || c == 0x32) {
                                    lst = TV_REF(tv_ref, c == 0x31
                                                         ? g_s1_except1[first]
                                                         : g_s1_except2[first]);
                                    s++;
                                    e = TV_REF(uint8_t, *lst);
                                    if (*e != 0x24) {
                                        for (;;) {
                                            e = TV_REF(uint8_t, *lst);
                                            if (*e != 0) {
                                                for (;;) {
                                                    v = wp->value;
                                                    if (v != 0x31 && *e != v)
                                                        break;
                                                    wp = Engine_StageNext(self, wp);
                                                    if (v != 0x31)
                                                        e++;
                                                    if (*e == 0)
                                                        break;
                                                }
                                            }
                                            v = *e;
                                            if (v == 0)
                                                break;
                                            lst++;
                                            wp = w0;
                                            if (v == 0x24)
                                                break;
                                        }
                                    }
                                    if (*e != 0)
                                        s += 3;
                                } else if (c == 0x30) {
                                    s++;
                                }
                                for (; *s != 0; s++)
                                    if (n < (int32_t)sizeof out - 1)
                                        out[n++] = *s;
                                if (stress == 1) {
                                    stress = 0;
                                    out[n++] = 0x31;
                                }
                            }
                        }
                        s++;
                        nd = Engine_StageNext(self, nd);
                    } while (more != 0);
                } while (nomatch != 0);
            }
            at = Engine_StageNext(self, at);
        } while (st->d18 != at);
    }

    n--;
    i = 0;
    at = st->d14;
    if (n >= 0) {
        for (;;) {
            at->value = out[i];
            at->flags = (at->flags & ~4u) | 3u;
            if (out[i] == 0x31)
                at->flags = (at->flags & ~8u) | 0x10u;
            at = Engine_StageNext(self, at);
            if (st->d18 == at)
                break;
            i++;
            if (i > n)
                break;
        }
    }

    end = st->d18;
    if (at == end && i < n) {
        /* more phonemes than letters: the '#' takes the next, and nodes are
         * added for the rest */
        i++;
        at->value = out[i];
        i++;
        at->flags = (at->flags & ~4u) | 3u;
        while (i <= n) {
            i++;
            at = Engine_NodeAlloc(self, at, 1, 3, out[i - 1]);
        }
    } else {
        /* fewer, or as many: free what is left over, and the '#' */
        if (at != end) {
            do {
                at = Engine_NodeFree(self, at, 1);
            } while (st->d18 != at);
        }
        at = Engine_NodeFree(self, at, 0);
    }
    st->d18 = at;
    self->s1_33c = at;
}
