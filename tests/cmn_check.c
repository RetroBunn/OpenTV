/*
 * What Mandarin's front end makes of text, for tests/cmn_check.py to hold to the Python:
 * for each line of UTF-8 in the first file, its list of syllables and its frames, into the
 * second.  Links the front end alone, no engine: the phonemes of words in Latin letters are
 * in a third file, a word, a tab and its phonemes to a line.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmn.h"

static char line[1 << 16];
static uint32_t text[1 << 16], at[1 << 16];
static char words[1 << 22];

static int say(void *ctx, const uint32_t *w, size_t n, char *out, size_t room)
{
    char x[1 << 10];
    const char *p;
    size_t i, k = 0;

    (void)ctx;
    x[k++] = '\n';
    for (i = 0; i < n && k + 4 < sizeof x; i++) {
        uint32_t c = w[i];

        if (c < 0x80) {
            x[k++] = (char)c;
        } else if (c < 0x800) {
            x[k++] = (char)(0xc0 | c >> 6);
            x[k++] = (char)(0x80 | (c & 63));
        } else {
            x[k++] = (char)(0xe0 | c >> 12);
            x[k++] = (char)(0x80 | (c >> 6 & 63));
            x[k++] = (char)(0x80 | (c & 63));
        }
    }
    x[k++] = '\t';
    x[k] = 0;
    p = strstr(words, x);
    if (p == NULL)
        return -1;
    p += k;
    k = strcspn(p, "\n");
    if (k + 1 > room)
        return -1;
    memcpy(out, p, k);
    out[k] = 0;
    return 0;
}

int main(int argc, char **argv)
{
    FILE *in = argc > 2 ? fopen(argv[1], "rb") : NULL, *out = argc > 2 ? fopen(argv[2], "wb") : NULL;

    if (in == NULL || out == NULL)
        return 2;
    if (argc > 3) {
        FILE *f = fopen(argv[3], "rb");

        if (f == NULL)
            return 2;
        words[fread(words, 1, sizeof words - 1, f)] = 0;
        fclose(f);
    }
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
        cmn_analyse(text, at, n, say, NULL, &l);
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
