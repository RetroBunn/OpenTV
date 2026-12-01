/*
 * OpenTV: TVTTS_EXT_LONG, and the second ring.
 *
 * The words of a text go on from the tokenizer to a ring of 4096 characters, ten at a
 * time, and those that are left when it has all been read, up to two hundred and ten, all
 * at once.  By then a number is the words for it, and eighty numbers are more than there
 * is room for; and what there is no room for is lost.  So a word waits until there is room
 * for all of it, and the speak loop comes back for those that are left.
 *
 * A character is two at most by then, a letter and its accent, and a command is its letter,
 * a length and up to sixteen numbers.  An empty ring has room for any word.
 */
#ifndef TV_ROOM_H
#define TV_ROOM_H

#include <string.h>

static int tv_has_room(Engine *self, const Token *t)
{
    const char *s = t->text2 != NULL ? t->text2 : t->text;
    int32_t need = 2 * (s != NULL ? (int32_t)strlen(s) : 0) + 2 + 20;

    return self->mid_rd == self->mid_wr || Engine_MidFree(self) >= need;
}

#endif
