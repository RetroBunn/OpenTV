/*
 * OpenTV: the wide-band filter, which makes 16000, 22050, 32000, 44100 and 48000 samples a
 * second out of an engine's 11025.  See wide.c.
 */
#ifndef TV_WIDE_H
#define TV_WIDE_H

#include <stdint.h>

#include "tvtts.h"
#include "tv_top.h"

typedef struct tv_wide tv_wide;

/* Whether the filter makes this rate. */
int tv_wide_has(uint32_t hz);

/* A filter for a rate that it makes, or NULL if there is no memory for it. */
tv_wide *tv_wide_new(uint32_t hz);
void tv_wide_free(tv_wide *w);

/* Where the engine is to make the top of it (src/tv_top.h).  NULL for no filter. */
TvTop *tv_wide_top(tv_wide *w);

/* An utterance begins, for `cb`.  From here to its end the engine's callback is
 * tv_wide_event, with the filter for its `user`. */
void tv_wide_begin(tv_wide *w, tvtts_callback cb, void *user);
int TVTTS_CALL tv_wide_event(const tvtts_event *e, void *user);

#endif
