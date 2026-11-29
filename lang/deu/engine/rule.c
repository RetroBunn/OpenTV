/*
 * Helpers of the rule interpreter.
 *
 * `TextIn_Advance` looks a token up, gets back a list of rules, and hands
 * each one to `Rule_Eval`, a recursive interpreter over a bytecode: a stream
 * of int16 words, one opcode per word, dispatched through an 88-entry jump
 * table for opcodes 4..0x5b.  Operands that are single bytes occupy the low
 * half of the following word, which is why every handler here advances
 * `rule_ip` by two and reads one byte.  The interpreter's state lives on the
 * `TextIn` at 0x68 onward -- the 0x3c this object has and the English one
 * does not.
 *
 * These are the arms of it that are separate functions, which is what let
 * them be replaced and checked one at a time while the dispatcher was still
 * the original's.  At the end of the file are the two classifiers that decide
 * what a token is before any rule runs at all.
 */
#include "de_engine.h"

/* Does the token carry these flags?  Mode 1 asks whether any of them are
 * set, anything else whether all of them are.  The bit set is Token.bits,
 * which is why the caller is handed the token and the offset is applied
 * here rather than by the interpreter. */
/* @0x10021690 */
int32_t TV_STDCALL Rule_TestBits(const uint32_t *want, Token *t, int32_t any)
{
    if (any == 1)
        return Bits_AnyIn(want, t->bits);
    return Bits_AllIn(want, t->bits);
}

/*
 * Spell a token's text out character by character into its replacement
 * text: each character's spoken name, separated by spaces.
 *
 * With `all` set every character above 0x1f is named; with it clear only
 * those whose class word has bit 2 or 3, which is letters and digits.  The
 * control characters at 0x1f and below are dropped either way, which is also
 * what keeps the one empty entry in the name table out of reach -- index
 * 0x1f is the only one of the 256 with no name.
 *
 * The buffer is the original's 132 bytes and the guard is its 100
 * characters, checked before each append rather than after.  That cannot
 * overflow: the longest name in the table is 22 characters, so the worst
 * append starts at 99 and ends at 123.
 *
 * The names are the shipped ones, typos and all -- "signo de pocentaje" is
 * missing its r, "Dollar" never made it out of English, and the exclamation
 * mark is named with a French apostrophe.  All three are audible, and all
 * three stay.
 */
/* @0x10056f78 */
extern const uint32_t g_char_flags[256];
/* @0x10056b78 */
extern const tv_ref g_char_names[256];
/* @0x10063b80 */
extern const char g_str_space[];

/* Set the token's trailing character from the operand, and park a value in
 * the token's spare word. */
/* @0x10021660 */
int32_t TV_THISCALL Rule_SetTrail(TextIn *self, Token *t, uint32_t v)
{
    uint8_t c = *(const uint8_t *)self->rule_ip;

    self->rule_ip = (int16_t *)((uint8_t *)self->rule_ip + 2);
    t->trail = c;
    t->d1c = v;
    return 1;
}

/* Compare the token's trailing character with the operand, leaving the
 * character behind in rule_trail either way.  The store is sign-extending
 * and the comparison is not, so a trailing character above 0x7f is recorded
 * as a negative number and still matches. */
/* @0x10021630 */
int32_t TV_THISCALL Rule_MatchTrail(TextIn *self, Token *t)
{
    uint8_t c = *(const uint8_t *)self->rule_ip;

    self->rule_ip = (int16_t *)((uint8_t *)self->rule_ip + 2);
    self->rule_trail = (int16_t)(int8_t)t->trail;
    return (uint8_t)(t->trail - c) == 0;
}

/* Unlink a token and keep it, where TextIn_RemoveToken unlinks it and frees
 * it.  The links are cleared and the token is parked in TextIn.detached.
 *
 * It refuses a token with nothing in front of it, the same refusal
 * TextIn_RemoveToken and TextIn_InsertAfter make, so the list it works on
 * always begins with the head node.  The original computes a return value
 * for that case first -- t->next -- and then takes the error path, which
 * returns zero regardless; the dead arm is kept below because it is what the
 * original does. */
/* @0x1001f1f0 */
Token *TV_THISCALL TextIn_Detach(TextIn *self, Token *t)
{
    Token *ret;

    if (t == NULL)
        return NULL;
    ret = t->prev != NULL ? t->prev : t->next;
    if (t->prev == NULL) {
        TextIn_Error(self, 0);
        return NULL;
    }
    t->prev->next = t->next;
    if (t->next != NULL)
        t->next->prev = t->prev;
    t->next = NULL;
    t->prev = NULL;
    self->detached = t;
    self->count--;
    return ret;
}

/*
 * Walk away from a token looking for one that carries the wanted flags, and
 * report how far it had to go.
 *
 * Each pass steps one token in the given direction and then keeps stepping
 * while the token it lands on has flag 0x51 set, which is what makes a token
 * transparent to this search; the pass stops on the first token that does
 * not.  Flag 0x54 is a wall: meeting one abandons the search outright.  Up
 * to `count` passes are made, so a count of 2 means "the second real token
 * along", not "within two tokens".
 *
 * The signed number of steps taken is left in TextIn.rule_trail on a hit and
 * is zero on every other path, including the ones that give up early.  It is
 * an int16 and it is not clamped, so a long enough walk wraps; nothing in
 * the corpus gets near that.
 *
 * Backwards, the head node ends the search, which is the same boundary
 * TextIn_Detach and TextIn_RemoveToken refuse to cross.
 *
 * The two flag tests at the end are asked in the order the original asks
 * them, and the second only adds the case the first cannot answer: an empty
 * want set, where nothing intersects but everything contains.  A `check`
 * other than 1 skips both, which makes the whole call a walk that always
 * answers no -- and four of the interpreter's opcodes do exactly that,
 * passing 2.  Whether that is deliberate or a slip is not established; what
 * is established is that the original behaves the same way, over every check
 * value the dispatcher is seen to pass.
 */
/* @0x10020f60 */
int32_t TV_THISCALL Rule_Scan(TextIn *self, const uint32_t *want, Token *t,
                              int32_t dir, int32_t count, int32_t check)
{
    int16_t steps = 0;
    int32_t i;

    self->rule_trail = 0;
    if (t == NULL)
        return 0;
    for (i = 0; i < count; i++) {
        int transparent = 1;
        while (transparent) {
            if (dir == -1) {
                t = t->prev;
                if (t == NULL || self->head == t)
                    return 0;
                steps--;
            } else {
                t = t->next;
                if (t == NULL)
                    return 0;
                steps++;
            }
            if (!Bits_Test(0x49, t->bits))
                transparent = 0;
            if (Bits_Test(0x4c, t->bits))
                return 0;
        }
        if (check == 1) {
            if (Bits_AnyIn(want, t->bits) || Bits_AllIn(want, t->bits)) {
                self->rule_trail = steps;
                return 1;
            }
        }
    }
    return 0;
}

/*
 * The interpreter's own words, twenty-eight of them: the units, Frau, Uhr, what
 * the signs are called.  The "komma" of a decimal is the twelfth.
 */
/* @0x10063b10 */
extern const tv_ref g_rule_words[28];

/* The error sink every part of the tokenizer reaches for.  It keeps the first
 * ten codes and counts them, and always answers -1 so that a caller can return
 * its result straight out. */
/* @0x1001f4e0 */
int32_t TV_THISCALL TextIn_Error(TextIn *self, int32_t code)
{
    if (self->err_count < 10) {
        self->errors[self->err_count] = code;
        self->err_count++;
    }
    return -1;
}

/*
 * Insert a spoken word next to a token.
 *
 * The operand names one of the fixed words, the new token is linked in before
 * or after the reference, and the word becomes its replacement text.  This is
 * how a rule turns a symbol into something sayable: "Punkt", "komma", "minus",
 * "strich", "Prozent".
 *
 * Two details of the original are kept.  The room asked of AllocString is
 * the word's length plus five, not plus one, so every one of these tokens
 * carries four bytes of slack for whatever appends to it later.  And the
 * operand is read sign-extended, so a negative one indexes off the front of
 * the table; nothing in the corpus produces one.
 */
/* @0x100216d0 */
int32_t TV_THISCALL Rule_InsertWord(TextIn *self, Token *ref, uint32_t v,
                                    int32_t dir)
{
    Token *t;
    const char *w;
    int32_t idx;
    size_t len;

    t = dir == -1 ? TextIn_InsertBefore(self, ref) : TextIn_InsertAfter(self, ref);
    idx = *self->rule_ip++;
    w = TV_REF(char, g_rule_words[idx]);
    len = strlen(w);
    if (AllocString(&t->text2, (int32_t)len + 5) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, w, len + 1);
    t->d1c = v;
    t->w0a = (int16_t)idx;
    t->w08 = (int16_t)idx;
    t->trail = ' ';
    return 1;
}

/* @0x10022350 */
int32_t TV_THISCALL Rule_SpellOut(TextIn *self, Token *t, uint32_t v,
                                  int32_t all)
{
    char buf[132];
    const char *s = t->text;
    size_t len;

    if (s == NULL)
        return 0;
    buf[0] = 0;
    for (; *s != 0; s++) {
        uint8_t c = (uint8_t)*s;
        if (strlen(buf) >= 0x64)
            break;
        if (c <= 0x1f)
            continue;
        if (all == 0 && (g_char_flags[c] & 0xc) == 0)
            continue;
        strcat(buf, TV_REF(char, g_char_names[c]));
        strcat(buf, g_str_space);
    }
    len = strlen(buf);
    if (AllocString(&t->text2, (int32_t)len + 1) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, buf, len + 1);
    t->d1c = v;
    return 1;
}

/*
 * Opcode 0x80: say the number, as a count of whatever follows.
 *
 * More than seven digits is spelled out instead.  Mode 2 is the plain reading
 * and mode 1 the one used when the token already carries flag 0x4a, or when
 * Rule_Scan finds that flag within two tokens ahead.
 */
/* @0x10021ac0 */
int32_t TV_THISCALL Rule_Op80(TextIn *self, Token *t, uint32_t v)
{
    uint32_t want[3];
    char buf[0x100];
    int32_t mode = 2;

    want[0] = 0;
    want[1] = 0;
    want[2] = 0;
    if (t == NULL || t->text == NULL)
        return 0;
    if (strlen(t->text) > 7)
        return Rule_SpellOut(self, t, v, 0);
    if (Bits_Test(0x42, t->bits)) {
        mode = 1;
    } else {
        Bits_Set(0x42, want);
        if (Rule_Scan(self, want, t, 1, 2, 1))
            mode = 1;
    }
    Number_Words(t->text, buf, 2, mode);
    if (AllocString(&t->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, buf);
    t->d1c = v;
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x47, t->bits);
    }
    return 1;
}

/* The abbreviation records, 0x2c bytes ahead of the expansion text
 * lang/spa/engine/tables.c searches: two int16 for the token's w08 and w0a, three dwords of
 * flags to be or-ed into it, the record's own flag set at +0x14, and the
 * expansion at +0x2c. */
/* @0x10058718 */
extern const uint8_t g_abbrev_rec[];
/* @0x10043398 */
extern int32_t g_abbrev_index[742];



/*
 * Read a number written in groups: thousands separated by spaces or full
 * stops, and a decimal part after a comma.
 *
 * It is the only handler that takes a Token ** rather than a Token *,
 * because it consumes several tokens and has to tell the interpreter which
 * one is left.  The digits of every group are pasted into one string, the
 * tokens that supplied them are removed, and the last token of the run
 * survives holding the whole thing spoken.
 *
 * A group joins if it carries flag 0x14 and not 0x0f, is exactly three
 * characters long, and follows the same separator as the first -- so
 * "1.234.567" joins and "1.234 567" does not.  At most fifteen groups.
 * After a comma, one more token is taken as the decimal part, and the words
 * become "<integer> coma <decimal>"; the comma is only looked for when the
 * rule's fourth argument is zero.
 *
 * Two things carry over from the other number handlers.  The formatter's
 * mode comes from flag 0x4a on the token or on one of the next two.  And the
 * text handed to it has to be writable -- here a local buffer for the joined
 * digits, and the decimal token's own text for the fraction.
 *
 * The value the formatter parsed is stored back into Token.num, which is the
 * only place that return value is used.
 */
/* @0x10021bf0 */
int32_t TV_THISCALL Rule_SayGroupedNumber(TextIn *self, Token **first,
                                          uint32_t v, int32_t force_space)
{
    char digits[256];
    char words[0x1000 + 256];
    char frac[0x1000];
    uint32_t want[3];
    Token *t = *first;
    int32_t mode = 2, comma = 0, merged = 1;
    uint8_t trail;
    size_t len;

    want[0] = want[1] = want[2] = 0;
    if (t == NULL || t->text == NULL)
        return 0;
    digits[0] = 0;
    words[0] = 0;
    trail = t->trail;
    strcat(digits, t->text);
    if (trail == ' ' || trail == '.') {
        while (t->next != NULL) {
            if (t->trail != trail)
                break;
            if (!Bits_Test(0x14, t->next->bits))
                break;
            if (Bits_Test(0xa, t->next->bits))
                break;
            if (t->next->len != 3)
                break;
            if (merged >= 6)
                break;
            strcat(digits, t->next->text);
            t = t->next;
            merged++;
        }
        trail = t->trail;
    }
    if (force_space == 0 && trail == ',' && t->next != NULL &&
        Bits_Test(0x14, t->next->bits) && !Bits_Test(0xa, t->next->bits)) {
        t = t->next;
        comma = t->num;
    }
    if (Bits_Test(0x42, t->bits)) {
        mode = 1;
    } else {
        Bits_Set(0x42, want);
        if (Rule_Scan(self, want, t, 1, 2, 1))
            mode = 1;
    }
    if (strlen(digits) > 0x11)
        return 0;
    Number_Words(digits, words, 2, mode);
    if (comma != 0) {
        strcat(words, g_str_space);
        strcat(words, TV_REF(char, g_rule_words[11]));       /* "Komma" */
        strcat(words, g_str_space);
        Number_Words(t->text, frac, 2, mode);
        strcat(words, frac);
    }
    len = strlen(words);
    if (AllocString(&t->text2, (int32_t)len + 5) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, words, len + 1);
    t->d1c = v;
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x47, t->bits);
    }
    if (force_space != 0)
        t->trail = ' ';
    if (t != *first) {
        Token *p = t->prev;
        while (*first != p)
            p = TextIn_RemoveToken(self, p, -1);
        *first = TextIn_RemoveToken(self, p, 1);
    }
    return 1;
}


/*
 * Is this token an abbreviation, and if so which one.
 *
 * The text is looked up as it stands; failing that, and only when folding its
 * accents actually changed it, the folded form is tried.  Abbrev_Find gives a
 * run of records with the same spelling, and each is then tested against the
 * token: the record carries a flag set of its own and every bit in it has to
 * hold.  Most bits simply have to be set on the token as well.  Four --
 * 25, 67, 68 and 70 -- and bit 69 form one group between them, of which any one
 * passing is enough; bit 69 asks that the token's text equal the expansion
 * exactly, and bit 71 asks for a trailing full stop.
 *
 * The first record that passes wins: its two int16 go into the token, its three
 * flag words are or-ed into the token's, the record itself goes into d18 and
 * flag 0x51 is cleared.  Returns whether one matched.
 */
/* @0x1001f640 */
int32_t TV_CDECL Rule_MatchAbbrev(Token *t)
{
    char folded[0x200];
    const uint8_t *rec = NULL;
    int32_t index = 0;
    int32_t count;
    int32_t changed = 0;
    int32_t n = 0;
    int32_t hit = 0;
    int32_t group = 1;
    int32_t ok = 1;
    int32_t left;

    if (t->text == NULL)
        return 0;

    count = Abbrev_Find(t->text, &index);
    if (count == 0) {
        const char *s = t->text;
        uint8_t c = (uint8_t)*s;

        while (c != 0) {
            uint8_t out = Accent_Fold(&c);

            if (out != 0) {
                folded[n++] = (char)out;
                if (c != 0) {
                    n++;
                    changed = 1;
                    folded[n - 1] = (char)c;
                }
            }
            c = (uint8_t)s[1];
            s++;
        }
        folded[n] = 0;
        if (changed)
            count = Abbrev_Find(folded, &index);
    }

    left = count;
    while (left-- > 0) {
        const uint32_t *recbits;
        int32_t bit = 0;

        if (hit != 0)
            goto apply;
        rec = g_abbrev_rec + g_abbrev_index[index];
        recbits = (const uint32_t *)(rec + 0x14);
        hit = 1;
        group = 1;
        ok = 1;
        for (;;) {
            bit = Bits_Next(bit, recbits);
            if (bit == 0) {
                if (ok != 0) {
                    hit = 1;
                    if (group != 0)
                        break;
                }
                hit = 0;
                break;
            }
            if (ok == 0) {
                hit = 0;
                break;
            }
            if (bit == 25 || bit == 48 || bit == 49 || bit == 51) {
                if (hit != 0 || group == 0)
                    group = Bits_Test(bit, t->bits);
                hit = 0;
            } else if (bit == 50) {
                if (hit != 0 || group == 0)
                    group = strcmp(t->text,
                                   (const char *)rec + 0x2c) == 0 ? 1 : 0;
                hit = 0;
            } else if (bit == 52) {
                if (t->trail != '.')
                    ok = 0;
            } else if (!Bits_Test(bit, t->bits)) {
                ok = 0;
            }
        }
        index++;
    }
    if (hit == 0)
        return 0;

apply:
    {
        const uint32_t *w = (const uint32_t *)(rec + 8);
        uint32_t *b = t->bits;
        int k;

        t->w08 = (int16_t)*(const int32_t *)rec;
        t->w0a = (int16_t)*(const int32_t *)(rec + 4);
        t->d18 = (void *)rec;
        for (k = 0; k < 3; k++)
            b[k] |= w[k];
        Bits_Clear(0x49, b);
    }
    return 1;
}

/*
 * Opcode 0x60: is there a token this far off with one of these flags?
 *
 * Walks `count` tokens away from the one given -- `count` is the operand --
 * forward or back according to `dir`, treating a token flagged 0x51 as not
 * counting and stopping dead at one flagged 0x54.  Each step lands on the next
 * token that is not transparent, and that token's d1c is looked up in `want`.
 * On a match the number of steps taken goes into rule_trail, signed, so the
 * caller knows how far away it was.
 */
/* @0x10021090 */
int32_t TV_THISCALL Rule_Op60(TextIn *self, const uint32_t *want, Token *t,
                              int32_t dir)
{
    int32_t count = (int32_t)*self->rule_ip;
    int16_t steps = 0;
    int32_t i;

    self->rule_trail = 0;
    self->rule_ip = self->rule_ip + 1;
    if (t == NULL)
        return 0;
    for (i = 0; i < count; i++) {
        int32_t transparent = 1;

        while (transparent) {
            if (dir == -1) {
                t = t->prev;
                if (t == NULL || self->head == t)
                    return 0;
                steps--;
            } else {
                t = t->next;
                if (t == NULL)
                    return 0;
                steps++;
            }
            if (!Bits_Test(0x49, t->bits))
                transparent = 0;
            if (Bits_Test(0x4c, t->bits))
                return 0;
        }
        if (Bits_Test((int32_t)t->d1c, want)) {
            self->rule_trail = steps;
            return 1;
        }
    }
    return 0;
}

/*
 * Opcode 0x64: put one of the interpreter's own words in the token's place.
 *
 * The operand names the word and also goes into both of the token's int16
 * fields.  Spanish's goes on to make the word plural when its last argument
 * says to; this one, like Italian's, takes the argument and does nothing with
 * it.
 */
/* @0x10021560 */
int32_t TV_THISCALL Rule_Op64(TextIn *self, Token *t, uint32_t v, int32_t n,
                              int32_t flag)
{
    const char *w = TV_REF(char, g_rule_words[n]);

    (void)flag;
    if (AllocString(&t->text2, (int32_t)strlen(w) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, w);
    t->w0a = (int16_t)n;
    t->w08 = (int16_t)n;
    t->d1c = v;
    if (t->prev != NULL && t->prev->trail == 0)
        t->prev->trail = ' ';
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x47, t->bits);
    } else if (t->trail == '.' && !Bits_Test(0x46, t->bits)) {
        t->trail = ' ';
    }
    return 1;
}

/*
 * What kind of number a token is, by its value, the character after it and
 * what the number before it was: part of a date (0x26 the day, 0x27 the month,
 * 0x28 the year, and 0x0b for any of the three), part of a time (0x2b the
 * hour, 0x29 the minutes, 0x0c for either), a decimal (0x0f, 0x12), an ordinal
 * (0x11), a postcode (0x0d).  Every number is 0x14.
 */
/* @0x1001e200 */
int32_t TV_STDCALL Rule_ClassifyNumber(Token *t)
{
    const uint32_t *before = t->prev != NULL ? t->prev->bits : NULL;
    uint32_t *b = t->bits;
    uint8_t trail = t->trail;

    Bits_Set(0x14, b);
    if (t->len == 5)
        Bits_Set(0x0d, b);

    switch (trail) {
    case 0x27:
        Bits_Set(0x2d, b);
        break;
    case ',':
        Bits_Set(0x12, b);
        Bits_Set(0x0f, b);
        break;
    case '-':
    case '.':
    case '/':
        if (!Bits_Test(0x26, before) && t->num > 0 && t->num < 0x20 && t->len < 3) {
            Bits_Set(0x26, b);
            Bits_Set(0x0b, b);
        }
        if (trail == '.') {
            Bits_Set(0x11, b);
            if (!Bits_Test(0x2b, before) && t->num >= 0 && t->num < 0x19 &&
                t->len < 3) {
                Bits_Set(0x2b, b);
                Bits_Set(0x0c, b);
            }
        }
        break;
    case ':':
        if (Bits_Test(0x2b, before)) {
            if (t->len == 2 && t->num >= 0 && t->num < 0x3c) {
                Bits_Set(0x29, b);
                Bits_Set(0x0c, b);
            }
        } else if (t->len < 3 && t->num >= 0 && t->num < 0x19) {
            Bits_Set(0x2b, b);
            Bits_Set(0x0c, b);
        }
        break;
    default:
        break;
    }

    if (Bits_Test(0x26, before)) {
        if (t->num > 0 && t->num < 0xd && t->len < 3) {
            Bits_Set(0x27, b);
            Bits_Set(0x0b, b);
        }
    } else if (Bits_Test(0x27, before)) {
        if ((t->len == 2 && t->num > 0x14) || (t->len == 4 && t->num < 0x7e4)) {
            Bits_Set(0x28, b);
            Bits_Set(0x0b, b);
        }
    }
    if (Bits_Test(0x2b, before)) {
        if (t->len == 2 && t->num >= 0 && t->num < 0x3c) {
            Bits_Set(0x29, b);
            Bits_Set(0x0c, b);
        }
    }
    t->w34 = 0;
    return 1;
}

/* Does the string end in this one? */
static int ends_in(const char *s, int32_t last, const char *tail)
{
    int32_t n = (int32_t)strlen(tail);

    return last + 1 >= n && strcmp(s + last + 1 - n, tail) == 0;
}

/* What a token says with letters that were left out: its own text, less `drop`
 * characters, and the rest of the word. */
static void spell_rest(Token *t, int32_t last, int32_t drop, const char *rest)
{
    AllocString(&t->text2, last + 6);
    strcpy(t->text2, t->text);
    t->text2[last + 1 - drop] = 0;
    strcat(t->text2, rest);
    if (t->trail == '.')
        t->trail = ' ';
}

/*
 * What kind of thing a token is.
 *
 * Its characters are counted by class, and flags go on as the counts come out:
 * all capitals, one capital and that the first, no vowels, letters and stops
 * by turns, nothing but signs.  Ten characters running that are each the same
 * as the one before it or the one before that are cut short, and an
 * "etcetera." is put after them.  A token of digits is a number and goes on
 * to Rule_ClassifyNumber.  The rest are looked at from the end, for the ways a
 * street is named -- gasse, allee, reihe, strasse, weg, postfach, graben --
 * which makes the number after it a house number; "str" is filled out to
 * "strasse" and "nr" to "nummer".  (A "platz" has to be thirty-two letters
 * long to count, which is no doubt a slip.)
 */
/* @0x1001da10 */
int32_t TV_THISCALL Rule_ClassifyToken(TextIn *self, Token *t)
{
    uint32_t *b = t->bits;
    char *s;
    uint32_t f = 0, was = 0;
    uint8_t c, one = 0, two = 0;
    int32_t upper = 0, letter = 0, digit = 0, stop = 0, cr = 0, sign = 0;
    int32_t vowel = 0, dotted = 0, first_upper = 0;
    int32_t i, run = 0, last;

    b[0] = 0;
    b[1] = 0;
    b[2] = 0;
    if (t->is_number != 0)
        return Rule_ClassifyNumber(t);
    s = t->text;
    if (s == NULL) {
        if (!(g_char_flags[(int32_t)(int8_t)t->trail] & 0x40))
            Bits_Set(0x49, b);
        return 1;
    }
    if (s[0] == '\n' || s[1] == '\n') {
        Bits_Set(0x4b, b);
        Bits_Set(0x4c, b);
        return 1;
    }

    for (i = 0; s[i] != 0; ) {
        c = (uint8_t)s[i];
        f = g_char_flags[c];
        if (c == '\r')
            cr++;
        if (f & 8)
            digit++;
        if (f & 0x40)
            stop++;
        if (f & 4) {
            letter++;
            if (one == '.' || i == 0)
                dotted++;
        }
        if (f & 0x10) {
            upper++;
            if (i == 0)
                first_upper = 1;
        }
        if (f & 0x80)
            vowel++;
        if (f & 0x20)
            sign++;
        if (c == '.' && (was & 4))
            dotted++;
        if (!(f & 0x20)) {
            if (one == c || two == c)
                run++;
            else
                run = 0;
            if (run >= 10) {
                Token *tok;

                s[i - 6] = 0;
                t->len = (int16_t)(t->len - 6);
                t->trail = ' ';
                tok = TextIn_InsertAfter(self, t);
                AllocString(&tok->text, 10);
                strcpy(tok->text, "etcetera.");
                tok->len = 9;
                tok->trail = ' ';
                break;
            }
        }
        two = one;
        one = c;
        was = f;
        i++;
    }

    if (first_upper && upper == 1)
        Bits_Set(0x30, b);
    Bits_Set(upper == i ? 0x19 : 0x33, b);
    if (upper > 1 || upper == i)
        Bits_Set(0x18, b);
    if (vowel == 0 && letter > 0)
        Bits_Set(0x18, b);
    if (i == dotted) {
        Bits_Set(7, b);
        Bits_Set(0x18, b);
    }
    if (upper == 0 && i == letter)
        Bits_Set(0x31, b);
    if (sign == i) {
        if (i == 1 && s[0] == 0x27)
            t->w08 = 0x303;
        if (i > 1 || !(was & 0x42))
            Bits_Set(0x49, b);
        if (i > 3)
            Bits_Set(2, b);
        if (i > 6 || cr != 0)
            Bits_Set(0x4c, b);
    }
    if (i == stop && i <= 2)
        Bits_Set(0x13, b);
    if (g_char_flags[(int32_t)(int8_t)t->trail] & 0x40)
        Bits_Set(0x13, b);
    if (g_char_flags[(int32_t)(int8_t)t->trail] & 0x20)
        Bits_Set(0x1a, b);
    if (i == digit) {
        t->w34 = 0;
        t->num = tv_atol(t->text);
        t->is_number = 1;
        return Rule_ClassifyNumber(t);
    }

    last = i - 1;
    if (last < 0)
        return 1;
    /* the original reads the last character it counted, which a token that
     * has been cut short still has */
    switch (s[last]) {
    case 'e':
        if ((last > 3 && (ends_in(s, last, "gasse") || ends_in(s, last, "allee") ||
                          ends_in(s, last, "reihe"))) ||
            (last > 5 && ends_in(s, last, "strasse")))
            Bits_Set(4, b);
        break;
    case 'g':
        if (last > 1 && ends_in(s, last, "weg"))
            Bits_Set(4, b);
        break;
    case 'h':
        if (last > 6 && ends_in(s, last, "postfach"))
            Bits_Set(4, b);
        break;
    case 'n':
        if (last > 4 && ends_in(s, last, "graben"))
            Bits_Set(4, b);
        break;
    case 'r':
        if (last > 1) {
            if (ends_in(s, last, "str")) {
                Bits_Set(4, b);
                spell_rest(t, last, 0, "asse");
            }
            if (s[last - 1] == 'n')
                spell_rest(t, last, 1, "nummer");
        }
        break;
    case 'z':
        if (last > 0x1f && ends_in(s, last, "platz"))
            Bits_Set(4, b);
        break;
    default:
        break;
    }
    return 1;
}

/*
 * Is this to be spelled out?  A word of four letters or fewer with fewer than
 * four capitals is, and so is any without a vowel.
 */
/* @0x1001eed0 */
int32_t TV_CDECL Word_IsAcronym(const char *s)
{
    int32_t vowels = 0, upper = 0, n = 0;

    for (; s[n] != 0; n++) {
        if (tv_strchr("AEIOUYaeiouy", (int32_t)s[n]) != NULL)
            vowels++;
        if (s[n] >= 'A' && s[n] <= 'Z')
            upper++;
    }
    if (upper < 4 && n < 5)
        return 1;
    return vowels < 1;
}

/*
 * Opcode 79: spell a token out if it is an acronym.  One in capitals is left
 * alone if the token beside it is in capitals too and is not an acronym: the
 * line is in capitals, not the word.
 */
/* @0x1001edf0 */
int32_t TV_THISCALL Rule_Acronym(TextIn *self, Token *t, uint32_t v)
{
    if (t->text == NULL)
        return 0;
    if (!Bits_Test(7, t->bits)) {
        int keep = 0;

        if (Word_IsAcronym(t->text) != 1) {
            keep = 1;
        } else if (Bits_Test(0x19, t->bits)) {
            if (t->prev != NULL && Bits_Test(0x19, t->prev->bits) &&
                Word_IsAcronym(t->prev->text) == 0)
                keep = 1;
            else if (t->next != NULL && Bits_Test(0x19, t->next->bits) &&
                     Word_IsAcronym(t->next->text) == 0)
                keep = 1;
        }
        if (keep) {
            t->d1c = v;
            return 1;
        }
    }
    if (t->trail == '.')
        t->trail = ' ';
    Rule_SpellOut(self, t, v, 0);
    return 1;
}

/* The token before this one that is not transparent; this one itself if there
 * is none. */
static Token *behind(Token *t)
{
    while (t->prev != NULL) {
        t = t->prev;
        if (!Bits_Test(0x49, t->bits))
            break;
    }
    return t;
}

/* An abbreviation's record: the token fields and flags Rule_MatchAbbrev puts on
 * the token, the flags the token has to have, the rule it belongs to, and the
 * expansion, which starts text_off bytes into the text. */
typedef struct {
    uint32_t w[8];
    uint32_t key;
    uint32_t flag;
    int16_t  w28;
    int16_t  text_off;
    char     pad;
    char     text[1];
} RuleRec;

/*
 * Opcodes 55 and 56: say the abbreviation a token was found to be.  Opcode 55
 * gives it an ending as well, when the flags of its record ask for one: 0x37
 * the plural in -n or -en and 0x38 the one in -e, after a number above one;
 * another the -n of "Millionen" where the number is two or three tokens back;
 * and another the genitive -s.
 */
/* @0x10021190 */
int32_t TV_THISCALL Rule_SayRecord(TextIn *self, Token *t, uint32_t key,
                                   int32_t ending)
{
    const RuleRec *rec;
    const char *src;
    char last;
    int32_t bit = 0, n;

    if (t == NULL)
        return TextIn_Error(self, 0);
    rec = (const RuleRec *)t->d18;
    if (rec == NULL || rec->key != key)
        return 0;
    src = rec->text + rec->text_off;
    if (AllocString(&t->text2, (int32_t)strlen(src) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, src);
    t->d1c = key;
    if (t->trail == '.' && !Bits_Test(0x46, t->bits))
        t->trail = ' ';
    if (t->prev != NULL && t->prev->trail == 0)
        t->prev->trail = ' ';
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x47, t->bits);
    }
    if (ending == 0)
        return 1;

    n = (int32_t)strlen(t->text2);
    if (n < 1)
        return 0;
    last = t->text2[n - 1];
    for (;;) {
        Token *p;

        bit = Bits_Next(bit, t->bits);
        if (bit == 0)
            break;
        switch (bit) {
        case 0x37:
        case 0x38:
            p = behind(t);
            if (p->num > 1) {
                if (bit == 0x38 && last != 'e')
                    strcat(t->text2, "e");
                if (bit == 0x37)
                    strcat(t->text2, last == 'e' ? "n" : "en");
            }
            break;
        case 0x3f:
            p = behind(t);
            if (Bits_Test(0x3c, p->bits) && last != 's')
                strcat(t->text2, "s");
            break;
        case 0x40: {
            int32_t many = 0, k;

            p = t;
            for (k = 0; k < 3; k++) {
                p = behind(p);
                if (k == 0) {
                    if (p->num > 1)
                        many = 1;
                    continue;
                }
                if (!many)
                    break;
                if (Bits_Test(0x3d, p->bits)) {
                    strcat(t->text2, "n");
                    break;
                }
                if (!Bits_Test(0x22, p->bits))
                    break;
            }
            break;
        }
        default:
            break;
        }
    }
    return 1;
}

/* Opcode 78: say the number, as an ordinal if flag 0x24 is on it. */
/* @0x10021780 */
int32_t TV_THISCALL Rule_SayNumber(TextIn *self, Token *t, uint32_t v)
{
    char digits[0x34];
    char words[0x1000];
    int32_t mode = Bits_Test(0x42, t->bits) ? 1 : 2;

    tv_itoa(t->num, digits, 10);
    Number_Words(digits, words, Bits_Test(0x24, t->bits) ? 1 : 2, mode);
    if (AllocString(&t->text2, (int32_t)strlen(words) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, words);
    t->d1c = v;
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x47, t->bits);
    }
    return 1;
}

/*
 * Opcode 72: say an ordinal.  Its ending comes from the three words before it:
 * -n after one with flag 0x39, -m after 0x3a, none after 0x3b, and -r if none
 * of them has any of the three.
 */
/* @0x10021870 */
int32_t TV_THISCALL Rule_SayNumberText(TextIn *self, Token *t, uint32_t v)
{
    uint32_t want[3] = { 0, 0, 0 };
    /* 0x100 in the original */
    char words[0x1000];
    Token *p = t;
    int32_t mode = 2, n, found = 0;

    if (t->text == NULL || strlen(t->text) > 0x11)
        return 0;
    if (Bits_Test(0x42, t->bits)) {
        mode = 1;
    } else {
        Bits_Set(0x42, want);
        if (Rule_Scan(self, want, t, 1, 2, 1))
            mode = 1;
    }
    Number_Words(t->text, words, 1, mode);
    Bits_Set(0x24, t->bits);
    for (n = 0; n < 3; n++) {
        p = behind(p);
        if (Bits_Test(0x39, p->bits)) {
            strcat(words, "n");
            found = 1;
            break;
        }
        if (Bits_Test(0x3a, p->bits)) {
            strcat(words, "m");
            found = 1;
            break;
        }
        if (Bits_Test(0x3b, p->bits)) {
            found = 1;
            break;
        }
    }
    if (!found)
        strcat(words, "r");
    if (AllocString(&t->text2, (int32_t)strlen(words) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, words);
    if (t->trail == 0)
        Bits_Set(0x47, t->bits);
    t->trail = ' ';
    t->d1c = v;
    return 1;
}

/*
 * Opcode 77: say the digits in pairs, as a telephone number is.  A pair with
 * a nought in front is a digit by itself; the nought is said as the number 0
 * is, which is not at all.
 */
/* @0x10021fa0 */
int32_t TV_THISCALL Rule_Op85(TextIn *self, Token *t, uint32_t v)
{
    char pair[0x64];
    char scratch[0x64];
    char zero[2] = { '0', 0 };
    char out[0x400];
    int32_t pairs, at = 0;

    out[0] = 0;
    if (t == NULL || t->text == NULL || strlen(t->text) > 0x11)
        return 0;
    pairs = (int32_t)t->len;
    if (pairs > 0) {
        pairs = (pairs + 1) >> 1;
        do {
            at += 2;
            pair[0] = t->text[at - 2];
            pair[2] = 0;
            pair[1] = t->text[at - 1];
            if (pair[0] == '0') {
                Number_Words(zero, scratch, 2, 2);
                strcat(out, scratch);
                strcat(out, g_str_space);
                Number_Words(&pair[1], scratch, 2, 2);
                strcat(out, scratch);
            } else {
                Number_Words(pair, pair, 2, 2);
                strcat(out, pair);
            }
            strcat(out, g_str_space);
        } while (--pairs != 0);
    }
    if (AllocString(&t->text2, (int32_t)strlen(out) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, out);
    t->d1c = v;
    return 1;
}

/*
 * Opcode 0x77: join this token onto the one before it.
 *
 * What each of them says -- text2 if it has one, its own text otherwise --
 * goes end to end into the previous token, and where the first ends with the
 * same character the second begins with, that character is said once.  The
 * token this was called on keeps its text; the previous one now says both.
 */
/* @0x100221c0 */
int32_t TV_THISCALL Rule_Op77(TextIn *self, Token *t, uint32_t v)
{
    /* 255 and 128 in the original, with nothing to stop either being overrun */
    char first[0x3000];
    char second[0x1800];
    Token *prev;
    const char *s;

    memcpy(first, g_str_space, 2);
    memset(first + 2, 0, sizeof first - 2);
    memcpy(second, g_str_space, 2);
    memset(second + 2, 0, sizeof second - 2);

    prev = t->prev;
    if (prev == NULL || self->head == prev)
        return 0;
    s = prev->text2 != NULL ? prev->text2 : prev->text;
    if (s != NULL)
        strcpy(first, s);
    s = t->text2 != NULL ? t->text2 : t->text;
    if (s != NULL)
        strcpy(second, s);
    {
        /* When the first string came out empty the original reads the byte
         * before its buffer, which is the last byte of the second one and is
         * always zero: the buffers are cleared above and nothing fills either
         * of them to the end.  So an empty first string compares zero, which
         * is what the 0 below is. */
        size_t len = strlen(first);
        char last = len > 0 ? first[len - 1] : 0;

        strcat(first, last == second[0] ? second + 1 : second);
    }
    /* the original does not check this one */
    AllocString(&prev->text2, (int32_t)strlen(first) + 5);
    strcpy(prev->text2, first);
    if (prev->d1c == 0)
        prev->d1c = v;
    return 1;
}
