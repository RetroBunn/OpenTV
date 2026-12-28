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

/* The error sink every part of the tokenizer reaches for.  It keeps the
 * first ten codes and counts them, and always answers -1 so that a caller
 * can return its result straight out.
 *
 * Nothing in the corpus reaches it -- no input the differential test carries
 * makes the tokenizer give up -- so it is one of the few functions here
 * whose evidence is entirely the unit case.  That is also why the ring is
 * worth having decompiled: the moment an input does trip it, the codes are
 * readable from the object rather than lost inside the DLL.
 */
/* @0x1001e4d0 */
int32_t TV_THISCALL TextIn_Error(TextIn *self, int32_t code)
{
    if (self->err_count < 10) {
        self->errors[self->err_count] = code;
        self->err_count++;
    }
    return -1;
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

/*
 * Say a short number from a token's text, or spell it out if it is long.
 *
 * The third of the number handlers, and the one that has somewhere to go
 * when the text is too long: above seven characters it hands the token
 * straight to Rule_SpellOut with `all` clear, so a long run of digits is
 * read out digit by digit instead of being named.
 *
 * Against Rule_SayNumberText, which takes up to seventeen: this asks the
 * formatter for style 4 rather than style 1, it leaves flag 0x31 alone
 * rather than setting it, and it fills in a trailing space only when there
 * was none.  The way it picks the formatter's mode is the same -- flag 0x4a
 * on the token, or on one of the next two real tokens.
 *
 * Like the other one it hands the token's own text to the formatter, which
 * needs it writable.
 */
/* @0x10022390 */
int32_t TV_THISCALL Rule_SayNumberOrSpell(TextIn *self, Token *t, uint32_t v)
{
    uint32_t want[3];
    char out[256];
    int32_t mode = 2;
    size_t len;

    if (t == NULL || t->text == NULL)
        return 0;
    if (strlen(t->text) > 7)
        return Rule_SpellOut(self, t, v, 0);
    if (Bits_Test(0x52, t->bits)) {
        mode = 1;
    } else {
        want[0] = want[1] = want[2] = 0;
        Bits_Set(0x52, want);
        if (Rule_Scan(self, want, t, 1, 2, 1))
            mode = 1;
    }
    Number_Words(t->text, out, 4, mode);
    len = strlen(out);
    if (AllocString(&t->text2, (int32_t)len + 5) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, out, len + 1);
    t->d1c = v;
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x57, t->bits);
    }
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
 * Say a token as a word, or spell its letters out.
 *
 * A token of one character is left alone.  Flag 7 forces the spelling.
 * Otherwise Word_IsAcronym decides, with one softening: a token that looks
 * like initials is still said as a word if a neighbour carrying flag 0x19
 * reads as a word itself, which is how initials embedded in real text avoid
 * being spelled one letter at a time.  The token before is consulted first
 * and the token after second, and either one is enough.
 *
 * Said as a word, the text is lowercased into the replacement text.  Spelled
 * out, a trailing full stop is turned into a space first, so the letters do
 * not end on a sentence break that was really an abbreviation mark.
 *
 * The lowercasing goes through a 104-byte stack buffer with no length check,
 * which is the original's and is a real defect: a token of 104 characters or
 * more overruns it into the return address.  The tokenizer splits on spaces,
 * so it takes an unbroken run that long to reach -- a URL or a row of
 * symbols would do it.  Reproduced as-is; beyond that length neither the
 * original nor this has defined behaviour.
 */
/* @0x1001f890 */
int32_t TV_THISCALL Rule_Acronym(TextIn *self, Token *t, uint32_t v)
{
    char buf[104];
    int spell = 0;
    size_t len;

    if (t->text == NULL)
        return 0;
    /* A single letter before an apostrophe is an elided article or
     * preposition -- l'albero, d'oro -- and a lone Y is left alone too.  Any
     * other single letter goes through the same tests as a longer token;
     * Spanish answers 1 for every one of them here and looks no further. */
    if (t->len == 1 && t->trail == '\'')
        return 0;
    if (t->len == 1 && t->text[0] == 'Y')
        return 0;
    if (Bits_Test(7, t->bits)) {
        spell = 1;
    } else if (Word_IsAcronym(t->text) == 1) {
        spell = 1;
        /* Only a token that carries 0x19 itself gets the softening; without
         * it the spelling stands whatever the neighbours look like. */
        if (Bits_Test(0x18, t->bits)) {
            if (t->prev != NULL && Bits_Test(0x18, t->prev->bits) &&
                Word_IsAcronym(t->prev->text) == 0)
                spell = 0;
            else if (t->next != NULL && Bits_Test(0x18, t->next->bits) &&
                     Word_IsAcronym(t->next->text) == 0)
                spell = 0;
        }
    }
    if (spell) {
        if (t->trail == '.')
            t->trail = ' ';
        Rule_SpellOut(self, t, v, 0);
        return 1;
    }
    len = strlen(t->text);
    if (AllocString(&t->text2, (int32_t)len + 1) == -1)
        return TextIn_Error(self, 0);
    memcpy(buf, t->text, len + 1);
    tv_strlwr(buf);
    memcpy(t->text2, buf, strlen(buf) + 1);
    t->d1c = v;
    return 1;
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
    /* 256 each in the original: the part after the comma has no limit on its
     * length, and a long one overruns them */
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
    char folded[0x140];         /* 0xb8 in the original */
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
#if !defined(TV_HOOK_BUILD)
    /* OpenTV: "sa" is "knows" long before it is a company */
    if (tv_it_ext_words && strcmp(t->text, "sa") == 0)
        return 0;
#endif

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

/* The word Rule_ClassifyToken puts in place of ten or more of the same
 * character in a row. */
/* @0x10060a90 */
extern const char g_str_etcetera[];

/*
 * What kind of word a token is, as flags.
 *
 * The token's flag set is cleared and then built from one walk over its text,
 * counting what each character is against the class table: digits, letters,
 * capitals, vowels, punctuation, arithmetic operators, Roman numeral letters,
 * carriage returns, and the dots and letters that make up a dotted
 * abbreviation.  A count equal to the length means every character was of that
 * kind, and that is what most of the flags below test.
 *
 *   0x48  a capital and only one, so the word is merely capitalised
 *   0x18 / 0x4b  every letter a capital, or not
 *   0x17  more than one capital, or all capitals, or letters and no vowel at
 *         all, or all dots and letters -- between them, "spell it out"
 *   7     a dotted abbreviation
 *   0xd, 0x13  a Roman numeral, with its value in Token.num -- but only one
 *         below 39, or a year from 1901 to 1996
 *   0x49  no capital, and letters throughout or a dotted abbreviation
 *   0x58, 2, 0x5b  all punctuation: 0x58 unless it is one sentence mark,
 *         0x5b once past six of them or if a carriage return was among them
 *   0x12  all operators, or a trailing one
 *   0x19  trailing punctuation
 *   0x36  Roman numeral letters with an 'e' after them, and 0xd and 0x13 too
 *         when they make a number below 39
 *
 * All digits is not a flag but a different question, so it hands the token to
 * Rule_ClassifyNumber with its value in Token.num, and so does a token that
 * arrives already marked as a number.  A newline in the first two characters
 * is 0x5a and 0x5b and nothing else.
 *
 * Those are Italian's flag numbers; docs/ITALIAN.md has them against
 * Spanish's.  It is not Spanish's function renumbered, though.  Spanish takes
 * any Roman numeral, and makes one a month when the number before it could be
 * a day; this takes only the small ones and the years, and has no months.
 * Spanish compares the capitals with the length where this compares them with
 * the letters.  Spanish's count of dots and letters never includes the first
 * letter, so its test for a dotted abbreviation cannot pass for one that
 * starts with a letter; this starts the count at one.  And the run of ten is
 * found by comparing a sign-extended character with one that is not, so here
 * it is never found among characters of 0x80 and above.
 *
 * Ten or more of the same character in a row -- a rule of dots, say -- is cut
 * back to the four that came before them and "etcetera." is inserted after it
 * as a token of its own.
 *
 * The trailing character is looked up with its sign kept, so a trailing
 * character above 0x7f reads the class table at a negative index -- 0x200
 * bytes before the table for 0x80, four bytes before it for 0xff.  Faithful
 * to the original, which does the same, and the reason the flags do not have
 * to make sense there.
 */
/* @0x1001e500 */
int32_t TV_THISCALL Rule_ClassifyToken(TextIn *self, Token *t)
{
    const char *s;
    uint32_t *bits = t->bits;
    uint32_t cls = 0;             /* the class word of the character before */
    int32_t dotted = 0, upper = 0, roman = 0, letters = 0, digits = 0;
    int32_t ops = 0, crs = 0, punct = 0, vowels = 0, starts_upper = 0;
    uint8_t prev = 0, prev2 = 0;
    int32_t run = 0;              /* how many of the same character in a row */
    int32_t n = 0;

    bits[0] = 0;
    bits[1] = 0;
    bits[2] = 0;
    if (t->is_number != 0)
        return Rule_ClassifyNumber(t);
    s = t->text;
    if (s == NULL) {
        if ((g_char_flags[(int32_t)(int8_t)t->trail] & 0x40) == 0)
            Bits_Set(0x58, bits);
        return 1;
    }
    if (s[0] == '\n' || s[1] == '\n') {
        Bits_Set(0x5a, bits);
        Bits_Set(0x5b, bits);
        return 1;
    }

    if (s[0] != 0) {
        for (;;) {
            uint8_t c = (uint8_t)s[n];
            uint32_t k = g_char_flags[c];

            if (c == '\r')
                crs++;
            if (k & 8)
                digits++;
            if (k & 0x40)
                ops++;
            if (k & 0x200)
                roman++;
            if (k & 4) {
                letters++;
                /* the letter a dotted abbreviation opens with counts too,
                 * which is what lets n == dotted ever be true */
                if (n == 0)
                    dotted = 1;
                if (prev == '.')
                    dotted++;
            }
            if (k & 0x10) {
                upper++;
                if (n == 0) {
                    starts_upper = 1;
                    dotted = 1;
                }
            }
            if (k & 0x80)
                vowels++;
            if (k & 0x20)
                punct++;
            if (c == '.' && (cls & 4))
                dotted++;
            if ((k & 0x20) == 0) {
                /* the two before are sign-extended and this one is not, so a
                 * run of one character of 0x80 or more is never seen as one */
                if ((int32_t)(int8_t)prev == (int32_t)c)
                    run++;
                else if ((int32_t)(int8_t)prev2 == (int32_t)c)
                    run++;
                else
                    run = 0;
                if (run >= 10) {
                    Token *tok;

                    /* the four before the run stay, and everything from there
                     * on becomes a token of its own */
                    t->text[n - 6] = 0;
                    t->trail = ' ';
                    t->len = (int16_t)(t->len - 6);
                    tok = TextIn_InsertAfter(self, t);
                    AllocString(&tok->text, 10);
                    strcpy(tok->text, g_str_etcetera);
                    tok->len = 9;
                    tok->trail = ' ';
                    break;
                }
            }
            prev2 = prev;
            n++;
            prev = c;
            cls = k;
            if (s[n] == 0)
                break;
        }
    }

    if (starts_upper && upper == 1)
        Bits_Set(0x48, bits);
    Bits_Set(upper == letters ? 0x18 : 0x4b, bits);
    if (upper > 1 || upper == n)
        Bits_Set(0x17, bits);
    if (vowels == 0 && letters > 0)
        Bits_Set(0x17, bits);
    if (n == dotted) {
        Bits_Set(7, bits);
        Bits_Set(0x17, bits);
    }
    if (n == roman) {
        int32_t v = Roman_Value(t->text);

        /* up to XXXVIII, or a year of this century: MCMI to MCMXCVI */
        if (v > 0 && (v < 0x27 || (v > 0x76c && v < 0x7cd))) {
            Bits_Set(0xd, bits);
            Bits_Set(0x13, bits);
            t->num = v;
        }
    }
    if (upper == 0 && (n == letters || n == dotted))
        Bits_Set(0x49, bits);
    if (n == punct) {
        if (n == 1 && s[0] == '\'')
            t->w08 = 0x25f;
        if (n > 1 || (cls & 0x42) == 0)
            Bits_Set(0x58, bits);
        if (n > 3)
            Bits_Set(2, bits);
        if (n > 6 || crs != 0)
            Bits_Set(0x5b, bits);
    }
    if (n == ops && n <= 2)
        Bits_Set(0x12, bits);
    if (g_char_flags[(int32_t)(int8_t)t->trail] & 0x40)
        Bits_Set(0x12, bits);
    if (g_char_flags[(int32_t)(int8_t)t->trail] & 0x20)
        Bits_Set(0x19, bits);
    if (n == digits) {
        int32_t v = tv_atol(t->text);

        t->w34 = 0;
        t->num = v;
        t->is_number = 1;
        return Rule_ClassifyNumber(t);
    }

    n--;
    if ((uint8_t)s[n] == 'e' && n > 0 && n == roman) {
        int32_t v;

        Bits_Set(0x36, bits);
        v = Roman_Value(t->text);
        if (v > 0 && v < 0x27) {
            Bits_Set(0xd, bits);
            Bits_Set(0x13, bits);
            t->num = v;
        }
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

/* @0x1006c238 */
extern const char g_str_zero[];        /* "0" */

/*
 * Opcode 0x85: read a run of digits two at a time.
 *
 * Up to seventeen digits, taken in pairs and each pair said as a number with a
 * space after it, which is how a telephone number or a long reference is read
 * out.  A pair beginning with a zero says "cero" and then the second digit on
 * its own.
 */
/* @0x100228a0 */
int32_t TV_THISCALL Rule_Op85(TextIn *self, Token *t, uint32_t v)
{
    /* The original reserves three bytes for the pair and then has
     * Number_Words write the words back over the same buffer, which reaches
     * into the 0x61 bytes of frame that follow it and are used for nothing
     * else.  The size here is that whole span, so the frame is laid out as the
     * original laid it out and nothing else moves. */
    char pair[0x64];
    char scratch[0x64];
    char out[400];
    int32_t pairs, at = 0;

    out[0] = 0;
    /* The original reads t->len before it tests t for null, so a null token
     * faults there rather than returning; the order is safe here instead. */
    if (t == NULL || t->text == NULL)
        return 0;
    if (strlen(t->text) > 0x11)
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
                /* Number_Words truncates what it is given, which is why the
                 * original hands it the string in .data rather than a copy;
                 * kept as it was. */
                Number_Words((char *)g_str_zero, scratch, 2, 2);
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
/* @0x10022ae0 */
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

/*
 * What kind of number a numeric token is, as flags.
 *
 * Flag 0x13 says "a number" and goes on unconditionally, and five digits add
 * 0xa.  What follows the number then decides the rest:
 *
 *   0xaa   an ordinal, feminine: 0x52 and 0x36
 *   0xba   an ordinal, masculine: 0x36
 *   ,      0x11 and 0xc
 *   - /    a day, if it is 1 to 31 in at most two digits and the token
 *          before was not one: 0x40 and 8
 *   .      0x10, and an hour if it is 0 to 24 in at most two digits and the
 *          token before was not one: 0x45 and 9
 *   :      a time: 0x45 for the hour, or 0x43 for the minutes when the token
 *          before was the hour
 *   none   an hour, when it is 0 to 24 and the next token starts with an h
 *
 * and then, whatever the trailing character, the token before is looked at:
 * after a day comes a month (0x41), after a month a year (0x42), and after an
 * hour the minutes (0x43).
 *
 * Against Spanish's: a leading zero is not flagged, an ordinal still goes
 * through the checks on the token before, a full stop makes an hour and never
 * a day, the "15 h" form is Italian's own, and the minutes after an hour may
 * be one digit.
 */
/* @0x1001e9b0 */
int32_t TV_STDCALL Rule_ClassifyNumber(Token *t)
{
    uint32_t *bits = t->bits;
    uint32_t *prev = NULL;

    Bits_Set(0x13, bits);
    if (t->len == 5)
        Bits_Set(0xa, bits);
    if (t->prev != NULL)
        prev = t->prev->bits;

    switch (t->trail) {
    case 0xaa:
        Bits_Set(0x52, bits);
        Bits_Set(0x36, bits);
        break;
    case 0xba:
        Bits_Set(0x36, bits);
        break;
    case 0:
        if (t->num >= 0 && t->num <= 0x18 && t->next != NULL &&
            t->next->text[0] == 'h') {
            Bits_Set(0x45, bits);
            Bits_Set(9, bits);
        }
        break;
    case ',':
        Bits_Set(0x11, bits);
        Bits_Set(0xc, bits);
        break;
    case '-':
    case '/':
        if (!Bits_Test(0x40, prev) && t->num > 0 && t->num < 0x20 &&
            t->len < 3) {
            Bits_Set(0x40, bits);
            Bits_Set(8, bits);
        }
        break;
    case '.':
        Bits_Set(0x10, bits);
        if (!Bits_Test(0x45, prev) && t->num >= 0 && t->num < 0x19 &&
            t->len < 3) {
            Bits_Set(0x45, bits);
            Bits_Set(9, bits);
        }
        break;
    case ':':
        if (Bits_Test(0x45, prev)) {
            if (t->len == 2 && t->num >= 0 && t->num < 0x3c) {
                Bits_Set(0x43, bits);
                Bits_Set(9, bits);
            }
        } else if (t->len < 3 && t->num >= 0 && t->num < 0x19) {
            Bits_Set(0x45, bits);
            Bits_Set(9, bits);
        }
        break;
    default:
        break;
    }

    if (Bits_Test(0x40, prev)) {
        if (t->num > 0 && t->num < 0xd && t->len < 3) {
            Bits_Set(0x41, bits);
            Bits_Set(8, bits);
        }
    } else if (Bits_Test(0x41, prev)) {
        if ((t->len == 2 && t->num > 0x14) ||
            (t->len == 4 && t->num < 0x7e4)) {
            Bits_Set(0x42, bits);
            Bits_Set(8, bits);
        }
    }
    if (Bits_Test(0x45, prev) && t->len <= 2 && t->num >= 0 &&
        t->num < 0x3c) {
        Bits_Set(0x43, bits);
        Bits_Set(9, bits);
    }
    t->w34 = 0;
    return 1;
}

/* Only the fields Rule_SayRecord reads; the rest is unexamined. */
typedef struct {
    uint8_t  unknown00[0x20];
    uint32_t key;                /* 0x20, matched against the rule's */
    uint8_t  unknown24[6];
    int16_t  text_off;           /* 0x2a, from the start of text[] */
    uint8_t  unknown2c[1];
    char     text[1];            /* 0x2d */
} RuleRec;

/*
 * Say the text of the record the tokenizer attached to a token, and make it
 * agree if the rule asks.
 *
 * The record hangs off Token.d18 and carries a key of its own; the handler
 * does nothing unless that key matches the one the rule passes.  The spacing
 * it settles is Spanish's: a trailing full stop becomes a space unless flag
 * 0x4e says to keep it, a token in front with no trailing character gets a
 * space, and a token with none of its own gets one and flag 0x57.
 *
 * The agreement is Italian's.  A token flagged 0x4f is a unit that follows a
 * number, and when that number is more than one its last letter is made
 * plural: a to e, and e or o to i.  A token flagged 0x50 or 0x51 is a word
 * written without its ending, which it takes from the last letter of the
 * token after it or the one before it -- a, e, i or o in either case, and o
 * for anything else or when there is no such token.
 */
/* @0x10021a30 */
int32_t TV_THISCALL Rule_SayRecord(TextIn *self, Token *t, uint32_t key,
                                   int32_t plural)
{
    const RuleRec *rec;
    const char *src, *other;
    int32_t count = 0;
    char ending = 'o';
    size_t len;

    if (t == NULL)
        return TextIn_Error(self, 0);
    rec = (const RuleRec *)t->d18;
    if (rec == NULL)
        return 0;
    if (rec->key != key)
        return 0;
    src = rec->text + rec->text_off;
    len = strlen(src);
    if (AllocString(&t->text2, (int32_t)len + 5) == -1)
        return TextIn_Error(self, 0);
    memcpy(t->text2, src, len + 1);
    t->d1c = key;
    if (t->trail == '.' && !Bits_Test(0x4e, t->bits))
        t->trail = ' ';
    if (t->prev != NULL && t->prev->trail == 0)
        t->prev->trail = ' ';
    if (t->trail == 0) {
        t->trail = ' ';
        Bits_Set(0x57, t->bits);
    }
    if (plural == 0)
        return 1;

    len = strlen(t->text2);
    if ((int32_t)len < 1)
        return 0;

    if (Bits_Test(0x4f, t->bits)) {
        if (t->prev != NULL)
            count = t->prev->num;
        if (count > 1) {
            char c = t->text2[len - 1];

            if (c == 'a')
                c = 'e';
            else if (c == 'e' || c == 'o')
                c = 'i';
            t->text2[len - 1] = c;
        }
        return 1;
    }

    if (Bits_Test(0x50, t->bits))
        other = t->next != NULL ? t->next->text : NULL;
    else if (Bits_Test(0x51, t->bits))
        other = t->prev != NULL ? t->prev->text : NULL;
    else
        return 1;
    if (other != NULL)
        ending = other[strlen(other) - 1];

    switch (ending) {
    case 'A': case 'a':
        strcat(t->text2, "a");
        break;
    case 'E': case 'e':
        strcat(t->text2, "e");
        break;
    case 'I': case 'i':
        strcat(t->text2, "i");
        break;
    default:
        strcat(t->text2, "o");
        break;
    }
    return 1;
}

/*
 * Opcode 0x64: put one of the interpreter's own words in the token's place.
 *
 * The operand names the word and also goes into both of the token's int16
 * fields.  Spanish's goes on to make the word plural when its last argument
 * says to; Italian's takes the argument and does nothing with it.
 */
/* @0x10021df0 */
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
        Bits_Set(0x57, t->bits);
    } else if (t->trail == '.' && !Bits_Test(0x4e, t->bits)) {
        t->trail = ' ';
    }
    return 1;
}

/* The months, 1 to 12. */
/* @0x100600b8 */
extern const tv_ref g_month_names[13];

/*
 * Opcode 0x82: a fraction, over two tokens.  "3/4" is "tre quarti".
 *
 * The first token is said as a cardinal and the one after it as an ordinal,
 * whose last letter becomes an i when the first counted more than one.  Both
 * are feminine if the first token carries flag 0x52 or one beside it does.
 * Spanish's opcode 0x82 is a different thing, an ordinal with a plural.
 *
 * No input in tests/corpus_it reaches this; tools/fuzz.py's do.
 */
/* @0x1001f3c0 */
int32_t TV_THISCALL Rule_Op82(TextIn *self, Token *t, uint32_t v)
{
    uint32_t want[3] = { 0, 0, 0 };
    /* 0x100 in the original, which twenty-odd digits overrun */
    char buf[0x1000];
    int32_t mode = 2;
    int32_t count = t->num;
    Token *d;

    if (Bits_Test(0x52, t->bits)) {
        mode = 1;
    } else {
        Bits_Set(0x52, want);
        if (Rule_Scan(self, want, t, 1, 2, 1))
            mode = 1;
    }
    if (t->text == NULL)
        return 0;
    Number_Words(t->text, buf, 2, mode);
    Bits_Set(0x37, t->bits);
    if (AllocString(&t->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, buf);
    t->trail = ' ';

    d = t->next;
    if (d->text == NULL)
        return 0;
    Number_Words(d->text, buf, 1, mode);
    if (count > 1)
        buf[strlen(buf) - 1] = 'i';
    Bits_Set(0x37, d->bits);
    if (AllocString(&d->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(d->text2, buf);
    if (d->trail == 0)
        Bits_Set(0x57, d->bits);
    d->trail = ' ';
    d->d1c = v;
    return 1;
}

/*
 * Opcode 0x78: a date.  "3 gennaio 1997".
 *
 * Three tokens at most: the day, which is the ordinal when it is 1 and the
 * cardinal otherwise; the month, by name, after dropping a token flagged
 * 0x12 that stands in the way; and, when a number follows that could be a
 * year -- four digits between 1001 and 2099, or two between 51 and 99 -- that
 * number said in full.  The cursor is left on the last token taken.
 *
 * Italian puts nothing between the parts, where Spanish says "de" and "del".
 *
 * No input in tests/corpus_it reaches this; tools/fuzz.py's do.
 */
/* @0x1001f590 */
int32_t TV_THISCALL Rule_Op78(TextIn *self, Token **tp, uint32_t v)
{
    char buf[0x50];
    Token *t = *tp;
    int32_t mode = Bits_Test(0x52, t->bits) ? 1 : 2;

    Number_Words(t->text, buf, t->num == 1 ? 1 : 2, mode);
    if (AllocString(&t->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, buf);
    t->trail = ' ';
    t->d1c = v;

    t = t->next;
    if (t == NULL)
        return TextIn_Error(self, 0);
    if (Bits_Test(0x12, t->bits)) {
        t = TextIn_RemoveToken(self, t, 1);
        if (t == NULL)
            return TextIn_Error(self, 0);
    }
    if (t->num <= 0 || t->num >= 0xd)
        return 0;
    if (AllocString(&t->text2, 0xc) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, TV_REF(char, g_month_names[t->num]));
    t->trail = ' ';
    t->d1c = v;
    *tp = t;

    t = t->next;
    if (t == NULL || t->is_number == 0)
        return 1;
    if (!((t->len == 4 && t->num > 1000 && t->num < 0x834) ||
          (t->len == 2 && t->num > 50 && t->num < 100)))
        return 1;
    Number_Words(t->text, buf, 4, mode);
    if (AllocString(&t->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, buf);
    t->d1c = v;
    *tp = t;
    return 1;
}
