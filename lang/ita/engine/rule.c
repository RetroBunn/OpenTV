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
#include "it_engine.h"

/* Does the token carry these flags?  Mode 1 asks whether any of them are
 * set, anything else whether all of them are.  The bit set is Token.bits,
 * which is why the caller is handed the token and the offset is applied
 * here rather than by the interpreter. */
/* @0x10021f20 */
int32_t TV_STDCALL Rule_TestBits(const uint32_t *want, Token *t, int32_t any)
{
    if (any == 1)
        return Bits_AnyIn(want, t->bits);
    return Bits_AllIn(want, t->bits);
}

/* Set the token's trailing character from the operand, and park a value in
 * the token's spare word. */
/* @0x10021ef0 */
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
/* @0x10021ec0 */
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
/* @0x1001e1e0 */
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
 * Insert a spoken word next to a token.
 *
 * The operand names one of twenty-nine fixed words, the new token is linked
 * in before or after the reference, and the word becomes its replacement
 * text.  This is how a rule turns a symbol into something sayable: "punto",
 * "virgola", "meno", "barra", "dollari".
 *
 * The table has not been fully translated.  Alongside the Italian there is
 * "tiret", which is French, and "minutes", "minimum" and "version", none of
 * which is Italian.  Spanish's table has "tiret" and "minutes" in the same way
 * and is three words shorter.  They are left exactly as the image has them:
 * what the engine says is what this table says, and correcting it would change
 * the audio.
 *
 * Two details of the original are kept.  The room asked of AllocString is
 * the word's length plus five, not plus one, so every one of these tokens
 * carries four bytes of slack for whatever appends to it later.  And the
 * operand is read sign-extended, so a negative one indexes off the front of
 * the table; nothing in the corpus produces one.
 */
/* @0x1006c118 */
extern const tv_ref g_rule_words[29];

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
/* @0x10021800 */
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
            if (!Bits_Test(0x58, t->bits))
                transparent = 0;
            if (Bits_Test(0x5b, t->bits))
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

/* @0x10021f60 */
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
/* @0x1005fb98 */
extern const uint32_t g_char_flags[256];
/* @0x10060070 */
extern const tv_ref g_char_names[256];
/* @0x1006c228 */
extern const char g_str_space[];

/* @0x10023100 */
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
 * Does this short token read as a word, or as initials?
 *
 * Answers 1 when it should be spelled out and 0 when it should be said as a
 * word, which is the way round the caller wants it.  Only three- and
 * four-letter tokens are really judged: anything shorter is spelled, anything
 * longer is said.
 *
 * The test builds a consonant/vowel pattern and then applies phonotactics
 * to it -- the same ones Spanish's does, instruction for instruction.  A token with no vowel after its first consonant is
 * initials -- CBS, IBM.  A doubled letter is a word.  An H at either end is
 * initials, H being silent.  Beyond that only three-letter tokens are
 * decided: two consonants in front are a word if the second is R or L
 * (BRA), initials if the first is S and the second is P, T or C (SPC), and a
 * word otherwise; and a vowel in each of the last two places is a word.
 * Everything else is initials.
 *
 * SOL and USA come out as words, IBM and CBS as initials, which is the
 * behaviour to keep in mind when reading it.
 */
/* @0x10060acc */
extern const char g_str_vowels[];      /* "AEIOUYaeiouy" */
/* @0x10060ac8 */
extern const char g_str_ptc[];

/* The abbreviation records, 0x2c bytes ahead of the expansion text
 * lang/ita/engine/tables.c searches: two int16 for the token's w08 and w0a, three dwords of
 * flags to be or-ed into it, the record's own flag set at +0x14, and the
 * expansion at +0x2c. */
/* @0x10061658 */
extern const uint8_t g_abbrev_rec[];
/* @0x10045970 */
extern int32_t g_abbrev_index[507];

/*
 * Say a token's number.
 *
 * The number is turned into digits and then into words, and the words
 * become the token's replacement text.  Two of the token's flags steer it:
 * 0x4a picks the first of the formatter's two modes rather than the second,
 * and 0x31 picks style 1 rather than style 4.  A negative number is refused
 * outright.
 *
 * A token that had no trailing character gets a space and flag 0x50, which
 * is how a number that ran to the end of its text is given something to sit
 * against before the next token.
 *
 * The two buffers are the original's: 52 bytes for the digits and 256 for
 * the words, laid out exactly as its frame lays them out.
 */
/* @0x10022010 */
int32_t TV_THISCALL Rule_SayNumber(TextIn *self, Token *t, uint32_t v)
{
    char digits[52];
    char words[256];
    int32_t mode = 2, style;
    size_t len;

    if (t->num < 0)
        return 0;
    if (Bits_Test(0x52, t->bits))
        mode = 1;
    tv_itoa(t->num, digits, 10);
    style = Bits_Test(0x36, t->bits) ? 1 : 4;
    Number_Words(digits, words, style, mode);
    len = strlen(words);
    if (AllocString(&t->text2, (int32_t)len + 5) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, words, len + 1);
    t->d1c = v;
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x57, t->bits);
    }
    return 1;
}

/*
 * Say a number that is held as text rather than as a number.
 *
 * Rule_SayNumber works from Token.num, which is an int32 and so tops out at
 * ten digits.  This one works from Token.text and accepts up to seventeen,
 * which is what the length guard is for.
 *
 * The formatter's first mode is chosen when the token itself carries flag
 * 0x4a or when one of the next two real tokens does; otherwise the second.
 * That is the only place Rule_Scan is used to decide something rather than
 * to measure a distance.
 *
 * Two things it does that Rule_SayNumber does not.  It sets flag 0x31 on the
 * token rather than reading it.  And it overwrites the trailing character
 * with a space whatever it was, where Rule_SayNumber only fills one in when
 * there was none -- the 0x50 flag still marks only the tokens that had none.
 *
 * It hands the formatter the token's own text rather than a copy, so that
 * text has to be writable; the formatter puts it back before returning.
 */
/* @0x10022110 */
int32_t TV_THISCALL Rule_SayNumberText(TextIn *self, Token *t, uint32_t v)
{
    uint32_t want[3];
    char out[256];
    int32_t mode = 2;
    size_t len;

    if (t == NULL || t->text == NULL || strlen(t->text) > 0x11)
        return 0;
    if (Bits_Test(0x52, t->bits)) {
        mode = 1;
    } else {
        want[0] = want[1] = want[2] = 0;
        Bits_Set(0x52, want);
        if (Rule_Scan(self, want, t, 1, 2, 1))
            mode = 1;
    }
    Number_Words(t->text, out, 1, mode);
    Bits_Set(0x36, t->bits);
    len = strlen(out);
    if (AllocString(&t->text2, (int32_t)len + 5) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, out, len + 1);
    if (t->trail == 0)
        Bits_Set(0x57, t->bits);
    t->trail = ' ';
    t->d1c = v;
    return 1;
}

/* @0x1001fa40 */
int32_t TV_CDECL Word_IsAcronym(const char *s)
{
    char pat[5];
    char prev = 0;
    int32_t len, i, state = 0, repeats = 0;

    memset(pat, 0, sizeof pat);
    len = (int32_t)strlen(s);
    if (len < 3)
        return 1;
    if (len > 4)
        return 0;
    for (i = 0; s[i] != 0; i++) {
        char c = s[i];
        if (tv_strchr(g_str_vowels, c) != NULL) {
            pat[i] = 'V';
            if (state == 1)
                state = 2;
        } else {
            if (state == 0)
                state = 1;
            pat[i] = 'C';
        }
        if (prev == c)
            repeats++;
        prev = c;
    }
    if (repeats != 0)
        return 1;
    if (state != 2)
        return 1;
    if (s[0] == 'H' || s[i - 1] == 'H')
        return 1;
    if (len != 3)
        return 0;
    if (pat[0] == 'C' && pat[1] == 'C') {
        if (s[1] == 'R' || s[1] == 'L')
            return 0;
        if (s[0] == 'S' && tv_strchr(g_str_ptc, s[1]) != NULL)
            return 0;
        return 1;
    }
    return (pat[1] == 'V' && pat[2] == 'V') ? 1 : 0;
}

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
/* @0x100224d0 */
int32_t TV_THISCALL Rule_SayGroupedNumber(TextIn *self, Token **first,
                                          uint32_t v, int32_t force_space)
{
    char digits[256];
    char words[256];
    char frac[256];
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
            if (!Bits_Test(0x13, t->next->bits))
                break;
            if (Bits_Test(0xd, t->next->bits))
                break;
            if (t->next->len != 3)
                break;
            if (merged >= 0xf)
                break;
            strcat(digits, t->next->text);
            t = t->next;
            merged++;
        }
        trail = t->trail;
    }
    if (force_space == 0 && trail == ',' && t->next != NULL &&
        Bits_Test(0x13, t->next->bits) && !Bits_Test(0xd, t->next->bits)) {
        t = t->next;
        comma = t->num;
    }
    if (Bits_Test(0x52, t->bits)) {
        mode = 1;
    } else {
        Bits_Set(0x52, want);
        if (Rule_Scan(self, want, t, 1, 2, 1))
            mode = 1;
    }
    if (strlen(digits) > 0x11)
        return 0;
    t->num = Number_Words(digits, words, 4, mode);
    if (comma != 0) {
        strcat(words, g_str_space);
        strcat(words, TV_REF(char, g_rule_words[1]));        /* "virgola" */
        strcat(words, g_str_space);
        Number_Words(t->text, frac, 4, mode);
        strcat(words, frac);
    }
    len = strlen(words);
    if (AllocString(&t->text2, (int32_t)len + 5) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, words, len + 1);
    t->d1c = v;
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x57, t->bits);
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
 * 0x18, 0x48, 0x49 and 0x4b -- and bit 0x4a form one group between them, of
 * which any one passing is enough; bit 0x4a asks that the token's text equal the
 * expansion exactly, and bit 0x4c asks for a trailing full stop.  (Spanish has
 * the same six as 25, 67, 68, 70, 69 and 71.)
 *
 * The first record that passes wins: its two int16 go into the token, its three
 * flag words are or-ed into the token's, the record itself goes into d18 and
 * flag 0x58 is cleared.  Returns whether one matched.
 */
/* @0x1001fcf0 */
int32_t TV_CDECL Rule_MatchAbbrev(Token *t)
{
    char folded[0xb8];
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
            if (bit == 0x18 || bit == 0x48 || bit == 0x49 || bit == 0x4b) {
                if (hit != 0 || group == 0)
                    group = Bits_Test(bit, t->bits);
                hit = 0;
            } else if (bit == 0x4a) {
                if (hit != 0 || group == 0)
                    group = strcmp(t->text,
                                   (const char *)rec + 0x2c) == 0 ? 1 : 0;
                hit = 0;
            } else if (bit == 0x4c) {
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
        Bits_Clear(0x58, b);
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
/* @0x10021930 */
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
            if (!Bits_Test(0x58, t->bits))
                transparent = 0;
            if (Bits_Test(0x5b, t->bits))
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
 * Opcode 0x80: say the number, as a count of whatever follows.
 *
 * More than seven digits is spelled out instead.  Mode 2 is the plain reading
 * and mode 1 the one used when the token already carries flag 0x4a, or when
 * Rule_Scan finds that flag within two tokens ahead.
 */
/* @0x10022250 */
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
    if (Bits_Test(0x52, t->bits)) {
        mode = 1;
    } else {
        Bits_Set(0x52, want);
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
        Bits_Set(0x57, t->bits);
    }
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
/* @0x10022ae0 */
int32_t TV_THISCALL Rule_Op77(TextIn *self, Token *t, uint32_t v)
{
    char first[255];
    char second[128];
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
