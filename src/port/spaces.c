/*
 * A space that does not break is a space (OpenTV, TVTTS_EXT_WORDS).
 *
 * Web pages and word processors have it wherever a line should not end: "10 am", "Dr. Smith",
 * "12 500".  It is 0xa0 in cp1252, and none of the engines takes it for a space.  They ran what
 * is on either side of it together, so that in English "Hello world" was one word, "10 am"
 * had the word "am" in it, and "12 500" was "one two five zero zero".
 *
 * They get a plain one instead.  The German, Spanish and Italian engines read 12 500 as one
 * number with that.  The English engine says "twelve five hundred", and wants a comma there.
 * It gets one where the space keeps thousands together, and not in a telephone number.
 *
 * It is done in place, a character for a character.  French has its own, with the signs that
 * go with a number (lang/fra/port/symbols_fr.c), and Mandarin does it as it reads a text.
 */
#include <stddef.h>

#include "tvtts_port.h"

#define HARD 0xa0

static int digit(const char *t, size_t len, size_t i)
{
    return i < len && t[i] >= '0' && t[i] <= '9';
}

static size_t digits(const char *t, size_t len, size_t i)
{
    size_t n = 0;

    while (digit(t, len, i + n))
        n++;
    return n;
}

static int hard(const char *t, size_t len, size_t i)
{
    return i < len && (unsigned char)t[i] == HARD;
}

/* Where a number ends that begins at i and has its thousands kept apart by these spaces, as in
 * 1 250 000; or nought.  `after` is for one that comes after such a space itself. */
static size_t thousands(const char *t, size_t len, size_t i, int after)
{
    size_t first = digits(t, len, i), end = i + first;

    if (first < 1 || first > 3 || t[i] == '0')
        return 0;
    /* the end of something longer: a telephone number, a date, a decimal */
    if (i > 0 && (t[i - 1] == '+' || t[i - 1] == '.' || t[i - 1] == ',' || t[i - 1] == '/' ||
                  (t[i - 1] == '-' && i > 1 && digit(t, len, i - 2)) ||
                  (after && i > 1 && digit(t, len, i - 2))))
        return 0;
    while (hard(t, len, end) && digit(t, len, end + 1)) {
        if (digits(t, len, end + 1) != 3)
            return 0;
        end += 4;
    }
    /* 12 500,50 has a comma of its own */
    if (end == i + first || (end < len && (t[end] == ',' || t[end] == '-') &&
                             digit(t, len, end + 1)))
        return 0;
    return end;
}

void tv_plain_spaces(char *t, size_t len, int commas)
{
    size_t i, end = 0;
    int after = 0;                      /* the last was one of them, and is not any more */

    for (i = 0; i < len; i++) {
        if (commas && i >= end && digit(t, len, i) && (i == 0 || !digit(t, len, i - 1)))
            end = thousands(t, len, i, after);
        after = hard(t, len, i);
        if (after)
            t[i] = i < end ? ',' : ' ';
    }
}
