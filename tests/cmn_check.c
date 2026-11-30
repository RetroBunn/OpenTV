/*
 * What Mandarin's front end makes of text, for tests/cmn_check.py to hold to the Python:
 * for each line of UTF-8 in the first file, its list of syllables and its frames, into the
 * second.  Links the front end alone, no engine.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmn.h"

static char line[1 << 16];
static uint32_t text[1 << 16], at[1 << 16];

int main(int argc, char **argv)
{
    FILE *in = argc > 2 ? fopen(argv[1], "rb") : NULL, *out = argc > 2 ? fopen(argv[2], "wb") : NULL;

    if (in == NULL || out == NULL)
        return 2;
    while (fgets(line, sizeof line, in) != NULL) {
        size_t n = 0, i = 0, len = strcspn(line, "\r\n");
        cmn_list l;
        cmn_frames f;
        uint32_t k;

        while (i < len) {
            unsigned char c = (unsigned char)line[i];
            uint32_t v = c;
            int m = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4, q;

            if (m > 1)
                v = c & (0xffu >> (m + 1));
            for (q = 1; q < m; q++)
                v = v << 6 | (line[i + (size_t)q] & 63u);
            at[n] = (uint32_t)i;
            text[n++] = v;
            i += (size_t)m;
        }
        memset(&l, 0, sizeof l);
        cmn_analyse(text, at, n, &l);
        cmn_build(&l, 0.77, 0, &f);
        if (l.oom || f.oom)
            return 3;
        k = (uint32_t)l.n;
        fwrite(&k, 4, 1, out);
        fwrite(l.item, 2, l.n, out);
        k = (uint32_t)f.n;
        fwrite(&k, 4, 1, out);
        fwrite(f.frame, CMN_TRACKS, f.n, out);
        cmn_frames_free(&f);
        cmn_list_free(&l);
    }
    fclose(out);
    return 0;
}
