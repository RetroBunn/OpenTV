/*
 * Numbers.
 *
 * Roman numerals, and numbers into words, which is one of the things each language
 * wrote for itself.  French's has the seventies and nineties, and the liaison:
 * what the last word of a number does depends on what is counted.
 */
#include "fr_engine.h"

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
/* @0x10027880 */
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

/* @0x1005aab0 */
extern const char g_str_centieme[];
/* @0x1005aaa8 */
extern const char g_str_cent[];
/* @0x1005aa94 */
extern const char g_str_qvingtieme[];
/* @0x1005aa84 */
extern const char g_str_qvingt[];
/* @0x1005aa78 */
extern const char g_str_soixante[];
/* @0x1005aa70 */
extern const char g_str_et[];
/* @0x1005aa68 */
extern const char g_str_premier[];
/* @0x1005aa60 */
extern const char g_str_e[];
/* @0x1005aa5c */
extern const char g_str_une[];
/* @0x1005aa44 */
extern const char g_str_un[];
/* @0x1005aa54 */
extern const char g_str_zero_word[];
extern const char g_str_space[];

/* Numbers in words: 0 to 19, as they are and as ordinals, the tens likewise,
 * and what a group of three is of. */
/* @0x10059f80 */
extern const tv_ref g_num_units[20];
/* @0x10059fd0 */
extern const tv_ref g_num_units_ord[20];
/* @0x1005a020 */
extern const tv_ref g_num_tens[10];
/* @0x1005a048 */
extern const tv_ref g_num_tens_ord[10];
/* @0x1005a070 */
extern const tv_ref g_num_scale[4];
/* @0x1005a080 */
extern const tv_ref g_num_scale_one[4];
/* @0x1005a090 */
extern const tv_ref g_num_scale_ord[3];

#define WORD(tab, i) TV_REF(char, (tab)[i])

/*
 * The number in `digits`, after what is in `out`.  `kind` is 1 for an ordinal,
 * `mode` 1 for a feminine; `level` is how many groups of three there are after
 * this one and `flags` 1 if any of them is not nought.  Three digits and then
 * the rest, which is put back, so the digits have to be writable.
 *
 * French counts by twenty from sixty on, and says "et" before a one and before
 * the eleven of seventy-one, but not in eighty-one or ninety-one.
 */
/* @0x10022720 */
int32_t TV_CDECL Number_WordsEx(char *digits, char *out, int32_t kind,
                                int32_t mode, int32_t level, int32_t flags)
{
    char group[8];
    size_t len = strlen(digits);
    int32_t only = 1, v, rest, above;

    if (len > 3) {
        only = 0;
        strcpy(group, digits + len - 3);
        v = tv_atoi(group);
        if (v < 0)
            return -1;
        if (v != 0)
            flags |= 1;
        digits[len - 3] = 0;
        above = Number_WordsEx(digits, out, kind, mode, level + 1, flags);
        strcat(digits, group);
        if (above == -1)
            return -1;
        if (kind == 1 && flags == 0 && above != 0)
            strcat(out, WORD(g_num_scale_ord, level % 3));
        else if (above == 1)
            strcat(out, WORD(g_num_scale_one, level % 4));
        else if (above > 1 || level % 4 == 3)
            strcat(out, WORD(g_num_scale, level % 4));
    } else {
        v = tv_atoi(digits);
        if (v < 0)
            return -1;
    }
    if (only)
        out[0] = 0;

    rest = v % 100;
    if (v / 100 != 0) {
        if (v / 100 > 1)
            strcat(out, WORD(g_num_units, v / 100));
        strcat(out, kind == 1 && rest == 0 && level == 0 ? g_str_centieme : g_str_cent);
    }
    if (rest >= 80) {
        rest -= 80;
        strcat(out, kind == 1 && rest == 0 && level == 0 ? g_str_qvingtieme
                                                         : g_str_qvingt);
        if (kind == 1) {
            strcat(out, WORD(g_num_units_ord, rest));
            return v;
        }
    } else if (rest >= 70) {
        rest -= 60;
        strcat(out, g_str_soixante);
        if (kind == 1 && level == 0) {
            strcat(out, WORD(g_num_units_ord, rest));
            return v;
        }
        if (rest == 11)
            strcat(out, g_str_et);
    } else if (rest < 20) {
        if (kind == 1 && level == 0) {
            if (v == 1 && flags == 0) {
                strcat(out, g_str_premier);
            } else {
                strcat(out, g_str_space);
                strcat(out, WORD(g_num_units_ord, rest));
            }
            return v;
        }
    } else {
        int32_t ten = rest / 10;

        rest %= 10;
        if (kind == 1 && rest == 0 && level == 0) {
            strcat(out, WORD(g_num_tens_ord, ten));
        } else {
            strcat(out, WORD(g_num_tens, ten));
            if (ten == 2 && rest > 0)
                strcat(out, g_str_e);
        }
        if (kind == 1) {
            strcat(out, WORD(g_num_units_ord, rest));
            return v;
        }
        if (rest == 1)
            strcat(out, g_str_et);
        else
            goto units;
    }

    if (rest == 1) {
        if (v == 1 && (level % 4 == 1 ||
                       (level > 0 && kind == 1 && flags == 0)))
            return v;           /* "mille", not "un mille" */
        strcat(out, mode == 1 ? g_str_une : g_str_un);
        return v;
    }
units:
    if (v == 0 && level == 0 && only) {
        strcat(out, g_str_zero_word);
        return v;
    }
    if (v > 20)
        strcat(out, g_str_space);
    strcat(out, WORD(g_num_units, rest));
    return v;
}
