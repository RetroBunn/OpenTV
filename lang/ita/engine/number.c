/*
 * Numbers.
 *
 * Roman numerals, and numbers into words.  The second is one of the things
 * each language wrote for itself: Spanish's Number_Words is a 33-byte door
 * onto a recursive Number_WordsEx, and Italian's makes the ordinals itself
 * before going through it.
 */
#include "it_engine.h"

/*
 * A Roman numeral's value, or -1 if the string is not one.
 *
 * One letter at a time, with a look at the next so that the subtractive pairs
 * come out right: CD and CM, IV and IX, XL and XC.  Every letter also has a
 * set of letters it is allowed to be followed by, and anything outside that
 * set -- or outside C D I L M V X at all -- makes the whole string not a
 * numeral.  So IL and VX are refused rather than added up, and the check is
 * what makes "MIX" a number and "MIXED" a word.
 *
 * It does not check that the letters descend, so IXIX comes out as 18.
 */
/* @0x10022c70 */
int32_t TV_CDECL Roman_Value(const char *s)
{
    int32_t total = 0;
    int32_t i = 1;
    uint8_t c = (uint8_t)s[0];

    for (;;) {
        int32_t next = (int32_t)(int8_t)s[i];

        /* the original bounds every look-ahead at 'X' before its table */
        if (c == 'C' || c == 'D' || c == 'I' || c == 'L' || c == 'M' ||
            c == 'X') {
            if ((uint32_t)next > 0x58u)
                return -1;
        }
        switch (c) {
        case 'C':
            if (next == 'D') {
                total += 400;
                i++;
            } else if (next == 'M') {
                total += 900;
                i++;
            } else if (next == 0 || next == 'C' || next == 'I' ||
                       next == 'L' || next == 'V' || next == 'X') {
                total += 100;
            } else {
                return -1;
            }
            break;
        case 'D':
            if (next == 0 || next == 'C' || next == 'I' || next == 'L' ||
                next == 'V' || next == 'X')
                total += 500;
            else
                return -1;
            break;
        case 'I':
            if (next == 'V') {
                total += 4;
                i++;
            } else if (next == 'X') {
                total += 9;
                i++;
            } else if (next == 0 || next == 'I') {
                total += 1;
            } else {
                return -1;
            }
            break;
        case 'L':
            if (next == 0 || next == 'I' || next == 'V' || next == 'X')
                total += 50;
            else
                return -1;
            break;
        case 'M':
            if (next == 0 || next == 'C' || next == 'D' || next == 'I' ||
                next == 'L' || next == 'M' || next == 'V' || next == 'X')
                total += 1000;
            else
                return -1;
            break;
        case 'V':
            if (next == 0 || next == 'I')
                total += 5;
            else
                return -1;
            break;
        case 'X':
            if (next == 'C') {
                total += 90;
                i++;
            } else if (next == 'L') {
                total += 40;
                i++;
            } else if (next == 0 || next == 'I' || next == 'V' ||
                       next == 'X') {
                total += 10;
            } else {
                return -1;
            }
            break;
        default:
            return -1;
        }
        c = (uint8_t)s[i];
        if (c == 0)
            return total;
        i++;
    }
}

/* The words: zero to nineteen, their ordinals, the tens, and the names of
 * the groups of three -- for an ordinal, for one of them, and for several. */
/* @0x1005ff98 */
extern const tv_ref g_num_units[20];
/* @0x1005ffe8 */
extern const tv_ref g_num_ordinals[20];
/* @0x10060038 */
extern const tv_ref g_num_tens[10];
/* @0x100600a8 */
extern const tv_ref g_num_group_ord[4];
/* @0x10060098 */
extern const tv_ref g_num_group_one[4];
/* @0x10060088 */
extern const tv_ref g_num_group_many[4];
/* "z\351ro" */
/* @0x10060aa0 */
extern const char g_num_zero[];

/*
 * A run of digits in words, appended to `out`.  Returns the value of the
 * last three digits, or -1 if they are not a number.
 *
 * It works from the right.  Past three digits it cuts the last three off,
 * calls itself on what is in front with the depth one higher, names the group
 * it has just said -- Mille for a single one, Mila for more, and so on, the
 * capital being how the next stage knows to stress it -- and puts the three
 * digits back, so `digits` has to be writable and comes back as it was.
 * Then the three digits: the hundreds, then either a name from zero to
 * nineteen or a ten and a unit, with the ten's last vowel dropped before
 * uno and otto.
 *
 *   style 1   an ordinal: the last part comes from the ordinals, and for
 *             mode 1 a final o becomes a
 *   style 4   a count of things: a final one is "uno", or "una" for mode 1,
 *             where the plain style says "un"
 *
 * `more` is nonzero when something other than zeros lies to the right, and
 * is only passed down; nothing reads it.  A lone 1 in the thousands is not
 * said, the group name being enough, and zero is said only when it is the
 * whole number.
 */
/* @0x1001ece0 */
int32_t TV_CDECL Number_WordsEx(char *digits, char *out, int32_t style,
                                int32_t mode, int32_t depth, int32_t more)
{
    int32_t top = 1;
    int32_t len = (int32_t)strlen(digits);
    int32_t v, r, rem, units;
    char tail[8];
    size_t l;

    if (len > 3) {
        top = 0;
        strcpy(tail, digits + len - 3);
        v = tv_atoi(tail);
        if (v < 0)
            return -1;
        if (v != 0)
            more |= 1;
        digits[len - 3] = 0;
        r = Number_WordsEx(digits, out, style, mode, depth + 1, more);
        strcat(digits, tail);
        if (r == -1)
            return -1;
        if (style == 1)
            strcat(out, TV_REF(char, g_num_group_ord[depth % 3]));
        else if (r == 1)
            strcat(out, TV_REF(char, g_num_group_one[depth % 3]));
        else if (r > 1 || depth % 3 == 2)
            strcat(out, TV_REF(char, g_num_group_many[depth % 3]));
    } else {
        v = tv_atoi(digits);
        if (v < 0)
            return -1;
    }

    if (top != 0)
        out[0] = 0;
    rem = v % 100;
    if (v >= 100) {
        if (v >= 200)
            strcat(out, TV_REF(char, g_num_units[v / 100]));
        strcat(out, " cento ");
    }

    if (rem < 0x14) {
        if (v == 0 && depth == 0 && top != 0) {
            strcat(out, g_num_zero);
            return v;
        }
        if (v == 1 && depth % 3 == 1)
            return v;
        if (style == 1) {
            strcat(out, TV_REF(char, g_num_ordinals[rem]));
            if (mode == 1) {
                l = strlen(out);
                if (out[l - 1] == 'o')
                    out[l - 1] = 'a';
            }
            return v;
        }
        if (style == 4 && rem == 1 && depth == 0) {
            strcat(out, mode == 1 ? "una" : "uno");
            return v;
        }
        strcat(out, TV_REF(char, g_num_units[rem]));
        return v;
    }

    units = rem % 10;
    strcat(out, TV_REF(char, g_num_tens[rem / 10]));
    if (units == 1 || units == 8) {
        l = strlen(out);
        out[l - 1] = 0;
    }
    if (style == 4 && units == 1) {
        strcat(out, mode == 1 ? "una" : "uno");
        return v;
    }
    strcat(out, TV_REF(char, g_num_units[units]));
    return v;
}

/*
 * A number in words.  Returns what Number_WordsEx does.
 *
 * Everything but an ordinal goes straight through.  An ordinal of one digit
 * does too, and comes out of the table of ordinals.  A longer one is made
 * the way Italian makes them: the cardinal, less its last vowel, with -esimo
 * on the end, or -esima for mode 1.  The vowel stays when the number ends in
 * 3 or 6 outside the teens -- ventitreesimo, ventiseiesimo -- and after an
 * n; a trailing space goes along with the letter before it.  Ten is the one
 * that has to be said by name.
 */
/* @0x1001f230 */
int32_t TV_CDECL Number_Words(char *digits, char *out, int32_t style,
                              int32_t mode)
{
    int32_t len, n;
    size_t l;

    if (style != 1)
        return Number_WordsEx(digits, out, style, mode, 0, 0);
    len = (int32_t)strlen(digits);
    if (len < 2)
        return Number_WordsEx(digits, out, 1, mode, 0, 0);

    n = Number_WordsEx(digits, out, 2, mode, 0, 0);
    if (n == 10) {
        strcpy(out, mode == 1 ? "decima" : "decimo");
        return n;
    }
    if (digits[len - 2] == '1' ||
        (digits[len - 1] != '3' && digits[len - 1] != '6')) {
        l = strlen(out);
        if (out[l - 1] == ' ')
            out[l - 2] = 0;
        else if (out[l - 1] != 'n')
            out[l - 1] = 0;
    }
    strcat(out, mode == 1 ? "esima" : "esimo");
    return n;
}
