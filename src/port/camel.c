/*
 * Where one word is written as two: `CamelCase` said as `Camel Case`, under
 * TVTTS_EXT_CAMEL.
 *
 * The engine has no notion of it.  A capital inside a word reaches the
 * letter-to-sound rules and changes nothing, so `CamelCase` renders byte for
 * byte what `camelcase` renders and the two words run together.  NVDA splits
 * such words above its drivers, which is why the add-on sounded right where the
 * speak window did not, so this belongs in the library: `tv`, the speak window
 * and the SAPI voice then all agree.  English and Spanish both call it.
 *
 * Returns how many spaces the text wants; with `buf` non-NULL it writes the
 * split text there, which needs `len` plus that many bytes.
 *
 * Nothing inside an escape, `ESC [ ... <letter>`, is touched, and `ESC[1I` and
 * `ESC[0I` are watched going past, because between them the text is phonemes
 * rather than words and a capital names a different phoneme: split, `HeLO`
 * would become `He LO`.
 */
#include <stddef.h>

#include "tvtts_port.h"

#define ESC 27

size_t tv_camel_split(const char *t, size_t len, char *buf)
{
    size_t i, added = 0;
    int phone = 0;

    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)t[i];

        if (c == ESC) {
            /* copy the escape whole, and note a switch of input mode */
            int val = 0, seen = 0;

            while (i < len) {
                c = (unsigned char)t[i];
                if (buf != NULL)
                    buf[i + added] = (char)c;
                if (c >= '0' && c <= '9') {
                    val = val * 10 + (c - '0');
                    seen = 1;
                } else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                    if (c == 'I')
                        phone = seen ? (val != 0) : 0;
                    break;              /* the letter ends it */
                }
                i++;
            }
            continue;
        }

        /*
         * A capital after a lowercase letter or a digit starts a word.  So does
         * a capital that follows another capital and is followed by a lowercase
         * letter, which is what keeps `HTMLParser` from coming out as
         * `H T M L Parser`; an all-capitals word has no such letter after it and
         * stays whole.
         */
        if (!phone && c >= 'A' && c <= 'Z' && i > 0) {
            unsigned char prev = (unsigned char)t[i - 1];
            unsigned char next = (i + 1 < len) ? (unsigned char)t[i + 1] : 0;
            int prev_low = (prev >= 'a' && prev <= 'z') ||
                           (prev >= '0' && prev <= '9');
            int prev_up = (prev >= 'A' && prev <= 'Z');
            int next_low = (next >= 'a' && next <= 'z');

            if (prev_low || (prev_up && next_low)) {
                if (buf != NULL)
                    buf[i + added] = ' ';
                added++;
            }
        }
        if (buf != NULL)
            buf[i + added] = (char)c;
    }
    return added;
}
