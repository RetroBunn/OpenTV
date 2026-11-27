/*
 * Where the port layer can watch the synthesiser work, and steer one thing.
 *
 * OpenTV: none of this is the original's.  Four places in the engine call out
 * through these pointers, each NULL unless the port has set it -- src/port/
 * tvtts.c sets them for every synth it makes -- so the engine on its own, as
 * the hook build lays it over CGRM_EN, does exactly what it did.  Each is
 * handed the engine and nothing else: the port finds its own synth from
 * Engine.sapi, which is where everything per-synth lives, so the engine's
 * layout is untouched and one synth never sees another's calls.
 *
 *   tv_tap_frame    Synth_Frame has read the 22 tracks of the frame at trk_04,
 *                   before any of the voice's adjustments are made to them:
 *                   the frame exactly as tvtts_speak_frames would take it to
 *                   say the same thing again.
 *   tv_tap_phone    stage 3 is about to write a phoneme from trk_0c, or a
 *                   pause, a breath or a held tone, which comes as a space.
 *                   `flags` is the node's, whose 0x18 bits are its stress.
 *   tv_tap_period   the frame Synth_Frame is building is voiced: the whole
 *                   number of samples its period should last, or 0 to leave
 *                   it as track 17 and the voice's jitter make it.
 *   tv_tap_rebase   Tracks_Op has just taken 0x800 off every position, which
 *                   it does about every twenty seconds to keep them small, so
 *                   a count of frames from the start of an utterance has to
 *                   put it back.
 */
#include "engine.h"

void (*tv_tap_frame)(Engine *self);
void (*tv_tap_phone)(Engine *self, uint32_t sym, uint32_t flags);
int32_t (*tv_tap_period)(Engine *self);
void (*tv_tap_rebase)(Engine *self);
