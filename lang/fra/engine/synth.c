/*
 * The synthesiser's step.
 *
 * Engine_Step calls this once per pass.  It generates one frame of audio
 * when there is one to generate, clears the flag that said so, and notices
 * when the parameter tracks have run dry.  Then it runs the parameter-list
 * builder whatever happened, which is the function the image's one surviving
 * trace string calls ParL.
 *
 * The three guards at the top are the same three flags Synth_Gate works on,
 * read here rather than through it: the hold from ESC[H, the busy flag, and
 * the one that says a frame is due.
 */
#include "fr_engine.h"

/* @0x100077c0 */
uint8_t TV_THISCALL Synth_Step(Engine *self)
{
    if (self->synth_hold == 0 && self->synth_busy == 0 &&
        self->synth_19ad != 0) {
        if (self->w_212e != 0)
            Synth_Generate(self, self->sample_rate, self->filt_coef);
        self->synth_19ad = 0;
        if (self->trk_04 == self->trk_08)
            self->synth_busy = 1;
    }
    Prosody_Build(self);
    return 1;
}
