/*
 * The four parameter setters the SAPI layer calls, and the two diagnostics
 * that were compiled out of the shipping build.
 *
 * Engine_SetPitch, Engine_SetSpeed and Engine_SetVoice are the English
 * engine's, instruction for instruction: store the value, then copy it into
 * all five stage contexts, because a stage reads its own context and never
 * the engine.  Engine_SetSpeed's rate index is the same (wpm - 46) >> 3,
 * including the same two faults -- it runs off the end of a 26-row table
 * above row 25 and wraps unsigned below 46 wpm.  TVTTS_EXT_RATE clamps those
 * here, and Stage2_SetLength in length.c does the rest of what it does.
 *
 * Engine_SetVolume is the one that differs from English.  English scans a
 * table of boundaries; this computes the decibels in x87 and truncates:
 *
 *     fldlg2 ; fild vol ; fmul 1/65535 ; fyl2x ; fmul -10.0 ; _ftol
 *
 * which is log10(vol * (1/65535)) * -10.0, truncated toward zero, then
 * capped at 15.  That is the same step function src/engine/volume.c
 * tabulated for English, reached a different way, so the boundaries are
 * reused here rather than recomputed.  Reusing them is a measurement and
 * not an assumption for Spanish, where unit_es sweeps it against CGRM_ES.DLL
 * over every volume the original accepts.  Italian's Engine_SetVolume is that
 * engine's instruction for instruction, and the corpus runs it at a handful of
 * volumes; the sweep itself has not been brought across.
 *
 * Tabulating rather than calling log10 is the decision src/engine/volume.c
 * explains at length.  What reaches the audio is a step function with a few
 * dozen steps, so a libm that rounds the last bit differently -- another
 * platform, another compiler, or SSE2 in place of the x87 the original used,
 * where fyl2x carries 80 bits of intermediate precision -- would move one
 * boundary by one volume and look exactly like a decompilation bug.
 */
#include "it_engine.h"

/* log10(vol * (1/65535)) * -10.0, truncated, capped at 15.
 *
 * The function is non-increasing in vol -- log10 rises, the negative scale
 * falls, and truncation preserves the order -- so each attenuation owns one
 * contiguous run of volumes and only the ends of the runs need storing.
 * g_atten_bound[k - ES_ATTEN_MIN] is the largest volume whose attenuation is
 * still at least k, and the answer is the largest such k.  Starting the walk
 * at ES_ATTEN_MAX is what caps the result at 15, which is the original's
 * explicit "cmp eax, 0xf".
 *
 * Volumes above 65535 give a negative attenuation, which the original allows:
 * _ftol rounds toward zero rather than down, and nothing clamps the low end.
 */
#define ES_ATTEN_MIN (-48)
#define ES_ATTEN_MAX 15

static const uint32_t g_atten_bound[64] = {
    0xffffffffu, 0xf676c58du, 0xc3c5f567u, 0x9b821c0eu, 0x7b864b48u, 0x621e7b24u,
    0x4df05196u, 0x3de8b0a9u, 0x312d0fe0u, 0x270fd8efu, 0x1f072940u, 0x18a57a27u,
    0x1393cbbdu, 0x0f8d02ceu, 0x0c5a3abau, 0x09cfd91du, 0x07cb3b5bu, 0x0630de77u,
    0x04eae7fcu, 0x03e7fc17u, 0x031a50ecu, 0x0276f29du, 0x01f52df9u, 0x018e19e1u,
    0x013c3912u, 0x00fb2f4fu, 0x00c785efu, 0x009e7ca5u, 0x007de3ffu, 0x0063ff9bu,
    0x004f6e7eu, 0x003f1842u, 0x00321e32u, 0x0027cf63u, 0x001f9f4eu, 0x00191e54u,
    0x0013f3cbu, 0x000fd943u, 0x000c96ccu, 0x0009fff5u, 0x0007f173u, 0x00064f39u,
    0x00050305u, 0x0003fb23u, 0x00032987u, 0x00028308u, 0x0001fec7u, 0x000195b9u,
    0x00014247u, 0x0000cb58u, 0x0000a185u, 0x0000804du, 0x000065e9u, 0x000050f3u,
    0x0000404du, 0x00003313u, 0x00002892u, 0x0000203au, 0x00001999u, 0x00001455u,
    0x00001026u, 0x00000cd4u, 0x00000a30u, 0x00000818u
};

static int32_t Volume_ToAtten(uint32_t vol)
{
    int32_t k = ES_ATTEN_MAX;

    while (k > ES_ATTEN_MIN && vol > g_atten_bound[k - ES_ATTEN_MIN])
        k--;
    return k;
}

/* @0x10008960 */
void TV_THISCALL Engine_SetPitch(Engine *self, int32_t pitch)
{
    int i;

    self->pitch = pitch;
    for (i = 0; i < 5; i++)
        self->stage_ctx[i].pitch = pitch;
}

/*
 * OpenTV: TVTTS_EXT_FINE (src/tv_rate.h), and how long this engine takes at each
 * row: what its tables have, and past them what the cut lengths come to.
 * tools/rate_curve.py measures them.
 */
int tv_it_ext_fine = 0;
int tv_it_ext_glide = 0;

const TvRateCurve tv_it_rate_curve = {
    {
        22798, 22101, 20368, 19156, 18568, 17241, 16332, 15483, 14387,
        12991, 11814, 11014, 10444, 10000,  9543,  9068,  8406,  8023,
         7367,  7058,  7067,  6905,  6515,  6420,  6184,  6093
    },
    0,
    1,      /* retimed: src/tv_retime.h */
    1035    /* row 9 measures 103.5 wpm */
};

/* @0x10008990 */
void TV_THISCALL Engine_SetSpeed(Engine *self, int32_t wpm)
{
    int32_t idx = (int32_t)((uint32_t)(wpm - 46) >> 3);
    int i;

    /* OpenTV: held inside the rows there are with the extension on, and left
     * alone with it off, so the corpus still checks both faults. */
    if (tv_it_ext_rate) {
        if (wpm < 46)
            idx = 0;
        else if (idx > IT_RATE_ROW_MAX)
            idx = IT_RATE_ROW_MAX;
    }
    self->speed_wpm = wpm;
    self->rate_index = idx;
    for (i = 0; i < 5; i++)
        self->stage_ctx[i].rate_index = idx;
    if (tv_it_ext_fine) {
        idx = tv_rate_row(wpm);
        self->rate_index = it_v_rate_row(self->voice, idx, wpm);
        for (i = 0; i < 5; i++)
            self->stage_ctx[i].rate_index =
                it_v_rate_row(self->stage_ctx[i].voice, idx, wpm);
        tv_rate_set(self->rate_st, self->stage_ctx[4].rate_index, wpm);
    }
}

/* Below 0x50 the output is muted instead of attenuated, and the attenuation
 * fields are left holding whatever the last audible volume put there. */
/* @0x100089c0 */
void TV_THISCALL Engine_SetVolume(Engine *self, uint32_t vol)
{
    int32_t att;
    int i;

    if (vol < 0x50) {
        self->mute = 1;
        return;
    }
    self->mute = 0;
    att = Volume_ToAtten(vol);
    self->volume_atten = att;
    for (i = 0; i < 5; i++)
        self->stage_ctx[i].volume_atten = att;
}

/* @0x10008a30 */
void TV_THISCALL Engine_SetVoice(Engine *self, uint32_t voice)
{
    int i;

    /* Ten voices and OpenTV's own, and a number past them is ignored without a
     * word. */
    if (voice >= (uint32_t)(IT_STOCK_VOICES + it_extra_voice_count) &&
        !it_v_defined((int32_t)voice))
        return;
    self->voice = (int32_t)voice;
    for (i = 0; i < 5; i++)
        self->stage_ctx[i].voice = (int32_t)voice;
    /* OpenTV: the row a rate is spoken at is the voice's */
    if (tv_it_ext_fine && self->rate_st[TV_RATE_ROW] != 0)
        Engine_SetSpeed(self, self->speed_wpm);
}

/*
 * The engine's two diagnostics, both compiled down to a bare return in the
 * shipping build.  They are worth writing out rather than leaving bound to
 * the DLL, because the port has to link without them and because a stage
 * that calls one must not be left with a hole.
 *
 * Two call sites still carry their format strings, and they are the only
 * place in the image where a name from the original source survives:
 * sub_1000af40 reports "ERROR: Arith.c Extend():   TCon=%d", which gives
 * that function its name and its file, and sub_1000f0b0 traces
 * "ParL[P_F0]= %d", which says the parameter list is indexed by symbolic
 * names and that P_F0 is one of them.
 *
 * Engine_Trace's first argument is whatever object the caller is tracing --
 * the engine in both sub_1000f0b0 and Extend -- so it is typed as a bare
 * pointer rather than guessed at.
 */
/* @0x10008a60 */
void TV_CDECL Engine_Trace(void *obj, const char *fmt, ...)
{
    (void)obj;
    (void)fmt;
}

/* @0x10008a70 */
void TV_THISCALL Engine_Error(Engine *self, int32_t code)
{
    (void)self;
    (void)code;
}
