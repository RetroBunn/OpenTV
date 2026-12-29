/*
 * Common definitions for the TruVoice decompilation.
 *
 * The same sources build two ways:
 *   TV_HOOK_BUILD  32-bit, linked into the harness; each decompiled function
 *                  replaces the original inside the running CGRM_EN.DLL, and
 *                  structs must match the original layout exactly.
 *   (default)      portable standalone build.
 *
 * Address annotations: a comment of the form  / * @0x1002c810 * /  directly
 * before a declaration names the function/global's address in CGRM_EN.DLL
 * (tools/gen_hookmap.py reads these).
 */
#ifndef TV_COMMON_H
#define TV_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(TV_HOOK_BUILD)
#  if !defined(__i386__)
#    error "the hook build must be compiled for 32-bit x86"
#  endif
/* Original calling conventions (MSVC 4.2): member functions pass `this` in
 * ECX and pop their own arguments. */
#  define TV_THISCALL __attribute__((thiscall))
#  define TV_STDCALL  __attribute__((stdcall))
#  define TV_CDECL    __attribute__((cdecl))
#  define TV_LAYOUT_ASSERT(x) _Static_assert(x, #x)
#else
/* Nothing outside the engine calls into it, so the standalone build can use
 * the compiler's own convention throughout. */
#  define TV_THISCALL
#  define TV_STDCALL
#  define TV_CDECL
/* The object still has the original's layout wherever pointers are four
 * bytes wide, and one place (layout.c) reaches into it by raw offset, so
 * keep checking it there too. */
#  if defined(__i386__)
#    define TV_LAYOUT_ASSERT(x) _Static_assert(x, #x)
#  else
#    define TV_LAYOUT_ASSERT(x) _Static_assert(1, "layout differs off 32-bit x86")
#  endif
#endif

#define TV_COUNTOF(a) (sizeof(a) / sizeof((a)[0]))

/*
 * The voice in track 21, whose high four bits it has.  Fifteen of them is as far as that
 * goes, and from there the low four, which are 0 in every one of Centigram's voices,
 * count on.  Nothing in a text can put a fifteen there: ESC[21;<n>l stops at 127.
 */
#define TV_V_TRACK(v)   ((v) < 15 ? (v) << 4 : 0xf0 | ((v) - 15))
#define TV_V_OF(track)  (((track) & 0xf0) != 0xf0 ? ((track) & 0xf0) >> 4 : 15 + ((track) & 15))

/*
 * A voice of OpenTV's own can raise its formants by nearly half, and then a frame that is
 * high already would be read for past the end of the tables: a third formant over the
 * top of the band, and a width over 716 hertz, which is as far as theirs goes.  One that
 * a caller makes can go further yet, both ways, so the first two formants have an end too,
 * and a width stays wide enough to die away.  Its third formant stops short of the top,
 * where the resonance is as good as two and squeals.  `p` is the 22 tracks, after the
 * voice's percentages.
 */
static inline void tv_v_within(int32_t *p, int32_t top, int32_t changed)
{
    int32_t i;

    if (changed && p[11] * 16 > top * 25 / 32)
        p[11] = (top * 25 / 32) >> 4;

    for (i = 9; i < 11; i++)
        if (p[i] > 380)
            p[i] = 380;
    if (p[11] * 16 >= top)
        p[11] = (top - 0xa) >> 4;
    for (i = 13; i < 16; i++)
        p[i] = p[i] > 358 ? 358 : p[i] < 15 ? 15 : p[i];
}

/* A level that has to go in 16 bits, and is not to come out with its sign turned over. */
static inline int16_t tv_v_held(int32_t v)
{
    return (int16_t)(v > 0x7fff ? 0x7fff : v < -0x7fff ? -0x7fff : v);
}

/* The same of a voice that a caller has changed, and of any other what the original would
 * store. */
static inline int16_t tv_v_kept(int32_t changed, int32_t v)
{
    return changed ? tv_v_held(v) : (int16_t)v;
}

/*
 * What a filter of the synthesizer comes to, `twice` twice and `once` over 32768.  The
 * original's sum is of 32 bits, and one that is too much for them comes out with its sign
 * turned over, which a filter goes on answering for good, at the top of its voice.  Of the
 * voices the engines came with only Josefa gets there, in Spanish, where TVTTS_EXT_LIMIT has
 * the sum in full.  One that a caller has changed can, and has it always.
 */
static inline int32_t tv_v_sum(int32_t changed, int32_t twice, int32_t once)
{
    int64_t v;

    if (!changed)
        return (int32_t)((uint32_t)twice * 2u + (uint32_t)once) >> 15;
    v = ((int64_t)twice * 2 + once) >> 15;
    return v > 0x7fff ? 0x7fff : v < -0x7fff ? -0x7fff : (int32_t)v;
}

/*
 * How much noise a voice that is `part` hundredths noise has.  Most of it is where the ear
 * is keenest, so as much of it as there was voice is a good deal louder: past a quarter,
 * which is as breathy as a voice of the library's is, it goes up more slowly, and a
 * whisper is about as loud as the voice was.
 */
static inline int32_t tv_v_noisy(int32_t part)
{
    return part <= 25 ? part : 25 + (part - 25) / 7;
}

#endif
