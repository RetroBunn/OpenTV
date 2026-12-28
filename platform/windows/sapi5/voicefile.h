/*
 * One voice in a file, to send to somebody: what the NVDA add-on exports and imports
 * (platform/windows/nvda/synthDrivers/_opentvVoices.py), so that a voice made in one can
 * be used in the other.
 */
#ifndef TV_VOICEFILE_H
#define TV_VOICEFILE_H

#include "settings.h"

#define TV_WHY 400

/* A voice out of a file, with number 0.  If it cannot be had the answer is 0, and `why`,
 * of TV_WHY characters, says so to the person. */
int tv_file_read(const WCHAR *path, TvCustom *v, WCHAR *why);
/* A Win32 error code. */
DWORD tv_file_write(const WCHAR *path, const TvCustom *v);

#endif
