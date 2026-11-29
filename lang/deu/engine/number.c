/*
 * Numbers in words.
 *
 * The words run together, as German's do: "dreiundzwanzig",
 * "zweitausendsechsundzwanzig".  They are spelled for the seven-bit set the
 * rest of the engine works in, fuenf and zwoelf and dreissig, and the spelling
 * rules take it from there.
 */
#include "de_engine.h"

/* 0 to 19, as they are and as ordinals; the tens likewise */
/* @0x10057378 */
extern const tv_ref g_num_units[20];
/* @0x100573c8 */
extern const tv_ref g_num_units_ord[20];
/* @0x10057418 */
extern const tv_ref g_num_tens[10];
/* @0x10057440 */
extern const tv_ref g_num_tens_ord[10];
/* a thousand, a million, a milliard and a billion: of more than one, of one,
 * and as ordinals */
/* @0x10057468 */
extern const tv_ref g_num_scale[4];
/* @0x10057478 */
extern const tv_ref g_num_scale_one[4];
/* @0x10057488 */
extern const tv_ref g_num_scale_ord[4];
/* @0x10057498 */
extern const tv_ref g_month_names[13];

#define WORD(table, i)  TV_REF(char, table[i])

/*
 * One group of three digits, after everything above it has been said.
 *
 * `kind` is 1 for an ordinal and 2 for a number, `depth` how many groups stand
 * below this one.  The string of digits is cut short as it is gone through,
 * and the caller's is left so.  Four digits beginning with a one and not "10"
 * are said as hundreds: "neunzehnhundert".  The answer is the value of the
 * group, which is what decides between one million and two, or -1 if it would
 * not read.
 */
/* @0x1001e420 */
int32_t TV_CDECL Number_WordsEx(char *digits, char *out, int32_t kind,
                                int32_t mode, int32_t depth)
{
    char group[8];
    int32_t n = (int32_t)strlen(digits);
    int32_t v, rest;

    if (n <= 3 ||
        (n == 4 && depth == 0 && digits[0] == '1' && digits[1] != '0')) {
        strcpy(group, digits);
        out[0] = 0;
    } else {
        int32_t k = depth % 4;

        strcpy(group, digits + n - 3);
        digits[n - 3] = 0;
        v = Number_WordsEx(digits, out, kind, mode, depth + 1);
        if (v == -1)
            return -1;
        if (kind == 2) {
            if (v == 1)
                strcat(out, WORD(g_num_scale_one, k));
            else if (v > 1 || k == 3)
                strcat(out, WORD(g_num_scale, k));
        } else {
            strcat(out, WORD(g_num_scale_ord, k));
        }
    }

    v = tv_atoi(group);
    if (v < 0)
        return -1;
    rest = v % 100;
    if (v >= 100) {
        if (v >= 200)
            strcat(out, WORD(g_num_units, v / 100));
        strcat(out, kind == 1 && rest == 0 ? " hundertste " : " hundert ");
    }
    if (rest < 20) {
        if (v == 1 && depth % 4 == 1)
            return v;               /* "tausend", not "eintausend" */
        strcat(out, depth == 0 && kind == 1 ? WORD(g_num_units_ord, rest)
                                            : WORD(g_num_units, rest));
        return v;
    }
    if (rest % 10 != 0) {
        strcat(out, WORD(g_num_units, rest % 10));
        strcat(out, "und");
    }
    strcat(out, kind == 1 && depth == 0 ? WORD(g_num_tens_ord, rest / 10)
                                        : WORD(g_num_tens, rest / 10));
    return v;
}

/* Always 0, where the other engines give back the number. */
/* @0x1001e8a0 */
int32_t TV_CDECL Number_Words(char *digits, char *out, int32_t kind,
                              int32_t mode)
{
    Number_WordsEx(digits, out, kind, mode, 0);
    return 0;
}

/*
 * Opcode 74: a fraction, this token over the next one.  The one below is the
 * ordinal with an l on the end, "dritte" and "drittel", and two is "halb".
 * Before a feminine it is "eine" and "halbe" -- or was meant to be: the "eine"
 * is put in a buffer that Number_Words then starts again.
 */
/* @0x1001e8d0 */
int32_t TV_THISCALL Rule_Op82(TextIn *self, Token *t, uint32_t v)
{
    /* 0x100 in the original */
    char buf[0x1000];
    Token *d = t->next;
    int32_t mode = 2;

    if (d == NULL)
        return 0;
    if (Bits_Test(0x42, d->bits) && d->num == 2)
        mode = 1;
    if (t->text == NULL)
        return 0;
    Number_Words(t->text, buf, 2, mode);
    Bits_Set(0x25, t->bits);
    if (AllocString(&t->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, buf);
    t->trail = ' ';
    t->d1c = v;

    if (d->num == 2) {
        strcpy(buf, mode == 1 ? "halbe" : "halb");
    } else {
        if (d->text == NULL)
            return 0;
        Number_Words(d->text, buf, 1, mode);
        strcat(buf, "l");
    }
    Bits_Set(0x25, d->bits);
    if (AllocString(&d->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(d->text2, buf);
    if (d->trail == 0)
        Bits_Set(0x47, d->bits);
    d->trail = ' ';
    d->d1c = v;
    return 1;
}

/*
 * Opcode 71: a date, as far as it goes: the day as an ordinal, the month, and
 * the year if what follows is one.
 *
 * To a year of four digits the original adds a string it never wrote, what is
 * on its stack in front of its buffer.  No rule asks for this opcode, so there
 * is nothing to say what that is.
 */
/* @0x1001eb00 */
int32_t TV_THISCALL Rule_Op78(TextIn *self, Token **tp, uint32_t v)
{
    /* 0x50 in the original, which no year and few days can fill */
    char buf[0x1000];
    Token *t = *tp;

    if (t->text == NULL)
        return 0;
    Number_Words(t->text, buf, 1, 2);
    if (AllocString(&t->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, buf);
    t->trail = ' ';
    t->d1c = v;

    t = t->next;
    if (t == NULL)
        return TextIn_Error(self, 0);
    if (t->num <= 0 || t->num >= 0xd)
        return 0;
    if (AllocString(&t->text2, 0xc) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, WORD(g_month_names, t->num));
    t->trail = ' ';
    t->d1c = v;
    *tp = t;

    t = t->next;
    if (t == NULL || t->is_number == 0)
        return 1;
    if (!((t->len == 4 && t->num > 0x3e8 && t->num < 0x834) ||
          (t->len == 2 && t->num > 0x32 && t->num < 0x64)))
        return 1;
    Number_Words(t->text, buf, 2, 2);
    if (AllocString(&t->text2, (int32_t)strlen(buf) + 5) == -1)
        return TextIn_Error(self, 0);
    strcpy(t->text2, buf);
    t->d1c = v;
    *tp = t;
    return 1;
}
