/*
 * OpenTV: TVTTS_EXT_LONG, a text of any length.
 *
 * What is to be said goes into a ring of 4096 characters, and Engine_Feed puts it there
 * ten lines at a time, or twenty in the engines of 1995, without asking whether they fit.
 * What does not is lost:  a line is cut where the ring is full, and so are lines in the
 * middle of a text whose paragraphs are long.  A line of more than 32767 characters comes
 * to a negative number of them, and none is said.  And what ends a text, which is nine
 * characters of commands, can be cut like anything else, and the engines of 1995 then look
 * for the rest of a command for ever.
 *
 * So a text that may not fit comes this way instead, and one that does is Engine_Feed's,
 * as it was.  A line at a time goes in, done to as Engine_Feed does, for as long as there
 * is room; one that has more to it than there is room for goes in as far as a space, and the
 * rest of it after.  The engine cannot tell, since it takes a character at a time and is
 * given more before it has come to the end of what it has.  It must not run out in the middle
 * of a word, which would be two, or of a command, which would be none, and that is what
 * the space is for.
 *
 * Before including this an engine says TV_FEED_LINES, how many lines it takes at a time;
 * TV_FEED_STOP, what it ends a short line with; TV_FEED_WORD(t), the first of the words that
 * have been read and not gone on; and, if it reads a line of capitals as words and leaves out
 * a line that has none, TV_FEED_TIDY.
 */
#ifndef TV_FEED_H
#define TV_FEED_H

#include <stdint.h>

/* What the ring has room for:  one place is never used, Engine_InPut keeps nine for
 * Engine_InUnget, and Engine_InPutEnd wants nine places of its own. */
#define TV_FEED_KEEP  9
#define TV_FEED_END   9

/* A line that has been begun and not ended, and whether it is being read in small letters. */
typedef struct {
    int mid, caps;
} TvFeed;

/* Whether all of it goes into an empty ring, whatever is done to its lines: each has a newline
 * after it, and a short one a stop of two characters. */
static int tv_feed_fits(const char *text, uint32_t len)
{
    const uint32_t most = 4095 - TV_FEED_KEEP - TV_FEED_END;
    uint32_t i, n = len + 3;

    for (i = 0; i < len && n <= most; i++)
        if (text[i] == '\n' || text[i] == '\r')
            n += 3;
    return n <= most;
}

static int tv_feed_alpha(uint8_t c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* A command, from its ESC, to after the letter that it ends with. */
static uint32_t tv_feed_command(const char *text, uint32_t len, uint32_t i)
{
    i += 2;
    while (i < len && !tv_feed_alpha((uint8_t)text[i]))
        i++;
    return i < len ? i + 1 : len;
}

static int tv_feed_is_command(const char *text, uint32_t len, uint32_t i)
{
    return text[i] == 0x1b && i + 1 < len && text[i + 1] == '[';
}

/*
 * How far to go from p:  to the end of the line, if it is no more than `most` characters,
 * and if it is more, to where it can be cut.  That is after a space or before a command, or
 * where there is neither in all of it, anywhere.
 */
static uint32_t tv_feed_line(const char *text, uint32_t len, uint32_t p, uint32_t most,
                             int by_lines, int *whole)
{
    uint32_t i = p, cut = p, next;

    *whole = 1;
    while (i < len) {
        uint8_t c = (uint8_t)text[i];

        if (by_lines && (c == '\n' || c == '\r'))
            return i;
        if (tv_feed_is_command(text, len, i)) {
            cut = i;
            next = tv_feed_command(text, len, i);
        } else {
            next = i + 1;
        }
        if (next - p > most) {
            *whole = 0;
            return cut > p ? cut : p + most;
        }
        i = next;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
            cut = i;
    }
    return i;
}

#ifdef TV_FEED_TIDY
static int tv_feed_symbol(uint8_t c)
{
    switch (c) {
    case 0xa2: case 0xa3: case 0xa5: case 0xa7: case 0xa9: case 0xae: case 0xb1:
    case 0xb6: case 0xbc: case 0xbd: case 0xbe: case 0xd7: case 0xf7:
        return 1;
    default:
        return 0;
    }
}

/* Whether a line is all in capitals, and whether it has no words, as Engine_Feed has it; and
 * where it ends.  Once it is neither, the rest of it is not looked at. */
static uint32_t tv_feed_kind(const char *text, uint32_t len, uint32_t p, int *caps, int *wordless)
{
    uint32_t i = p;

    *caps = *wordless = 1;
    while (i < len && text[i] != '\n' && text[i] != '\r') {
        uint8_t c = (uint8_t)text[i];

        if (tv_feed_is_command(text, len, i)) {
            *wordless = 0;
            if (i + 3 < len && text[i + 2] == '1' && text[i + 3] == 'I')
                *caps = 0;
            i = tv_feed_command(text, len, i);
            continue;
        }
        if (tv_islower(c) || c > 0x7f)
            *caps = 0;
        if (tv_isalnum(c) || c > 0xbf || tv_feed_symbol(c))
            *wordless = 0;
        if (!*caps && !*wordless)
            break;
        i++;
    }
    return i;
}
#endif

/* Characters, in small letters if that is how they are read; a command is as it is. */
static void tv_feed_put(Engine *self, const char *text, uint32_t len, uint32_t p, uint32_t e, int caps)
{
    while (p < e) {
        if (caps && tv_feed_is_command(text, len, p)) {
            uint32_t to = tv_feed_command(text, len, p);

            for (; p < to && p < e; p++)
                Engine_InPut(self, (uint8_t)text[p]);
            continue;
        }
#ifdef TV_FEED_TIDY
        Engine_InPut(self, caps ? (uint8_t)tv_tolower((uint8_t)text[p]) : (uint8_t)text[p]);
#else
        Engine_InPut(self, (uint8_t)text[p]);
#endif
        p++;
    }
}

/* As much as there is room for of what is left of a text, in place of Engine_Feed. */
static void tv_feed_long(Engine *self, TvFeed *f, const char *text, uint32_t len, uint32_t *ppos)
{
    int lines = 0, any = 0;

    if (*ppos == 0) {
        self->feed_pos = 0;
        f->mid = f->caps = 0;
    }
    while (self->feed_pos < len && lines < TV_FEED_LINES) {
        int32_t room = Engine_InFree(self) - TV_FEED_KEEP - 3;
        uint32_t p = self->feed_pos, e, n;
        int whole, caps = 0, wordless = 0;

        if (room <= 0)
            break;
        e = tv_feed_line(text, len, p, (uint32_t)room, self->preformat != 0, &whole);
        if (!self->preformat) {
            tv_feed_put(self, text, len, p, e, 0);
            self->feed_pos = e;
            any = 1;
            if (!whole)
                break;
            continue;
        }
        if (!whole && lines > 0)
            break;                      /* when there is more room it may be */
#ifdef TV_FEED_TIDY
        if (f->mid) {
            caps = f->caps;
        } else {
            uint32_t end = tv_feed_kind(text, len, p, &caps, &wordless);

            if (wordless) {             /* all of it has been looked at */
                whole = 1;
                e = end;
            }
        }
#else
        (void)wordless;
#endif
        any = 1;
        if (!whole) {
            tv_feed_put(self, text, len, p, e, caps);
            self->feed_pos = e;
            f->mid = 1;
            f->caps = caps;
            break;
        }

        /* the end of a line, and what is done to it there */
        n = e;
        while (n > p && (text[n - 1] == ' ' || text[n - 1] == '\t' || (e == len && text[n - 1] == 0)))
            n--;
        self->feed_pos = e;
        if (e < len) {
            self->feed_pos++;
            if (self->feed_pos < len && text[self->feed_pos] == (text[e] == '\n' ? '\r' : '\n'))
                self->feed_pos++;
        } else if (n == p && !f->mid) {
            break;                      /* nothing after the last newline */
        }
#ifdef TV_FEED_TIDY
        if (wordless && n > p && !f->mid) {
            Engine_InPut(self, '.');
        } else
#endif
        if (n > p) {
#ifndef TV_FEED_TIDY
            self->fmt = 1;
#endif
            tv_feed_put(self, text, len, p, n, caps);
            if (n - p < 0x28 && !f->mid) {
                char d = text[n - 1];

                if (d != '.' && d != '!' && d != '?' && d != ',' && d != ';') {
                    const char *stop = TV_FEED_STOP;

                    for (; *stop != 0; stop++)
                        Engine_InPut(self, (uint8_t)*stop);
                }
            }
#ifndef TV_FEED_TIDY
        } else if (!f->mid && self->fmt != 0) {
            Engine_InPut(self, '.');
            self->fmt = 0;
#endif
        }
        Engine_InPut(self, '\n');
        f->mid = f->caps = 0;
        lines++;
    }
    /* What ends it goes in whole or waits. */
    if (self->feed_pos >= len && Engine_InFree(self) >= TV_FEED_KEEP + TV_FEED_END) {
        Engine_InPutEnd(self);
        self->item_done = 1;
        any = 1;
    }
    if (any)
        self->st_input_empty = 0;
    *ppos = self->feed_pos;
}

/*
 * At the start of an utterance: what was left of the one before, if it was stopped.  The
 * engine's reset is not of this.  It would not know that it had a new text, and would say
 * the words that it had read of the old one, two hundred and ten of them at most, and then
 * go on to the new.
 */
static void tv_feed_forget(Engine *self)
{
    TextIn *t = self->textin;

    if (t != NULL)
        while (TV_FEED_WORD(t) != NULL)
            TextIn_RemoveToken(t, TV_FEED_WORD(t), 1);
    self->item_done = 1;
}

/*
 * The text an utterance is, by whichever way it goes in.  `at` is how far in it is, and the
 * answer whether any of it, or the end of it, went in now.
 */
static int tv_feed(Engine *self, TvFeed *f, int longer, const char *text, uint32_t len, uint32_t *ppos)
{
    uint32_t was = *ppos;

    if (longer)
        tv_feed_long(self, f, text, len, ppos);
    else
        Engine_Feed(self, text, len, ppos);
    return *ppos != was || self->item_done;
}

#endif
